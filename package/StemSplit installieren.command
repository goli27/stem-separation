#!/bin/bash
# StemSplit Installer: kopiert die Plugins und richtet das Backend ein.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
clear
echo "=============================================="
echo "  StemSplit wird installiert"
echo "=============================================="
echo

AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"
VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
mkdir -p "$AU_DIR" "$VST3_DIR"

echo "1/2  Plugins kopieren ..."
rm -rf "$AU_DIR/StemSplit.component" "$VST3_DIR/StemSplit.vst3"
cp -R "$HERE/Plugins/StemSplit.component" "$AU_DIR/"
cp -R "$HERE/Plugins/StemSplit.vst3" "$VST3_DIR/"
# Downloads sind von macOS markiert ("Quarantaene"); ohne das laden DAWs das Plugin nicht.
xattr -dr com.apple.quarantine "$AU_DIR/StemSplit.component" "$VST3_DIR/StemSplit.vst3" 2>/dev/null || true
# AU-Cache auffrischen, damit Logic das Plugin sofort findet
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true
echo "     AU:   $AU_DIR/StemSplit.component"
echo "     VST3: $VST3_DIR/StemSplit.vst3"
echo

echo "2/2  Backend einrichten (Python, KI-Modelle ca. 2,9 GB) ..."
echo "     Das dauert je nach Internet 5 bis 20 Minuten."
echo
bash "$HERE/Backend/install-backend-mac.sh"

echo
echo "=============================================="
echo "  Fertig! DAW neu starten und StemSplit"
echo "  als Effekt auf eine Spur legen."
echo "=============================================="
echo
read -n 1 -s -r -p "Taste druecken zum Schliessen ..."
