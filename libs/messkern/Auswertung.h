#pragma once
#include "Messwerk.h"

// Everything that is worked out from the measured data: key, tempo, mix check, comparisons.
namespace Mess
{
// where the sound of the song ends: played silence behind it must not count for RMS, crest and DR
inline size_t songEnde (const std::vector<Zelle>& z) { size_t n = z.size(); while (n > 0 && z[n - 1].q[0] + z[n - 1].q[1] < 1e-12f) --n; return n; }
struct Tonart { int grundton = 0; bool moll = false; double anteil = 0; };                           // anteil: 0..1
std::vector<Tonart> tonarten (const std::array<double, 12>& chroma);                                 // best first
std::array<double, 12> chroma (const std::vector<Zelle>&, size_t von, size_t bis);
std::string tonartName (const Tonart&), notenName (double hz, double a, double* cent = nullptr), camelot (const Tonart&);
struct Tempo { double bpm = 0, sicher = 0, zweites = 0; };
Tempo tempo (const std::vector<Anschlag>&, double von, double bis);

struct Grenze { double hz = 0; bool steil = false, hart = false; };                                   // highest frequency with content, steil = cut off by a filter, hart = as abruptly as only MP3 and AAC do it
Grenze grenzfrequenz (const std::array<double, spalten>& leistung, double rate);
struct Inhalt
{
    double anteil[5] { nichts, nichts, nichts, nichts, nichts };                                      // bass, mids, treble, below 20 Hz, above 20 kHz: dB of the whole energy
    Grenze grenze; double hochgerechnetVon = 0; int kbit = 0;                                         // suspected: old sample rate, bit rate of a lossy file (0 = no suspicion)
    double stillAnfang = 0, stillEnde = 0; std::vector<std::pair<double, double>> pausen;             // s; place and length
};
Inhalt inhalt (const std::vector<Zelle>&, const std::vector<Welle>&, const std::array<double, spalten>& leistung, double rate);

struct Dienst { const char* name; double ziel, spitze; bool lauter; const char* stand; };
const std::vector<Dienst>& dienste();
struct Wiedergabe { double aenderung, lufs, spitze; bool begrenzt; };
Wiedergabe beimDienst (const Dienst&, double lufs, double spitze);

struct Vergleich { double prozent = 0; std::array<float, baender> unterschied {}; };                 // own minus reference, equally loud
Vergleich vergleiche (const Klangbild& ich, const Klangbild& ziel);
Klangbild mische (const std::vector<Klangbild>&);                                                     // several references -> one target range

struct Hinweis { int gewicht = 0; std::string titel, text, rat; double t = -1; int art = 0; double von = 0, bis = 0; };       // art says how to look for the track behind it
                                          // gewicht 3 = important, 2 = worth a look, 1 = note, 0 = fine
struct PruefDaten
{
    Werte w; Klangbild bild; const Klangbild* ziel = nullptr; Werte zielWerte; bool summe = true, fertig = false;       // fertig = a master, not a mix
    double lufsZiel = 0, tpGrenze = -1; std::vector<Ereignis> ereignisse; double gleichspannung = 0; double brummen = 0, brummDb = 0, rauschen = nichts;
    std::array<double, 8> phase {}; double stillAnfang = 0, stillEnde = 0; int bits = 0; double rate = 0;
};
std::vector<Hinweis> pruefe (const PruefDaten&);
// Which track is behind a problem of the master? 1 range of frequencies, 2 peak, 3 clip, 4 click, 5 drop-out, 6 side signal, 7 side signal in the bass, 8 one-sided, 9 DC
struct Spurdatei { std::string name; const std::vector<Zelle>* song; const std::vector<Ereignis>* ereignisse; double gleich; double db = 0; };       // db = way into the mix
std::string verursacher (const Hinweis&, const std::vector<Spurdatei>&);
void sucheBrummen (const std::array<float, spalten>& ruhe, double laut, double& hz, double& ueber);     // laut = level of the music, dBFS

struct Verdeckung { double anteil = 0; std::array<float, baender> band {}; };                         // 0..1 of the common time
Verdeckung verdeckung (const std::vector<Zelle>& a, const std::vector<Zelle>& b, size_t von, size_t bis);
struct Zeile { double von, bis, wert; };                                                              // wert 0..1
std::vector<Zeile> verstaendlich (const std::vector<Zelle>& stimme, const std::vector<std::vector<Zelle>>& andere);
struct Versatz { double samples = 0, staerke = 0; bool gedreht = false; };
Versatz versatz (const std::vector<float>& a, const std::vector<float>& b, int hoechstens);

struct Schlagvergleich { double ms = 0, streuung = 0, cent = 0, db = 0; int gemeinsam = 0, nurA = 0, nurB = 0; std::vector<std::pair<double, double>> einzeln; };
Schlagvergleich vergleicheSchlaege (const std::vector<Anschlag>& a, const std::vector<Anschlag>& b, double fenster = 0.06);
struct Raster { double ms = 0, streuung = 0; int anzahl = 0; std::vector<std::pair<double, double>> einzeln; };       // against the grid of the song
Raster gegenRaster (const std::vector<Anschlag>&, int proViertel);
struct Naht { double t; float pegel, klang; double cent; };
std::vector<Naht> naehte (const std::vector<Zelle>&);
struct Ausklang { double rt60 = 0; int stellen = 0; };
Ausklang ausklang (const std::vector<Welle>&);
struct Klirr { double hz = 0, db = nichts, thd = 0, thdn = 0, fremd = nichts, fremdHz = 0; std::array<double, 10> stufe {}; };
Klirr klirr (const float* x, int n, double rate);                                                     // n = power of two
}
