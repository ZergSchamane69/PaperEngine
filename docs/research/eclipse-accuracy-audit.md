# Audit des Finsternismaximums

## Definition und Referenz

Greatest Eclipse bezeichnet den kleinsten Abstand der Mondschattenachse vom Erdzentrum. Der alte Test minimierte bereits einen Achsabstand. Seine Achse verlief durch die gleichzeitige geometrische Mondposition parallel zur geozentrischen Sonnenrichtung. Die Rotation ging erst in den zweiten Schritt ein, die Bestimmung des Orts. Die vollständige Bedeckung ist ein separater Test am Ort. Eine Aussage zur längsten Totalitätsdauer würde eine weitere zeit- und ortsabhängige Suche erfordern. [NASA-Definition](https://eclipse.gsfc.nasa.gov/SEhelp/SEglossary.html)

Die Suche verwendet geometrische baryzentrische JPL-Positionen in doppelter Genauigkeit. Die bestehende Erde ist NAIF 399, der Mond 301, die Sonne 10. Die Auswertung nutzt die J2000-Ekliptikspuren von Horizons und die geozentrische Beobachterposition. Die Vergleichsrechnung nutzt Newtonsche Empfangslichtlaufzeit, geozentrische Aberration und die Linie zwischen den scheinbaren Mittelpunkten. Erdkörper und Zeitachse der Darstellung eignen sich weiterhin für den Wallpaperbetrieb. [Horizons-Handbuch](https://ssd.jpl.nasa.gov/horizons/manual.html) · [NAIF-Lichtlaufzeit](https://naif.jpl.nasa.gov/pub/naif/toolkit_docs/FORTRAN/spicelib/spkezp.html)

Die Referenzwerte stammen aus NASA GSFC, Fred Espenak. Die Tabellen nennen TDT (TT) und ein aus der jeweiligen ΔT-Annahme berechnetes UT. Für die Differenz wird TT verwendet. Für die Anzeige gilt an allen drei geprüften Tagen TAI−UTC = 37 s und TT−TAI = 32,184 s. Für den Ort verwendet die Analyse beobachtetes UT1−UTC, Polbewegung und Himmelspolkorrekturen der IERS C04 statt der ΔT-Prognosen der NASA-Seiten. Horizont, Projektion und tatsächliche Beobachtung gehören zur lokalen Geometrie. [NASA 2017](https://eclipse.gsfc.nasa.gov/SEbeselm/SEbeselm2001/SE2017Aug21Tbeselm.html) · [NASA 2024](https://eclipse.gsfc.nasa.gov/SEbeselm/SEbeselm2001/SE2024Apr08Tbeselm.html) · [NASA 2026](https://eclipse.gsfc.nasa.gov/SEbeselm/SEbeselm2001/SE2026Aug12Tbeselm.html) · [IERS C04](https://hpiers.obspm.fr/eop-pc/index.php?index=C04&lang=en)

## Fehlerbudget vor der Integration

Vergleich der schrittweisen Varianten mit derselben Ephemeridentabelle in einer separaten Rechnung mit ERFA. Die Ortswerte sind WGS84-Geodäten zur Referenz. Die Zahlen sind kumulative Residuen und dürfen nicht als unabhängige Fehler addiert werden.

| Methode | 2017 Δt / Ort | 2024 Δt / Ort | 2026 Δt / Ort |
|---|---:|---:|---:|
| Gleichzeitige Positionen, parallele Achse, Greenwich-Näherung und Kugel | +35,50 s / 38,64 km | +33,87 s / 55,77 km | +35,00 s / 77,84 km |
| Echte Verbindungslinie Sonne–Mond | +35,50 s / 34,33 km | +33,87 s / 55,74 km | +35,00 s / 46,73 km |
| Empfangslichtlaufzeit für Sonne und Mond | −0,02 s / 24,25 km | +0,43 s / 44,45 km | +0,58 s / 32,36 km |
| Geozentrische Aberration | −0,02 s / 24,61 km | +0,43 s / 45,02 km | +0,58 s / 32,46 km |
| IAU 2006/2000A, ERA mit IERS-UT1, Polbewegung und Polkorrekturen, weiterhin Kugel | −0,02 s / 20,80 km | +0,43 s / 15,18 km | +0,58 s / 32,09 km |
| WGS84-Schnitt und geodätische Koordinaten | −0,02 s / 0,13 km | +0,43 s / 1,02 km | +0,58 s / 0,64 km |

Die separate Änderung von UTC auf UT1 im alten Greenwich-Modell verschob den Ort entlang des Breitengrads um etwa 0,13 km (2017), 0,007 km (2024) und 0,002 km (2026). Der Zeitpunkt blieb gleich. IAU-Präzession und Nutation erzeugen die größere Rahmenkorrektur. Das Ellipsoid wirkt über Schnittfläche und geodätische Breite. Die Lage der Achse hängt nicht von der Umrissform des Mondes ab. Die Modellradien beeinflussen Bedeckung und Kegelbreite. Die NASA-Tabellen dokumentieren unterschiedliche Mondradien für Umbra und Penumbra sowie ihre jeweiligen Ephemeridenmodelle. [IERS Conventions, Kapitel 5](https://iers-conventions.obspm.fr/chapter5.php) · [ERFA](https://github.com/liberfa/erfa/tree/v2.0.1)

## Rechenweg und verbleibende Unsicherheit

- Die Analyse berechnet die Empfangslichtlaufzeit iterativ im Baryzentrum. Der Erdmittelpunkt bleibt am Empfangszeitpunkt fixiert. Der Mond ist rund 1,2 Lichtsekunden entfernt. Währenddessen bewegt sich die Erde baryzentrisch um mehrere Dutzend Kilometer. Im alten Modell fehlte die Verschiebung des Mondes durch diese Bewegung im Bezug zum Erdmittelpunkt. Der Schritt allein erklärt rund 33–35 Sekunden.
- Für das geozentrische Maximum steht die Achse durch die lichtlaufzeit- und aberrationskorrigierten Mittelpunkte. Eine grobe Suche über den ganzen UTC-Tag schließt das Minimum ein. Die Bisektion des symmetrischen Differenzenquotienten vermeidet die Rundungsprobleme nahezu gleicher Abstandswerte. Suchschritte von 60 und 10 Sekunden mit Abschlussintervallen von 5 und 0,5 ms ergaben Terminunterschiede bis rund 2 ms. Dieser Wert misst die numerische Wiederholbarkeit.
- Die Oberfläche erhält erst nach der Zeitsuche das vollständige IAU-2006/2000A-Drehmodell von ERFA mit IERS-Abweichungen. Die sechs im Test gespeicherten C04-Zeilen sind wörtlich entnommene Beobachtungsdaten an den jeweiligen Mitternachtsgrenzen. Die Bibliothek akzeptiert zwei beliebige aufeinanderfolgende IERS-Stützstellen. UT1−TT wird gleichförmig über einen UTC-Schalttag interpoliert. Die abgeflachte WGS84-Oberfläche liefert den Achsenschnitt und geodätische Koordinaten. [IERS-Testdaten](../../tests/fixtures/eclipse-eop-c04.txt) · [IERS C04-Metadaten](https://datacenter.iers.org/versionMetadata.php?filename=latestVersionMeta%2F234_EOP_C04_20.62-NOW234.txt) · [ERFA WGS84](https://github.com/liberfa/erfa/blob/v2.0.1/src/eform.c)
- Die glatten Sonnen- und Mondradien entsprechen dem bestehenden Körperkatalog. Gemeinsame äußere und innere Tangenten liefern die radialen Kegelquerschnitte in der Schnittebene senkrecht zur Achse. Die vorhandene Scheibenüberdeckung bestätigt Totalität bei allen drei Orten. Die lokale Näherung zieht die Oberflächenposition von den geozentrisch scheinbaren Vektoren ab. Mondrandtopografie, Offset vom Massen- zum Figurzentrum, lokales Gelände, individuelle Beobachtergeschwindigkeit und lokale Kontaktzeiten bleiben außerhalb dieser Rechnung. 
- Für 2017 verwendet die NASA-Seite DE405. Die beiden anderen Seiten verwenden VSOP87/ELP2000-85. Ephemeriden, Mondradien und prognostizierte ΔT-Werte sind verschiedene Beiträge. Aus C04 ergibt sich zur berechneten Zeit UT1−UTC von etwa +0,340 s, −0,017 s und +0,011 s. Daraus folgen tatsächliche TT−UT1-Abstände von 68,844 s, 69,201 s und 69,173 s gegenüber 68,4 s, 70,6 s und 71,4 s in den Referenztabellen. Allein diese Differenzen entsprechen je nach Breite rund 0,17 km, 0,59 km und 0,44 km Längsverschiebung. Der übrige Ortsrest lässt sich aus dieser Rechnung keinem einzelnen Beitrag eindeutig zuordnen.

## Unabhängige Ephemeridenprüfung

Eine separate Python-Rechnung wertet den originalen JPL-DE440s-SPK direkt aus. Sie verwendet baryzentrische Sonne sowie Erde und Mond relativ zum Erde-Mond-Baryzentrum und transformiert explizit in dasselbe geozentrische System. Für den Interpolationsvergleich werden aus demselben Kernel zusätzliche Stützstellen auf dem Raster der PaperEngine-Tabelle gebildet. Damit trennt der Vergleich die Abtastung vom Wechsel des Ephemeridenmodells.

| Ereignis | DE440 mit gleichem Raster gegenüber direktem DE440 | WGS84-Ortsverschiebung daraus |
|---|---:|---:|
| 2017 | +0,050 s | etwa 0,02 km |
| 2024 | +0,029 s | etwa 0,01 km |
| 2026 | +0,048 s | etwa 0,02 km |

Der Vergleich DE441-Tabelle gegen direktes DE440 ergibt Zeitdifferenzen von etwa +0,049 s, +0,027 s und +0,045 s. Die kleine Differenz zwischen diesen zwei Versuchen umfasst den Modellwechsel und numerische Details der Rechnungen. Die Stichproben belegen die Größenordnung für diese Ereignisse. Numerischer Vergleich (`benchmarks/v0.8.0/eclipse-reference.txt`, local only) · [Reproduktionsskript](../../tools/eclipse-audit-reference.py) · [NAIF SPK-Dateien](https://naif.jpl.nasa.gov/pub/naif/generic_kernels/spk/planets/)

Zur optionalen Reproduktion `tools/eclipse-audit-reference.py <de440s.bsp> <eopc04.1962-now>` im Projektordner mit Python 3.12 und `numpy`, `pyerfa 2.0.1.5`, `jplephem 2.24` und `geographiclib 2.1` ausführen. DE440s hat SHA-256 `c1c7feeab882263fc493a9d5a5b2ddd71b54826cdf65d8d17a76126b260a49f2`. Der C04-Stand ist in der Fixture fixiert. Die C++-Analyse nutzt weiterhin ERFA 2.0.1 unter BSD-3-Clause. Das zusätzliche Material wird im Audit verwendet. Die wissenschaftliche Suche läuft weder während der Vorschau noch im Wallpaper-Framepfad.

