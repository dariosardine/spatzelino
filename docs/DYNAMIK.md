# Spatzelino Dynamik

Stand 30.12.2026: **Etappe 1, der Kompressor.** Plan und Reihenfolge stehen im Planungsdokument, feste Regler-Nummern in `DYNAMIK-REGLER.md`, Rechte in `DYNAMIK-RECHTE.md`.

## Aufbau

| Ort | Inhalt |
|---|---|
| `libs/dynamikkern/Werte` | alle Regler, Skalen, Texte, Verhalten |
| `libs/dynamikkern/Bausteine.h` | Filter, Kennlinie, Bewegung, Vorausschau, Lautheit |
| `libs/dynamikkern/Kompressor` | ein Kompressor, rechnet nur Verstärkungen aus |
| `libs/dynamikkern/Kette` | zwölf Plätze, Reihe und fünf Parallelwege, Oversampling, Hörhilfen |
| `plugins/dynamik` | Plugin, Fenster, Presets |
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

## Noch nicht enthalten

- Verhalten „Aufwärts“ und „Maximal“ und damit die Wirkung von „Größte Anhebung“: Etappe 5
- Ansicht „Einfach“: Etappe 3. Punch-Regler: Etappe 4. Gelernte andere Spur als Auslöser: Etappe 2
- Export-Oversampling geht bis 32-fach. 256-fach aus dem Plan bringt bei reiner Lautstärkeregelung nichts Messbares und kommt, falls nötig, mit der Färbung
- Blindtest gegen gekaufte Kompressoren: offen, das kann nur ein Mensch hören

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

**In Cubase nicht geprüft:** Automation, Export, MIDI-Auslöser, Controller zuweisen, Fenster bei 125 bis 200 %. Automation, Export und MIDI sind nur in den eigenen Tests gelaufen.

**Presets an echten Spuren** (nur Zahlen): 31 Presets, davon 28 an Ausschnitten gemessen, meist 1 bis 4 dB im Schnitt. Schwellen für Overheads, Drum-Bus und E-Bass danach geändert. Gehört hat sie noch niemand.
