# Milchstraße als Referenzgalaxie

## Bestand und Quellen

Der Vergleichsbuild ist `build/events-0923` mit Versionskennung 0.9.2.3. Er enthält galaktische Zielnavigation, die Sonnenumgebung samt vorhandenem Sternkatalog und den lokalen Himmel mit geometrischem Horizont. Eine freie Translation ohne Kameraziel und ein Himmelsatlas sind auf diesem Stand nicht vorhanden. Die Referenzstrecke verwendet die vorhandenen Anflüge, Drehung und Zoom. Der neue Build `build/milky-way` behält dieselbe Versionskennung.

Die ESA-Außenansichten sind Strukturreferenzen für Balken, Arme, Scheibe und Bulge. Die Gaia-Hammerprojektion ist die Beobachtungsreferenz für sternreiche und durch Staub verdunkelte Bereiche aus der Sonnenumgebung. Die Bilder dienen der Betrachtung. PaperEngine integriert daraus keine Bildtexturen oder neuen Kataloge. [ESA Draufsicht](https://www.esa.int/media/about-us/directorates/science/gaia/the-milky-way-galaxy-and-its-neighbours-face-on) · [ESA Kantenansicht](https://www.esa.int/media/about-us/directorates/science/gaia/the-milky-way-galaxy-and-its-neighbours-edge-on) · [Gaia DR4 von innen](https://www.esa.int/media/about-us/directorates/science/gaia/the-milky-way-in-full-colour-from-gaia-s-data-release-4-hammer-projection)

M42 verwendet die gerundete Katalogrichtung und etwa 414 pc als Anker. Menten et al. ermittelten 414 ± 7 pc für den eingebetteten Orionnebel-Sternhaufen mittels VLBA-Parallaxen. Hubble zeigt eine von jungen Sternen geformte Kavität. PaperEngine modelliert Gas, dunkle Kanten und Farbe prozedural. [Menten et al. 2007](https://arxiv.org/abs/0709.0485) · [SIMBAD zu M42](https://simbad.idia.ac.za/simbad/sim-ref?bibcode=2007A%26A...474..515M&simbo=on) · [NASA Hubble M42](https://science.nasa.gov/mission/hubble/science/explore-the-night-sky/hubble-messier-catalog/messier-42/)

Die Richtung des Galaktischen Zentrums übernimmt den schon vorhandenen Anker bei rund 8,2 kpc. Die Zentralansicht zeigt die modellierte Sternpopulation des Bulges und veränderliche Staubdichte. Eine Auflösung einzelner Sterne im Kern oder von Sagittarius A* wird damit nicht beansprucht. [NASA Referenz zum Zentralgebiet](https://science.nasa.gov/asset/hubble/compassscale-annotated-image-of-the-center-of-the-milky-way/)

## Modell und Kosten

Die Milchstraße integriert entlang von Sehstrahlen ein deterministisches Emissions- und Staubfeld. Der Balken endet in zwei kräftigeren Armen. Zwei schwächere, ungleich geformte Segmente ergänzen sie. Wolken und Staubspuren liegen im Koordinatensystem der Scheibe. Die äußere Dichte fällt über eine breite Zone ab. In der Kantenansicht kommt die dünne Scheibe mit zentralem Bulge zur Geltung. Bei größerer optischer Weglänge nähert sich die Belichtung stetig an. Stabile Zellabtastung lockert regelmäßige Reihen auf. Die Modelle von Andromeda und Triangulum verwenden ihre bisherigen Koeffizienten.

Der lokale Himmel liest aus einer kleinen, einmal berechneten Richtungstabelle. Deren Werte stammen aus demselben Feld aus der Position der Sonne. Die Ausrichtung folgt der vorhandenen Erddrehung und dem lokalen Ost-Nord-Zenit-System. Der Horizont bleibt geometrisch. Das Band ist deshalb auch im Tageslicht einblendbar und modelliert keine atmosphärische Aufhellung oder Extinktion. Für die Zentrumsrichtung ergab die Minutensuche bei Referenzzeit J2000 eine obere Kulmination von **+8,686° bei 52,38° N** und **−3,934° bei 65° N**, jeweils bei rund **180° Azimut** am Testmeridian 0°. Das ist ein Test der Richtung zum Zentrum.

Das Feld behält das Raster und die bisherige Obergrenze von acht Integrationsschritten je Sehstrahl. Der Orionnebel bekommt nur einen begrenzten, sichtbaren Ausschnitt im bestehenden Raster. Sternkatalog, Kalibrierung, Presets und DirectWrite-Renderer werden weiterverwendet.

## Gestaltungsdurchläufe

1. Der getrennte Milchstraßenpfad brachte den Balken und eine dünnere Scheibe hervor. Die Arme waren auf dem Desktop noch zu blass und der Kern aus der Nähe zu gleichmäßig.
2. Breitere armgebundene Leuchtzonen und eine sanfte Belichtungsanpassung verbesserten die Zwischenräume. Das Zentrum brauchte kleinere Helligkeits- und Staubstrukturen zur Orientierung.
3. Die Zentralstruktur wurde verfeinert und die Standardkamera weiter gefasst. Beim vollständigen Vergleichslauf lag Render-P95 noch bei 23,8 ms gegenüber 21,8 ms im Referenzbuild.
4. Die bilineare Abtastung und die Schritte entlang des Sehstrahls wurden vereinfacht. Draufsicht und Innenansicht aus Durchlauf 3 und 4 haben identische PNG-Prüfsummen. Durchlauf 4 ist der ausgewählte Build.

## Desktop-Abnahme

Sechs gezielte Release-Tests bestanden. Auf dem kalibrierten Dreimonitor-Desktop wurden Außenansicht, Sonnenumgebung, M42 und das Galaktische Zentrum aus dem Manager übernommen. Die tatsächliche Taskleistenaktion führte zurück zur Erde. Bei 52,38° N und 65° N wurde der lokale Himmel mit öffentlichen Testkoordinaten auf das Wallpaper übernommen. Das Panel zeigte das Zentrum einmal oberhalb und einmal unterhalb des Horizonts. Die gespeicherte Auswahl und die persönliche Standortdatei wurden nach der Prüfung wiederhergestellt.

Die Bildpaare verwenden dieselben Kameraposen, dasselbe Sichtfeld und dasselbe Kalibrierungsprofil. Die Ausgabe-Mosaike werden aus den echten Windows-Wallpaper-Fenstern zusammengesetzt. Die Schwarzweiß-Gegenüberstellung zeigt denselben Bildausschnitt aus den beiden Originalaufnahmen. Alle Durchläufe und Originalbilder (`build/milky-way-review/PaperEngine-Milchstrasse-Vergleichsbilder.zip`, local only)

## Kurzer Fahrvergleich bei 30 FPS

Beide Builds flogen aus derselben Schrägansicht zur Sonnenumgebung. Die drei kalibrierten Ausgaben waren 1440 × 2560, 1920 × 1080 und 3840 × 2160 bei 150 % auf dem 4K-Monitor. Der Vergleich verwendete zwei Sekunden Warmlauf und acht Sekunden Messfenster mit dem gesamten Anflug. Die identische Kamerafahrt startete nach Beginn der Messung. Die übrige Zeit enthält Leerlauf. CPU ist der Prozessanteil am gesamten Rechner. GPU bezeichnet die aktivste gemessene Prozess-Engine. [Messskript](../../tools/measure.ps1) · Referenz-Rohwert (`build/milky-way-review/timing-baseline.json`, local only) · Kandidat-Rohwert (`build/milky-way-review/timing-candidate.json`, local only)

| Messung | Referenz v0.9.2.3 | Durchlauf 4 |
|---|---:|---:|
| App-Frames / erfolgreiche Presents | 143 / 429 | 143 / 429 |
| Tickabstand P95 | 33,7 ms | 33,7 ms |
| Renderaufruf P95 einschließlich Presents | 21,7 ms | 10,8 ms |
| Prozess-CPU | 2,08 % | 1,12 % |
| Prozess-GPU | 0,38 % | 0,30 % |
| Working Set am Messende | 60,68 MiB | 59,49 MiB |
| ETW-Present-Intervalle P95 über die drei Swapchains | 34,2–34,4 ms | 34,0–34,2 ms |
| ETW-Displaywechsel-Intervalle P95 über die drei Swapchains | 37,5–37,9 ms | 37,4–42,8 ms |

PresentMon erfasste je 141 Presents pro Swapchain. Zwei zugeordnete Anzeigeintervalle des Kandidaten lagen bei rund 50 ms. Das größte im Referenzlauf lag bei 47,4 ms. Die Verbesserung des Renderpfads ging in der Stichprobe mit ungünstigeren Anzeigeintervallen auf zwei Ketten einher. Der Kurzlauf belegt keinen bestimmten Effekt auf den physischen Scan-out oder auf wahrgenommenes Ruckeln.
