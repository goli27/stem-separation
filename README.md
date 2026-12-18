# StemSplit

VST3/AU-Plugin für macOS, das einen Song in **6 Stems** trennt und sie als kleine Wellenformen anzeigt.
Jeden Stem einfach per Drag & Drop in die DAW ziehen.

| Stem | Modell |
|---|---|
| Vocals | Gabox **Mel-Band Roformer FV4** (`mel_band_roformer_vocals_fv4_gabox.ckpt`) |
| Drums, Bass, Guitar, Piano, Other | **BS-Roformer SW** (`BS-Roformer-SW.ckpt`) |

Overlap ist standardmäßig **8** (im Plugin umstellbar: 2 / 4 / 8 / 16).

## So funktioniert's

Die Modelle laufen nicht im Audio-Thread, sondern in einem lokalen Hintergrundprozess
([python-audio-separator](https://github.com/nomadkaraoke/python-audio-separator)).
Das Plugin startet ihn, zeigt den Fortschritt und lädt die fertigen WAVs als Wellenformen.
Die Stems landen in `~/Music/StemSplit/<Songname>/` und bleiben dort, damit die DAW sie findet.

## 1. Backend installieren (einmalig)

Braucht Python 3.10 bis 3.13 und ca. 5 GB Platz (PyTorch + 1,6 GB Modelle).

Im Terminal:
```bash
bash scripts/install-backend-mac.sh
```
Kein Python? `brew install python@3.12` oder Installer von python.org.

Das Script legt alles nach `~/Library/Application Support/StemSplit`,
inklusive eigenem ffmpeg, und lädt beide Modelle vorab.

## 2. Plugin bauen

Braucht CMake 3.22+ und Xcode. JUCE wird automatisch geladen.

```bash
cmake -B build -G Xcode
cmake --build build --config Release
```
Das Plugin wird nach dem Build automatisch installiert
(`~/Library/Audio/Plug-Ins/VST3` und `~/Library/Audio/Plug-Ins/Components`).
Zusätzlich gibt es eine Standalone-App zum Testen.

**Ohne selbst zu bauen:** Jeder Push baut über GitHub Actions automatisch eine Universal-Version (Apple Silicon + Intel).
Unter *Actions* → letzter Lauf → *Artifacts* → `StemSplit-macOS` herunterladen, dann:
```bash
cp -R StemSplit.component ~/Library/Audio/Plug-Ins/Components/
cp -R StemSplit.vst3 ~/Library/Audio/Plug-Ins/VST3/
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/StemSplit.component ~/Library/Audio/Plug-Ins/VST3/StemSplit.vst3
```
Danach die DAW neu starten (Logic: ggf. Plug-in-Manager neu scannen).

## 3. Benutzen

1. StemSplit als Effekt auf eine Spur legen.
2. Audiodatei ins Plugin ziehen (oder auf das Feld klicken).
3. **Stems trennen** klicken.
4. Fertige Stems: ▶ zum Vorhören (läuft über den Plugin-Ausgang), Zeile anfassen und in die DAW ziehen.
   **Ordner** öffnet den Stem-Ordner im Finder.

Das Plugin merkt sich die Stems im Projekt, sie sind beim nächsten Öffnen wieder da.

## Geschwindigkeit

Zwei große Modelle hintereinander sind rechenintensiv. Apple Silicon nutzt automatisch die GPU (MPS).
Auf Intel-Macs (nur CPU) dauert ein Song viele Minuten; Overlap 4 halbiert grob die Zeit.

## Hinweise

- GarageBand und andere stark gesandboxte Hosts dürfen evtl. keine Hintergrundprozesse starten.
  Logic, Ableton, FL Studio, Bitwig, Reaper und Cubase sollten funktionieren.
- Lizenzen: JUCE (AGPLv3 oder kommerzielle JUCE-Lizenz), audio-separator (MIT).
  Die Modellgewichte gehören ihren Autoren (Gabox, jarredou); vor kommerzieller Weitergabe deren Bedingungen prüfen.
