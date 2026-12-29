# Spatzelino Stage

**Stand 29.12.2026:** ins gemeinsame Projekt geholt und durchgehend auf 64 Bit umgebaut. Kennung `Stg1`, alte Projekte laden weiter. Der alte Stand (10.11.2026) liegt im privaten Projekt `spatzelino-stage`.

## Was es macht
Spuren auf einer Bühne aufstellen: Pan, Entfernung in Metern, Höhe, Breite, Ausrichtung. Dazu frühe Reflexionen aus einem Raummodell, Hall-Wege, Bewegung, Szenen und Gruppen. Alles bleibt mono-verträglich.

## Aufbau
| Datei | Inhalt |
|---|---|
| `PluginProcessor` | Audioweg, Parameter, Zustand |
| `Biquad.h`, `HeightModel.h`, `RoomModel` | Filter, Höhe, Raumgeometrie |
| `libs/klangkern/Faltung` | Faltungshall in 64 Bit ohne Latenz, auch für das Plugin Raum |
| `libs/klangkern/Raumklang` | berechneter Raumhall „Natürlich“ |
| `CrossProcess`, `SharedStage` | gemeinsame Bühne aller Fenster (gemeinsamer Speicher, Fassung 11) |
| `StageVerbund`, `VerbundSeite` | Verbindung zu Messen und Level, Hauptmikrofon |

## Klangversion
Jede Instanz merkt sich ihre Klangversion. **1** = Hall wie bis November 2026, **2** = natürlicher Raumhall, gleich laut bei jeder Samplerate, volle Höhen in den Reflexionen bewegter Quellen. Alte Projekte bleiben bei 1, bis man im Menü „Bühne › Werkzeuge“ umstellt.

## Dateien für die anderen Plugins (`%TEMP%/Spatzelino`)
- liest `Balance.xml` und `Songkarte.xml` (Messen) und die Spurdaten von Level
- schreibt `Buehne.xml`: Position, Meter, Instrument, Gruppe, Pegel je Spur, dazu die Räume

Gelesene Daten ändern nie von selbst einen Klang.

## Prüfen
`StageTests` (alle Prüfungen), `StageTests bilder <Ordner>` (Bilder), `StageTests referenz <Ordner>` (feste Szenen rechnen), `StageTests referenz <alt> <neu>` (vergleichen).
