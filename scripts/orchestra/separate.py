"""StemSplit orchestra mode: MVSep Mega 53 (BS-Roformer, ZFTurbo, MIT) with low memory use.

Only the requested stems are accumulated, so a long track does not need
53 full-length buffers (that alone would be >5 GB for a 5 minute song).

Usage:
  separate.py INPUT --model_dir DIR --output_dir DIR --stems strings,brass,... [--overlap 2] [--chunk_seconds 10]

Prints tqdm-style "NN%|" progress lines (the plugin parses them).
Writes "<name>_(<Label>).wav" for every requested stem.
"""
import argparse
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import numpy as np
import soundfile as sf
import librosa
import torch
import yaml

MODEL_CKPT = "mvsep_mega_model_bs_roformer_53_stems_v1.ckpt"
MODEL_YAML = "mvsep_mega_model_bs_roformer_53_stems.yaml"

# StemSplit stem id -> (model instrument, file label)
STEMS = {
    "strings":    ("strings", "Strings"),
    "woodwind":   ("woodwind", "Woodwinds"),
    "brass":      ("brass", "Brass"),
    "percussion": ("percussion", "Percussion"),
    "timpani":    ("timpani", "Timpani"),
    "harp":       ("harp", "Harp"),
    "piano":      ("piano", "Piano"),
    "vocals":     ("vocal", "Vocals"),
}


def log(msg):
    print(time.strftime("%H:%M:%S"), "-", msg, flush=True)


def pick_device():
    if torch.backends.mps.is_available():
        return torch.device("mps")
    if torch.cuda.is_available():
        return torch.device("cuda")
    return torch.device("cpu")


def window(size, fade):
    w = torch.ones(size)
    w[:fade] = torch.linspace(0, 1, fade)
    w[-fade:] = torch.linspace(1, 0, fade)
    return w


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("input")
    ap.add_argument("--model_dir", required=True)
    ap.add_argument("--output_dir", required=True)
    ap.add_argument("--stems", required=True)
    ap.add_argument("--overlap", type=int, default=2)
    ap.add_argument("--chunk_seconds", type=float, default=0, help="0 = model default (10 s)")
    args = ap.parse_args()

    wanted = [s for s in args.stems.split(",") if s in STEMS]
    if not wanted:
        sys.exit("No valid stems requested")

    with open(os.path.join(args.model_dir, MODEL_YAML)) as f:
        config = yaml.load(f, Loader=yaml.FullLoader)
    instruments = list(config["training"]["instruments"])
    idx = [instruments.index(STEMS[s][0]) for s in wanted]

    from models.bs_roformer.bs_roformer import BSRoformer

    log("Loading model " + MODEL_CKPT)
    model_cfg = dict(config["model"])
    model = BSRoformer(**model_cfg)
    state = torch.load(os.path.join(args.model_dir, MODEL_CKPT), map_location="cpu", weights_only=False)
    if isinstance(state, dict) and "state_dict" in state:
        state = state["state_dict"]
    model.load_state_dict(state)
    del state
    device = pick_device()
    model = model.to(device).eval()
    log(f"Device: {device}")

    sr = config["audio"]["sample_rate"]
    mix, _ = librosa.load(args.input, sr=sr, mono=False)
    if mix.ndim == 1:
        mix = np.stack([mix, mix])
    mix = torch.from_numpy(mix[:2].astype(np.float32))

    chunk = int(args.chunk_seconds * sr) if args.chunk_seconds > 0 else int(config["audio"]["chunk_size"])
    overlap = max(1, args.overlap)
    step = chunk // overlap
    fade = chunk // 10
    border = chunk - step
    length = mix.shape[-1]
    padded = length > 2 * border and border > 0
    if padded:
        mix = torch.nn.functional.pad(mix.unsqueeze(0), (border, border), mode="reflect").squeeze(0)

    total = mix.shape[-1]
    result = torch.zeros((len(idx), 2, total), dtype=torch.float32)
    counter = torch.zeros(total, dtype=torch.float32)
    win = window(chunk, fade)
    idx_t = torch.tensor(idx, device=device)

    starts = list(range(0, total, step))
    with torch.inference_mode():
        for n, i in enumerate(starts):
            part = mix[:, i:i + chunk]
            seg = part.shape[-1]
            mode = "reflect" if seg > chunk // 2 else "constant"
            part = torch.nn.functional.pad(part.unsqueeze(0), (0, chunk - seg), mode=mode).to(device)
            out = model(part)                      # (1, 53, 2, chunk)
            out = out.index_select(1, idx_t)[0].float().cpu()
            del part

            w = win.clone()
            if i == 0:
                w[:fade] = 1
            if i + step >= total:
                w[-fade:] = 1
            result[..., i:i + seg] += out[..., :seg] * w[:seg]
            counter[i:i + seg] += w[:seg]
            del out
            if device.type == "mps":
                torch.mps.empty_cache()

            pct = int(100 * (n + 1) / len(starts))
            print(f"\r{pct:3d}%|{'#' * (pct // 10):<10}| {n + 1}/{len(starts)}", flush=True)

    result /= counter.clamp_min(1e-8)
    if padded:
        result = result[..., border:-border]
    result = result.nan_to_num_(0.0).numpy()

    os.makedirs(args.output_dir, exist_ok=True)
    base = os.path.splitext(os.path.basename(args.input))[0]
    for k, s in enumerate(wanted):
        path = os.path.join(args.output_dir, f"{base}_({STEMS[s][1]}).wav")
        sf.write(path, result[k].T, sr, subtype="FLOAT")
        log("Wrote " + path)


if __name__ == "__main__":
    main()
