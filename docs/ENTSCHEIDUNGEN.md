# Technische Entscheidungen

**28.12.2026: neueste stabile Versionen, danach fest.** JUCE 9.0.7, VST3 SDK 3.8.1 (Validator), pluginval 1.0.4, checkout 7.0.1, upload-artifact 7.0.2. Ein Wechsel geschieht bewusst, mit allen Prüfungen, nie von allein: Sonst könnte ein altes Projekt plötzlich anders klingen.

**28.12.2026: C++20.** C++23 gilt im Compiler von Microsoft noch als Vorschau.

**28.12.2026: kleiner Zusatz in JUCE.** JUCE reicht vom Kanal nur Name und Farbe weiter. `cmake/PatchJuce.cmake` ergänzt zwei Aufrufe für Kanal-Kennung, Ort im Kanal, Akkorde und Skalen. Passt eine neue JUCE-Version nicht mehr, bricht der Bau mit klarer Meldung ab.

**28.12.2026: Reihenfolge in der Insert-Kette wird gemessen, nicht erfragt.** VST3 meldet sie nicht. Jede Instanz zählt, wer auf ihrem Kanal dieselbe Projektposition schon gerechnet hat. Nur bei laufendem Projekt.

**28.12.2026: gemeinsamer Speicher enthält nur Anzeigedaten.** Er verändert nie den Klang.

**29.12.2026: Pre-Gain in Cubase automatisch setzen ist möglich, aber nicht gebaut.** Die MIDI-Remote-Schnittstelle von Cubase kennt den Pre-Gain eines Kanals (`mPreFilter.mGain`). Ein Plugin erreicht sie nur über einen MIDI-Anschluss, unter Windows also über einen virtuellen MIDI-Treiber als Zusatzprogramm. Dazu käme die Zuordnung der Kanäle über Bänke. Der Pre-Gain-Modus zeigt deshalb weiter den Wert zum Eintragen.

**29.12.2026: nur echte Stereopaare werden vorgeschlagen** (L/R, links/rechts). Kick In und Out oder Snare oben und unten bleiben einzeln, koppeln geht von Hand.

## Messen (29.12.2026)

**Ein Fenster mit zehn Seiten, keine vielen kleinen Plugins.** Alle Anzeigen lesen dieselbe Messung, darum widersprechen sie sich nie. Eine freie Seite und ein zweites Fenster decken den Rest ab.

**Der Audioteil schreibt nur in einen Ringspeicher.** Ein einziger Rechenfaden für alle Instanzen misst im Hintergrund. Im Export leert der Audioteil den Ring selbst, damit auch bei schneller Ausgabe nichts fehlt.

**Gemessen wird nach Songposition, nicht nach Zeit.** Wer nur den Refrain neu abspielt, ersetzt nur den Refrain. Lautheit, Umfang und Bericht gelten immer für den ganzen Song.

**Hören ist nie im Export und wird nie gespeichert.** Mono, Seite, Bereich, Referenz und Testton gibt es nur bei offenem Fenster.

**Ogg-Probe mit echtem Vorbis, AAC und Opus nicht.** Vorbis ist in JUCE enthalten, für AAC und Opus kämen fremde Bibliotheken mit eigenen Lizenzen dazu.

**Kein Surround, kein eigenes PDF.** Du produzierst in Stereo; der HTML-Bericht lässt sich aus jedem Browser als PDF drucken.

**Eingebauter Zielbereich „Deine Musiksammlung“.** Mittelwerte aus 169 zufällig gewählten Songs der Sammlung, nur Zahlen, kein Ton, keine Titel. Ein Anhaltspunkt für fertige, gemasterte Musik, kein Ziel für einen Mix.

**Brummen wird nur in echten Pausen gesucht.** Sonst hält das Messgerät jeden Bass bei 50 Hz für Brummen.

**Hinweise mit Grenze:** höchstens die wichtigsten, und Zahlen stehen nie als Urteil da.

**29.12.2026, Nachtrag Messen: Fader werden ausgerechnet, nicht erfragt.** VST3 gibt Plugins den Faderstand nicht. Die Energien aller Spuren müssen in jedem Moment und jedem Frequenzbereich die Summe ergeben, daraus folgt der Weg jeder Spur in den Mix (libs/messkern/Mischung.cpp). Wo das nicht eindeutig ist, steht ein Strich statt einer Zahl.

**Tonart und Tempo legt Dario fest, nicht das Plugin.** Die Messung schlägt vor, ein Klick übernimmt. Die Songkarte liegt im Cubase-Projekt und als Songkarte.xml für die anderen Plugins, der Vorschlag für Stage als Balance.xml. Beide Dateien ändern nie von selbst einen Klang.

## Stage-Umbau (29.12.2026)

**Alles zwischen Ein- und Ausgang rechnet in einem 64-Bit-Block.** Mit einem 32-Bit-Host wird genau einmal am Ausgang gerundet.

**Eigene Faltung statt der von JUCE.** JUCE faltet nur in 32 Bit. Die eigene arbeitet auf einem festen Raster von 64 Samples, ohne Latenz und mit verteilter Last. Das Ergebnis hängt nicht von der Blockgröße ab.

**Unterschied zur alten Version: höchstens 0,006 dB.** Die 32-Bit-Version verlor sehr kleine Lautstärkeschritte (Breitenausgleich, lange Rampen bei hohen Raten). Das ist jetzt richtig und wird nicht nachgebaut.

**Speicher der Hall-Wege nur bei Bedarf.** Der gemeinsame Speicher ist reserviert, belegt wird nur der Teil der wirklich benutzten Spuren.

**Hall-Wege, Hüllkurvenfolger und „Platz für Gesang“ hören live auf andere Spuren.** Das ist die Ausnahme von „nur Gelerntes verändert den Klang“: Sie sind ab Werk aus und wirken nur, wenn man sie einschaltet, wie ein selbst gelegter Sidechain.

**Ein Send auf „Aus“ bleibt aus, auch wenn der Gruppen-Hall hochgeht.** Aus heißt aus.

**Gruppen- und Hörer-Regler folgen anderen Spuren erst nach dem Stopp.** Sonst schreibt Cubase bei Schreib-Automation dieselbe Bewegung auf jede Spur. Hörbar wirkt der gemeinsame Wert sofort überall.
