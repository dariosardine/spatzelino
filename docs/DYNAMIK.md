# Spatzelino Dynamik

Stand 30.12.2026: **Etappe 1, der Kompressor, und Etappe 2, das Lernen.** Plan und Reihenfolge stehen im Planungsdokument, feste Regler-Nummern in `DYNAMIK-REGLER.md`, Rechte in `DYNAMIK-RECHTE.md`.

## Aufbau

| Ort | Inhalt |
|---|---|
| `libs/dynamikkern/Werte` | alle Regler, Skalen, Texte, Verhalten |
| `libs/dynamikkern/Bausteine.h` | Filter, Kennlinie, Bewegung, Vorausschau, Lautheit |
| `libs/dynamikkern/Kompressor` | ein Kompressor, rechnet nur Verstärkungen aus |
| `libs/dynamikkern/Karte` | Mitschreiben, Analyse, Vorausberechnung, Warnungen, Vorschlag |
| `libs/dynamikkern/Kette` | zwölf Plätze, Reihe und fünf Parallelwege, Oversampling, Hörhilfen |
| `plugins/dynamik` | Plugin, Fenster, Presets, `DynLernen` (Ablauf), `DynLernseite` (Ansicht) |
| `werkzeuge/DynLabor.cpp` | Presets an Aufnahmen messen, gibt nur Zahlen aus |

## Regeln für später

- **Reihenfolge von `enum Zusatz` nie ändern**, Neues nur hinter das Ende. Die Nummern stehen als `mNN.zK` im Projekt und in den freien Automations-Plätzen.
- **Bestehende Skalen nie ändern.** Automation speichert 0 bis 1, eine andere Skala wäre ein anderer Wert. Auswahlen haben immer 64 Plätze, neue Einträge kommen ans Ende.
- **Ändert sich der Klang bestehender Einstellungen**, steigt `klangversion`, und alte Projekte rechnen mit der alten Fassung.

## Entscheidungen

- **Nur die Änderung wird gerechnet und zum unberührten Signal addiert.** Greift nichts ein, ist der Ausgang Bit für Bit der Eingang, auch mit Oversampling, Mix und Vorausschau.
- **Attack und Release heißen: 90 % der Änderung in dB.** Das Messfenster (RMS) kommt dazu. Deshalb steht unter der Kennlinie die wirklich gemessene Zeit.
- **Hörpunkt hinter der Regelung:** Die Kennlinie wird so umgerechnet, dass die angezeigte Ratio stimmt. Eine unendliche Ratio wird dabei zu etwa 33:1, mehr trägt eine Rückkopplung nicht.
- **Vorausschau mit Hörpunkt dahinter:** Der Hörpunkt nutzt die unverzögerte Regelung, sonst würde der Kreis schwingen.
- **Mehrere Module mit Vorausschau:** Ein späteres Modul hört das frühere ohne dessen Vorausschau. Der Unterschied liegt nur im Zeitpunkt, höchstens um die eingestellte Vorausschau.
- **Oversampling „Automatisch“** schaltet 2-fach (Export 8-fach) ein, sobald ein Kompressor schneller als 0,5 ms greift oder schneller als 10 ms loslässt. Die Latenz ändert sich nur bei gestopptem Song.
- **Hörhilfen, Lupe und Vergleich** sind nie im Export und werden nie gespeichert.

## Etappe 2: wie das Lernen funktioniert

- **Jedes Abspielen und jeder Export schreibt mit:** Spitze, RMS und Mittelwert je Millisekunde und Kanal, 24 Bereiche alle 10 ms, Tonhöhe alle 20 ms. Neues gilt erst nach dem Stopp.
- **Die Vorausberechnung ist derselbe Kompressor-Code.** Acht nachgebildete Werte stehen für eine Millisekunde. Dadurch gilt jedes Verhalten von selbst auch in der Vorschau.
- **Unverändertes bleibt unverändert:** Weicht ein neuer Durchlauf höchstens 0,15 dB ab, bleibt der alte Wert. Sonst wären zwei Exporte nicht gleich. Im Speicher liegt genau das, was auch ins Projekt kommt (0,1 dB).
- **Die Karte steht hinter dem XML im Projektstand** (letzte 8 Byte: Länge und Kennung). Presets anderer Spuren überschreiben sie nicht.
- **Gelernt** nutzt eine Vorausschau in Länge der Attack (höchstens 50 ms) ohne Latenz. **Beste Kurve**: tiefster Wert der Umgebung, dann zwei gleitende Mittel. Vorbilder mit Charakter bleiben wie eingestellt. **Gemischt**: Kurve aus der Karte plus Unterschied des Pegels.
- **Passt der Klang nicht mehr** (1,5 dB, bei Gemischt 6 dB, nach etwa 90 ms), übernimmt Live in 50 ms. Das Gleiche gilt, sobald ein Regler bewegt oder automatisiert wird, bis die neue Kurve fertig ist.
- **Level liest die echte Regelung** aus einer Datei je Instanz (`.regel`). Sitzen zwei Dynamik auf einer Spur, zeigt Level nur die neuere.

Abweichungen vom Plan: 24 Bereiche alle 10 statt 5 ms. Gehörte Pegel hinter Filtern werden nicht mitgeschrieben, bei gefiltertem Steuersignal ist die Vorschau deshalb immer „ungefähr“. Warnung 4 (Limiter) und 9 (Lispeln) brauchen Module späterer Etappen. Der Versatz wird auf 1 ms genau ausgeglichen; in Cubase war er im Test immer null.

## Noch nicht enthalten

- Verhalten „Aufwärts“ und „Maximal“ und damit die Wirkung von „Größte Anhebung“: Etappe 5
- Ansicht „Einfach“: Etappe 3. Punch-Regler: Etappe 4. Gelernte andere Spur als Auslöser: mit dem Ausweichen in Etappe 4
- Export-Oversampling geht bis 32-fach. 256-fach aus dem Plan bringt bei reiner Lautstärkeregelung nichts Messbares und kommt, falls nötig, mit der Färbung
- Blindtest gegen einen gekauften Kompressor: Dateien liegen vor, Ergebnis offen

## Gemessen (30.12.2026)

Alle Zahlen kommen aus `DynamikKernTests` und `DynamikTests`, zusammen 98 Prüfungen, auch auf Windows bei jedem Bau.

| Vorgabe aus dem Plan | Ergebnis |
|---|---|
| Neutral, Bit für Bit | ja, in 32 und 64 Bit, auch mit Vorausschau und bis 32-fach |
| Kennlinie auf 0,05 dB | höchstens 0,03 dB daneben, 8 Ratios mal 4 Knees und Sinus mit RMS |
| Attack und Release auf 5 % oder ein Sample | erfüllt in 36 Fällen von 44,1 bis 768 kHz |
| Spiegelfrequenzen höchste Stufe unter −100 dB | −107 dB unter 20 kHz (5 kHz, Attack 0,05 ms, Release 5 ms). 2-fach −59 dB, 8-fach −91 dB |
| Bassverzerrung angezeigt gleich gemessen | ja, 41 Hz: 2,54 % in beiden |
| Gleich laut auf 0,2 LU | Rest unter 0,01 LU |
| Mix 50 % höchstens 0,1 dB Klangunterschied | 0,005 dB |
| Kein Knacken | elf Umschaltungen, größter Schritt 0,004 |
| Zwei Exporte gleich | ja, Bit für Bit, auch mit anderer Blockgröße |
| Latenz auf das Sample | ja, Abspielen und Export |
| Validator, pluginval Stufe 10 | ohne Fehler |

**In Cubase Pro 15:** Einsetzen, Preset, Regler ziehen und tippen, Speichern und Laden, Sidechain von der Kick, Fenster öffnen und schließen. 43 Spuren mit je zwei Kompressoren, 44,1 kHz, Puffer 1024: ASIO-Guard bei etwa 13 % der Anzeige, keine Aussetzer in rund 12 Sekunden.

**In Cubase nicht geprüft:** Automation, MIDI-Auslöser, Controller zuweisen, Fenster bei 125 bis 200 %. Automation und MIDI sind nur in den eigenen Tests gelaufen.

**Presets an echten Spuren** (nur Zahlen): 31 Presets, davon 28 an Ausschnitten gemessen, meist 1 bis 4 dB im Schnitt. Schwellen für Overheads, Drum-Bus und E-Bass danach geändert. Gehört hat sie noch niemand.

**Export in Cubase:** neutral bitgenau, solange Ton da ist. In digitaler Stille steht ±1e-10 (−200 dB) am Ausgang, das kommt nicht aus diesem Code. Mit Kompression gleich der eigenen Rechnung bis auf diesen Wert.

## Etappe 2 gemessen (30.12.2026)

**In Cubase Pro 15:** Projekt aus Etappe 1 klingt Bit für Bit gleich. Beim Export gelernt, Vorschlag, Betrieb „Gelernt“: zwei Exporte und ein dritter nach Schließen und Öffnen des Projekts sind Bit für Bit gleich. 12 Sekunden abgespielt. „Beste Kurve“, „Gemischt“, die Anzeige in Level und viele Spuren gleichzeitig sind dort noch nicht geprüft.


20 Ausschnitte echter Spuren, Threshold beim leisesten Zehntel, 3:1, 5 ms, 120 ms. Abweichung der vorausberechneten von der echten Regelung, 95 % der Zeit liegen darunter:

| Verhalten | Mitte der 20 Spuren | schlechteste Spur |
|---|---|---|
| Sauber | 0,04 dB | 0,09 dB |
| Geschmeidig, Röhren-Opto | 0,03 dB | 0,29 dB |
| Röhre, Opto, Bus, Vielseitig, Klassisch | 0,08 bis 0,12 dB | 0,48 dB |
| Stimme, Mastering | 0,15 bis 0,18 dB | 0,62 dB |
| Druckvoll, Pumpen (messen Spitzen) | 0,3 bis 0,5 dB | 1,4 dB, deshalb „ungefähr“ |

Die Vorgabe von 0,1 dB ist damit bei „Sauber“ erfüllt, bei den anderen nicht überall. Rechnen: rund 0,1 s für 20 s Song. Mitschreiben: rund 0,5 % eines Kerns je Spur. Vorschläge an 20 Spuren: 9-mal „nichts zu tun“. Gehört hat sie noch niemand.

## Etappe 3, erster Teil (30.12.2026)

**Neu:** Modul „Silben, Plosive, Atmer“, Modul „Färbung“, Presets „Opto Röhre“ und „FET Schwarz“. **Es fehlen:** De-Esser und alles, was daran hängt (Patentfrage, siehe `DYNAMIK-RECHTE.md`), Stimmen koppeln, Spielgeräusche, Regelung von Hand ändern, Schlösser für Presets, Ansicht „Einfach“, Regelung im Spektrum.

| Teil | Gemessen |
|---|---|
| Silben angleichen, 100 %, Ausdruck 0 | Schwankung der Silben um ihr Umfeld, gelernt: 6,8 → 4,1, 8,0 → 5,2 und 7,8 → 4,8 dB an drei echten Stimmen. Live schwächer, bei einem gleichmäßigen Chor sogar minimal schlechter (3,0 → 3,3 dB): für diesen Regler ist „Gelernt“ gedacht |
| Plosive | künstlicher Stoß bei 60 Hz: −9,3 dB, daneben 0,000 dB. An echten Stimmen ausgelöst: keinmal, keinmal und 6-mal je Minute. Ob das echte P waren, hat niemand gehört |
| Färbung, Drive 0 | Bit für Bit gleich, auch mit Oversampling |
| Falsche Töne durch Drive | unter 20 kHz, Ton bei 5 kHz: −90 dB mit 20 dB Drive (4-fach), −78 dB mit 40 dB Drive (8-fach) |

### Opto Röhre gegen einen echten LA-2A

`werkzeuge/AnalogPasst.cpp` stellt den Kompressor so ein, dass er sich wie ein aufgenommenes Gerät bewegt. Daten: SignalTrain LA2A 1.1. Angepasst an neun Ausschnitte (113 s), geprüft an sechs anderen (495 s Musik), 5-ms-Blöcke:

| Stellung | Hälfte der Zeit daneben weniger als | 95 % der Zeit weniger als |
|---|---|---|
| Compress, 65 | 0,27 bis 0,33 dB | 0,50 bis 1,27 dB |
| Limit, 65 | 0,32 bis 0,33 dB | 1,11 bis 1,27 dB |
| Limit, 80 | 0,37 bis 0,43 dB | 1,18 bis 1,21 dB |

**Grenzen:** ein einziges Gerät, zwei Stellungen von Peak Reduction. Bei den künstlichen, springenden Testsignalen der Sammlung weicht es stark ab (95 % unter 12,5 dB, teils durch sehr tiefe Töne in kurzen Messblöcken). Die Röhrenfarbe ist nur auf den Klirrwert des Datenblatts eingestellt (0,25 % typisch), nicht an den Aufnahmen gemessen. „FET Schwarz“ beruht nur auf Handbuchwerten.
