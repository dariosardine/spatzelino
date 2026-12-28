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
