#include "Werte.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace Dyn
{
namespace
{
using S = Skala;
constexpr const char* noten = "aus|1/64|1/32|1/16 T|1/16|1/16 P|1/8 T|1/8|1/8 P|1/4 T|1/4|1/4 P|1/2|1 Takt|2 Takte";
constexpr double notenWert[] = { 0, 1.0 / 16, 1.0 / 8, 1.0 / 6, 0.25, 0.375, 1.0 / 3, 0.5, 0.75, 2.0 / 3, 1, 1.5, 2, 4, 8 };
constexpr const char* formen = "Gerundet|Gleichmäßig|S-Kurve|Erst langsam";
constexpr const char* quellen = "Eigenes Signal|Modul 1|Modul 2|Modul 3|Modul 4|Modul 5|Modul 6|Modul 7|Modul 8|Modul 9|Modul 10|Modul 11|Modul 12|Sidechain 1|Sidechain 2|MIDI-Noten|Songraster";

const S leer { "–", S::linear, 0, 1, 0, 2, "", nullptr, "" };
const S fest[festeJeModul] {
    { "An", S::wahl, 0, 1, 1, 0, "", "Aus|An", "Schaltet das Modul weich ein und aus." },
    { "Art", S::wahl, 0, 1, 0, 0, "", "Leer|Kompressor|Gate|Stimme|Anschlag|Aufwärts|Bänder|Spektral|Ausweichen|Spitzen|Färbung", "Was dieses Modul ist." },
    { "Mix", S::linear, 0, 100, 100, 0, "%", nullptr, "Mischt das Signal vor dem Modul dazu. 50 % ist Parallelkompression in einem Regler." },
    { "Stärke", S::linear, 0, 200, 100, 0, "%", nullptr, "Skaliert die Regelung in dB. 50 % heißt: halb so viel Reduktion, gleiche Bewegung." },
    { "Makeup", S::linear, -40, 40, 0, 1, "dB", nullptr, "Lautstärke hinter dem Modul. „Messen“ setzt den Wert, der gleich laut macht." },
    { "Wirkbereich", S::wahl, 0, 1, 0, 0, "", "Stereo|Nur Mitte|Nur Seite|Nur links|Nur rechts|Mitte und Seite", "Worauf das Modul wirkt." },
    { "Low-Cut", S::logNull, 20, 2000, 0, 0, "Hz", nullptr, "Das Modul hört nichts unter dieser Frequenz. Gegen Pumpen durch Bass und Kick. Der Klang selbst wird nicht gefiltert." },
    { "High-Cut", S::logarithmisch, 500, 22000, 22000, 0, "Hz", nullptr, "Das Modul hört nichts über dieser Frequenz." },
    { "Threshold", S::linear, -80, 0, 0, 1, "dBFS", nullptr, "Darüber wird geregelt." },
    { "Ratio", S::ratio, 0, 0, 0, 2, "", nullptr, "4:1 heißt: 4 dB zu laut wird 1 dB zu laut. Hinter unendlich wird Lautes leiser als Leises." },
    { "Knee", S::linear, 0, 72, 6, 1, "dB", nullptr, "Übergang an der Schwelle. Breit beginnt früh und unauffällig." },
    { "Attack", S::logNull, 0.005, 10000, 10, 2, "ms", nullptr, "Zeit, bis 90 % der Regelung da sind. Lang lässt Anschläge durch." },
    { "Release", S::logarithmisch, 1, 25000, 100, 1, "ms", nullptr, "Zeit, bis 90 % der Regelung wieder weg sind." },
    { "Hold", S::logNull, 0.1, 5000, 0, 1, "ms", nullptr, "Wartet vor dem Release. Eine halbe Periode des tiefsten Tons nimmt dem Bass die Verzerrung." },
    { "Verhalten", S::wahl, 0, 1, 0, 0, "", "Sauber|Vielseitig|Geschmeidig|Druckvoll|Röhren-Opto|Röhre|Klassisch|Opto|Stimme|Mastering|Bus|Pumpen|Eigenes", "Wie der Kompressor hört und sich bewegt." },
    { "Erkennung", S::wahl, 0, 1, 0, 0, "", "wie Verhalten|Spitze|RMS|Mittelwert|Lautheit|Echte Spitze", "Was als Pegel gilt." },
    { "Hörpunkt", S::hoerpunkt, -1, 100, -1, 0, "%", nullptr, "0 % hört vor der Regelung, genau und schnell. 100 % hört dahinter, weich wie viele alte Geräte." },
    { "Kopplung", S::linear, 0, 100, 100, 0, "%", nullptr, "100 %: beide Seiten regeln gleich, die Mitte bleibt stehen. 0 %: jede Seite für sich." },
    { "Größte Absenkung", S::linear, 0, 60, 60, 1, "dB", nullptr, "Mehr wird nie weggenommen." },
    { "Punch", S::linear, -12, 12, 0, 1, "dB", nullptr, "" },
    leer, leer, leer, leer };

const S global[globale] {
    { "Eingang", S::linear, -40, 40, 0, 1, "dB", nullptr, "Pegel vor allen Modulen." },
    { "Ausgang", S::linear, -40, 40, 0, 1, "dB", nullptr, "Pegel hinter allen Modulen." },
    { "Bypass", S::wahl, 0, 1, 0, 0, "", "Aus|An", "Alles aus, die Latenz bleibt gleich." },
    { "Betrieb", S::wahl, 0, 1, 0, 0, "", "Live|Gelernt|Beste Kurve|Gemischt", "Live reagiert wie jeder Kompressor. Gelernt kennt den Song und sieht Anschläge voraus, ohne Latenz. Beste Kurve gleicht mit der kleinsten Bewegung aus. Gemischt nimmt die Zeitpunkte aus der Karte und misst den Pegel live." },
    { "Vorausschau", S::linear, 0, 50, 0, 1, "ms", nullptr, "Alle Module sehen so weit in die Zukunft. Kostet genau so viel Latenz." },
    { "Stärke gesamt", S::linear, 0, 200, 100, 0, "%", nullptr, "Skaliert die Regelung aller Module." },
    { "Mix gesamt", S::linear, 0, 100, 100, 0, "%", nullptr, "Mischt das unbearbeitete Signal dazu, ohne Auslöschungen." },
    { "Budget", S::linear, 0, 20, 0, 1, "dB", nullptr, "So viel dürfen alle Module im Schnitt zusammen wegnehmen. Darüber kommt eine Warnung. 0 heißt: 10 dB." },
    { "Oversampling", S::wahl, 0, 1, 0, 0, "", "Automatisch|Aus|2-fach|4-fach|8-fach|16-fach|32-fach", "Rechnet feiner, damit schnelle Regelung keine falschen Töne erzeugt." },
    { "Genau bis Weich", S::linear, 0, 100, 50, 0, "%", nullptr, "Nur für „Beste Kurve“. Links trifft sie jede Silbe, rechts bewegt sie sich so wenig wie möglich." }, leer, leer, leer, leer, leer, leer, leer,
    { "Differenz", S::linear, 0, 1, 0, 2, "", nullptr, "" }, leer,
    { "Balance", S::linear, -100, 100, 0, 0, "%", nullptr, "Links oder rechts leiser." }, leer, leer, leer, leer };

const S zus[zEq] {
    { "Fenster", S::logarithmisch, 1, 300, 10, 1, "ms", nullptr, "Messfenster für RMS, Mittelwert und Lautheit. Kurz folgt jeder Schwingung, lang nur der Lautstärke." },
    { "Spitzenanteil", S::linear, 0, 100, 0, 0, "%", nullptr, "Mischt die Spitze in die Messung." },
    { "Zwei Wege", S::wahl, 0, 1, 0, 0, "", "Aus|An", "Ein zweiter Weg hört nur auf Spitzen, mit eigenem Release. Der stärkere gewinnt." },
    { "Gewicht", S::linear, -100, 100, 0, 0, "%", nullptr, "Links zählt die Dauer mehr, rechts die Spitze." },
    { "Release der Spitzen", S::logarithmisch, 1, 5000, 40, 1, "ms", nullptr, "Release des zweiten Wegs." },
    { "Form des Knees", S::wahl, 0, 1, 0, 0, "", "Bogen|Hart|S-Kurve|Ungleich", "Ungleich beginnt weit unter der Schwelle und endet kurz darüber." },
    { "Ratio am Ende", S::ratio, 0, 0, 0, 2, "", nullptr, "Die Ratio wächst über 20 dB bis zu diesem Wert. 1:1 heißt aus." },
    { "Größte Anhebung", S::linear, 0, 24, 0, 1, "dB", nullptr, "Grenze nach oben. Wird mit den Modulen gebraucht, die anheben." },
    { "Form Attack", S::wahl, 0, 1, 0, 0, "", formen, "Gleichmäßig heißt: feste dB pro Sekunde, 9 dB in der eingestellten Zeit." },
    { "Form Release", S::wahl, 0, 1, 0, 0, "", formen, "Gleichmäßig heißt: feste dB pro Sekunde, 9 dB in der eingestellten Zeit." },
    { "Tempo bei viel Reduktion", S::linear, -100, 100, 0, 0, "%", nullptr, "Rechts wird es bei viel Reduktion schneller, links langsamer." },
    { "Glättung", S::linear, 0, 100, 0, 0, "%", nullptr, "Rundet die Regelkurve, höchstens 20 ms." },
    { "Gedächtnis", S::linear, 0, 100, 0, 0, "%", nullptr, "Kurze Spitzen lösen sich schnell, lange Lautstärke langsam." },
    { "Stufen", S::wahl, 0, 1, 1, 0, "", "Eine|Zwei|Drei", "Zahl der Release-Stufen für das Gedächtnis." },
    { "Folgt dem Material", S::linear, 0, 100, 0, 0, "%", nullptr, "Attack und Release werden bei Schlägen kürzer und bei Flächen länger." },
    { "Attack mindestens", S::logarithmisch, 0.01, 1000, 0.1, 2, "ms", nullptr, "Untere Grenze der Automatik." },
    { "Attack höchstens", S::logarithmisch, 0.01, 1000, 80, 1, "ms", nullptr, "Obere Grenze der Automatik." },
    { "Release mindestens", S::logarithmisch, 1, 5000, 30, 0, "ms", nullptr, "Untere Grenze der Automatik." },
    { "Release höchstens", S::logarithmisch, 1, 25000, 1000, 0, "ms", nullptr, "Obere Grenze der Automatik." },
    { "Release als Note", S::wahl, 0, 1, 0, 0, "", noten, "Release folgt dem Songtempo." },
    { "Kopplung nach", S::wahl, 0, 1, 0, 0, "", "Lauterer Kanal|Summe|Leistung", "Woraus der gemeinsame Pegel entsteht." },
    { "Kopplung bei Anschlägen", S::hoerpunkt, -1, 100, -1, 0, "%", nullptr, "Eigener Wert für Anschläge. Links außen gilt überall der Hauptregler." },
    { "Über Kreuz", S::linear, 0, 100, 0, 0, "%", nullptr, "100 %: Die eine Seite regelt die andere, im M/S-Betrieb die Mitte die Seite." },
    { "Kopplung ab", S::logNull, 20, 2000, 0, 0, "Hz", nullptr, "Tiefer wird nicht gekoppelt." },
    { "Kopplung bis", S::logarithmisch, 500, 22000, 22000, 0, "Hz", nullptr, "Höher wird nicht gekoppelt." },
    { "Hört auf", S::wahl, 0, 1, 0, 0, "", quellen, "Worauf das Modul hört. Ein Modul weiter hinten in der Kette kann keines davor auslösen." },
    { "Fremdanteil", S::linear, 0, 100, 100, 0, "%", nullptr, "100 %: nur der fremde Auslöser. Darunter hört das Modul auch auf sich selbst." },
    { "MIDI-Note", S::linear, -1, 127, -1, 0, "", nullptr, "Nur diese Note löst aus. Links außen: jede." },
    { "Raster", S::wahl, 0, 1, 10, 0, "", noten, "Notenwert für den Auslöser „Songraster“." },
    { "Impuls", S::logarithmisch, 1, 2000, 30, 0, "ms", nullptr, "Länge des Auslösers bei MIDI und Raster." },
    { "Glocke", S::logarithmisch, 20, 20000, 3000, 0, "Hz", nullptr, "Darauf hört das Modul stärker oder schwächer." },
    { "Glocke Stärke", S::linear, -24, 24, 0, 1, "dB", nullptr, "" },
    { "Glocke Breite", S::logarithmisch, 0.1, 20, 1, 2, "Q", nullptr, "" },
    { "Neigung", S::linear, -6, 6, 0, 1, "dB/Okt", nullptr, "Rechts hört das Modul mehr auf Höhen, links mehr auf Tiefen." },
    { "Betonung", S::wahl, 0, 1, 0, 0, "", "Aus|Bass schonen|Höhen betonen|6 kHz betonen|Lautheit", "Fertige Kurven für das Steuersignal." },
    { "Rauschen", S::linear, -121, -20, -121, 0, "dBFS", nullptr, "Mischt Rauschen in das Steuersignal. Macht die Regelung unruhiger, wie bei manchem alten Gerät." },
    { "EQ", S::wahl, 0, 1, 1, 0, "", "Aus|An", "Alle Bänder des Steuersignals ein oder aus." },
    { "Mischen", S::wahl, 0, 1, 0, 0, "", "Überblenden|Addieren", "Addieren lässt das trockene Signal in voller Stärke stehen." },
    { "Trockenes Signal", S::linear, -60, 12, 0, 1, "dB", nullptr, "Pegel des trockenen Signals." },
    { "Trocken ab", S::logNull, 20, 2000, 0, 0, "Hz", nullptr, "Low-Cut im trockenen Signal. Dreht dort die Phase, deshalb ab Werk aus." },
    { "Trocken bis", S::logarithmisch, 500, 22000, 22000, 0, "Hz", nullptr, "High-Cut im trockenen Signal." },
    { "Makeup der Seite", S::linear, -24, 24, 0, 1, "dB", nullptr, "Zusätzlich zum Makeup, nur bei „Mitte und Seite“." },
    { "Weg", S::wahl, 0, 1, 0, 0, "", "In Reihe|Parallel A|Parallel B|Parallel C|Parallel D|Parallel E", "In Reihe oder auf einem Parallelweg." } };
const S neu[zEnde - zEqEnde] {
    { "Halten in Pausen", S::linear, -101, -20, -101, 0, "dBFS", nullptr, "Unter diesem Pegel bleibt die Regelung stehen. So kommt in Pausen kein Rauschen hoch. Links außen: aus." },
    { "Release-Verzögerung", S::linear, 0, 200, 0, 0, "ms", nullptr, "Die Regelung wartet, bevor sie loslässt, und zwar erst wenn das Signal wirklich leiser bleibt." },
    { "Gleich viel Kompression", S::linear, 0, 100, 0, 0, "%", nullptr, "Der Threshold wandert mit der Lautstärke der Spur mit. 100 %: Leise Strophe und lauter Refrain werden gleich stark komprimiert." },
    { "Tempo dafür", S::logarithmisch, 0.5, 10, 3, 1, "s", nullptr, "So schnell folgt der Threshold." },
    { "Fenster folgt dem Ton", S::wahl, 0, 1, 0, 0, "", "Aus|An", "Messfenster und Hold sind genau eine halbe Schwingung des gelernten Tons lang. Der Bass bleibt sauber. Braucht die gelernte Karte." },
    { "Vibrato schützen", S::linear, 0, 100, 0, 0, "%", nullptr, "Auf gehaltenen Tönen mit Vibrato löst die Lautstärkebewegung keine Regelung aus. Braucht die gelernte Karte." },
    { "Plosive bis", S::logNull, 20, 500, 0, 0, "Hz", nullptr, "Nur darunter wird der Stoß abgefangen. Links außen: knapp unter dem tiefsten gelernten Ton, sonst 110 Hz." },
    { "Farbe", S::wahl, 0, 1, 0, 0, "", "Röhre|FET|Diode|Übertrager|Band|Glanz", "Röhre: weich, viel gerade Obertöne. FET: kantiger, ungerade. Diode: früh und rau. Übertrager: Wärme unten. Band: runde Höhen. Glanz: nur neue Höhen." },
    { "Hörbar", S::wahl, 0, 1, 0, 0, "", "Ja|Nur für andere Module", "Nur für andere Module: Der Klang bleibt unberührt, aber andere Module können auf das gefärbte Signal hören (Labor, „Hört auf“)." } };
const S farbe[festeJeModul] {
    fest[rAn], fest[rArt], { "Mix", S::linear, 0, 100, 100, 0, "%", nullptr, "Wie viel von der Farbe dazukommt." }, leer, fest[rMakeup], fest[rWirk], leer, leer,
    { "Drive", S::linear, 0, 40, 0, 1, "dB", nullptr, "Wie heiß das Signal in das Bauteil geht. Links außen ist die Farbe ganz aus. Leise Stellen bleiben gleich laut." },
    { "Gerade Obertöne", S::linear, 0, 200, 100, 0, "%", nullptr, "Klingen voll und warm." },
    { "Ungerade Obertöne", S::linear, 0, 200, 100, 0, "%", nullptr, "Klingen dicht und kantig." },
    { "Mit der Regelung", S::linear, 0, 200, 0, 0, "%", nullptr, "Je mehr die Kompressoren davor wegnehmen, desto mehr Farbe. 100 %: 1 dB Drive je dB." },
    { "Höhenabfall", S::linear, 0, 12, 0, 1, "dB", nullptr, "Alte Geräte verlieren oben etwas. Ab Werk aus." },
    { "Übertrager", S::linear, 0, 200, 0, 0, "%", nullptr, "Sättigt nur den Bass, wie Eisen im Signalweg." },
    { "Bassverhalten", S::linear, -6, 6, 0, 1, "dB", nullptr, "Hebt oder senkt unter 70 Hz, wie ein Übertrager." },
    { "Rauschen", S::linear, -121, -40, -121, 0, "dBFS", nullptr, "Grundrauschen des Geräts. Ab Werk aus." }, leer,
    { "Arbeitspunkt", S::linear, -12, 12, 0, 1, "dB", nullptr, "0 dB: 0 VU ist ein Sinus mit −18 dBFS Spitze, genau wie in Level." },
    { "Höhen sauber ab", S::logNull, 1000, 20000, 0, 0, "Hz", nullptr, "Darüber entsteht kaum Verzerrung. Gegen harsche S und Becken." },
    leer, leer, leer, leer, leer };
const S stimme[festeJeModul] {
    fest[rAn], fest[rArt], fest[rMix], { "Stärke", S::linear, 0, 200, 100, 0, "%", nullptr, "Skaliert alles, was dieses Modul verändert." }, fest[rMakeup], leer, leer, leer, leer, leer, leer, leer, leer, leer,
    { "Atmer", S::wahl, 0, 1, 1, 0, "", "Gehen mit|Bleiben|Bleiben, S auch", "Bleiben: Während eines Atmers halten alle Kompressoren still, er wird also nicht lauter als vorher. Die Atmer kommen aus Level." },
    { "Plosive", S::linear, 0, 100, 0, 0, "%", nullptr, "Fängt den tiefen Stoß bei P und B ab, nur in diesem Moment." },
    { "Silben angleichen", S::linear, 0, 100, 0, 0, "%", nullptr, "Gleicht laute und leise Silben oder Töne aneinander an, höchstens 6 dB." },
    { "Ausdruck erhalten", S::linear, 0, 100, 30, 0, "%", nullptr, "So viel Unterschied bleibt stehen. 100 % lässt 6 dB in beide Richtungen frei." },
    leer, leer, leer, leer, leer, leer };
const S eq[6] {
    { "Art", S::wahl, 0, 1, 0, 0, "", "Aus|Low-Cut|High-Cut|Low-Shelf|High-Shelf|Glocke|Notch|Bandpass|Neigung|Allpass", "" },
    { "Frequenz", S::logarithmisch, 10, 24000, 1000, 0, "Hz", nullptr, "" },
    { "Stärke", S::linear, -36, 36, 0, 1, "dB", nullptr, "" },
    { "Breite", S::logarithmisch, 0.1, 40, 0.71, 2, "Q", nullptr, "" },
    { "Flanke", S::wahl, 0, 1, 1, 0, "", "6 dB/Okt|12 dB/Okt|18 dB/Okt|24 dB/Okt|36 dB/Okt|48 dB/Okt|72 dB/Okt|96 dB/Okt|Brickwall", "" },
    { "Kanal", S::wahl, 0, 1, 0, 0, "", "Stereo|Mitte|Seite", "" } };

double ratioWert (double n)                      // slope: 0 = 1:1, 0.5 = 2:1, 1 = infinite, above = negative ratios
{
    if (n <= 0) return 0;
    if (n < 0.8) return 1 - 1 / (1 + 99 * std::pow (n / 0.8, 3.2));
    if (n < 0.82) return 1;
    return 1 + 1 / (50 * std::pow (0.3 / 50, std::min (1.0, (n - 0.82) / 0.18)));
}
double ratioNorm (double k)
{
    if (k <= 0) return 0;
    if (k < 0.9899) return 0.8 * std::pow ((1 / (1 - k) - 1) / 99, 1 / 3.2);
    if (k <= 1.001) return 0.81;
    return std::min (1.0, 0.82 + 0.18 * std::log (1 / (k - 1) / 50) / std::log (0.3 / 50));
}
std::string zahl (double v, int stellen)
{
    char t[40]; std::snprintf (t, sizeof t, "%.*f", stellen, std::abs (v)); const bool null = std::strtod (t, nullptr) == 0;
    for (auto* p = t; *p; ++p) if (*p == '.') *p = ',';
    return (v < 0 && ! null ? "−" : "") + std::string (t);
}
std::string kurz (double v, int stellen) { auto t = zahl (v, stellen); if (t.find (',') != std::string::npos) { while (t.back() == '0') t.pop_back(); if (t.back() == ',') t.pop_back(); } return t; }
}

double Skala::wert (double n) const
{
    n = std::clamp (n, 0.0, 1.0);
    switch (form)
    {
        case linear: { const double v = lo + (hi - lo) * n; return std::abs (v) < (hi - lo) * 1e-7 ? 0 : v; }
        case logarithmisch: return n >= 1 ? hi : lo * std::pow (hi / lo, n);
        case logNull: return n < 0.0005 ? 0 : lo * std::pow (hi / lo, n);
        case wahl: return std::min (std::round (n * (wahlPlaetze - 1)), (double) anzahl() - 1);
        case ratio: return ratioWert (n);
        case hoerpunkt: return n < 0.01 ? -1 : 100 * std::clamp ((n - 0.02) / 0.98, 0.0, 1.0);
    }
    return 0;
}
double Skala::norm (double v) const
{
    switch (form)
    {
        case linear: return std::clamp ((v - lo) / (hi - lo), 0.0, 1.0);
        case logarithmisch: return std::clamp (std::log (std::max (v, lo) / lo) / std::log (hi / lo), 0.0, 1.0);
        case logNull: return v <= 0 ? 0 : std::clamp (std::log (std::max (v, lo) / lo) / std::log (hi / lo), 0.0005, 1.0);
        case wahl: return std::clamp (v, 0.0, (double) anzahl() - 1) / (wahlPlaetze - 1);
        case ratio: return ratioNorm (v);
        case hoerpunkt: return v < 0 ? 0 : 0.02 + 0.98 * std::clamp (v / 100, 0.0, 1.0);
    }
    return 0;
}
int Skala::anzahl() const { int n = 1; if (wahlen) for (auto* p = wahlen; *p; ++p) n += *p == '|'; return n; }
std::string Skala::wahltext (int i) const
{
    const char* p = wahlen; if (p == nullptr) return {};
    for (; i > 0 && *p; ++p) i -= *p == '|';
    const char* e = p; while (*e && *e != '|') ++e;
    return { p, e };
}
std::string Skala::text (double v) const
{
    if (form == wahl) return wahltext ((int) v);
    if (form == hoerpunkt && v < 0) return this == &fest[rHoerpunkt] ? "wie Verhalten" : "wie Kopplung";
    if (form == ratio)
    {
        if (v <= 0) return "1:1";
        if (std::abs (v - 1) < 1e-3) return "∞:1";
        const double r = 1 / (1 - v); return (r < 0 ? "−" : "") + kurz (std::abs (r), std::abs (r) < 10 ? 2 : 1) + ":1";
    }
    if (form == logNull && v <= 0 && this != &neu[zPlosivHz - zEqEnde]) return std::string (einheit) == "Hz" ? "aus" : "0 ms";
    if (this == &zus[zMidiNote]) { if (v < -0.5) return "alle"; static const char* t[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; const int m = (int) std::lround (v); return t[m % 12] + std::to_string (m / 12 - 2); }
    if (this == &neu[0] && v <= -100.5) return "aus";
    if (this == &neu[zPlosivHz - zEqEnde] && v <= 0) return "auto";
    if (this == &zus[zRauschen] && v < -120.5) return "aus";
    if (this == &farbe[fRauschen] && v < -120.5) return "aus";
    const std::string e = einheit;
    if (e == "Hz") { if (hi == 22000 && v > 21900) return "aus"; return v >= 1000 ? zahl (v / 1000, v < 10000 ? 2 : 1) + " kHz" : zahl (v, v < 100 ? 1 : 0) + " Hz"; }
    if (e == "ms") return v <= 0 ? "0 ms" : v >= 999.5 ? zahl (v / 1000, 2) + " s" : zahl (v, v < 0.0995 ? 3 : v < 9.995 ? 2 : v < 99.95 ? 1 : 0) + " ms";
    return zahl (v, stellen) + (e.empty() ? "" : " " + e);
}
bool Skala::lies (const std::string& roh, double& w) const
{
    std::string t; for (char c : roh) if (c != ' ') t += (char) (c == ',' ? '.' : std::tolower ((unsigned char) c));
    for (size_t p; (p = t.find ("\xe2\x88\x92")) != std::string::npos;) t.replace (p, 3, "-");
    if (t.empty()) return false;
    const auto hat = [&] (const char* s) { return t.find (s) != std::string::npos; };
    if (form == wahl) { for (int i = 0; i < anzahl(); ++i) { std::string a; for (char c : wahltext (i)) if (c != ' ') a += (char) std::tolower ((unsigned char) c); if (a == t) { w = i; return true; } } }
    if (form == hoerpunkt && t.rfind ("wie", 0) == 0) { w = -1; return true; }
    if (hat ("aus") || hat ("off") || (this == &neu[zPlosivHz - zEqEnde] && hat ("auto"))) { w = form == logarithmisch ? hi : form == ratio ? 0 : lo > 0 && form == logNull ? 0 : lo; return true; }
    if (form == ratio && (hat ("inf") || hat ("\xe2\x88\x9e"))) { w = 1; return true; }
    if (this == &zus[zMidiNote])
    {
        if (t.rfind ("all", 0) == 0) { w = -1; return true; }
        if (t[0] >= 'a' && t[0] <= 'g' && t.size() >= 2) { static const int ton[] = { 9, 11, 0, 2, 4, 5, 7 }; int m = ton[t[0] - 'a']; size_t i = 1; if (t[i] == '#') { ++m; ++i; } w = std::clamp (m + 12.0 * (std::strtol (t.c_str() + i, nullptr, 10) + 2), 0.0, 127.0); return true; }
    }
    const std::string e = einheit;
    if (e == "Hz" && t[0] >= 'a' && t[0] <= 'g' && t.size() >= 2)              // A4, C#3, eb1
    {
        static const int ton[] = { 9, 11, 0, 2, 4, 5, 7 }; int m = ton[t[0] - 'a']; size_t i = 1;
        if (t[i] == '#') { ++m; ++i; } else if (t[i] == 'b' && i + 1 < t.size()) { --m; ++i; }
        char* ende = nullptr; const long o = std::strtol (t.c_str() + i, &ende, 10);
        if (ende != t.c_str() + i) { w = 440 * std::pow (2.0, (m - 9) / 12.0 + (double) (o - 4)); w = std::clamp (w, lo, hi); return true; }
    }
    char* ende = nullptr; double v = std::strtod (t.c_str(), &ende);
    if (ende == t.c_str()) return false;
    const std::string rest = ende;
    if (form == ratio) { if (rest.rfind ("%", 0) == 0) v = 1 / std::max (1e-9, 1 - v / 100); w = std::abs (v) < 1e-9 ? 1 : v > 0 && v < 1 ? 0 : 1 - 1 / v; w = std::clamp (w, 0.0, 1 + 1 / 0.3); return true; }
    if (rest.rfind ("x", 0) == 0 && e == "dB") v = 20 * std::log10 (std::max (1e-6, v));
    else if (rest.rfind ("x", 0) == 0 && e == "%") v *= 100;
    else if (rest.rfind ("k", 0) == 0) v *= 1000;
    else if (e == "ms" && rest.rfind ("s", 0) == 0) v *= 1000;
    else if (rest.rfind ("%", 0) == 0 && e != "%" && form == linear) v = lo + (hi - lo) * v / 100;
    w = form == logNull && v <= 0 ? 0 : form == hoerpunkt ? std::clamp (v, -1.0, 100.0) : form == wahl ? std::clamp (v, 0.0, (double) anzahl() - 1) : std::clamp (v, lo, hi);
    return true;
}

const Skala& festeSkala (int art, int f) { return f < 0 || f >= festeJeModul ? leer : art == artStimme ? stimme[f] : art == artFaerbung ? farbe[f] : art == artKompressor || f <= rArt ? fest[f] : leer; }
const Skala& zusatzSkala (int z) { return z < zEq ? zus[z] : z < zEqEnde ? eq[(z - zEq) % 6] : neu[z - zEqEnde]; }
const Skala& globalSkala (int g) { return global[g]; }
bool globalBenutzt (int g) { return g == gEin || g == gAus || g == gBypass || g == gVorausschau || g == gStaerke || g == gMix || g == gOversampling || g == gBalance || g == gBetrieb || g == gBudget || g == gWeichheit; }
bool festBenutzt (int art, int f) { return f <= rArt || (art == artKompressor && f < rPunch) || (art == artStimme && (f == rStaerke || f == rMakeup || (f >= sAtmer && f <= sBewegung))) || (art == artFaerbung && f != rStaerke && f != rLow && f != rHigh && f != fToleranz && f <= fSauber); }
double notenSchlaege (int w) { return notenWert[std::clamp (w, 0, (int) std::size (notenWert) - 1)]; }

ModulWerte::ModulWerte (int art)
{
    for (int i = 0; i < festeJeModul; ++i) f[(size_t) i] = art == artStimme ? stimme[i].start : art == artFaerbung ? farbe[i].start : fest[i].start;
    f[rArt] = art;
    for (int i = 0; i < zEnde; ++i) z[(size_t) i] = zusatzSkala (i).start;
    static const double hz[eqBaender] = { 40, 100, 250, 600, 1500, 3500, 7000, 14000 };
    for (int b = 0; b < eqBaender; ++b) z[(size_t) (zEq + b * 6 + eHz)] = hz[b];
}

// ---------------------------------------------------------------- behaviours
namespace
{
struct V { int erkennung; double hoer; double w[14]; const char* satz; };
constexpr int teile[14] { zFenster, zSpitzenanteil, zZweiWege, zGewicht, zRelease2, zKneeForm, zRatioEnde, zAttackForm, zReleaseForm, zTempoGr, zGlaettung, zGedaechtnis, zStufen, zMaterial };
// own tuning, made for this plugin. Start values, to be judged by ear.
const V tabelle[vAnzahl] {
    //            window peak two  weight rel2 knee end  attF relF tempo smooth mem stages mat
    { 2,   0, {   10,   0,  0,   0,   40,   0,   0,   0,   0,    0,   0,   0,  1,   0 }, "Rechnet genau, was eingestellt ist. Fällt nicht auf." },
    { 2,   0, {    8,  30,  0,   0,   40,   2,   0,   0,   0,   15,   5,  20,  1,  40 }, "Passt sich an. Ein guter Anfang, wenn unklar ist, was die Spur braucht." },
    { 2,   0, {   30,   0,  0,   0,   40,   2,   0,   2,   2,    0,  40,  35,  1,  20 }, "Gleitet statt zu greifen. Für Flächen, Streicher, Background." },
    { 1,   0, {    5,   0,  0,   0,   40,   0,   0,   2,   0,   40,   0,   0,  1,  25 }, "Lässt den Anschlag durch und greift dann zu. Für Drums, Bass, gezupfte Gitarre." },
    { 2,  70, {   20,   0,  0,   0,   40,   3, 0.80,  0,   0,  -20,  15,  60,  1,   0 }, "Weich wie eine Lampe, die Ratio wächst mit. Für Gesang und Bass." },
    { 3, 100, {   10,   0,  0,   0,   40,   3, 0.90,  0,   0,    0,  10,  70,  2,   0 }, "Träge und rund, greift bei viel Pegel immer fester. Für Busse und Gesang." },
    { 2, 100, {    5,  20,  0,   0,   40,   0,   0,   0,   0,   30,   0,   0,  1,  15 }, "Hört hinter sich selbst, lebendig und leicht rau. Für fast alles mit Rhythmus." },
    { 3,  60, {   10,   0,  0,   0,   40,   2,   0,   0,   0,  -30,  10, 100,  2,   0 }, "Löst erst schnell, dann langsam, je länger es laut war. Für Gesang." },
    { 2,   0, {   15,   0,  1, -10,   45,   2,   0,   0,   0,   10,  10,  25,  1,  50 }, "Ein Weg hält die Lautstärke, einer fängt Spitzen. Für Gesang und Rap." },
    { 2,   0, {   50,   0,  1, -20,   60,   2,   0,   0,   0,    0,  25,  40,  2,  30 }, "Bewegt sich so wenig wie möglich. Für Summe und Stems." },
    { 2, 100, {   10,  20,  0,   0,   40,   0,   0,   0,   0,    0,   0,  60,  1,   0 }, "Verbindet mehrere Spuren zu einer Bewegung. Für Drum-Bus und Musik-Bus." },
    { 1,   0, {    5,   0,  0,   0,   40,   1,   0,   0,   3,    0,   0,   0,  0,   0 }, "Deutlich hörbar: erst unten bleiben, dann hochziehen." },
    { 0,  -1, {}, "Alle Einzelwerte in der Ansicht „Labor“." } };
}
bool gehoertZumVerhalten (int z) { return std::find (std::begin (teile), std::end (teile), z) != std::end (teile); }
void verhaltenEinsetzen (int v, ModulWerte& m)
{
    if (v < 0 || v >= vEigen) { if (m.f[rErkennung] == 0) m.f[rErkennung] = 2; if (m.f[rHoerpunkt] < 0) m.f[rHoerpunkt] = 0; return; }
    const auto& t = tabelle[v];
    if (m.f[rErkennung] == 0) m.f[rErkennung] = t.erkennung;
    if (m.f[rHoerpunkt] < 0) m.f[rHoerpunkt] = t.hoer;
    for (int i = 0; i < 14; ++i) m.z[(size_t) teile[i]] = t.w[i];
}
const char* verhaltenSatz (int v) { return tabelle[std::clamp (v, 0, vAnzahl - 1)].satz; }
}
