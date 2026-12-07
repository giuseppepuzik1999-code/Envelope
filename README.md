# Envelope Tool

Ein schlankes VST3-Effekt-Plugin, das die Lautstärke einer Spur mit einer
editierbaren Hüllkurve formt. Die Hüllkurve wird entweder **im Takt der DAW**
oder **bei jedem erkannten Noten-Anschlag** neu gestartet.

![Screenshot](docs/screenshot.png)

## Funktionen

**Trigger-Modi**

| Modus | Was passiert |
| --- | --- |
| **Tempo Sync** | Liest BPM und Song-Position der DAW und startet die Hüllkurve auf jedem Raster-Schritt: 1/32, 1/16T, 1/16, 1/8T, 1/8, 1/4T, 1/4, 1/2, 1 Bar, 2 Bars, 4 Bars. Bar-Längen folgen der Taktart der DAW. Bei gestopptem Transport läuft die Hüllkurve im DAW-Tempo frei weiter, damit man sie trotzdem hört. |
| **Transient** | Erkennt den Anschlag (Attack) einzelner Noten im Eingangssignal und startet die Hüllkurve bei jeder neuen Note. |
| **MIDI** | Startet die Hüllkurve bei jedem eingehenden MIDI-Note-On (sample-genau). Siehe unten, wie man MIDI in FL Studio an den Effekt schickt. |

**Hüllkurve (Shape)**

- **Attack**: Anstiegszeit (0,1 ms – 1 s). Jeder Trigger startet bei 0, ein kurzer Übergang (< 1 ms) verhindert Klicks.
- **Hold**: Wie lange der volle Pegel gehalten wird.
- **Decay**: Abfallzeit bis zum Sustain-Pegel.
- **Sustain**: Pegel, auf dem die Hüllkurve bis zum nächsten Trigger bleibt.
- **Curve**: Form des Decays, von rund/langsam (−1) über linear (0) bis steil/exponentiell (+1).
- **Depth**: Wie stark die Hüllkurve wirkt (0 % = unbearbeitet, 100 % = volle Wirkung).

**Noten-Erkennung (nur im Transient-Modus)**

- **Threshold**: Sobald der Pegel von unten über den Threshold steigt, wird immer getriggert. Erst wenn der Pegel wieder 3 dB unter den Threshold gefallen ist, ist dieser Trigger wieder scharf (verhindert Flattern, wenn ein Signal genau auf dem Threshold liegt).
- **Sensitivity**: Für Noten, die kommen, während der Pegel noch über dem Threshold ist (z. B. schnelle Hits auf einem ausklingenden Ton): So viele dB muss der Pegel gegenüber dem kurzen Durchschnitt springen (kleiner = empfindlicher, 0,5 – 24 dB).
- **Retrigger**: Mindestabstand zwischen zwei erkannten Noten (1 ms – 1 s).

Die Erkennung nutzt den lautesten Kanal (kein Mono-Mix, damit sich Stereo-Anteile
nicht auslöschen) und reagiert ohne Verzögerung auf das erste Sample über dem
Threshold. Der Balken unter der Grafik zeigt im Transient-Modus genau den Pegel,
der mit dem Threshold verglichen wird, und die Threshold-Marke. Der Punkt oben
rechts blinkt bei jedem Trigger.

**MIDI-Trigger (nur im MIDI-Modus)**

- **Note**: *Any* = jede Note triggert, sonst nur die gewählte Note (Oktav-Zählung wie in FL Studio, Note 60 = C5).
- **Velocity**: Wie stark die Anschlagstärke die Wirkung (Depth) skaliert. 0 % = jede Note wirkt gleich, 100 % = leise Noten wirken entsprechend schwächer.

**Bedienung der Regler**: Shift gedrückt halten beim Ziehen (oder Mausrad) für
10× feinere Schritte, Doppelklick setzt auf den Standardwert zurück, ein Klick
auf den Wert darunter erlaubt die direkte Eingabe (z. B. `-37.5`).

**Kurve direkt bearbeiten**: Im Kurvenfenster lassen sich die Punkte ziehen.
Erster Punkt = Attack, zweiter = Hold (beide waagerecht), Endpunkt = Decay
(waagerecht) und Sustain (senkrecht). Den Decay-Abschnitt hoch- oder
runterziehen biegt die Kurve (Curve). Shift = fein, Doppelklick auf einen Punkt
setzt ihn zurück. Im Tempo-Sync-Modus zeigt das Fenster die Notenwerte
(1/2, 1/4, 1/8, …; bei Triolen-Teilern 1/16T usw.) als beschriftete Linien,
und die Punkte rasten dort ein (Shift gedrückt = ohne Einrasten).

### MIDI in FL Studio an den Effekt schicken

1. Envelope wie gewohnt in einen Mixer-Insert laden.
2. Im Envelope-Fenster oben links auf das Zahnrad/Menü → *Settings* (Wrapper-Einstellungen) und bei **MIDI → Input port** eine freie Portnummer wählen, z. B. 1.
3. Im Channel Rack einen **MIDI Out**-Kanal anlegen und dort denselben **Port** (1) einstellen.
4. Noten für den MIDI-Out-Kanal ins Piano Roll schreiben, in Envelope den Modus **MIDI** wählen.

**Output**: Ausgangspegel (−24 bis +12 dB).

## Typische Einstellungen

- **Sidechain-Pumpen**: Tempo Sync, 1/4, Attack ca. 100–200 ms, Hold 0, Sustain 100 %. Mit Depth die Stärke einstellen.
- **Gate / Plucks kürzen**: Transient, Attack 1 ms, Hold 20 ms, Decay 100 ms, Sustain 0 %.
- **Trancegate-artig**: Tempo Sync, 1/16, Attack 1 ms, Decay 60 ms, Sustain 0 %.

## Bauen

Voraussetzungen: CMake ≥ 3.22, ein C++17-Compiler (Visual Studio 2022, Xcode
oder GCC/Clang) und Git. JUCE wird beim ersten Konfigurieren automatisch
heruntergeladen.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Das Plugin liegt danach unter `build/Envelope_artefacts/Release/VST3/Envelope Tool.vst3`.
Kopiere es in den VST3-Ordner deines Systems:

- Windows: `C:\Program Files\Common Files\VST3`
- macOS: `~/Library/Audio/Plug-Ins/VST3`
- Linux: `~/.vst3`

Mit `-DENVELOPE_COPY_PLUGIN=ON` kopiert der Build das Plugin automatisch dorthin.
Zusätzlich wird eine Standalone-App gebaut.

Optionen:

- `-DJUCE_DIR=/pfad/zu/JUCE` nutzt eine lokale JUCE-Kopie statt des Downloads.
- `-DENVELOPE_BUILD_TESTS=ON` baut die DSP-Tests (`ctest --test-dir build`).

Linux braucht außerdem die Entwicklerpakete für ALSA, X11, Xrandr, Xinerama,
Xcursor, Xcomposite, Freetype und Fontconfig (siehe `.github/workflows/build.yml`).

## Fertige Builds (GitHub Actions)

Jeder Push (auf jeden Branch) und jeder Pull Request baut das Plugin automatisch
für Windows, macOS (Universal: Apple Silicon + Intel) und Linux und lässt die
DSP-Tests laufen. Reine Doku-Änderungen (`*.md`, `docs/`) lösen keinen Build aus.

Download: Reiter *Actions* → gewünschter Lauf → unten unter *Artifacts*:

- `Envelope-VST3-<System>`: das VST3-Plugin
- `Envelope-Standalone-<System>`: die Standalone-App

Jedes Artifact enthält ein Archiv (`.zip` bzw. `.tar.gz`). Entpacken und das
Plugin in den VST3-Ordner kopieren (siehe oben). Artifacts werden 90 Tage aufbewahrt.

Wird ein Versions-Tag wie `v0.1.0` gepusht, hängt die Pipeline alle Dateien
zusätzlich an ein GitHub-Release.

Die Builds sind nicht signiert. Unter macOS musst du das Plugin daher eventuell mit
`xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Envelope Tool.vst3`
freigeben.

## Aufbau

```
Source/
  PluginProcessor.*      Parameter, Host-Transport, Audio-Verarbeitung
  PluginEditor.*         Oberfläche (Hüllkurven-Grafik, Regler)
  Parameters.h           Parameter-IDs und Raster-Werte
  dsp/
    EnvelopeGenerator.h  AHDS-Hüllkurve mit Retrigger
    SyncClock.h          Raster-Trigger aus der DAW-Position (PPQ)
    TransientDetector.h  Anschlagserkennung (schneller vs. langsamer Pegelverfolger)
tests/DspTests.cpp       Tests für die DSP-Bausteine, ohne JUCE
```

## Lizenz

Das Plugin nutzt [JUCE](https://juce.com) (AGPLv3 oder kommerzielle JUCE-Lizenz).
Für eine Veröffentlichung musst du eine der beiden Lizenzen einhalten.
