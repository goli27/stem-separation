"""StemSplit DeFormer mode: Meta FAIR DeFormer (12 stems in one pass).

Weights: https://huggingface.co/facebook/DeFormer (CC-BY-NC 4.0, non-commercial,
gated: accept the terms on Hugging Face once, then download a checkpoint).
Code: https://github.com/facebookresearch/DeFormer (CC-BY-NC 4.0), installed with --no-deps,
we only need its model and checkpoint loader (torch). Audio I/O and resampling via
soundfile/librosa, which StemSplit already has.

Usage:
  separate.py INPUT --model_dir DIR --output_dir DIR --stems vocals,strings,... [--overlap 0.5]

Looks for a checkpoint in --model_dir (deformer_m.pt, deformer_paper_adv.pt,
deformer_paper.pt, deformer_s.pt). If none is there it also looks in ~/Downloads
and moves the file into --model_dir.

Prints tqdm-style "NN%|" progress lines (the plugin parses them).
Writes "<name>_(<Label>).wav" for every requested stem.
"""
import argparse
import os
import shutil
import sys
import time

import numpy as np
import soundfile as sf
import torch

# DeFormer-S first: on an M1 with 16 GB it needs ~45 s per 4 s window, M needs ~180 s and swaps.
CHECKPOINTS = ["deformer_s.pt", "deformer_m.pt", "deformer_paper_adv.pt", "deformer_paper.pt"]

# StemSplit stem id -> (DeFormer slot, file label)
STEMS = {
    "vocals":     ("vocals", "Vocals"),
    "drums":      ("drums", "Drums"),
    "bass":       ("bass", "Bass"),
    "piano":      ("piano", "Piano"),
    "acguitar":   ("ac_guitar", "Acoustic Guitar"),
    "eguitar":    ("e_guitar", "Electric Guitar"),
    "winds":      ("wind", "Winds"),
    "keys":       ("keys", "Keys"),
    "strings":    ("strings", "Strings"),
    "mallets":    ("pitched_perc", "Mallets"),
    "sitar":      ("sitar", "Sitar"),
    "sfx":        ("sfx", "SFX"),
}


def log(msg):
    print(time.strftime("%H:%M:%S"), "-", msg, flush=True)


def find_checkpoint(model_dir, explicit=None):
    if explicit:
        return explicit
    for name in CHECKPOINTS:
        p = os.path.join(model_dir, name)
        if os.path.isfile(p) and os.path.getsize(p) > 1_000_000:
            return p
    downloads = os.path.expanduser("~/Downloads")
    for name in CHECKPOINTS:
        p = os.path.join(downloads, name)
        if os.path.isfile(p) and os.path.getsize(p) > 1_000_000:
            target = os.path.join(model_dir, name)
            log(f"Uebernehme {p} -> {target}")
            os.makedirs(model_dir, exist_ok=True)
            shutil.move(p, target)
            return target
    sys.exit("DeFormer-Modell fehlt: auf huggingface.co/facebook/DeFormer Bedingungen akzeptieren "
             "und deformer_s.pt in den Downloads-Ordner laden.")


def _rows(fn, x, chunk):
    """Apply fn to x [N, ...] in slices of `chunk` rows, writing into one output buffer."""
    out = torch.empty_like(x)
    for i in range(0, x.shape[0], chunk):
        out[i:i + chunk] = fn(x[i:i + chunk])
    return out


def _demix_block(block, x, chunk):
    """AxialJointBlock.forward for B=1, x [K, Fr, T, C], in row slices to cap peak memory."""
    K, Fr, T, C = x.shape
    h = _rows(block.time_attn, x.permute(1, 0, 2, 3).reshape(Fr, K * T, C), chunk)
    x = h.view(Fr, K, T, C).permute(1, 0, 2, 3)
    del h
    h = _rows(block.freq_attn, x.permute(2, 0, 1, 3).reshape(T, K * Fr, C), chunk)
    del x
    x = h.view(T, K, Fr, C).permute(1, 2, 0, 3).contiguous()
    del h
    flat = x.view(K * Fr, T, C)
    for i in range(0, flat.shape[0], chunk):
        flat[i:i + chunk] = block.mlp(flat[i:i + chunk])
    return x


def _fusion(fusion, x, skip, chunk):
    """JointFusionLayer over frequency-row slices (each row is attended on its own)."""
    out = torch.empty_like(x)
    for i in range(0, x.shape[2], chunk):
        out[:, :, i:i + chunk] = fusion(x[:, :, i:i + chunk], skip[:, :, i:i + chunk])
    return out


def separate_window(model, mix, sel, chunk=16, half=False):
    """Same result as model(mix)[:, sel] for B=1, but with much less memory and work:
    the De-Mix bottleneck runs in row slices, and only the requested stems are decoded
    (the decoder treats every stem separately, so the others are simply skipped)."""
    import torch.nn.functional as F
    from deformer.model.blocks import PerSlotReadout
    cfg = model.cfg
    L = mix.shape[-1]
    spec = model._stft(F.pad(mix, (0, cfg.stft_padding())))
    latent, levels = model._encode(spec)
    bn = model.bottleneck
    _, C, Fr, T = latent.shape
    # Optional float16 on the Apple GPU for the heavy middle part (STFT/iSTFT stay float32).
    amp = torch.autocast(mix.device.type, dtype=torch.float16, enabled=half and mix.device.type != "cpu")
    with amp:
        h = _bottleneck(bn, latent, Fr, T, chunk)
    del latent
    outs = []
    for k in sel:
        with amp:
            x = (bn.contract(h[k]) * bn.affine_scale[k] + bn.affine_shift[k]).permute(2, 0, 1).unsqueeze(0)
            for fusion, up, (skip, sizes, sizes_in) in zip(model.fusions, model.upsamplers, reversed(levels)):
                x = _fusion(fusion, x, skip, 8 * chunk)
                x = up.slots[k](x, sizes, sizes_in) if isinstance(up, PerSlotReadout) else up(x, sizes, sizes_in)
        outs.append(model._istft(x.float(), 1)[0, 0, :, :L])
    return torch.stack(outs)                                              # [k, C, L]


def _bottleneck(bn, latent, Fr, T, chunk):
    h = bn.expand(latent[0].permute(1, 2, 0)).view(Fr, T, bn.n_slots, bn.width)
    h = h.permute(2, 0, 1, 3) + bn.embed                                 # [K, Fr, T, width]
    for block in bn.blocks:
        h = _demix_block(block, h, chunk)
    return h


def pick_device():
    if torch.backends.mps.is_available():
        return torch.device("mps")
    if torch.cuda.is_available():
        return torch.device("cuda")
    return torch.device("cpu")


def read_audio(path, sr):
    try:
        wav, file_sr = sf.read(path, dtype="float32", always_2d=True)
        wav = wav.T
    except Exception:
        import librosa  # mp3/m4a via audioread/ffmpeg
        wav, file_sr = librosa.load(path, sr=None, mono=False)
        wav = np.atleast_2d(wav).astype(np.float32)
    if wav.shape[0] == 1:
        wav = np.repeat(wav, 2, axis=0)
    wav = wav[:2]
    if file_sr != sr:
        import librosa
        wav = librosa.resample(wav, orig_sr=file_sr, target_sr=sr, res_type="soxr_hq")
    return np.ascontiguousarray(wav), file_sr


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("input")
    ap.add_argument("--model_dir", required=True)
    ap.add_argument("--output_dir", required=True)
    ap.add_argument("--stems", required=True)
    ap.add_argument("--overlap", type=float, default=0.5, help="window overlap fraction in [0, 1)")
    ap.add_argument("--ckpt", default=None)
    ap.add_argument("--device", default=None)
    ap.add_argument("--half", action="store_true", help="float16 on the GPU (faster, less memory)")
    ap.add_argument("--max_windows", type=int, default=0, help="stop after N windows (speed test)")
    args = ap.parse_args()

    wanted = [s for s in args.stems.split(",") if s in STEMS]
    if not wanted:
        sys.exit("No valid stems requested")

    from deformer.inference import load_model

    ckpt = find_checkpoint(args.model_dir, args.ckpt)
    log(f"Loading model {os.path.basename(ckpt)}")
    model = load_model(ckpt, "cpu")
    cfg = model.cfg
    idx = [cfg.sources.index(STEMS[s][0]) for s in wanted]

    device = torch.device(args.device) if args.device else pick_device()
    model.to(device)
    log(f"Device: {device}")

    mix, in_sr = read_audio(args.input, cfg.sample_rate)
    n = mix.shape[-1]
    seg = cfg.segment_samples
    overlap = min(max(args.overlap, 0.0), 0.9)
    hop = max(1, int(round(seg * (1 - overlap))))

    wav = torch.from_numpy(mix)
    wav = torch.nn.functional.pad(wav, (0, max(0, seg - n)))
    total = wav.shape[-1]
    starts = list(range(0, max(total - seg, 0) + 1, hop))
    if starts[-1] + seg < total:
        starts.append(total - seg)

    # Same overlap-add as deformer.inference.Separator, but only the requested stems are kept
    # (12 full-length float buffers would be ~1.4 GB for a 5 minute song) and progress is printed.
    weight = torch.hann_window(seg, periodic=True).clamp_min(1e-2)
    acc = torch.zeros(len(idx), wav.shape[0], total)
    norm = torch.zeros(total)

    print("  0%|", flush=True)
    with torch.inference_mode():
        for i, s in enumerate(starts):
            chunk = wav[:, s:s + seg].unsqueeze(0)
            try:
                t0 = time.time()
                out = separate_window(model, chunk.to(device), idx, half=args.half)
            except Exception as e:  # MPS op missing or out of memory: continue on CPU
                if device.type == "cpu":
                    raise
                log(f"{device} failed ({e}); falling back to CPU")
                device = torch.device("cpu")
                model.to(device)
                if hasattr(torch, "mps"):
                    torch.mps.empty_cache()
                out = separate_window(model, chunk, idx)
            out = out.float().cpu()                                          # [k, C, seg]
            if device.type == "mps":
                torch.mps.empty_cache()
            if i == 0:
                log(f"first window: {time.time() - t0:.1f} s on {device}, {len(starts)} windows in total")
            if args.max_windows and i + 1 >= args.max_windows:
                log("stopping early (--max_windows)")
                return
            acc[..., s:s + seg] += out * weight
            norm[s:s + seg] += weight
            print(f"{int(100 * (i + 1) / len(starts)):3d}%|", flush=True)

    acc = (acc / norm.clamp_min(1e-8))[..., :n].numpy()

    os.makedirs(args.output_dir, exist_ok=True)
    name = os.path.splitext(os.path.basename(args.input))[0]
    for k, stem_id in enumerate(wanted):
        audio = acc[k]
        if in_sr != cfg.sample_rate:
            import librosa  # give the DAW the song's own sample rate back
            audio = librosa.resample(audio, orig_sr=cfg.sample_rate, target_sr=in_sr, res_type="soxr_hq")
            out_sr = in_sr
        else:
            out_sr = cfg.sample_rate
        path = os.path.join(args.output_dir, f"{name}_({STEMS[stem_id][1]}).wav")
        sf.write(path, audio.T, out_sr, subtype="FLOAT")
        log(f"Wrote {path}")


if __name__ == "__main__":
    main()
