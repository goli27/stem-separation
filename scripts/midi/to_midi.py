"""StemSplit: audio stem -> MIDI with Spotify Basic Pitch (Apache-2.0), ONNX model, no TensorFlow.

Usage: to_midi.py INPUT OUTPUT.mid [--clean off|normal|strong] [--onset X --frame Y]

INPUT is a stem WAV or, in the plugin's "Nur MIDI" mode, any audio file (M4A/AAC etc. are
decoded with the bundled ffmpeg first, librosa cannot read them).

Cleanup (default "normal"): audio-to-MIDI tools often chop one long tone into many short
re-attacks (tremolo, vibrato, bow changes, reverb dips). We join consecutive notes of the
same pitch when the gap is short AND the model saw no clear new attack there, i.e. the
onset probability at the second note is weak or the tone never really stopped sounding.
"Strong" also removes short octave/fifth ghost notes and tiny blips.

Prints "NN%|" progress lines for the plugin.
"""
import argparse
import logging
import os
import shutil
import subprocess
import sys
import tempfile
import warnings

logging.disable(logging.WARNING)   # basic_pitch warns about missing TF/CoreML on import
warnings.filterwarnings("ignore")

import numpy as np

CLEAN = {
    # max_gap: longest gap that may be bridged (s)
    # audio_attack: audio onset strength (relative to the track's 95th percentile) that counts as a new attack
    # model_attack: Basic Pitch onset probability for that pitch that confirms a new attack
    # blip: drop quiet notes shorter than this (s); ghosts: drop quiet octave/twelfth doubles
    "off":    None,
    "normal": dict(max_gap=0.15, audio_attack=0.20, model_attack=0.30, blip=0.0, ghosts=False),
    "strong": dict(max_gap=0.30, audio_attack=0.30, model_attack=0.40, blip=0.09, ghosts=True),
}


def progress(p):
    print(f"\r{p:3d}%|", flush=True)


def clean_notes(notes, model_output, cfg, audio_path):
    """notes: list of (start, end, pitch, amplitude, bends).

    A boundary between two same-pitch notes is a real re-attack only if BOTH the audio
    shows an attack there (spectral flux) AND the model's onset head agrees for that pitch.
    Tremolo, vibrato and bow changes move the model's onset but barely the flux, so they get joined.
    """
    import librosa
    from basic_pitch.note_creation import model_frames_to_time
    MIDI_OFFSET = 21   # lowest piano key, row 0 of the model output

    onset = model_output["onset"]           # (frames, 88)
    times = model_frames_to_time(onset.shape[0])

    y, sr = librosa.load(audio_path, sr=22050, mono=True)
    env = librosa.onset.onset_strength(y=y, sr=sr, hop_length=256, aggregate=np.median)
    env_t = librosa.times_like(env, sr=sr, hop_length=256)
    nz = env[env > 0]
    env = env / (np.percentile(nz, 95) if nz.size else 1.0)

    def audio_attack(t):
        i = int(np.searchsorted(env_t, t))
        return float(env[max(0, i - 3):i + 4].max()) if env.size else 0.0

    def fr(t):
        return int(np.clip(np.searchsorted(times, t), 0, len(times) - 1))

    def onset_peak(pitch, t):
        i, k = fr(t), pitch - MIDI_OFFSET
        if not 0 <= k < onset.shape[1]:
            return 1.0
        return float(onset[max(0, i - 2):i + 3, k].max())

    notes = [list(n) for n in notes]
    by_pitch = {}
    for n in notes:
        by_pitch.setdefault(n[2], []).append(n)

    merged = []
    for pitch, ns in by_pitch.items():
        ns.sort(key=lambda n: n[0])
        cur = ns[0]
        for nxt in ns[1:]:
            gap = nxt[0] - cur[1]
            re_attack = (audio_attack(nxt[0]) >= cfg["audio_attack"]
                         and onset_peak(pitch, nxt[0]) >= cfg["model_attack"])
            if gap <= cfg["max_gap"] and not re_attack:
                cur[1] = max(cur[1], nxt[1])
                cur[3] = max(cur[3], nxt[3])
                if cur[4] is not None and nxt[4] is not None:
                    cur[4] = list(cur[4]) + list(nxt[4])
            else:
                merged.append(cur)
                cur = nxt
        merged.append(cur)

    if cfg["blip"] > 0:
        merged = [n for n in merged if n[1] - n[0] >= cfg["blip"] or n[3] > 0.6]

    if cfg["ghosts"]:
        # Quiet notes an octave/twelfth/two octaves above a louder note that covers them.
        keep = []
        for n in merged:
            ghost = False
            for m in merged:
                if m is n or n[2] - m[2] not in (12, 19, 24):
                    continue
                overlap = min(n[1], m[1]) - max(n[0], m[0])
                if overlap > 0.8 * (n[1] - n[0]) and n[3] < 0.6 * m[3]:
                    ghost = True
                    break
            if not ghost:
                keep.append(n)
        merged = keep

    merged.sort(key=lambda n: (n[0], n[2]))
    return [tuple(n) for n in merged]


DIRECT = (".wav", ".aif", ".aiff", ".flac", ".ogg", ".mp3")


def decodable_copy(path):
    """Returns (path librosa can read, temp dir to delete or None)."""
    if path.lower().endswith(DIRECT):
        return path, None
    ff = shutil.which("ffmpeg")
    if not ff:
        try:
            import imageio_ffmpeg
            ff = imageio_ffmpeg.get_ffmpeg_exe()
        except Exception:
            return path, None
    tmp = tempfile.mkdtemp(prefix="stemsplit-midi-")
    wav = os.path.join(tmp, "audio.wav")
    r = subprocess.run([ff, "-v", "error", "-y", "-i", path, "-vn", wav],
                       stdin=subprocess.DEVNULL, capture_output=True, text=True)
    if r.returncode != 0 or not os.path.exists(wav):
        shutil.rmtree(tmp, ignore_errors=True)
        print("Audiodatei nicht lesbar: " + (r.stderr.strip().splitlines() or ["ffmpeg-Fehler"])[-1], flush=True)
        sys.exit(1)
    return wav, tmp


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("input")
    ap.add_argument("output")
    ap.add_argument("--clean", choices=list(CLEAN), default="normal")
    ap.add_argument("--onset", type=float, default=0.5, help="onset threshold (lower = more notes)")
    ap.add_argument("--frame", type=float, default=0.3, help="frame threshold")
    ap.add_argument("--min_note_ms", type=float, default=80.0)
    args = ap.parse_args()

    progress(5)
    audio, tmp = decodable_copy(args.input)
    try:
        convert(args, audio)
    finally:
        if tmp:
            shutil.rmtree(tmp, ignore_errors=True)


def convert(args, audio):
    from basic_pitch import ICASSP_2022_MODEL_PATH
    from basic_pitch.inference import predict
    from basic_pitch.note_creation import note_events_to_midi
    progress(20)

    model_output, midi, notes = predict(
        audio,
        model_or_model_path=ICASSP_2022_MODEL_PATH,
        onset_threshold=args.onset,
        frame_threshold=args.frame,
        minimum_note_length=args.min_note_ms,
        melodia_trick=True,
    )
    progress(85)

    raw = len(notes)
    if CLEAN[args.clean]:
        notes = clean_notes(notes, model_output, CLEAN[args.clean], audio)
        midi = note_events_to_midi(notes)
    progress(95)
    midi.write(args.output)
    progress(100)
    print(f"Wrote {args.output} ({len(notes)} notes, {raw} before cleanup)", flush=True)
    if not notes:
        sys.exit(2)


if __name__ == "__main__":
    main()
