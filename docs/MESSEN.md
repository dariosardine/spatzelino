# Spatzelino Messen

**Stand 29.12.2026:** fertig gebaut und in Cubase 15 geprüft. Offen: Verlauf der Gain Reduction (braucht Dynamik), Stage muss Balance.xml noch lesen, EQ, Dynamik und Master müssen Zielbereich.xml und Songkarte.xml noch lesen, Surround.

Auftrag (29.12.2026, 08:44): komplett autonom bauen, testen, in Cubase prüfen, Bericht mit Bildern. Keine Rückfragen.
Planungsdokument: Claude-Doc 1d9352d2-5522-41ba-990b-6b32242debd0, Knoten 87735007-72a3 (33 Funktionen).

Aus der Recherche dazu (34 ff.): PSR, DR, Punch pro Band; K-System, PPM I/II, AES17; Verlauf und Histogramm; Songwert nach Position (nur geänderte Stelle neu abspielen);
Streaming-Ansicht; Oszilloskop mit Trigger und Takt; farbige Wellenform; Goniometer in 3 Arten; Raumspektrum (Frequenz gegen Panorama); Mono-Verlust pro Band in dB; Terzbänder;
Standbild und Kurvenvergleich, Übereinstimmung in %, Richtungslinie; Bereich solo hören, Mono/Mid/Side; Kette vorher/nachher zwischen zwei Instanzen; Testsignale, Klirrfaktor, Frequenzgang;
Datei prüfen mit echter Ogg-Vorbis-Probe; Fehlerliste mit Sprung; Gesangs-Balance; Mixstände vergleichen; Bit-Anzeige; Versatz und Polung zweier Spuren; Werte kopieren (Text, CSV, Bild); Brummen.

Aufbau: libs/messkern (ohne JUCE) -> plugins/messen (Prozessor, Fenster, Anzeigen) -> tests/MessTests.cpp.


Seite „Analyse“ (plugins/messen/Analyse.cpp): alle Werte für Song und Datei, Vorbild war die Audioanalyse eines Musikplayers. Eine Datei auf der Kommandozeile messen: `MessTests datei <Pfad>`.
