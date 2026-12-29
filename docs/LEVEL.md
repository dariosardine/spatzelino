# Spatzelino Level, Festlegungen der Phase 1

- **Klangversion 1.** Steigt nur, wenn alte Projekte sonst anders klingen würden.
- **Lernen** legt 100 Messpunkte pro Sekunde ab, geordnet nach Songposition. Ein Loop zählt deshalb nicht doppelt. Gemessen wird nur bei laufender Wiedergabe.
- **Aktiv** ist alles bis 30 dB unter dem Pegel, der mindestens eine Sekunde lang erreicht wird.
- **RMS** ist die rechnerische mittlere Leistung über 300 ms, ohne den AES17-Zuschlag von 3 dB. Ein Sinus mit Spitze −18 dBFS hat −21 dBFS RMS.
- **VU**: Nadel mit 300 ms, ein Sinus mit Spitze −18 dBFS zeigt 0 VU.
- **LUFS** nach ITU-R BS.1770, mit FFmpeg verglichen.
- **Anschlag**: Median der Schläge, die höchstens 10 dB unter den kräftigsten liegen.
- **Spitzen-Schutz** nutzt die höchste Abtastwert-Spitze, keine Zwischenwerte (True Peak). Im Float-Weg von Cubase entsteht dort keine Übersteuerung.
- **Gain** wirkt in 64 Bit mit genau einer Rundung. Bei 0 dB wird kein Sample angefasst.
- **Vergleich gleich laut** und **Differenz hören** kommen mit dem Ride (Phase 2). Bei einem festen Gain wären beide ohne Aussage.

# Phase 2: Ride, Pausen, Atmer (29.12.2026)

- **Kurve statt Reaktion.** Aus dem Gelernten entsteht eine Liste von Stützpunkten in Sekunden. Der Ton-Thread liest nur die Songposition. Deshalb klingen Wiedergabe, Export und jede Blockgröße Bit für Bit gleich.
- **Einheiten.** Klingende Stellen werden zu Einheiten in der Länge der Zeitebene verbunden, zuerst über die kleinsten Lücken. Lange Stellen werden nur an Senken geteilt, nie mitten in einem gehaltenen Ton. In einer Einheit bewegt sich der Gain nicht: Anschläge behalten ihre Form.
- **Bezug.** Jede Einheit wird mit ihrer Umgebung (etwa ±10 s, nie über eine Songteil-Grenze) verglichen. „Songdynamik“ mischt zwischen Umgebung und ganzem Song.
- **Nie angehoben** werden Pausen, Atmer, alles unter der Schutz-Schwelle und Ausklänge.
- **Schnellster Wechsel:** eine Schwingung des tiefsten Tons, mindestens 4 ms. Darunter würde Bass verzerren.
- **Rumpeln** unter 200 Hz gilt nicht als Gesang. Spuren, die überwiegend dort liegen (Bass, Kick), werden als „bassartig“ erkannt und anders behandelt.
- **Pausen** beginnen dort, wo der Ton im Rauschen verschwunden ist, plus Nachlauf. Ein Atmer direkt vor dem Einsatz bleibt offen.
- **Abgleich mit dem Gelernten:** alle 50 ms Spitzenvergleich. Weichen 5 von 10 Blöcken um mehr als 6 dB ab, gilt nur noch der feste Gain. Klingt es in einer stummen Pause plötzlich, öffnet sie im selben Block. Während der Aufnahme wirkt nur der feste Gain.
- **Regler nach dem Anwenden** wirken sofort (Kurve wird im Hintergrund neu gerechnet, unter 20 ms bei 7 Minuten Gesang). Neu Gelerntes wirkt erst nach „Anwenden“.
- **Automation von Kurven-Reglern** wird beim Export im Ton-Thread gerechnet, damit zwei Exporte gleich sind. Ride, Stille und Gain sind ganz normal automatisierbar.
- **Im Projekt** stehen Messdaten, Regler und Handkorrekturen, nicht die Kurve selbst. Ändert sich die Rechnung später, muss die Klangversion steigen und die alte Rechnung erhalten bleiben.

# Phase 3 bis 5

- **Presets** füllen nur Regler. Der Gain und der Pre-Gain-Modus werden nie angefasst. Low-Cut und S-Laute zählen schon beim Lernen. An 10 echten Spuren änderten sie das Ergebnis um höchstens 0,4 dB, deshalb gibt es nur einen leisen Hinweis.
- **Gruppe:** kleinster Vorschlag aller Mitglieder als gemeinsamer Gain, eine Kurve aus dem jeweils lautesten Mitglied. Jede Spur vergleicht sich weiter mit ihren eigenen Messdaten.
- **Zentralschalter** werden nicht gespeichert und gelten auch im Export: Was man hört, wird exportiert.
- **Musik-Bezug** merkt sich die Lautstärke der anderen Spuren beim Anwenden. Danach hängt der Klang von keiner anderen Spur mehr ab.
- **Bass-Ausgleich** vergleicht den Bereich unter 200 Hz mit dem Rest, bereinigt um die Tonhöhe. Filter: Low-Shelf erster Ordnung, nur an den betroffenen Stellen.
- **Live-Modus** misst 300 ms und regelt in Schritten von 32 Samples. Er kann nicht vorausschauen.
- **Ride-Automation schreiben** läuft über den Fenster-Thread, etwa 20 Werte pro Sekunde. Das ist gröber als die Kurve im Plugin.
- **Spurdaten:** Datei je Instanz im Temp-Ordner, für das spätere Dynamik-Plugin. Nur zur Information.

**Ausgleich im Ride (29.12.2026).** Ein Ride senkt laute Stellen und würde die Spur unter ihr Ziel drücken. In der Kurve steckt deshalb eine Konstante, die die lautesten Stellen (Regler „Laute Stellen“) wieder dorthin bringt, wo sie ohne Ride lägen. So bleibt das Ziel richtig, und Ride an und aus sind gleich laut. Die höchste Spitze wächst dadurch nie. „Anheben max.“ kann um diese Konstante überschritten werden.

**Blindtest (29.12.2026).** Zehn Runden, gleich laut, mit Auswertung gegen reines Raten. Anzeigen, die das Ergebnis verraten würden, sind währenddessen aus.
