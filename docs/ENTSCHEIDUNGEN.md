# Technische Entscheidungen

**28.12.2026: neueste stabile Versionen, danach fest.** JUCE 9.0.7, VST3 SDK 3.8.1 (Validator), pluginval 1.0.4, checkout 7.0.1, upload-artifact 7.0.2. Ein Wechsel geschieht bewusst, mit allen Prüfungen, nie von allein: Sonst könnte ein altes Projekt plötzlich anders klingen.

**28.12.2026: C++20.** C++23 gilt im Compiler von Microsoft noch als Vorschau.

**28.12.2026: kleiner Zusatz in JUCE.** JUCE reicht vom Kanal nur Name und Farbe weiter. `cmake/PatchJuce.cmake` ergänzt zwei Aufrufe für Kanal-Kennung, Ort im Kanal, Akkorde und Skalen. Passt eine neue JUCE-Version nicht mehr, bricht der Bau mit klarer Meldung ab.

**28.12.2026: Reihenfolge in der Insert-Kette wird gemessen, nicht erfragt.** VST3 meldet sie nicht. Jede Instanz zählt, wer auf ihrem Kanal dieselbe Projektposition schon gerechnet hat. Nur bei laufendem Projekt.

**28.12.2026: gemeinsamer Speicher enthält nur Anzeigedaten.** Er verändert nie den Klang.
