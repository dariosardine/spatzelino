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
