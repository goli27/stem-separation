#!/bin/bash
# StemSplit backend installer for macOS.
# Creates a private Python 3.12 (via uv) with audio-separator, a bundled ffmpeg,
# the orchestra-mode script, the DeFormer mode, and pre-downloads all models (~2.9 GB).
# DeFormer weights (Meta, CC-BY-NC, gated on Hugging Face) are not downloaded automatically:
# accept the terms on huggingface.co/facebook/DeFormer and put deformer_s.pt (small model; M is too slow on Apple Silicon) into ~/Downloads.
# Run once (and again after updates):  bash scripts/install-backend-mac.sh
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
MEGA_URL="https://github.com/ZFTurbo/Music-Source-Separation-Training/releases/download/v1.0.21"
DEFORMER_COMMIT="5adac7a7b51dab825457565a207fcfaae3d838cd"

if [[ "$(uname)" == "Darwin" ]]; then
  DIR="$HOME/Library/Application Support/StemSplit"
else
  DIR="${XDG_CONFIG_HOME:-$HOME/.config}/StemSplit"
fi
mkdir -p "$DIR/bin" "$DIR/models"

# Private Python 3.12 via uv (no Homebrew or system Python needed).
UV_VERSION="0.14.0"
case "$(uname -s)-$(uname -m)" in
  Darwin-arm64)  UV_TRIPLE="aarch64-apple-darwin" ;;
  Darwin-x86_64) UV_TRIPLE="x86_64-apple-darwin" ;;
  Linux-x86_64)  UV_TRIPLE="x86_64-unknown-linux-gnu" ;;
  Linux-aarch64) UV_TRIPLE="aarch64-unknown-linux-gnu" ;;
  *) echo "Nicht unterstuetzte Plattform: $(uname -s) $(uname -m)"; exit 1 ;;
esac
if [[ ! -x "$DIR/bin/uv" ]] || ! "$DIR/bin/uv" --version | grep -q "$UV_VERSION"; then
  echo "Lade uv $UV_VERSION ..."
  TMP="$(mktemp -d)"
  curl -fsSL "https://github.com/astral-sh/uv/releases/download/$UV_VERSION/uv-$UV_TRIPLE.tar.gz" | tar xz -C "$TMP"
  mv "$TMP/uv-$UV_TRIPLE/uv" "$DIR/bin/uv"
  rm -rf "$TMP"
fi
export UV_PYTHON_INSTALL_DIR="$DIR/python"
export UV_CACHE_DIR="$DIR/uv-cache"

echo "Richte Python-Umgebung ein (dauert ein paar Minuten) ..."
rm -rf "$DIR/venv"
"$DIR/bin/uv" venv --python 3.12 --managed-python "$DIR/venv"
"$DIR/bin/uv" pip install --python "$DIR/venv/bin/python" "audio-separator[cpu]==0.49.1" audioread imageio-ffmpeg pretty-midi mir-eval
# Spotify Basic Pitch for audio -> MIDI. --no-deps: we use its ONNX model via onnxruntime
# (already installed), its TensorFlow pin would clash with numpy 2.
"$DIR/bin/uv" pip install --python "$DIR/venv/bin/python" --no-deps "basic-pitch==0.4.0"
# Meta DeFormer (CC-BY-NC 4.0). --no-deps: it only needs torch, which audio-separator brought.
TMP="$(mktemp -d)"
curl -fsSL -o "$TMP/DeFormer.tar.gz" "https://github.com/facebookresearch/DeFormer/archive/$DEFORMER_COMMIT.tar.gz"
"$DIR/bin/uv" pip install --python "$DIR/venv/bin/python" --no-deps "$TMP/DeFormer.tar.gz"
rm -rf "$TMP"
rm -rf "$DIR/uv-cache"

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

# Orchestra mode: MVSep Mega 53 (ZFTurbo, MIT) run by our own low-memory script
rm -rf "$DIR/orchestra"
cp -R "$HERE/orchestra" "$DIR/orchestra"
cat > "$DIR/stemsplit-orchestra.sh" <<LAUNCH
#!/bin/bash
export PATH="$DIR/bin:$DIR/venv/bin:/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin"
export PYTORCH_ENABLE_MPS_FALLBACK=1
export PYTHONUNBUFFERED=1
exec "$DIR/venv/bin/python" -I "$DIR/orchestra/separate.py" "\$@"
LAUNCH
chmod +x "$DIR/stemsplit-orchestra.sh"

# DeFormer mode (Meta FAIR, 12 stems in one pass)
rm -rf "$DIR/deformer"
cp -R "$HERE/deformer" "$DIR/deformer"
cat > "$DIR/stemsplit-deformer.sh" <<LAUNCH
#!/bin/bash
export PATH="$DIR/bin:$DIR/venv/bin:/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin"
export PYTORCH_ENABLE_MPS_FALLBACK=1
export PYTHONUNBUFFERED=1
exec "$DIR/venv/bin/python" -I "$DIR/deformer/separate.py" "\$@"
LAUNCH
chmod +x "$DIR/stemsplit-deformer.sh"

# Audio -> MIDI launcher
rm -rf "$DIR/midi"
cp -R "$HERE/midi" "$DIR/midi"
cat > "$DIR/stemsplit-midi.sh" <<LAUNCH
#!/bin/bash
export PATH="$DIR/bin:$DIR/venv/bin:/usr/bin:/bin"
export PYTHONUNBUFFERED=1
exec "$DIR/venv/bin/python" -I "$DIR/midi/to_midi.py" "\$@"
LAUNCH
chmod +x "$DIR/stemsplit-midi.sh"

echo "Lade Modelle (einmalig, ca. 2,9 GB)..."
"$DIR/stemsplit-backend.sh" --download_model_only -m mel_band_roformer_vocals_fv4_gabox.ckpt --model_file_dir "$DIR/models"
"$DIR/stemsplit-backend.sh" --download_model_only -m BS-Roformer-SW.ckpt --model_file_dir "$DIR/models"
for f in mvsep_mega_model_bs_roformer_53_stems.yaml mvsep_mega_model_bs_roformer_53_stems_v1.ckpt; do
  if [[ ! -s "$DIR/models/$f" ]]; then
    echo "Lade $f ..."
    curl -fL --progress-bar -o "$DIR/models/$f.part" "$MEGA_URL/$f"
    mv "$DIR/models/$f.part" "$DIR/models/$f"
  fi
done

# DeFormer weights: gated on Hugging Face, so take them from ~/Downloads if they are there.
# (The plugin also looks in ~/Downloads on the first DeFormer run.)
DEFORMER_FOUND=""
for f in deformer_s.pt deformer_m.pt deformer_paper_adv.pt deformer_paper.pt; do
  if [[ -s "$DIR/models/$f" ]]; then DEFORMER_FOUND="$f"; break; fi
  if [[ -s "$HOME/Downloads/$f" ]]; then
    mv "$HOME/Downloads/$f" "$DIR/models/$f"
    DEFORMER_FOUND="$f"; break
  fi
done

echo ""
if [[ -z "$DEFORMER_FOUND" ]]; then
  echo "Hinweis DeFormer: Das Modell muss einmal von Hand geladen werden."
  echo "  1. https://huggingface.co/facebook/DeFormer oeffnen, anmelden, Bedingungen akzeptieren"
  echo "  2. Unter 'Files' deformer_s.pt herunterladen (184 MB) und im Downloads-Ordner lassen"
  echo "  StemSplit holt sich die Datei beim ersten DeFormer-Lauf von dort."
  echo ""
fi
echo "Fertig. StemSplit-Backend liegt in: $DIR"
