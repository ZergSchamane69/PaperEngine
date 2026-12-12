# PaperEngine-Architektur

## Runtime und Manager ab v0.3.0

`PaperEngine.exe` besitzt die Wallpaper-Fenster, die Desktop-Uhr, den lokalen Steuerkanal und das Tray. `PaperEngine.Manager.exe` besitzt die Bibliothek und eine Vorschau mit eigenem `Output` und eigener Medienzeit. Beide Programme verwenden denselben Parser, Scheduler und Renderer. Beim Schließen des Managers enden der Client, die Vorschau und die Arbeitsthreads des Managers. [Architekturentscheidung](v0.3.0-proposal.md) · [Realisierung und Abnahme](../benchmarks/v0.3.0.md)

### Steuerkanal

Vier lokale Duplex-Endpunkte folgen dem Namen `\\.\pipe\PaperEngine.v1.<session>.<logonSid>.<slot>`. Jeder Endpunkt beansprucht seinen Namen als erste und einzige Instanz. Dadurch braucht die Anmeldesitzung in der DACL keine Berechtigung zum Erstellen weiterer Serverinstanzen. Windows weist entfernte Verbindungen ab. Beide Seiten prüfen Sitzung, Anmelde-ID und Integritätsstufe. Mutationen und Abonnements sind auf die ausführbaren PaperEngine-Dateien der Installation begrenzt. Eine portable Installation unter demselben schreibberechtigten Benutzer verwendet dessen Vertrauensgrenze.

Ein Pipe-Frame trägt einen 32-Bit-Längenpräfix in Little Endian und genau ein UTF-8-JSON-Objekt von höchstens 64 KiB. `Hello` handelt Version 1 aus. `GetState` liefert die laufende Instanz, Konfigurations- und Speicherrevision, Statussequenz, aktive Auswahl und effektive Wiedergabe. `WatchState` wartet ereignisgesteuert auf Änderungen. `GetTopology` liest achsengetreue Rechtecke seitenweise mit Versionsprüfung. `GetStats` liest die Laufzeitzähler. Schreiben verwendet `ApplySelection`, `ReloadConfig`, `SetPaused`, `ReloadTopology`, `Shutdown` oder für die bisherige Statistik-CLI `ResetStats`.

`ApplySelection` erfordert die erwartete Instanz und beide Revisionen. `Accepted` bestätigt die Annahme zur Prüfung. `Applied` bestätigt die übernommene Auswahl. Eingabefehler liefern `Rejected`, konkurrierende Änderungen `Conflict`. Während eines laufenden Commits erhält eine weitere Änderung `Busy` als Fehlercode. Eine kürzlich abgeschlossene identische Anfrage kann über ihre Request-ID wiedererkannt werden. Nach einem Neustart weist `lastRequestId` den dauerhaften Commit aus. Eine normale Änderung aktualisiert die Quelle am Controller. Bei geänderter Kalibrierung bereitet der Controller die Projektion und notwendige GPU-Zielressourcen vor, bevor der Worker die bestätigte Datei ersetzt.

### Formate

| Pfad unter `%LOCALAPPDATA%\PaperEngine` | Inhalt |
|---|---|
| `active.json` und `active.bak` | `formatVersion: 1`, `storeRevision`, `lastRequestId`, Auswahl- und Profil-IDs sowie vollständiges `config` im bestehenden Schema. |
| `Library/items/<uuid>/manifest.json` | `manifestVersion: 1`, `id`, `kind: clip`, Anzeigename, Quellreferenz `clip.json`, Vorschau und optionale Metadaten. |
| `Library/presets/<uuid>.json` | `presetVersion: 1`, `id`, `name`, `wallpaperId` und `overrides` als Parametergruppen. |
| `Library/profiles/<uuid>.json` | `profileVersion: 1`, `id`, `name` und `calibration` im vorhandenen Schema mit Windows-Gerätepfaden. |
| `Library/library-settings.json` | Favoriten anhand ihrer stabilen Bibliotheks- oder Preset-ID. |
| `Cache/thumbnails/*.png` | Entbehrliche Standbilder der Vorschau je Auswahl und DPI. |

v0.2.0 verwendet ein gemeinsames Weltgitter und drei eingebaute Animation Sources. `prepare` aktualisiert die Quelle einmal pro Szenenbild. `readTile` liefert die sichtbaren Weltzellen als geliehene Sicht. Die Welle verwendet Scratch pro Viewport. Torus und Clip leihen jeweils Zeilen aus einem gemeinsamen, endlichen Bild. Der Controller bestimmt gemeinsame Medienzeit, Takt und Gültigkeit der Ausgaben. [Entwurf](v0.2.0-proposal.md) · [Abnahme und Messungen](../benchmarks/v0.2.0.md)

`paper_core` enthält Raster, Zeitabbildung, Welle, Torus und Clipwiedergabe. JSON-Laden und Live-Konfiguration befinden sich beim Windows-Laufzeitcode. Der Loader bereitet reine CPU-Daten auf einem WinRT-MTA-Thread vor. Der Controller übernimmt nur das Ergebnis des jüngsten Auftrags. GPU, Fenster und Bewegung der Medienuhr verbleiben beim Controllerthread. Ein kleines, unveränderliches Clip-Asset kann gleichzeitig beim Renderer und beim Inhaltsvergleich gehalten werden.

Das logische Bild ist durch die aktuelle Quelleninstanz und deren `visualId` bestimmt. Ein neuer Clip, neue Parameter oder Farben entwerten die Zustandsmarke je Viewport. Neue Ziele beginnen ebenfalls ohne gültiges Bild. Der eigentliche Draw rekonstruiert das Ziel vollständig. Bei `Hold` wartet der Controller auf Nachrichten oder Wiederherstellung, bei diskreten Clips auf den nächsten zulässigen Präsentationsslot. Automatische und manuelle Pause behalten die bisherige Zeitbasis.

## Vorhandener Windows-Unterbau aus v0.1.1

Die gemeinsamen Zeitregeln für die integrierten Quellen stehen im Abschnitt [Smooth Playback](#smooth-playback-in-v021).

Im automatischen Modus entsprechen die Weltkoordinaten den nativen Desktop-Pixeln. Die primäre linke obere Ecke liegt bei (0, 0). Ein Viewport führt Weltrechteck und Ausgabemaß getrennt. Ganzzahlige Abrundung hält die Zellgrenzen auch links und oberhalb des Ursprungs stabil. Teilweise sichtbare Randzellen werden am jeweiligen Renderziel beschnitten. Lücken zwischen den Monitoren verbrauchen keinen Framebuffer.

Ein Controller liest die Simulationszeit einmal pro Tick und übergibt denselben Wert an alle aktiven Ausschnitte. Er überspringt verpasste Termine. Während einer Pause behalten alle Ausgaben den zuletzt gezeichneten Szenenzeitpunkt. Ein wiederhergestellter oder zuvor verdeckter Ausschnitt kann diesen Stand einmal nachzeichnen. Der Scan-out unterschiedlich schneller Panels bleibt Sache von DWM und Treiber. Das Zellbild enthält Intensitätsindizes in eine ASCII-Palette. Ein späterer Frame- oder Cache-Decoder kann an derselben Grenze ansetzen.

**Spanning** verwendet dieselbe Szene und Welttransformation für alle Viewports. **Independent** benötigt später eine Szenenzuordnung anhand des Zielgerätepfads. **Hybrid** ergänzt vor dem Zeichnen eine lokale Zellebene. Seit v0.2.2 kann eine Kalibrierung je Zielgerät Maßstab und Ursprung vorgeben. Der Ursprung kann einen vermessenen Steg einschließen. Die effektive Windows-DPI liefert keine mechanischen Abstände. Independent und Hybrid bleiben Entwurf.

Der Explorer-Adapter erzeugt eigene Child-Fenster und prüft ihre Einordnung. Ein verborgenes Top-Level-Fenster empfängt Display-, Sitzungs- und Explorer-Ereignisse. Größenwechsel, Geräteverlust und der Verlust des Hosts führen zum erneuten Aufbau. Ein Fallback trägt „Vorschau“ im Fenstertitel und erscheint im Log. Das Programm schreibt keine Wallpaper-Einstellungen in die Registry.

Ein D3D11-Gerät bedient alle Viewports, pro Ziel eine gleich große Swapchain. Bei mehreren Grafikadaptern kann DWM Flächen kopieren. Eine Gerätegruppe je Adapter wäre anhand realer Multi-GPU-Messungen zu bewerten. Die globale Simulationszeit erzwingt keinen gleichzeitigen physischen Scan-out.

Die Windows-Schleife wartet auf Nachrichten und einen relativen hochauflösenden Einmal-Timer. Seine Fälligkeit ergibt sich aus der nächsten absoluten Deadline. Manuelle Pause eines integrierten Wallpapers und Sitzungssperre schalten auch die einsekündige Sichtbarkeitsprüfung ab. Ein wartender Vorschau-Fallback kann bei manueller Pause weiterhin den Explorer suchen. Bei automatischer Verdeckung bleibt diese Prüfung zur Wiederaufnahme aktiv. Sie erkennt normale undurchsichtige Fenster, die jeweils einen ganzen Monitorarbeitsbereich überdecken. Kombinationen aus mehreren überlappenden Teilfenstern können weiter Rendering auslösen.

Der Abgleich liest zuerst einen vollständigen Snapshot. Pro Quelle, Weltrechteck und Betriebsmodus kann das vorhandene Fenster übernommen werden. Bei integrierten Fenstern müssen auch Shell-Prozess, Elternfenster, Z-Ordnung und Pixelrechteck passen. Die Vorschau bezieht DPI und Arbeitsbereich in den Vergleich ein. Neue oder beschädigte Ausgaben erhalten eigene Targets. Nach erfolgreichem Abgleich werden ausgediente Ausgaben freigegeben. WM_NCDESTROY entwertet den gespeicherten Handle direkt im Fensterobjekt. Das D3D11-Gerät und die Fontressourcen überleben reguläre Anzeige- und Shell-Änderungen.

Wenn beim Start oder nach einem Wechsel vorübergehend keine vollständige Abfrage gelingt, ruht die Simulation, und die nächste Abfrage erfolgt nach 250 ms bis höchstens 15 s. Eine Displaynachricht kann den Versuch vorziehen. Wiederholte nicht behebbare Renderfehler beim Start oder Zeichnen führen zu einem protokollierten Fehlerexit. Nach einem Shell-Fallback wird die Anbindung bei passenden Systemereignissen und ansonsten in größeren Abständen erneut versucht.

## Vertikaler Monitorversatz

PaperEngine übernimmt für jeden aktiven Monitor `rcMonitor` aus `GetMonitorInfoW`. Die Weltfläche ergibt sich aus den kleinsten linken/oberen und größten rechten/unteren Koordinaten. Pixelrechtecke sind halboffen. Ein Weltpunkt `(x,y)` liegt auf einem Monitor, wenn `left ≤ x < right` und `top ≤ y < bottom`. Seine lokalen Pixelkoordinaten sind `(x − left, y − top)`. Der Explorer-Adapter übersetzt die Fensterecke in die Koordinaten des Elternfensters und vergleicht anschließend das tatsächliche Bildschirmrechteck mit dem Monitorrechteck. [Virtueller Windows-Desktop](https://learn.microsoft.com/en-us/windows/win32/gdi/the-virtual-screen) · [MONITORINFO](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-monitorinfo)

| Monitor | Größe in Pixeln | Von Windows gemeldeter Ursprung am 23.11.2026 | Ursprung im Test „links tiefer“ |
|---|---:|---:|---:|
| Links, Hochkant | 1440 × 2560 | (−1440, −1236) | (−1440, **+137**) |
| Mitte, primär | 1920 × 1080 | (0, 0) | (0, 0) |
| Rechts, 4K | 3840 × 2160 | (1920, −1080) | (1920, −1080) |

Im Test berühren sich links und Mitte bei **x = 0** ausschließlich für **137 ≤ y < 1080**. Die letzten und ersten sichtbaren Pixel sind benachbart bei x = −1 und x = 0. Bei Welt-y = 300 liegt der Marker auf beiden Seiten in Weltzellzeile 15, links auf lokaler Pixelhöhe 163 und mittig auf 300. Bei y = 136 hat nur die Mitte eine Seite an dieser Naht, bei y = 1080 nur der Hochkantmonitor. Die linke Oberkante schneidet 17 Pixel in Weltzellzeile 6 hinein. Tile und Renderer berücksichtigen diese angeschnittene Zeile.

Die normale Vorschau zeigt pro Monitor ein verkleinertes Fenster. Der Arbeitsbereich bestimmt Fensterposition und verfügbare Größe. Für Inhalt und Ausschnitt verwendet sie das vollständige Monitorrechteck. Die folgende Gesamtansicht setzt die drei **gerenderten Vorschau-Clients** im selben Maßstab an ihre Test-Weltkoordinaten. Die Detailbilder zeigen den Seitenwechsel über zwei Clipframes. Der separate Modus `--sample-1080` ist ein einzelner 1920-×-1080-Referenzclient für Benchmarks.

![Testvorschau mit positivem Y-Versatz links und zwei gerenderten Bildern derselben Naht](monitorversatz.png)

**Nachweis.** `offset_spanning` vergleicht drei Wellenzeitpunkte mit einer zusammenhängenden Weltreferenz und prüft einen endlichen Clip mit eigenem Zeilenabstand an allen 943 gemeinsamen Pixelhöhen. `offset_preview` liest die tatsächlichen Clientpixel der drei Testfenster. In beiden Animationsphasen müssen jeweils 1.156 geprüfte Zellen mit dem vorgegebenen Weltmuster übereinstimmen. Beide Prüfungen bestanden. Auch der Vergleichspfad mit DirectXTK bestand den Pixeltest. Gesamtlauf nach Ergänzung: Release 18/18, DirectXTK-Build 19/19, AddressSanitizer-Kernfälle 13/13. Die Vorschauprüfung lässt sich mit `python -B tests/offset_preview.py build/release-021/topology_fixture.exe --captures build/offset-frames` wiederholen. [Weltkoordinaten- und Tile-Test](../../tests/core_tests.cpp) · [Vorschau-Pixeltest](../../tests/offset_preview.py)

Auf dem realen Desktop stimmten alle drei Explorer-Child-Rechtecke mit einer unabhängigen Windows-Abfrage überein. Zwei gezielt geladene Standbilder prüften den Marker auf den tatsächlichen Wallpaper-Flächen bei Welt-y = 300 bis 359. Von je 72 untersuchten Zellen pro Seite waren im ersten Bild links 18 und mittig 0 belegt, im zweiten links 0 und mittig 18. Der positive Ursprung wurde mit dem Testprovider geprüft. Die Windows-Anzeigeanordnung blieb in der gemeldeten Konfiguration.

## Projektion und Diagnose in v0.2.2

Die Shell positioniert jedes Fenster weiter am unveränderten nativen Monitorrechteck. Die Weltabbildung wird je Viewport aus diesem Rechteck und optional aus dem stabilen Zielgerätepfad berechnet. Für einen lokalen Pixelpunkt `p`, die linke obere Windows-Ecke `d`, den Weltversatz `o` und den Maßstab `s` gilt `world = d + o + p / s`. Die bisherige Logzeile `world=` bezeichnet die Hülle der nativen Windows-Rechtecke. Die Zeilen `projection source=…` enthalten den wirksamen Maßstab, Versatz, Weltbereich und Zellbereich je Ausgabe. Die inverse Abbildung lautet `p = (world − (d + o)) × s`. Der Standard ist `s = 1` und `o = (0,0)`. Der gleiche Skalar wirkt horizontal und vertikal. Für gespiegelte Windows-Ziele verwendet die gemeinsame Fläche die logische Abbildung. Der feste 1080p-Benchmarkclient hat seine eigene definierte Referenzfläche.

Ein umschließendes Pixelrechteck mit abgerundeter oberer/linker und aufgerundeter unterer/rechter Kante bestimmt die zu lesenden Weltzellen. Zum Zeichnen bleibt der genaue Ursprung erhalten. Der Abstand der ersten Weltzelle zum Ursprung wird vor dem Umwandeln nach `float` in doppelter Genauigkeit gebildet. Bei einer Vorschau kommt der Faktor Clientgröße/native Größe je Achse hinzu. DirectWrite und DirectXTK verwenden dieselben vorberechneten Werte. Das native Renderziel schneidet die äußersten Glyphen ab.

Eine Kalibrierungsänderung aktualisiert die betroffenen Ausschnitte und zeichnet sie auch bei manueller Pause neu. Ihr Medienzeitpunkt bleibt erhalten. Ein Topologieabgleich berechnet den Gerätebezug der übernommenen Ausgaben erneut. Die Quelle `geometry` liest dieselben Tiles wie die Welle. Sie zeichnet Gitter und Koordinaten in globalen Zellen, markiert die äußerste geschnittene Zellreihe eines Viewports und bewegt die Diagonale und die Figur aus einer gemeinsamen Medienzeit. Bei gemeinsamem Höhenbereich läuft der Marker durch dessen Mitte. In gestapelten Layouts besucht er die Viewport-Mittelpunkte. Reguläre Quellen speichern kein Diagnoseraster. [Transformationsanalyse](../research/v0.2.2-geometrie.md) · [Abnahme und Messungen](../benchmarks/v0.2.2.md)

## Physische Karte und unabhängige Achsen in v0.2.3

Die Karte verwendet die kleinsten ungerundeten linken und oberen Koordinaten aller projizierten Viewports als Ursprung. X wächst nach rechts, Y nach unten. Für einen Szenenpunkt `S` und die minimale Ecke `M` gilt `K = S − M`. Der bisherige gemeinsame Rasteranker (0,0) liegt damit in der Karte bei `−M`. Bildschirmfenster behalten ihre nativen Windows-Koordinaten. `map viewport` protokolliert die kontinuierlichen Kartenrechtecke aller Ausgaben, `map origin` die Hüllengröße und die Position des Rasterankers. Erst bei der Auswahl der sichtbaren Zellen wird gerundet.

Die bestehende Projektion unterstützt zusätzlich einen vertikalen Maßstab `scaleY`. Ohne Angabe übernimmt Y den Wert von `scale`. Weltpunkt, Rücktransformation, Tile-Auswahl und Textrenderer verwenden dieselben beiden Achsenfaktoren. Das aktuelle Tischprofil definiert mit dem mittleren Panel die Umrechnung in Millimeter: eine horizontale Welteinheit entspricht 598/1920 mm, eine vertikale 336/1080 mm. Die Welle liest weiter die globalen Zellindizes. Maßstab und Render-Transformation werden beim Anlegen oder Ändern der Projektion vorbereitet. [Geometrienachweis und Desktop-Abnahme](../benchmarks/v0.2.3.md)

## Smooth Playback in v0.2.1

| Größe | Bedeutung |
|---|---|
| Animationszeit | Aktive monotone Zeit seit Start, ohne Dauer vollständiger Pausen. Ein Anker skaliert sie in ganzzahlige Mikrosekunden Medienzeit. Eine Tempoänderung erhält die Position. Eine neue Quelle beginnt bei null. |
| Quellframe | Der Clip sucht das erste kumulierte Ende **nach** der Medienzeit, bei Schleifen relativ zur Loopdauer. Eine exakte Grenze gehört zum neuen Bild. |
| Simulation | Welle und Torus werden direkt für den gemeinsamen Medienzeitpunkt ausgewertet. Es gibt keine nachzuholenden Integrationsschritte. |
| Render-Tick | Der Controller wertet die Quelle höchstens einmal je regulärem nominalem Slot aus. Pausenende und Frequenzwechsel setzen die Rasterphase neu. Statische Quellen und lange Haltezeiten dürfen Slots auslassen. |
| Present | Je gültigem, sichtbarem und geänderten Ziel ein Draw mit DXGI-Present. Die App zählt erfolgreiche Rückgaben. Ein ungültiges oder neues Ziel kann auch außerhalb eines regulären Ticks das aktuelle Bild erhalten. |
| Anzeige | PresentMon ordnet nach Möglichkeit einen Displaywechsel je Swapchain zu. Der Monitor aktualisiert sich nach seinem eigenen Takt. Gleichzeitige physische Sichtbarkeit und die Anzeige jedes einzelnen Quellframes sind nicht garantiert. |

Für eine Nennfrequenz **f** beginnt Slot **n** bei `Rasterursprung + floor(n × UhreinheitenProSekunde / f)` Uhreinheiten. Die Implementierung rechnet innerhalb einer Sekunde. Dadurch entsteht auch nach Monaten kein kumulativer Rundungsfehler. Bei verspätetem Aufwachen verbraucht sie nur den jüngsten erreichten Slot. Die nächste Fälligkeit bleibt am absoluten Raster ausgerichtet.

Ein kontinuierlicher Effekt verwendet jeden verfügbaren Slot. Für eine diskrete Quelle liefert der Zeitanker zuerst den frühesten realen Zeitpunkt, an dem die nächste Mediengrenze gilt. Der Controller wählt den ersten noch freien Slot, dessen Beginn höchstens 1 ms **vor** dieser Grenze liegt oder sie bereits erreicht hat. Er wartet bis zum späteren der beiden Zeitpunkte. Die Toleranz beträgt intern höchstens eine halbe Periode. Bei den einstellbaren 15, 30 und 60 FPS beträgt sie 1 ms. Pro Slot kann ein Aufruf damit um bis zu 1 ms variieren, hinzu kommen Betriebssystemlatenz und Renderarbeit. Der Controller wartet blockierend auf seinen Einmal-Timer oder eine Windows-Nachricht.

Ein 17/17/16-ms-Loop ab Rasterursprung hat bei 60 FPS die geplanten Fälligkeiten 0, 17, 34, 50, 67 und 84 ms. Der 34-ms-Wechsel erhält den Slot bei 33⅓ ms. Der Aufruf erfolgt frühestens bei 34 ms. Findet ein Aufwachen erst bei 52 ms statt, wird direkt das dort gültige Bild gewählt. Für einen 120-ms-Halt entstehen zwischen Bildwechseln keine periodischen Quellaufrufe. Bei 120 Quellbildern/s und 60 Slots/s können auch auf einem 144-Hz-Panel höchstens 60 reguläre Auswertungen/s stattfinden.

Der FPS-Wert begrenzt die Zahl belegbarer Slots. Ein kurz vor dem nächsten Slot verspätet bedienter Timer kann zwei tatsächlich beobachtete Tickstarts näher zusammenbringen als eine Nennperiode. Windows-Nachrichten, ein blockierender Treiber oder der Compositor können umgekehrt größere Abstände verursachen. Die sichtbare Dauer einzelner Frames ergibt sich deshalb erst aus der Messung am jeweiligen Ausgabepfad.

Alle Monitore leihen Ausschnitte derselben Auswertung. Ein wieder sichtbares Ziel erhält das aktuelle Bild. Eine manuelle Pause oder die vollständige Verdeckung friert die aktive Zeit ein. Ein Einbildclip oder das Ende eines einmaligen Clips deaktiviert den Frametimer. Eine fortlaufende Warteschlange, die jeden Quellframe bis zur Präsentation festhält, würde den Bezug zur Echtzeit unter Last aufgeben. Die Desktop-Wiedergabe verwendet ausschließlich Smooth Playback. [Entscheidung und Quellen](../research/v0.2.1-timing.md) · [Messungen](../benchmarks/v0.2.1.md)

Beim Clip ist der Frameindex die Inhaltskennung. Bleibt er gleich, spart ein bereits aktuelles Ziel sowohl den Ausschnittabruf als auch den Draw. Zwei getrennt gespeicherte Frames mit identischem Zellinhalt besitzen eigene Indizes. Ein einziger Frame mit längerer Dauer drückt einen solchen Halt direkt aus.
## Procedural Lab ab v0.4.0

Der neue Generator-Katalog verbindet eine statische Parametertabelle mit der bestehenden CPU-Quelle, dem Parser und dem nativen Editor. Die Runtime übernimmt vorbereitete Änderungen über `ApplySelection` und seine bestehenden Revisionsprüfungen. Die Pipe-Hauptversion bleibt 1. Das Merkmal `generatorParameters` kennzeichnet erweiterte Generatorparameter. Welle, Torus, Starfield, Particle Flow und Vortex verwenden `prepare` und `readTile`. Die neuen Effekte erhalten die gemeinsame Weltbox aus der bestehenden Kalibrierung. Die GPU zeichnet weiterhin ASCII-Tiles über DirectWrite und das bestehende Referenzraster. [Parameter und Formate](v0.4.0-parameters.md) · [Architekturvorschlag](v0.4.0-proposal.md) · [Abnahme](../benchmarks/v0.4.0.md)

