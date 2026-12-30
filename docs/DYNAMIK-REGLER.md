# Dynamik: feste Regler-Nummern

Beschlossen am 30.12.2026 in Etappe 0. **Eine vergebene Kennung wird nie geändert oder neu belegt**, sonst springen Automationen in alten Songs auf falsche Regler. Kennung des Plugins: `Dyn1`.

## Aufbau

| Bereich | Kennung | Anzahl |
|---|---|---|
| Ganzes Plugin | `g.<name>` | 24 |
| Modul 1 bis 12 | `m01.<name>` bis `m12.<name>` | 12 × 24 = 288 |
| Freie Automations-Plätze | `frei.01` bis `frei.64` | 64 |
| Anzeige der Regelung, nur lesen | `anzeige.gr` | 1 |
| **Zusammen** | | **377** |

- Die Nummer gehört zum **Modul**, nicht zum Ort. `m03` bleibt `m03`, wenn das Modul in der Kette wandert. Die Reihenfolge steht getrennt im Projektstand.
- Jeder Modulplatz hat dieselben 24 Kennungen. Was `wert1` bedeutet, legt die Art des Moduls fest (Tabelle unten). Der Name in Cubase ändert sich mit der Art.
- Alles, was nicht in die 24 passt, steht im Projektstand. Soll es automatisiert werden, legt man es auf einen freien Platz.
- VST3 bildet aus dem Text eine Zahl. Gerechnet mit der Liste `dynamik-regler.txt`: 377 Texte, 377 verschiedene Zahlen. In Etappe 1 prüft ein Test bei jedem Bau, dass keine zwei Texte dieselbe Zahl ergeben und dass die Liste sich nie ändert.

## Ganzes Plugin (`g.`)

`ein`, `aus`, `bypass`, `betrieb`, `vorausschau`, `staerke`, `mix`, `budget`, `oversampling`, `weichheit`, `dichte`, `anschlag`, `ausklang`, `ruhe`, `schaerfe`, `faerbung`, `lautheit`, `differenz`, `seite`, `balance`, `obergrenze`, `res1`, `res2`, `res3`

`res` heißt: reserviert, sichtbar erst, wenn vergeben.

## Je Modul (`mNN.`)

Fest für jede Art: `an`, `art`, `mix`, `staerke`, `makeup`, `wirkbereich`, `low`, `high`

| Kennung | Kompressor | Gate | Stimme | Anschlag | Aufwärts | Bänder | Ausweichen | Spitzen | Färbung |
|---|---|---|---|---|---|---|---|---|---|
| `wert1` | Threshold | Schwelle | Stärke S | Anschlag | Stärke | Threshold | Tiefe | Clipper-Grenze | Drive |
| `wert2` | Ratio | Ratio | Stärke SCH | Ausklang | Obergrenze | Ratio | Zielabstand | Form | Gerade |
| `wert3` | Knee | Hysterese | Stärke T | Anschlagdauer | Untergrenze | Knee | Form | Lauter ohne Spitze | Ungerade |
| `wert4` | Attack | Attack | Höchstgrenze | Ausklangdauer | Attack | Attack | Vorlauf | Obergrenze | Regelverzerrung |
| `wert5` | Release | Release | Bereich ab | Empfindlichkeit | Release | Release | Rücklauf | Release | Höhenabfall |
| `wert6` | Hold | Hold | Klangfarbe | Zeit 1 | Atmer | Reichweite | Bereich ab | Anschlag | Übertrager |
| `wert7` | Verhalten | Betriebsart | Atmer | Zeit 2 | Rauschen | Bandkante 1 | Bereich bis | Kopplung | Bassverhalten |
| `wert8` | Erkennung | Reichweite | Plosive | Zeit 3 | Zone leise | Bandkante 2 | Rang | Spitzen-Ziel | Rauschen |
| `wert9` | Hörpunkt | Kürzeste Pause | Silben | Zeit 4 | Zone Mitte | Bandkante 3 | – | Verteilung | Toleranz |
| `wert10` | Kopplung | Kopplung | Bewegung | Zeit 5 | Zone laut | Bandkante 4 | – | Oversampling | Arbeitspunkt |
| `wert11` | Größte Absenkung | Schläge angleichen | Höhen zurück | Spitzenschutz | Kopplung | Kopplung | – | – | Höhen sauber |
| `wert12` | Punch | – | Verschluckte Laute | – | – | – | – | – | Kanaltoleranz |
| `wert13` bis `wert16` | reserviert | | | | | | | | |

Spektral nutzt die Spalte Bänder. Jede Gleichsetzung hier gilt ab der ersten veröffentlichten Version als fest.
