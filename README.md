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

**Hüllkurve (Shape)**

- **Attack**: Anstiegszeit (0,1 ms – 1 s). Jeder Trigger startet bei 0, ein kurzer Übergang (< 1 ms) verhindert Klicks.
- **Hold**: Wie lange der volle Pegel gehalten wird.
- **Decay**: Abfallzeit bis zum Sustain-Pegel.
- **Sustain**: Pegel, auf dem die Hüllkurve bis zum nächsten Trigger bleibt.
- **Curve**: Form des Decays, von rund/langsam (−1) über linear (0) bis steil/exponentiell (+1).
- **Depth**: Wie stark die Hüllkurve wirkt (0 % = unbearbeitet, 100 % = volle Wirkung).

**Noten-Erkennung (nur im Transient-Modus)**

- **Threshold**: Mindestpegel, ab dem ein Anschlag zählt.
- **Sensitivity**: Wie stark der Pegel gegenüber dem Durchschnitt springen muss (kleiner = empfindlicher).
- **Retrigger**: Mindestabstand zwischen zwei erkannten Noten.

Der Balken unter der Grafik zeigt im Transient-Modus den Eingangspegel und die
Threshold-Marke. Der Punkt oben rechts blinkt bei jedem Trigger.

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
