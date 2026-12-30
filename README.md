# Spatzelino Plugins

Gemeinsames Projekt aller Spatzelino-Plugins (D∆RIO). Ein Projekt, viele VST3-Plugins, ein gemeinsames Fundament.

Stand Dezember 2026: Level (Pegel einrichten), Messen (Analyse), Dynamik (Kompressor, Etappe 1 von 9) und Stage (Bühne, Panorama, Raum) sind gebaut, weitere folgen. Gemacht für Cubase unter Windows.

| Ordner | Inhalt |
|---|---|
| `libs/fundament` | Verzeichnis aller Instanzen (gemeinsamer Speicher), Daten vom Host |
| `libs/klangkern` | Messen und Rechnen, reines C++ ohne JUCE |
| `libs/dynamikkern` | Kompressor und Kette von Dynamik, reines C++ ohne JUCE |
| `libs/messkern` | Auswertung für Messen (Lautheit, Song-Karte, Tonart, Tempo, Fehler), reines C++ ohne JUCE |
| `libs/oberflaeche` | Farben, Schrift, Bedienelemente |
| `plugins/` | Ein Ordner je Plugin |
| `tests/` | Eigene Prüfungen, laufen bei jedem Bau |
| `cmake/PatchJuce.cmake` | Zwei kleine Zusätze in JUCE für Kanal- und Akkorddaten |
| `docs/` | Kennungen und Entscheidungen |

## Bauen

Die Läufe „Messen schnell“, „Stage schnell“ und „Dynamik schnell“ bauen nur ein Plugin, „Bau und Pruefung“ alles.
Jeder Push auf `familie` baut unter Windows und prüft mit eigenen Tests, Steinbergs VST3-Validator und pluginval (Stufe 10).
Das fertige Plugin liegt als Artefakt „Spatzelino-Windows“ im Lauf.

Lokal: `cmake -B build -DSPATZELINO_TESTS=ON && cmake --build build --config Release`
