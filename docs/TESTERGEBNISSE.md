# Testplugin 0.1.0 in Cubase Pro 15, 28.12.2026

Windows 11, i7-1185G7, Focusrite USB ASIO, 44,1 kHz, Block 1024, ASIO-Guard Normal.

| Frage | Ergebnis |
|---|---|
| Spurname, Farbe, Index, Kanal-Kennung, Ort | kommen alle an (Felder 255) |
| Zwei Spuren mit gleichem Namen | über die Kanal-Kennung sicher getrennt |
| Zwei Plugins auf einer Spur | erkennen einander |
| Reihenfolge in der Kette | 2.373 von 2.373 Blöcken richtig, live und im ASIO-Guard-Vorlauf |
| Kanal-Kennung nach Speichern, Beenden, Laden | gleich; die Laufzeit-ID ändert sich |
| Kopie eines Projekts | hat dieselben Kanal-Kennungen wie das Original |
| Zwei offene Projekte | Cubase entlädt die Plugins des inaktiven Projekts, nur das aktive ist im Verzeichnis |
| Host-Zeiger / Handler-Zeiger | Host-Zeiger für alle gleich, Handler-Zeiger je Instanz: beide taugen nicht als Projekt-Kennung |
| Tempo, Takt, Aufnahme-Status | kommen an |
| Akkord-Feld im ProcessContext | wird von Cubase nie gesetzt |
| Akkord- und Skalen-Ereignisse auf Audiospur | kommen nicht an |
| Akkorde über MIDI-Spur (Mithören an, Ausgang = MIDI-Eingang des Plugins) | Text, Grundton, Bass, Maske und Skala kommen an, dazu Noten |
| Start mitten in einem Akkord | Noten kommen sofort, das Akkord-Ereignis erst beim nächsten Wechsel |
| 64 Bit | funktioniert, wenn Cubase auf „64 bit float“ steht (Neustart nötig) |

## Folgen

- Akkorde: eine MIDI-Spur speist ein Plugin, dieses verteilt über den gemeinsamen Speicher an alle anderen.
- Startet das Lied mitten im Akkord, den Akkord aus den Noten bestimmen.
- Noch nicht geprüft: Umsortieren der Inserts bei laufendem Projekt, Gruppen- und FX-Kanäle, Export, andere Blockgrößen und Abtastraten.

# Level an echten Aufnahmen (29.12.2026)

92 Spuren: „Immer noch, zu zweit“ (Stems, 361 s), Gesangs-Takes, Konzertmitschnitt mit Übersprechen.

| Frage | Ergebnis |
|---|---|
| Leere Kanäle | kein Vorschlag mehr (früher +48 dB) |
| Falsche Meldung „passt nicht“ | 0 Sekunden auf allen 92 Spuren |
| Was in stummen Pausen lag | Gesang: höchstens −30 dB unter den lauten Stellen, im Spektrogramm geprüft: Rumpeln, keine Töne |
| Ausklänge von Klavier und Gitarre | bleiben, nach der Korrektur der Rauschmessung |
| Rechenzeit | 43 Stereospuren: 0,3 % eines Kerns, beim Lernen 9 % |
| Gleichzeitiger Zugriff | Thread Sanitizer: 831 Eingriffe während 119.720 Blöcken, 0 Meldungen |

Noch nicht geprüft: neues Fenster und Ride in Cubase selbst.
