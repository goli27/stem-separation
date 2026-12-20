# StemSplit

VST3/AU-Plugin für macOS, das einen Song in Stems trennt und sie als kleine Wellenformen anzeigt.
Jeden Stem einfach per Drag & Drop in die DAW ziehen.

Oben rechts wählst du den Modus:

**Band**

| Stem | Modell |
|---|---|
| Stimme, Begleitung | Gabox **Mel-Band Roformer FV4** (`mel_band_roformer_vocals_fv4_gabox.ckpt`) |
| Drums, Bass, Gitarre, Piano, Rest | **BS-Roformer SW** (`BS-Roformer-SW.ckpt`) |

**Orchester** (experimentell)

| Stem | Modell |
|---|---|
| Streicher, Holzbläser, Blechbläser, Percussion, Pauken, Harfe, Piano, Stimme | **MVSep Mega 53** von ZFTurbo (`mvsep_mega_model_bs_roformer_53_stems_v1.ckpt`) |

**DeFormer** (experimentell, nur nicht-kommerziell)

| Stem | Modell |
|---|---|
| Stimme, Drums, Bass, Piano, Akustikgitarre, E-Gitarre, Keys, Streicher, Bläser, Mallets, Sitar, SFX | **Meta FAIR DeFormer** (`deformer_m.pt`, 12 Stems in einem Durchgang) |

Gewichte und Code von DeFormer stehen unter **CC-BY-NC 4.0** (keine kommerzielle Nutzung). Die Gewichte sind
auf Hugging Face freigabepflichtig und werden deshalb nicht automatisch geladen: auf
[huggingface.co/facebook/DeFormer](https://huggingface.co/facebook/DeFormer) anmelden, Bedingungen akzeptieren,
unter *Files* `deformer_m.pt` (610 MB) herunterladen und im Downloads-Ordner lassen. Beim ersten DeFormer-Lauf
verschiebt StemSplit die Datei nach `~/Library/Application Support/StemSplit/models`. Liegt stattdessen
`deformer_s.pt` dort, wird das kleine Modell bevorzugt: Auf einem M1 mit 16 GB braucht DeFormer-S etwa 45 s pro
4-Sekunden-Fenster (ein 4-Minuten-Song also rund 45 bis 60 Minuten), DeFormer-M etwa 180 s und mehr als 16 GB RAM.
Das Script `scripts/deformer/separate.py` nutzt nur das Modell aus dem DeFormer-Paket (installiert mit `--no-deps`),
läuft auf Apple Silicon über MPS und fällt bei Problemen auf die CPU zurück. Qualität Schnell / Ausgewogen / Hoch /
Maximal = Fenster-Overlap 0 / 25 / 25 / 50 %.

**Neu in 2.0: Stems zu MIDI.** Jeder fertige Stem hat einen Knopf „→ MIDI“. Er wandelt den Stem mit
[Spotify Basic Pitch](https://github.com/spotify/basic-pitch) (Apache-2.0) in Noten um. Danach zieht man den
MIDI-Knopf direkt auf eine MIDI-/Instrumentenspur. Die `.mid` liegt neben der WAV. Basic Pitch erkennt Tonhöhen,
deshalb sind Drums und Percussion ungenau. Version 1 ohne MIDI liegt auf dem Branch `v1`.

**MIDI-Bereinigung** (Menü „MIDI: …“): Audio-zu-MIDI zerhackt lange Töne oft in viele kurze Anschläge
(Tremolo, Vibrato, Bogenwechsel, Hall). „Bereinigt“ verbindet direkt aufeinanderfolgende gleiche Töne, außer
das Audio *und* das Modell zeigen an dieser Stelle einen neuen Anschlag. Echte schnelle Tonwiederholungen bleiben
so erhalten. „Stark bereinigt“ überbrückt längere Lücken und entfernt zusätzlich leise Oktav-Geisternoten und
Mini-Noten. Beim Umstellen werden vorhandene MIDI-Dateien neu berechnet; ein Klick auf einen fertigen MIDI-Knopf
rechnet diesen Stem neu.

**Nur MIDI** (dritter Modus oben rechts): wandelt den ganzen Track ohne Trennen direkt in MIDI um, wie die
kleine App „Nur MIDI“. Menü „Noten: wenige / normal / viele“ stellt die Empfindlichkeit von Basic Pitch ein
(onset/frame 0,65/0,4 · 0,5/0,3 · 0,35/0,2), „MIDI: …“ die Bereinigung wie oben. Die `.mid` landet in
`~/Music/StemSplit/<Song>/<Song> - MIDI.mid`, nie neben der Originaldatei. M4A/AAC werden vorher mit dem
mitgelieferten ffmpeg dekodiert. Am besten für Solo-Instrumente, Klavier oder kleine Besetzungen.

Über die farbigen Chips (oder das Menü daneben) wählst du, welche Stems du brauchst.
Es laufen nur die Modelle, die dafür nötig sind: „Nur Stimme“ braucht z. B. nur FV4 und ist deutlich schneller.

Qualität: Schnell / Ausgewogen / **Hoch** / Maximal entspricht Overlap 2 / 4 / **8** / 16.
Im Orchester-Modus wird Overlap auf maximal 4 begrenzt, weil das Modell sehr groß ist.

## So funktioniert's

Die Modelle laufen nicht im Audio-Thread, sondern in einem lokalen Hintergrundprozess
([python-audio-separator](https://github.com/nomadkaraoke/python-audio-separator)).
Das Plugin startet ihn, zeigt den Fortschritt und lädt die fertigen WAVs als Wellenformen.
Die Stems landen in `~/Music/StemSplit/<Songname>/` und bleiben dort, damit die DAW sie findet.

## 1. Backend installieren (einmalig)

Braucht ca. 6 GB Platz (eigenes Python 3.12 über uv, PyTorch, 2,9 GB Modelle). Ein vorhandenes Python wird nicht benötigt.
Nach einem Update des Repos das Script einfach noch mal laufen lassen.

Im Terminal:
```bash
bash scripts/install-backend-mac.sh
```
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

## Weitergeben

Jeder Push baut über GitHub Actions das fertige Paket `StemSplit-macOS.zip`
(Plugins, Doppelklick-Installer `StemSplit installieren.command`, Backend, `LIESMICH.txt`).
Das ZIP kann man direkt an andere Mac-Nutzer schicken; die Anleitung steht in `LIESMICH.txt`.

## 3. Benutzen

1. StemSplit als Effekt auf eine Spur legen.
2. Audiodatei ins Plugin ziehen (oder auf das Feld klicken).
3. Modus (Band / Orchester / DeFormer) und Stems wählen, dann **Stems trennen** klicken.
4. Fertige Stems: ▶ zum Vorhören (läuft über den Plugin-Ausgang), Zeile anfassen und in die DAW ziehen.
   **Ordner** öffnet den Stem-Ordner im Finder.

Das Plugin merkt sich die Stems im Projekt, sie sind beim nächsten Öffnen wieder da.

## Geschwindigkeit

Zwei große Modelle hintereinander sind rechenintensiv. Apple Silicon nutzt automatisch die GPU (MPS).
Auf Intel-Macs (nur CPU) dauert ein Song viele Minuten; Overlap 4 halbiert grob die Zeit.

## Orchester-Modus und Arbeitsspeicher

Das Mega-53-Modell erkennt 53 Instrumente. StemSplit behält davon nur die gewählten Gruppen im Speicher,
deshalb reichen etwa **7 GB RAM** (gemessen) statt der sonst empfohlenen 16 GB Grafikspeicher.
Auf einem Mac mit 16 GB also möglichst große andere Programme schließen, solange getrennt wird.
Die Stems ergeben zusammen nicht exakt den Originalmix, und einzelne Instrumente im Tutti trennt das Modell
weniger sauber als ganze Gruppen.

## Hinweise

- GarageBand und andere stark gesandboxte Hosts dürfen evtl. keine Hintergrundprozesse starten.
  Logic, Ableton, FL Studio, Bitwig, Reaper und Cubase sollten funktionieren.
- Lizenzen: JUCE (AGPLv3 oder kommerzielle JUCE-Lizenz), audio-separator (MIT),
  Basic Pitch (Apache-2.0, Spotify), `scripts/orchestra/models` stammt aus [Music-Source-Separation-Training](https://github.com/ZFTurbo/Music-Source-Separation-Training) (MIT, siehe `scripts/orchestra/LICENSE-MSST`).
  Die Modellgewichte gehören ihren Autoren (Gabox, jarredou, ZFTurbo/MVSep); vor kommerzieller Weitergabe deren Bedingungen prüfen.
