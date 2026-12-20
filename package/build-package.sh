#!/bin/bash
# Baut StemSplit-macOS.zip lokal (gleicher Inhalt wie der GitHub-Build).
# Aufruf im Repo-Ordner:  bash package/build-package.sh
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -B build-pkg -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DJUCE_COPY_PLUGIN_AFTER_BUILD=OFF
cmake --build build-pkg --config Release --target StemSplit_VST3 StemSplit_AU

rm -rf dist && P=dist/StemSplit
mkdir -p "$P/Plugins" "$P/Backend"
cp -R build-pkg/StemSplit_artefacts/Release/VST3/StemSplit.vst3 "$P/Plugins/"
cp -R build-pkg/StemSplit_artefacts/Release/AU/StemSplit.component "$P/Plugins/"
codesign --force --deep -s - "$P/Plugins/StemSplit.vst3" "$P/Plugins/StemSplit.component"
cp scripts/install-backend-mac.sh "$P/Backend/"
cp -R scripts/orchestra "$P/Backend/orchestra"
cp -R scripts/midi "$P/Backend/midi"
cp -R scripts/deformer "$P/Backend/deformer"
find "$P/Backend/orchestra" -name __pycache__ -prune -exec rm -rf {} +
cp "package/StemSplit installieren.command" package/LIESMICH.txt "$P/"
chmod +x "$P/StemSplit installieren.command" "$P/Backend/install-backend-mac.sh"
(cd dist && ditto -c -k --sequesterRsrc --keepParent StemSplit StemSplit-macOS.zip)
echo
echo "Fertig: $(pwd)/dist/StemSplit-macOS.zip"
open dist
