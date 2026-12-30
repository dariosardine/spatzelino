# Dynamik: Patente, Messdaten, fremde Plugins

Stand 30.12.2026. Erste Durchsicht, **keine Rechtsberatung** und keine vollständige Suche.

| Hinweis | Befund | Folge für uns |
|---|---|---|
| [EP3692530B1](https://patents.google.com/patent/EP3692530B1/en), Dolby, De-Esser | in Kraft bis 10/2038 (laut Google), Deutschland benannt. Anspruch 1 verlangt beides: Zisch-Energie gegen die Hüllkurve des **vorherigen** Puffers **und** eine Schwelle für die Nulldurchgangsrate | Wir vergleichen mit dem **gelernten Vokal** der Stimme und nutzen **keine** Nulldurchgangsrate |
| US11322170B2, Dolby | US-Fassung davon | wie oben |
| EP3261089B1, Dolby, De-Esser | Deutschland benannt, laut Google in Kraft. **Wortlaut des europäischen Anspruchs noch nicht gelesen.** Die US-Fassung US10867620B2 verlangt in Anspruch 1: Stimme ja/nein erkennen, Zischlaut erkennen, seinen Pegel mit einem **über viele Abschnitte geschätzten Pegel ohne Zischlaute** vergleichen, dann senken | trifft unseren Plan Nr. 81 (Abstand zum gelernten Vokal) fast genau. **So nicht bauen.** Bis zur Klärung kein De-Esser im Repository |
| US12462826B2, EP4000064B1, Dolby, Zischlaute | EP erteilt 04/2024. Passt Schwellen der Zischlaut-Erkennung an, je nachdem ob ein Knall erkannt wurde | keine solche Anpassung |
| EP3847644B1, US12125495 | erteilt 01/2025, „unerwünschten Anteil senken“, Anspruch nicht gelesen | vor dem De-Esser lesen |
| Älterer, freier Weg | dbx 902 (Handbuch spätestens 1990): vergleicht Höhen und ganzes Signal **im selben Moment**, ohne Schwelle | geplanter Ersatz für Nr. 81: dieses Verhältnis, dazu S-Laute untereinander angleichen. Noch nicht beschlossen |
| US9661438B1, Amazon, Limiter | sehr nah am üblichen Limiter mit Vorausschau. Keine Fassung in Deutschland gefunden | vor Etappe 6 klären, älteren Stand der Technik sammeln |
| US9225310B1, iZotope, Limiter | nur USA, bis 2034. Wählt zwischen mehreren Hüllkurven über ein Verdeckungsmodell | so nicht bauen |
| US11394356, Amazon, Limiter | Anspruch nicht gelesen | vor Etappe 6 lesen |
| US9667214, Release | in den USA erloschen, EP laut Google nicht in Kraft | vermutlich frei |
| US10008998, Messwerte | erloschen | vermutlich frei |
| US7839951 | betrifft Funksender, kein Audio | nicht relevant |
| US9559650, US12051435, „TMT“ | nicht gelesen oder nicht gefunden | vor der jeweiligen Etappe |

US-Patente gelten nicht in Deutschland, ein öffentliches Repository erreicht aber auch die USA.

## Messdaten

- **Benutzt:** SignalTrain LA2A Dataset 1.1, Benjamin Colburn und Scott Hawley, [Zenodo 3824876](https://zenodo.org/records/3824876), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Daraus stammen die Werte der Presets „Opto Röhre“. Die Aufnahmen selbst liegen nicht im Repository.
- **Alle anderen Datensätze:** Lizenz ungeprüft, also nicht verwenden. Zahlen aus Handbüchern und Aufsätzen sind Fakten und dürfen genannt werden.

## Vergleich mit gekauften Plugins

Die aktuellen Lizenztexte von Arturia und Universal Audio wurden nicht gelesen, FabFilter verbietet Reverse Engineering. Deshalb gilt:

- **Hören und gleich laut vergleichen: ja.**
- **Kein Zerlegen, kein Nachlesen von Programmdateien, keine Presets, Bilder oder Namen übernehmen.**
- **Keine Messwerte fremder Plugins in dieses Repository.**
