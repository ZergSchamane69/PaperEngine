# Changelog

## Unreleased

- Organize source files by responsibility, consolidate the Markdown quickstart and add a gallery of real wallpaper and preview captures.
- Keep the library available when the favorites field has the wrong type. Preserve unrelated settings when saving a favorite.
- Separate clock and horizon text from Win32 controls. Build and test the existing astronomical clock on its own.
- Use stable Windows build directories, verify both executable versions before packaging and include Gaia credits. Remove stale version identifiers from download requests.
- Publish English build, usage and architecture guides. Existing user profiles, scene settings and historical releases are unchanged.

## 0.9.2.3 · Mein Standort und Himmel von hier

- Lokal speicherbarer Erdstandort per Koordinaten oder Rechtsklick auf die Erdkugel. Optionaler Windows-Standort nach Einwilligung im Manager.
- Lokaler Himmel für Sonne, Mond und Planeten mit geometrischem Horizont, Himmelsrichtungen und Azimut/Höhe im Datenpanel.
- Unabhängige Orts- und Zeitsteuerung mit explizitem Übernehmen aufs Wallpaper. [Topozentrischer JPL-Vergleich](docs/research/v0.9.2.3-local-sky.md)

## 0.9.2.2 · Ereigniszeitleiste und Beobachtungsperspektiven

- Globale UTC-Kontakte für die beiden Sonnenfinsternisse, pausiertes Ziehen, Vor- und Rückwärtslauf sowie optional die berechnete Schattenmittellinie.
- Totale Mondfinsternis vom 8. November 2022 mit Halbschatten-, Kernschatten- und Totalitätsmarken.
- Saturn-Opposition 2025 und engste scheinbare Jupiter–Saturn-Begegnung 2020 aus Erdsicht. Für Jupiter–Saturn gibt es eine Systemansicht bei derselben Zeit. [Referenzvergleiche](docs/research/v0.9.2.2-event-timelines.md)

## 0.9.2.1 · Ringförmige Sonnenfinsternis

- **6. Februar 2027 · Ringförmige Sonnenfinsternis** in der Ereignisliste. Der gemeinsame JPL-Schattenpfad berechnet Maximum, Kameraziel und sichtbaren Sonnenring. Die Erdrotation verwendet eine eingefrorene IERS-Prognose. [Pfadvergleich und Abnahme](docs/research/v0.9.2.1-annular-eclipse.md)

## 0.9.2 · Astronomical Events

- **Zurück zur Erde** im Tray-Menü des Cosmic-Explorer-Wallpapers. Verwendet dieselbe Kamerafahrt wie der Manager.
- **Ereignisse …** im Explorer. Die totale Sonnenfinsternis vom 8. April 2024 lässt sich auswählen und anschließend gezielt aufrufen. Der ASCII-Mondschatten folgt der Simulationszeit und den lokalen JPL-Ephemeriden. [Berechnung und Referenzvergleich](docs/research/v0.9.2-eclipse-event.md)

## 0.9.1.4 · Galactic Explorer Feinschliff

Sirius, Alpha Centauri und Proxima verwenden unterscheidbare Sternkerne. Galaxien erhalten weichere Tonwertübergänge mit gebündelten Zeichenfarben. Fernreisen verteilen ihre Zeit nach der Länge der Zoomstrecken. Labels und Maßstab reagieren ruhiger auf Kamerabewegungen. [Bilddurchläufe und Abnahme](docs/architecture/v0.9.1.4-galactic-polish.md)

## 0.9.1.3 · Stellar Approach & Visual Polish

Die Vorschau sampelt das Galaxienlicht über ihren sichtbaren Ausschnitt. Bei Sirius teilen sich der blauweiße Lichtkern und die hypothetische Modellwelt eine schräge Systemansicht. Die Vorschau zeigt einen berechneten Maßstab und die feste Kartenepoche neben dem Explorer-Titel. [Kamerapose und Korrektur](docs/architecture/v0.9.1.3-stellar-approach.md)

## 0.9.1.2 · Stellare Nachbarschaft

Die Zielliste findet Sternnamen und Katalogaliase offline. Alpha Centauri A, B und der Systemschwerpunkt sind eigene Ziele. Für Proxima, Barnards Stern und Sirius A verwendet die Nachbarschaft überprüfte Astrometrie. Das Datenpanel nennt Entfernung, Referenzepoche und Quelle. [Katalog und Quellen](docs/research/v0.9.1.2-nearby-stars.md)

## 0.9.1.1 · Galactic Explorer Visual & Worldbuilding Upgrade

Milchstraße und Andromeda erhalten unterschiedliche Arm-, Staub- und Helligkeitsverteilungen. Schwache Deep-Sky-Punkte ergänzen die Lokale Gruppe. Beim Sternanflug wird der Marker zur räumlich projizierten Scheibe. Drei auswählbare Modellwelten und ein hypothetisches System in M31 tragen einen eigenen Datenstatus im Explorer. [Architektur](docs/architecture/v0.9.1.1-galactic-visual-upgrade.md)

## 0.9.1 · Galactic Explorer

Der Cosmic Explorer verbindet die Planetenansicht über denselben logarithmischen Zoom mit vier nahen Sternzielen, der Milchstraße, M31 und M33. Fünf Bibliotheksansichten, Zielauswahl, Kameraübergänge und Desktop-Picking erschließen die neuen Maßstäbe. Die Galaxien werden als orientierte räumliche Dichtefelder im gemeinsamen ASCII-Raster dargestellt. [Architektur](docs/architecture/v0.9.1-galactic-explorer.md) · Abnahme (`docs/benchmarks/v0.9.1.md`, local only)

## 0.9.0 · Real Satellite Tracking

- Der Cosmic Explorer zeigt die ISS, weitere Raumstationen, GPS, Galileo und eine Starlink-Auswahl anhand von CelesTrak-Bahnelementen. Die lokale Vorschau und das Wallpaper teilen Kamera, SGP4-Verfolgung, astronomische Uhr und Objektauswahl.
- Der Manager bietet Gruppen, Suche, explizite HTTPS-Aktualisierung, Offline-Cache und die Wahl zwischen Echtzeit, bestehender Simulationszeit und Elementepoche. Der Inspektor zeigt WGS84-Höhe, Bodenposition, TEME-Geschwindigkeit und den zeitlichen Abstand zur Epoche.

## 0.8.1.1 · Freie Desktop-Bildrate

- **Desktop-FPS** bietet mehr Vorgaben und akzeptiert eigene ganze Werte von 1 bis 1.000. Konfiguration und `--fps` verwenden denselben Bereich.

## 0.8.1 · Desktop Interaction & Object Picking

- Cosmic Explorer direkt auf dem Desktop bedienen. Strg+Alt+Leertaste oder Tray aktiviert den Modus. Esc oder Fokuswechsel gibt den Desktop frei.
- Gemeinsame Objektauswahl für Manager und Desktop mit Treffertiefe, kleinen sichtbaren Markern und Saturnringen. Einfachklick wählt, Doppelklick startet die Fokusfahrt.
- Live-Kameraänderungen der Runtime werden über die bestehenden Revisionen veröffentlicht und bleiben bis zum ausdrücklichen Speichern sitzungsbezogen.
- [Bedienung und Architektur](docs/architecture/v0.8.1-interaction.md) · Abnahme (`docs/benchmarks/v0.8.1.md`, local only)

## 0.8.0 · Astronomical Time & Real Ephemerides

- Offline-Positionen und Geschwindigkeiten aus NASA/JPL Horizons für Sonne, acht Planetenzentren und Mond. Der Manager zeigt Gültigkeitsbereich und Fallback an.
- Astronomische Uhr mit UTC-Datumsauswahl, Schaltsekunden, Echtzeit, Pause und vorwärts oder rückwärts laufendem Zeitraffer. Kamerapresets können den Zeitpunkt speichern.
- Historische Ansicht der Sonnenfinsternis vom 8. April 2024 mit gemeinsamer Beleuchtung und körperzentrierten Bahnhilfslinien.
- [Zeitsteuerung](docs/architecture/v0.8.0-astronomical-time.md) · [Daten](docs/research/v0.8.0-jpl-data.md) · Abnahme (`docs/benchmarks/v0.8.0.md`, local only)

## 0.7.0 · Planetary Visuals

- Nahansichten für alle acht Planeten, Sonne und Mond im Cosmic Explorer.
- Zeitabhängige Körperausrichtung und gemeinsame Sonnenbeleuchtung mit Phasen sowie weichen Teil- und Vollschatten.
- Merkur-, Mars- und Mondkarten aus MESSENGER-, Viking- und LRO-Daten. Eigenständige Wolkenmaterialien für Venus und die Gas- und Eisriesen.
- Jupiter mit Großem Rotem Fleck. Saturn mit Cassini-Teilung, Vorder- und Hinterkante sowie gegenseitiger Abschattung von Planet und Ringen.
- Bestehende Erdansichten, Natural Earth und Black Marble werden für die neuen astronomischen Ansichten weiterverwendet. Neue Presets geben Kamera und Simulationszeit vor.
- [Architektur](docs/architecture/v0.7.0-planetary-rendering.md) · [Quellen](docs/research/v0.7.0-planetary-data.md) · Tests und Messungen (`docs/benchmarks/v0.7.0.md`, local only)

## 0.6.1 · Performance Refinement

- Reduzierte Tile- und DirectWrite-Kosten für die Erdnahansicht. Bei ruhender Kamera und eingefrorener Zeit schläft der Framepfad nach dem letzten Bild. Abnahme (`docs/benchmarks/v0.6.1.md`, local only)

## 0.6.0 · Earth Night Lights

- NASA Black Marble 2016 mit zeitabhängigen Stadtlichtern und Wolkenabschattung im Cosmic Explorer. Abnahme (`docs/benchmarks/v0.6.0.md`, local only)
