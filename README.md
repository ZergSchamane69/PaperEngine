# PaperEngine 0.9.2.3 · Astronomical Events

Native ASCII-Wallpaper für Windows 11 mit einer lokalen Bibliothek. Welle, 3D-Torus, Starfield, Particle Flow, Vortex, der ASCII-Planet, Cosmic Explorer und ASCII-Clips verwenden auf dem Desktop ein gemeinsames Weltgitter und pro laufender Szene einen gemeinsamen Zeitpunkt. Der Manager öffnet eine eigene Vorschau. [Architektur](docs/architecture/README.md) · [Parameter und Presets](docs/architecture/v0.4.0-parameters.md) · [Tests und Messungen](docs/benchmarks/v0.9.1.1.md)

Der Cosmic Explorer bietet Nahansichten für alle Planeten, Mond und Sonne. Achsneigung, Phasen und Schatten folgen derselben Simulationszeit. Saturns Ringe zeigen die Cassini-Teilung und werfen Schatten auf die Wolken. [Changelog](CHANGELOG.md) · [Planetendarstellung](docs/architecture/v0.7.0-planetary-rendering.md)

**Ereignisse …** öffnet die gemeinsame UTC-Zeitleiste für die Sonnenfinsternisse 2024 und 2027, die totale Mondfinsternis 2022, die Saturn-Opposition 2025 und die enge Jupiter–Saturn-Begegnung 2020. Eintrag auswählen und **Zur Ereigniszeit springen** anklicken oder die Zeitleiste ziehen. **Rückwärts**, **Pause** und **Vorwärts** steuern die Vorschau. Die gepunktete Schattenmittellinie lässt sich für Sonnenfinsternisse zuschalten. Bei Jupiter–Saturn zeigen **Erdsicht** und **Systemansicht** dieselbe Zeit aus zwei Perspektiven. Ereignisänderungen erreichen das Wallpaper über **Übernehmen**. Die mitgelieferten JPL-Daten genügen für den Offline-Betrieb. [Berechnung, Quellen und Abnahme](docs/research/v0.9.2.2-event-timelines.md)

Unter **Mein Standort …** kannst du Koordinaten speichern oder auf der Erdkugel per Rechtsklick einen Ort setzen. **Himmel von hier** zeigt Sonne, Mond und Planeten zur gewählten Simulationszeit über einem geometrischen Horizont. Die Zielauswahl enthält auch Objekte unter dem Horizont. Windows-Ortung ist optional und wird erst im Standortdialog eingeschaltet. [Standortdaten und JPL-Vergleich](docs/research/v0.9.2.3-local-sky.md)

Wenn Cosmic Explorer als Wallpaper läuft, startet **Zurück zur Erde** im PaperEngine-Menü der Taskleiste dieselbe Kamerafahrt wie im Manager. Die laufende astronomische Uhr und die gespeicherte Auswahl bleiben erhalten. [Berechnung, NASA-Vergleich und Abnahme](docs/research/v0.9.2-eclipse-event.md)

## Von der Erde nach Andromeda

Im **Explorer** mit dem Mausrad von der Erde herauszoomen. Über die Zielliste lassen sich nahe Sterne, die Milchstraße, die Lokale Gruppe und Andromeda direkt anfliegen. Ein Doppelklick auf einen sichtbaren Katalogstern oder eine Galaxie startet dieselbe Kamerafahrt. Mit Ziehen die Blickrichtung ändern, mit **Zur Erde** zurückkehren. Die Bibliothek enthält fünf gespeicherte Ausgangsansichten von **Solar Neighborhood** bis **Andromeda**. **Übernehmen** zeigt die gewählte Ansicht als Wallpaper. Die galaktischen Strukturen verwenden einen statischen Katalog und prozedurale Sternwolken. [Modell und Bedienung](docs/architecture/v0.9.1-galactic-explorer.md)

Der Anflug auf **M31 - Modellstern** führt vom Sternmarker zur leuchtenden Scheibe. Die **Modellwelten** bei Proxima, Sirius und in Andromeda lassen sich in der Zielliste wählen oder beim Anflug anklicken. Ihr Datenpanel kennzeichnet sie als hypothetische Felswelt, Eiswelt oder Gasriese. [Darstellung und Datenstatus](docs/architecture/v0.9.1.1-galactic-visual-upgrade.md)

Im Feld **Ziel** nach einem Sternnamen oder einer Kennung wie **HIP 32349** suchen. **Enter** oder **Fokussieren** fliegt zum Ziel. **Alpha Centauri AB**, **Alpha Centauri A**, **Alpha Centauri B** und **Proxima Centauri** sind getrennte Ziele. Über **Sonne** und **Zur Erde** geht es zurück. [Offline-Katalog und Quellen](docs/research/v0.9.1.2-nearby-stars.md)

Die Milchstraße bietet zusätzlich die Ziele **Orionnebel (M42)** und **Galaktisches Zentrum**. **Himmel von hier** zeigt das modellierte Milchstraßenband aus der Sonnenumgebung. In dieser Ansicht meldet die Zielauswahl auch Höhe und Richtung des Galaktischen Zentrums. [Milchstraßenmodell und Vergleich](docs/research/milky-way-reference.md)

## Satelliten verfolgen

Im **Explorer → Satelliten …** eine Gruppe wählen und **Bahndaten aktualisieren** drücken. Für die ISS nach **25544** suchen, **Echtzeit** auswählen und **Verfolgen** drücken. Die Uhr unter der Vorschau steuert auch die Umlaufbahn. **Übernehmen** aktiviert die Ansicht als Wallpaper. **Zur Erde** löst die Verfolgung. Im Desktop-Interaktionsmodus wählt ein Klick das sichtbare Zeichen aus, ein Doppelklick verfolgt es.

Die lokale Kopie funktioniert offline. Die Option **Bei Elementepoche pausieren** zeigt einen heruntergeladenen Datensatz zu seiner Referenzzeit. Drei Tage Abstand lösen einen Altershinweis aus. Jenseits von 14 Tagen wird die Position ausgeblendet. [Satellitenmodus und Modellgrenzen](docs/architecture/v0.9.0-satellite-tracking.md)

## Bauen und starten

Erforderlich sind Windows 11 x64, Visual Studio oder Build Tools mit „Desktopentwicklung mit C++“, Windows-11-SDK, CMake und Ninja. Das Buildskript findet die Toolchain mit vswhere. Die Tests verwenden zusätzlich Python 3. Auf anderen Rechnern benötigt die EXE die passende Microsoft Visual C++ x64 Runtime.

```powershell
.\tools\build.cmd
.\build\release-091\PaperEngine.Manager.exe
```

Der Build führt CTest aus und öffnet kurz Vorschau- und Desktopfenster. Beende vorher den Manager und eine laufende Wallpaper-Instanz über deren eigene Bedienung. Der optionale DirectXTK-Vergleich entsteht mit `.\tools\build.cmd compare` unter `build\compare-090`.

Für einen externen PC erzeugt `.\tools\package-portable.ps1` das portable x64-ZIP unter `dist`. Es verwendet den Windows-Standard, eine statische Visual-C++-Laufzeit und einen eigenen Datenordner unter `%LOCALAPPDATA%\PaperEngine.Portable`. [Portable Startanleitung](docs/distribution/README.Portable.txt)

[Windows-Release-Hardening und Signieren](docs/distribution/windows-trust.md)

## Wallpaper Manager

Der neue ASCII-Planet ist als **Blaue Stunde** und **Nachtpassage** verfügbar. [Planet, Parameter und Presets](docs/architecture/v0.5.0-planet.md)

1. In **Bibliothek** ein Wallpaper oder Preset auswählen. Unter der Vorschau den Parameter im Dropdown wählen. Je nach Parameter erscheinen ein Regler mit Zahlenfeld, ein Texteingabefeld, ein Dropdown oder eine Checkbox. Tempo und Farben wirken ebenfalls in der Vorschau. **Aktivieren** startet bei Bedarf die Wallpaper-Runtime. **Übernehmen** bestätigt Änderungen an einer bereits aktiven Auswahl.
2. **Am Desktop bearbeiten** übernimmt die Änderung am Ende einer Sliderbewegung oder nach einer kurzen Eingabepause. Der Status zeigt die bestätigte Übernahme oder den Grund einer Ablehnung. Bei einer konkurrierenden Änderung lädt **Zurücksetzen** den aktuellen Stand.
3. **Standardwerte** setzt die Generatorparameter im Entwurf zurück. **Zurücksetzen** lädt die ausgewählte Vorlage oder den bestätigten Desktopstand. **Preset speichern** legt einen eigenen Bibliothekseintrag an. **Duplizieren** kopiert die gewählte Vorlage unter neuem Namen. **Clip importieren** übernimmt eine geprüfte lokale Kopie. **Favorit** markiert einen Eintrag. Der Manager speichert die Daten unter `%LOCALAPPDATA%\PaperEngine`.
4. **Monitore** zeigt die kalibrierte Bildflächenkarte und die native Windows-Anordnung samt Auflösung, DPI und Ausrichtung. Über **Profil übernehmen** lässt sich das ausgewählte Kalibrierungsprofil aktivieren.

**Desktop-FPS** ist ein Eingabefeld mit Vorgaben bis 360 FPS. Eigene Werte zwischen 1 und 1.000 lassen sich eintippen und mit **Übernehmen** bestätigen. Die tatsächlich sichtbare Bildrate hängt vom Monitor und von der Renderleistung ab.

Das X am Managerfenster beendet den Managerprozess. Die Wallpaper laufen weiter. Über das Tray-Symbol lässt sich der Manager wieder öffnen, der Desktop pausieren oder PaperEngine vollständig beenden. **Allgemein** zeigt die aktive Auswahl, die Bildrate und den Pausengrund.

## Cosmic Explorer bedienen

In der **Bibliothek → Cosmic Explorer** beginnt die Vorschau bei der farbigen Erde. Das Mausrad verändert den Abstand, Ziehen mit der linken Taste dreht die Kamera um das Fokusobjekt. Mit etwa neun Rastungen nach außen erreicht man bei Standardgeschwindigkeit die Mondbahn. Ein Klick auf einen Körper oder seinen Namen wählt ihn in der Zielliste aus. Ein Doppelklick startet den Fokusflug. Bei dicht beieinanderliegenden Planeten helfen die Zielliste und **Fokussieren**. **Zur Erde** und **Gesamtes System** stellen die beiden Ausgangsansichten her.

Die Bibliothek enthält eigene Ansichten wie **Jupiter – Great Red Spot**, **Saturn – Ringed Giant** und **Earth – Blue Marble (Cosmic Explorer)**. Die Nahansichten geben Kamera und Startzeit vor. Die Position der Sonne ergibt sich aus der Simulation.

**Earth – City Lights** öffnet den Blick auf Europa am Abend des 1. Januar 2000. Warme Glyphen zeigen die 2016 von Suomi NPP/VIIRS gemessenen Stadtlichter. Zum Vergleichen die Simulationstage pro Sekunde auf 0 stellen und **Stadtlichter der Erde** umschalten. Bei laufender Simulation wandern Städte zusammen mit den Kontinenten in die Tagseite und verblassen bei Sonnenaufgang. Die Beobachtungskarte ist offline eingebettet. [Datenquelle und Aufbereitung](docs/research/v0.6.0-night-lights.md)

Mit **Zeit …** öffnet sich die astronomische Uhr. **Zeit setzen** zeigt das eingegebene Datum in Pause. **Jetzt** folgt der Systemzeit in UTC. Mit **Vorwärts**, **Rückwärts** und einem frei wählbaren Zeitfaktor laufen die Körper von diesem Zeitpunkt aus weiter. **1×** spielt in normalem Tempo. Zoom, Drag und Objektfokus bleiben auch in Pause bedienbar.

Die Datei `horizons-v1.bin` neben den EXE-Dateien enthält NASA/JPL-Körperzentren für 1972–2050. Der Zeitdialog zeigt den verwendeten Anbieter und kennzeichnet die Kepler-Näherung außerhalb des Intervalls oder bei einem Dateifehler. Das Preset **Sonnenfinsternis · 8. April 2024** öffnet die Erde nahe dem globalen Maximum. Die Option **Zeitpunkt im Kamerapreset speichern** legt fest, ob eine gespeicherte Ansicht das Datum wiederherstellt. **Aktivieren** überträgt die Szene auf den Desktop. [Zeitsteuerung](docs/architecture/v0.8.0-astronomical-time.md) · [Ephemeriden und Grenzen](docs/architecture/v0.8.0-ephemerides.md) · [Quellen](docs/research/v0.8.0-jpl-data.md)

### Direkt auf dem Desktop

**Cosmic Explorer** als Wallpaper aktivieren, mit **Win+D** den Desktop anzeigen und **Strg+Alt+Leertaste** drücken. Das Mausrad zoomt, Ziehen mit links dreht die Kamera und Doppelklick fokussiert den Körper unter dem Zeiger. **Pos1** öffnet die Systemübersicht. **Esc** oder der Hotkey gibt den Desktop für Icons und Kontextmenü frei. Der Manager kann dabei geschlossen bleiben.

Die Kamera bleibt für die laufende Sitzung eingestellt. Beim erneuten Öffnen des Managers lässt sich die Desktopansicht als Preset speichern. Bei einer belegten Tastenkombination den Modus vom Desktop aus im Tray starten. `--interaction-key J` wählt beim Start beispielsweise **Strg+Alt+J**. [Details und Windows-Grenzen](docs/architecture/v0.8.1-interaction.md)

## Animation wählen

Die Runtime lädt beim regulären Start den zuletzt bestätigten lokalen Stand. Beim ersten Start gelten `paperengine.json` neben der EXE oder die eingebaute Welle mit 30 FPS. Ein zweiter Runtime-Start endet mit Exitcode 3. Für einen zeitlich begrenzten Test mit eigener Konfiguration startet die EXE als Vorschau.

```powershell
.\build\release-091\PaperEngine.exe --preview --seconds 10 --config .\examples\torus.json
.\build\release-091\PaperEngine.exe --preview --seconds 10 --config .\examples\clip.json
```

Die bisherigen Animationen lesen weiterhin `schemaVersion: 1`. Neue Generatoren und erweiterte Parameter verwenden `schemaVersion: 2` mit `animation.generatorVersion: 1`. Die kurze Datei `{"fps":30}` ist weiterhin gültig. Mit `--config` wird eine Datei für die gesamte Instanz gewählt. Manageränderungen gelten in diesem Modus für die laufende Sitzung. Relative Clip-Pfade beziehen sich auf den Ordner der Konfigurationsdatei.

| Einstellung | Bedeutung |
|---|---|
| `fps` | Ganze Zahl von 1 bis 1.000. Ein beim Start angegebenes `--fps` hat auch bei Live-Änderungen Vorrang. |
| `animation.type` | `wave`, `torus`, `starfield`, `particle_flow`, `vortex`, `planet`, `solar_explorer`, `clip`, `diagnostic_map` für die statische Nahtprüfung oder `geometry` für die bewegte Diagnose. |
| `animation.ramp` | Optional für `wave`. Zehn druckbare ASCII-Zeichen, beginnend mit einem Leerzeichen. |
| `animation.originCell` | Optional für Torus oder Clip. Zwei vorzeichenbehaftete Weltzellenkoordinaten. Standard `[0,0]`. |
| `animation.sizeCells` | Optional für Torus. Zwei positive Zellmaße, standardmäßig `[160,90]`. |
| `animation.file` | JSON-Clipdatei, erforderlich bei `clip`. |
| `playback.speedPermille` | Positive ganzzahlige Geschwindigkeit. `1000` entspricht 1× und `1250` entspricht 1,25×. Beim Torus skaliert sie beide Drehachsen. |
| `playback.loop` | Standard `true` beim Clip. Bei `false` hält das letzte Bild. |
| `palette` | `foreground` und `background` als opake `#RRGGBB`-Farben. |
| `calibration` | Optional je Windows-Zielpfad. `scale` gibt Ausgabepixel je Welteinheit an. Optional überschreibt `scaleY` diesen Wert für die vertikale Achse, `offsetX` und `offsetY` verschieben den Ursprung in Welteinheiten. Mit `referenceRaster: true` zeichnet DirectWrite bei einer physischen Vergrößerung auf beiden Achsen zuerst auf das Referenz-Pixelraster. Standard ist `false`. |
| `budgets` | Optional `inputBytes` und `residentBytes`. Standard 8 MiB pro Clipdatei und 32 MiB für gleichzeitig gehaltene aktive und neue CPU-Animationsdaten. |

Speichere Änderungen an der mit `--config` gewählten Datei oder an `paperengine.json` neben der EXE und sende `--apply-config`. Der Rückgabecode bestätigt das Einreihen. `config applied` oder `config rejected` im Log bestätigt das Ergebnis. Ein fehlerhafter Entwurf lässt die bisherige Szene weiterlaufen. Ein Tempo-, Farb- oder FPS-Wechsel bei gleicher Quelle behält den Medienzeitpunkt. Ein Generator- oder Clipwechsel startet die Medienzeit neu. Bei Regleränderungen innerhalb desselben Generators bleibt sie erhalten, solange der Änderungsplan keine neue Sitzung erfordert.

```powershell
.\build\release-091\PaperEngine.exe --apply-config
.\build\release-091\PaperEngine.exe --pause
.\build\release-091\PaperEngine.exe --resume
.\build\release-091\PaperEngine.exe --reload
.\build\release-091\PaperEngine.exe --stop
```

`--reload` gleicht die Anzeige- und Shell-Fenster erneut ab. `--stats` schreibt die Zähler seit der letzten Stichprobe. `--profile-animation` erfasst beim Start zusätzlich Dauer und Maxima für `prepare` und `readTile`. Das Standardlog liegt neben der EXE oder bei fehlenden Schreibrechten unter `%LOCALAPPDATA%\PaperEngine`. `--log` wählt einen Pfad.

## ASCII-Clips bearbeiten

Ein Clip enthält `schemaVersion`, `width`, `height` und `frames`. Jeder Frame hat eine positive ganzzahlige `durationMs` und ein vollständiges `rows`-Raster. Leerzeichen rechts zählen zur Breite. Erlaubt sind druckbare ASCII-Zeichen. Optionale Metadaten bestehen aus Textpaaren. [Beispielclip](examples/segel.json)

```powershell
python -B tools/clip.py unpack examples/segel.json build/segel-edit
python -B tools/clip.py pack build/segel-edit/manifest.json build/segel.json
```

Die Manifestreihenfolge bestimmt die Framefolge. `pack --pad` füllt kurze Zeilen rechts mit Leerzeichen auf. Die Wallpaper-Laufzeit lädt fertige JSON-Clips direkt.

**Wiedergabetakt.** Smooth Playback wählt für alle sichtbaren Monitore gemeinsam das zum Aufwachzeitpunkt gültige Bild. Liegt dessen Grenze bis zu 1 ms hinter einem Präsentationsslot, wartet die App bis zu dieser Grenze. Langsame oder statische Clips lassen ungenutzte Slots aus. Bei Überlast können Quellbilder entfallen. Verschieden schnelle Monitore können denselben Inhalt unterschiedlich lange zeigen. [Timing-Policy und Beispiele](docs/architecture/README.md#smooth-playback-in-v021)

## Geometrie und physische Kalibrierung

Der Standardmodus verwendet das vollständige Windows-Rechteck jedes Monitors. Der optionale Modus `geometry` zeigt horizontale und vertikale Referenzen, mit Weltzellkoordinaten beschriftete Kreuzungen, die Randzellen jedes Viewports, eine wandernde Diagonale und einen Marker aus `@`-Zeichen. Das Raster hat 10 × 5 Zellen pro kleinem Feld. Der Marker durchläuft den Desktop in zwölf Sekunden. Zum Beenden in der aktiven Konfiguration `animation.type` auf `wave` setzen und `--apply-config` senden. Die Umschaltung funktioniert auch in Pause.

Dieser Befehl startet nach dem kontrollierten Beenden der laufenden Instanz eine zwanzigsekündige Vorschau.

```powershell
.\build\release-091\PaperEngine.exe --preview --seconds 20 --config .\examples\geometry.json
```

Das Profil für PL2792Q, 27G2G8 und LG HDR 4K verwendet die lokalen Gerätepfade, 10 und 20 mm Stegbreite und die bündigen Unterkanten von Mitte und LG. Der LG beginnt 53 mm über der Mitte. Auf dem LG zeichnet DirectWrite die Zeichen mit derselben Pixelmaske wie auf dem AOC. Im Manager unter **Monitore** das **Kalibrierte Tischprofil** wählen und mit **Profil übernehmen** anwenden. Die gewählte Kalibrierung gilt anschließend für Welle, Torus und Clips. Das Tischprofil lässt sich auch per `--config` für die Welle starten. [Aktuelles Tischprofil](examples/calibration-27g2g8-wave.json) · [Historischer 4K-Nahttest](docs/benchmarks/v0.2.4.md)

## Desktop prüfen

Für die Nahtprüfung die laufende Runtime über das Tray beenden und aus dem Projektordner die kalibrierte ASCII-Karte für eine Minute starten.

```powershell
.\build\release-091\PaperEngine.exe --config .\examples\calibration-27g2g8-diagnostic-map.json --seconds 60
```

Mit **Win+D** den Desktop freilegen. Zwei helle `#`-Diagonalen laufen aus entgegengesetzten Richtungen durch das feine Punktraster. Beide liegen im gemeinsamen Höhenbereich, damit sie am Hochkantmonitor und am LG jeweils an den Kanten zur Mitte sichtbar sind. Das Diagnoseprofil setzt die gemeinsame Unterkante von Mitte und LG sowie den gemessenen Abstand von 53 mm an den Oberkanten an. Aus der 336 mm hohen mittleren Bildfläche ergibt sich für den LG eine Höhe von 389 mm. Seine Breite von rund 692 mm ist aus dem Seitenverhältnis 16:9 abgeleitet. Vergleiche die Lage und Strichstärke direkt an den leuchtenden Kanten. Die Linie setzt sich geometrisch über den physischen Steg fort. Nach dem Test startet der reguläre Aufruf ohne `--config` wieder die gespeicherte Auswahl. [Kalibrierte Karte](examples/calibration-27g2g8-diagnostic-map.json) · [Karte mit Windows-Anordnung](examples/diagnostic-map.json)

Die Animation verwendet die von Windows gemeldeten Monitorrechtecke einschließlich negativer Ursprünge und vertikaler Versätze. Die maßstäbliche Vorschau im Topologietest zeigt den Übergang vom tiefer beginnenden linken Hochkantmonitor zur Mitte. [Monitoranordnung und geprüfte Bildausschnitte](docs/architecture/README.md#vertikaler-monitorversatz)

1. Mit **Win+D** den Desktop freilegen. Prüfen, ob die Animation an den Monitorübergängen zusammenhängt und Icons bedienbar bleiben.
2. Pausieren, das Standbild prüfen und fortsetzen. Bei vollständiger Verdeckung pausiert der Takt automatisch.
3. Im Log steht `ready mode=wallpaper` für die Shell-Anbindung. Bei fehlendem Explorer-Host erscheinen beschriftete Vorschaufenster.

Für einen schnellen Entwicklungstest mit bereits gebauter Version lässt sich nur der betroffene Teil starten.

```powershell
ctest --test-dir build/release-091 -R 'manager_store|manager_integration|reference_wave_raster' --output-on-failure
```

`manager_store` arbeitet im Testverzeichnis. `manager_integration` braucht einen entsperrten Windows-Desktop mit Explorer und beendet seine eigenen Testprozesse. `tests/wave_band_probe.py --current-desk` vergleicht mit NumPy die gezeichneten Bildflächen im bestätigten 389-mm-Profil. Der historische Messmodus bleibt für seine eigene Referenz verfügbar. [Teststand und Messanordnung](docs/benchmarks/v0.4.0.md)

Die vorhandene Datei `ascii_torus.py` bleibt eine separat lauffähige Terminaldemo. Das native Torus-Modul verwendet ihr Geometrie- und Beleuchtungsmodell. [Technische Recherche](docs/research/v0.2.0-research.md) · [v0.1.1-Referenz](docs/benchmarks/v0.1.1.md)
