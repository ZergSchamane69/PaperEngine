PaperEngine v0.9.1 · Portable für Windows x64

Galactic Explorer: Im Explorer herauszoomen oder in der Zielliste Milchstraße (Milky Way), Andromeda oder Triangulum wählen und fokussieren. „Zur Erde“ kehrt zur Erdansicht zurück. Die galaktischen Daten sind eingebaut und offline nutzbar.

Starten

1. Das ZIP vollständig in einen Ordner entpacken. Die Dateien zusammenlassen.
2. PaperEngine.Manager.exe öffnen. In der Bibliothek einen Hintergrund
   auswählen und in der Vorschau ausprobieren.
3. Erst „Aktivieren“ startet das animierte Wallpaper auf dem Desktop.
   „Übernehmen“ sendet weitere Änderungen. „Preset speichern“ legt eine
   eigene Vorlage in der Bibliothek an.

Mitgeliefert sind Welle, Torus, Starfield, Particle Flow, Vortex und der
ASCII-Planet sowie der navigierbare Cosmic Explorer. Dazu kommen die eingebauten Presets einschließlich
„Blaue Stunde“, „Nachtpassage“ und „Earth – City Lights“ sowie der Beispielclip „Segel“.

Stadtlichter der Erde: NASA Earth Observatory / Joshua Stevens, mit Suomi-NPP-
VIIRS-Daten von Miguel Román, NASA GSFC (Black Marble 2016). Offline eingebettet.
https://science.nasa.gov/earth/earth-observatory/earth-at-night/maps/

Planetenkarten: MESSENGER MDIS LOI (Applied Coherent Technology Corporation,
NASA, Johns Hopkins APL, Arizona State University, Carnegie Science,
USGS Astrogeology), NASA Ames Viking / USGS MDIM 2.1 (Mars) und NASA SVS /
Ernie Wright / Lunar Reconnaissance Orbiter (Mond). Orientierung: NASA JPL /
NAIF, pck00011. Die Karten sind eingebettet.

Astronomische Zeit

Im Cosmic Explorer unter „Zeit …“ Datum und Uhrzeit eingeben und „Zeit setzen“
wählen. „Jetzt“ folgt der aktuellen UTC-Systemzeit. Ein Zeitfaktor mit
„Vorwärts“ oder „Rückwärts“ startet den Zeitraffer. „Pause“ hält die Körper an.
Das Finsternispreset zeigt die globale Geometrie vom 8. April 2024.

horizons-v1.bin neben beiden EXE-Dateien belassen. Die Offline-Tabelle
enthält geometrische Körperzentren von 1972 bis Ende 2050, aus numerischen
Zustandsvektoren der NASA/JPL Solar System Dynamics (Horizons, 2.12.2026)
für PaperEngine abgetastet und interpoliert. Quelle: https://ssd.jpl.nasa.gov/horizons/
Bei fehlenden oder beschädigten Daten und außerhalb des Intervalls zeigt der
Zeitdialog die Kepler-Näherung an. Kalenderumrechnung: ERFA 2.0.1, siehe
ERFA-LICENSE.txt. Die Anwendungen benötigen dafür keinen Internetzugriff.

Beenden

Das X schließt nur den Manager. Zum vollständigen Beenden im Infobereich
der Taskleiste das PaperEngine-Symbol öffnen und „PaperEngine beenden“
wählen. Im Manager gibt es denselben Befehl unter „Allgemein“.

Voraussetzungen

- Windows 11 x64 in einer lokalen, interaktiven Explorer-Desktopsitzung.
- x64-CPU. Der Produktionsbuild verwendet die x64-Basis einschließlich
  SSE2. Eine AVX-fähige CPU ist keine Voraussetzung.
- Funktionierender Direct3D-11-Grafiktreiber mit BGRA-Unterstützung sowie
  DXGI, Direct2D und DirectWrite. Das sind Windows-Komponenten. Bei einem
  Grafikfehler den Treiber des Geräteherstellers prüfen.
- Ein Bildschirm genügt. Auflösung, Anordnung und DPI kommen aus Windows.

Die Visual-C++-Laufzeit ist statisch eingebunden. Zum Start sind weder
Visual Studio noch ein separater Redistributable-Installer erforderlich.

Dateien und Einstellungen

PaperEngine läuft ohne Installation oder Autostart-Eintrag. Es nutzt
ein temporäres Wallpaper-Fenster hinter den Desktop-Symbolen. Die Windows-
Wallpaper-Einstellung des Benutzers bleibt erhalten.

Der erste Start nutzt den Windows-Standard mit 30 FPS und ohne physische
Korrekturen. Weitere Monitore folgen der von Windows gemeldeten Anordnung.
Bei unterschiedlichen Pixeldichten kann die physische Größe der Zeichen
zwischen Bildschirmen variieren.

Eigene Presets, bestätigte Auswahl und Vorschau-Cache liegen unter
%LOCALAPPDATA%\PaperEngine.Portable. Der Ordner ist vom regulären PaperEngine-
Profil getrennt und bleibt bei Verschieben der entpackten Programme auf
demselben PC verfügbar. Bei einem Kopieren auf einen anderen PC startet
die Bibliothek dort mit den mitgelieferten Einträgen. Das Laufzeitlog liegt
im entpackten Ordner oder bei fehlenden Schreibrechten im Benutzerdatenordner.

Wenn bereits eine andere PaperEngine-Version läuft, diese vollständig
beenden, bevor du „Aktivieren“ anklickst.

Für die Kommandozeile

PaperEngine.exe ohne Parameter öffnet ebenfalls den Manager. Mit
„--preview“ öffnet die EXE eine eigenständige Vorschau. Ein direkter
Desktopstart erfordert „--desktop“. „--stop“ beendet die passende laufende
Runtime. Den Manager und die Runtime im selben Ordner lassen.

Echte Satelliten im Explorer

Unter „Satelliten …“ zuerst die Gruppe wählen und „Bahndaten aktualisieren“ drücken.
„Nur ISS“ → „Echtzeit“ → „Verfolgen“ öffnet die laufende Bahn der Raumstation.
„Übernehmen“ aktiviert das Wallpaper. Nach dem ersten Abruf sind die Bahnelemente
offline unter %LOCALAPPDATA%\PaperEngine.Portable\Cache\satellites verfügbar.
