#!/bin/bash
# StemSplit backend installer for macOS (and Linux).
# Creates a private Python environment with audio-separator, a bundled ffmpeg
# and pre-downloads both models (~1.6 GB). Run once:  bash install-backend-mac.sh
set -euo pipefail

if [[ "$(uname)" == "Darwin" ]]; then
  DIR="$HOME/Library/Application Support/StemSplit"
else
  DIR="${XDG_CONFIG_HOME:-$HOME/.config}/StemSplit"
fi
mkdir -p "$DIR/bin" "$DIR/models"

# Pick a Python 3.10 - 3.13
PY=""
for c in python3.13 python3.12 python3.11 python3.10 python3; do
  if command -v "$c" >/dev/null 2>&1; then
    v=$("$c" -c 'import sys;print(sys.version_info[0]*100+sys.version_info[1])')
    if (( v >= 310 && v <= 313 )); then PY="$c"; break; fi
  fi
done
if [[ -z "$PY" ]]; then
  echo "Python 3.10-3.13 nicht gefunden."
  echo "Installieren mit:  brew install python@3.12   oder von https://www.python.org/downloads/"
  exit 1
fi
echo "Benutze $($PY --version)"

"$PY" -m venv "$DIR/venv"
"$DIR/venv/bin/pip" install --upgrade pip
"$DIR/venv/bin/pip" install "audio-separator[cpu]==0.49.1" audioread imageio-ffmpeg

# ffmpeg from imageio-ffmpeg, so no Homebrew is needed
FF=$("$DIR/venv/bin/python" -c 'import imageio_ffmpeg;print(imageio_ffmpeg.get_ffmpeg_exe())')
ln -sf "$FF" "$DIR/bin/ffmpeg"

cat > "$DIR/stemsplit-backend.sh" <<LAUNCH
#!/bin/bash
# Called by the StemSplit plugin. DAWs start plugins with a minimal PATH, so set it here.
export PATH="$DIR/bin:$DIR/venv/bin:/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin"
export PYTORCH_ENABLE_MPS_FALLBACK=1
export PYTHONUNBUFFERED=1
exec "$DIR/venv/bin/audio-separator" "\$@"
LAUNCH
chmod +x "$DIR/stemsplit-backend.sh"

echo "Lade Modelle (einmalig, ca. 1,6 GB)..."
"$DIR/stemsplit-backend.sh" --download_model_only -m mel_band_roformer_vocals_fv4_gabox.ckpt --model_file_dir "$DIR/models"
"$DIR/stemsplit-backend.sh" --download_model_only -m BS-Roformer-SW.ckpt --model_file_dir "$DIR/models"

echo ""
echo "Fertig. StemSplit-Backend liegt in: $DIR"
