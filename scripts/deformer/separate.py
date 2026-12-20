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

CHECKPOINTS = ["deformer_m.pt", "deformer_paper_adv.pt", "deformer_paper.pt", "deformer_s.pt"]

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
             "und deformer_m.pt in den Downloads-Ordner laden.")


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
    sel = torch.tensor(idx)

    print("  0%|", flush=True)
    with torch.inference_mode():
        for i, s in enumerate(starts):
            chunk = wav[:, s:s + seg].unsqueeze(0)
            try:
                out = model(chunk.to(device))
            except Exception as e:  # MPS op missing or out of memory: continue on CPU
                if device.type == "cpu":
                    raise
                log(f"{device} failed ({e}); falling back to CPU")
                device = torch.device("cpu")
                model.to(device)
                out = model(chunk)
            out = out[0, sel].float().cpu()                                  # [k, C, seg]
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
