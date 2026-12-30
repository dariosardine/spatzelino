# Dynamik, Etappe 0: Ergebnisse

Gemessen am 30.12.2026 in Cubase Pro 15, Windows 11, 44,1 kHz, Block 1024, 32 Bit float, in einem eigenen Testprojekt. Werkzeug: `plugins/prototyp` (nur für Tests, `-DSPATZELINO_PROTOTYP=ON`).

| Frage | Antwort | Folge für den Bau |
|---|---|---|
| Mehr als ein Sidechain-Eingang? | **Ja.** Zwei angemeldet, zwei einzeln wählbar, Signale getrennt (−3,9 gegen −100 dBFS). Mehr als zwei nicht probiert | zwei Eingänge fest einplanen |
| Regelung im Mischpult sichtbar? | **Nein.** Der gemeldete Wert erscheint in der MixConsole nirgends | Anzeige bleibt im Plugin und in „Alle Spuren“ |
| MIDI hinein und heraus? | **Ja.** Cubase bietet den Ausgang als MIDI-Quelle an, Superior Drummer spielt danach, Noten lassen sich aufnehmen | Schlagkarte als Noten ausgeben |
| Regelung als Automation schreiben? | **Nur grob.** 100 Werte pro Sekunde kommen an, liegen aber rund 0,1 s zu spät (mittlerer Fehler 9 %, höchstens 16 % des Bereichs) | nur für langsame Verläufe, nicht für Kompression |
| Automation genau lesen? | **Ja.** Bis zu 5 Punkte je Block, auch mitten im Block. JUCE reicht nur den letzten weiter | Zusatz zu JUCE bauen |
| Songposition hinter einem Plugin mit Latenz? | **Stimmt auf das Sample**, bei 4.800 und 48.000 Samples, auch beim Umschalten im Lauf | Nr. 217 ist nur noch eine Kontrolle |
| Wie gleich spielt ein VST-Instrument? | Superior Drummer 3, Kick In, feste Noten. **Start immer am Songanfang:** 86 % der 10-ms-Abschnitte Bit für Bit gleich, 90 % unter 0,02 dB, einzelne bis 7,2 dB. **Start mitten im Song:** 0 % gleich, Mitte 0,5 dB, 90 % unter 2,1 dB, höchstens 6,9 dB | Betrieb „Gemischt“ als Standard für VST-Instrumente. Export läuft vom Anfang und passt meist |
| Zweiter Ausgang für einen Insert? | **Nein.** Cubase schaltet ihn nicht ein und bietet keine Verkabelung | Hall-Weg von Stage |
| Abspielpunkt setzen? | **Nein.** VST3 hat dafür keine Funktion | Stelle nur zeigen |
| Wie viele Regler? | 1.005 je Plugin, 6 Instanzen: Einsetzen, Fenster und Abspielen ohne spürbare Verzögerung | geplant sind 377, genug Luft |
| Kosten der Dynamik-Karte? | 1,5 MB speichern dauert 3,5 ms je Plugin. 6 Plugins mit zusammen 9,2 MB Karte machten das Testprojekt 11 MB größer, der Rest stammt vor allem von Superior Drummer (Vermutung) | 43 Spuren: rund 65 MB und 0,15 s beim Speichern, vertretbar |

Nur einmal und nur mit Superior Drummer gemessen. Andere Instrumente können sich anders verhalten.

## Nebenbei gefunden

Die gemeinsame Erkennung der Insert-Reihenfolge zählte falsch, sobald ein Plugin mit Latenz dazwischen sitzt. Cubase meldet dahinter eine frühere Position. Behoben in `libs/fundament/Verzeichnis.cpp`, mit eigenem Test.

## Prüfstand

`libs/messkern/Pruefstand` misst Kennlinie, Zeiten, Klirr, Spiegelfrequenzen, Frequenzgang, Latenz, wahre Spitze, Rechenzeit und Bit-Gleichheit. Vorher an 19 Fällen mit bekannter Lösung geprüft, alle richtig. Bassverzerrung bei 41 Hz, 4:1, Attack 2 ms: 3,7 % bei 30 ms Release, 0,8 % bei 200 ms.

## Testspuren

41 Ausschnitte zu je höchstens 20 s aus eigenen Songs, als Kopie, nur auf dem PC unter `Dokumente/Spatzelino/Prototyp/Testspuren`. Nie in dieses Repository.
