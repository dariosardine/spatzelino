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

# Level in Cubase 15 (29.12.2026)

Testprojekt mit 8 Spuren (Kopien aus „Immer noch, zu zweit“), 44,1 kHz, 32 Bit float, Block 1024.

| Frage | Ergebnis |
|---|---|
| Presets nach Namen | 8 von 8 richtig |
| Alle lernen beim Abspielen, alle anwenden | 8 von 8, E-Bass −15,3 → −18,2, Klavier −33,2 → −20,0 |
| Alle lernen durch Export | geht, gleiche Werte, unter einer Minute statt 6 Minuten |
| Export E-Bass gegen Original | auf ganzer Länge genau −2,82 dB, Abweichung unter 0,000001 dB |
| Export Gesang gegen Original | Mitte +0,62 dB = 2,95 Gain + 0,7 Ride − 3,01 Pan-Gesetz von Cubase (Mono) |
| Speichern, Schließen, Laden | Kurve, Handkorrektur, Songteile, Gruppen und Regler bleiben |
| Paare und Kit koppeln | gleicher Gain in der Gruppe |
| Zeitachse von Hand, Rückgängig, A/B, Sperren, Blindtest, Differenz, Live | laufen |
| Ride als Automation | wird geschrieben und gelesen |

Gefunden und behoben: Hinweise schon während des Lernens; Status sprang nach dem Laden auf „bereit“; Fenster wurde bei jedem Öffnen etwas kleiner; der Schalter „Ride als Automation“ wurde selbst automatisiert und ließ sich nicht mehr umstellen; der Musik-Bezug hob die höchste Spitze über den Spitzen-Schutz (gemessen +1,5 dB, jetzt 0,01 dB).

## Spatzelino Messen (29.12.2026)

**Testprogramm:** 193 Prüfungen, 0 Fehler. Dazu ein Lauf mit Fadenprüfung (ThreadSanitizer, 0 Befunde) und einer mit Speicherprüfung (AddressSanitizer, 0 Befunde).

| Prüfung | Ergebnis |
|---|---|
| EBU Tech 3341 (LUFS, True Peak) und 3342 (Umfang) | alle benutzten Fälle innerhalb der Toleranz |
| Ausgang gleich Eingang | Bit für Bit, 32 und 64 Bit, 44,1 bis 768 kHz, Puffer 1 bis 8192 |
| 19 zufällige Songs gegen ffmpeg (ebur128) | LUFS, Umfang und True Peak gleich, höchstens 0,1 Abstand; einmal wich der Umfang ab, eine zweite Rechnung aus den Rohwerten gab Messen recht (3,1 LU) |
| Purple Rain, 192 kHz | True Peak 0,18 dBTP bei 5:35,8, von einer eigenen Rechnung mit 8-fachem Oversampling bestätigt; Pegel pro Kanal gleich wie ffmpeg |
| Tonart an 61 bekannten Songs | 46 genau richtig, 59 unter den ersten drei. Die angezeigte Sicherheit stimmt mit der Trefferquote überein |
| Tempo an 82 bekannten Songs | 80 richtig, halbes oder doppeltes Tempo mitgezählt, 71 genau |
| Grenzfrequenz und Hochrechnen | 8 von 8 Fällen richtig, auf 2 % genau |
| Knackser in fertiger Musik | 32 von 41 Songs ohne Meldung |
| Last | Audio-Thread 0,006 % pro Spur, Zeichnen etwa 6 ms je Bild |

Die Tonarten und Tempi der Vergleichssongs stammen aus dem Gedächtnis, einzelne können falsch sein.

Gefunden und behoben: Referenzen und Mixstände verloren beim Laden ihr Spektrum; Knackser-Fehlalarme an echter Musik; Stille hinter dem Song verfälschte RMS, Crest und DR; Brummen-Fehlalarme durch Bass; Tonart traf zuerst nur jeden zweiten Song.

**In Cubase 15 Pro (Testprojekt, 44,1 kHz, 32 Bit float):**

| Prüfung | Ergebnis |
|---|---|
| Gegen SuperVision von Steinberg, 90 s Mix | beide −18,6 LUFS, −3,30 dBTP, Umfang 2,7; Momentan max. −16,4 gegen −16,5 |
| Export bei eingeschaltetem „Mono hören“ | gleich dem Original, größte Abweichung 0,0000000001 (−199 dBFS, Rundung von Cubase) |
| Speichern und Laden | Songmessung bleibt |
| Dateien laden | MP3, FLAC und WAV über Windows |
| Referenz anhören, Mixstand, Bericht, zweites Fenster, Kettenvergleich | laufen; zwei Instanzen hintereinander zeigen 0,0 dB und 0 Samples Unterschied |
| MP3-Verdacht | 99 von 104 MP3-Dateien erkannt, 2 von 70 verlustfreien Songs fälschlich |

### Nachtrag 29.12.2026 abends: Rollen, Fader, Takt, Songkarte, AAC

Unter Windows 243, lokal 240 eigene Prüfungen, 0 Fehler. In Cubase 15 mit fünf echten Spuren: Fader +4, +3, −8, +6 und −2 dB (Mono-Spur, wird durch die Pan-Regel −5) auf 0,1 dB genau erkannt, Laden und Speichern geprüft, AAC-Probe läuft. Dazu an echten Spuren (Kopien, nichts davon im Repo):

| Prüfung | Ergebnis |
|---|---|
| Fader aus dem Klang, 10 Zufallsmischungen aus einem echten Song, teils mit Kompression, teils mit fehlenden Spuren | 23 von 93 Werten als sicher gezeigt, alle 23 auf 1,3 dB richtig |
| Dasselbe mit einer Live-Aufnahme voller Übersprechen (6 Mischungen) | 10 von 98 als sicher gezeigt, 8 davon richtig, 2 bis 7,5 dB daneben, beide bei fehlenden Spuren |
| Tempoverlauf | überall 128,0 BPM, wo er etwas zeigt; bei Gesang und Bandaufnahme meist leer |
| Schnitte | auf 24 Einzelspuren des Songs höchstens 3 Meldungen je Spur, vorher bis 73 |

## Spatzelino Stage: Umbau auf 64 Bit (29.12.2026)

Alte Fassung: 10.11.2026 (32 Bit). Gemessen auf Linux und Windows, dazu in Cubase 15 mit einem eigenen Testprojekt.

| Prüfung | Ergebnis |
|---|---|
| Eigene Tests | 925 von 925 |
| Steinberg-Validator, pluginval Stufe 10 | ohne Fehler |
| Neutral, 44,1 bis 768 kHz | Bit für Bit gleich, in 32 und 64 Bit |
| Verzerrung und Rauschen, ganzer Weg | −251 dB (48 kHz), −246 dB (192 kHz), −235 dB (768 kHz) |
| Faltung gegen unabhängige Rechnung | Abweichung unter −290 dB |
| Neu gegen alt, gleiche Einstellungen | Pegel höchstens 0,006 dB anders |
| Alte gespeicherte Zustände | 2.222 Werte, alle richtig |
| 64 Spuren und 4 Hall-Returns, 8 Threads, ThreadSanitizer | keine Meldung |
| Rechenlast Spur, 48 kHz (Prüfrechner) | neutral 1,26 % (alt 1,28), üblich 1,94 % (alt 1,91), alles an 5,4 % (alt 4,7) |
| Kirchenhall, eingebaut | 1,8 % (alt 4,7); bei 384 kHz 12,5 % (alt 309) |
| Nachhallzeit des neuen Raumklangs | höchstens 2,2 % neben dem Ziel (alt bis 223 % in den Höhen) |

Ziel „höchstens 30 % mehr“ erreicht: im teuersten Fall 16 % mehr. Grund: Bewegte Reflexionen behalten jetzt ihre Höhen.

### In Cubase 15 Pro

| Prüfung | Ergebnis |
|---|---|
| Projekt mit alter Fassung gespeichert, mit neuer geöffnet | alle Positionen und Werte gleich |
| Export alt gegen neu | Pegel +0,00003 dB, Unterschied −87,6 dB |
| Zwei Exporte mit der neuen Fassung | Bit für Bit gleich |
| Seite Verbund | liest Balance und Songkarte, „Alle Spuren“ setzt 3 Spuren, ein Schritt zurück |
| Ziehen auf der Bühne und Rückgängig | geht |
| Zwei Exporte mit eingebautem Kirchenhall | Bit für Bit gleich |
| Als Kanal-Panner | auf Stereospuren bietet Cubase nur seine eigenen Panner an |

Dabei gefunden und behoben: Das Fenster war für den Laptop zu hoch. Es passt sich jetzt beim ersten Öffnen an und merkt
sich seine Größe.

Wichtig für den Hall: Ohne Verbindung im Mixer berechnet Cubase den Hall-Kanal vor den Spuren, der Hall kam im Test 6 bis 17 ms
zu spät. Mehr Sync-Puffer hilft nicht. Abhilfe: in Cubase auf einer Spur einen Send auf den Hall-Kanal anlegen und
ausgeschaltet lassen. Gegengeprüft: mit 5, 4 und 1 Send „sample-genau“, ohne Send wieder zu spät. Stage misst die Verspätung jetzt, meldet
sie unter „Prüfen“ und erklärt die Abhilfe im Assistenten.

Fehlalarm: Reiter und Auswahlfelder rechts im Fenster schienen tot. Ursache war ein unsichtbares Fenster rechts auf dem
Bildschirm (Fernsteuerung), nicht das Plugin. Weiter links geht alles.

Nicht geprüft: Klang des neuen Halls nach Gehör, der fertige Song im Ganzen.
