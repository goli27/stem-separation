"""StemSplit: audio stem -> MIDI with Spotify Basic Pitch (Apache-2.0), ONNX model, no TensorFlow.

Usage: to_midi.py INPUT.wav OUTPUT.mid [--drums]
Prints "NN%|" progress lines for the plugin.
"""
import argparse
import logging
import sys
import warnings

logging.disable(logging.WARNING)   # basic_pitch warns about missing TF/CoreML on import
warnings.filterwarnings("ignore")


def progress(p):
    print(f"\r{p:3d}%|", flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("input")
    ap.add_argument("output")
    ap.add_argument("--onset", type=float, default=0.5, help="onset threshold (lower = more notes)")
    ap.add_argument("--frame", type=float, default=0.3, help="frame threshold")
    ap.add_argument("--min_note_ms", type=float, default=80.0)
    args = ap.parse_args()

    progress(5)
    from basic_pitch import ICASSP_2022_MODEL_PATH
    from basic_pitch.inference import predict
    progress(20)

    _, midi, notes = predict(
        args.input,
        model_or_model_path=ICASSP_2022_MODEL_PATH,
        onset_threshold=args.onset,
        frame_threshold=args.frame,
        minimum_note_length=args.min_note_ms,
        melodia_trick=True,
    )
    progress(90)
    midi.write(args.output)
    progress(100)
    print(f"Wrote {args.output} ({len(notes)} notes)", flush=True)
    if not notes:
        sys.exit(2)


if __name__ == "__main__":
    main()
