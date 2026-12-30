#pragma once
#include "Kette.h"
#include "messkern/Rechnen.h"
#include <memory>

// The dynamics map: what the song is at the input of the plugin, millisecond by millisecond, and everything that follows from it.
// Pure C++. The recorder runs on the audio thread, everything else on a thread of its own.
namespace Dyn
{
constexpr int kBaender = 24, kSchritt = 5, tonSchritt = 20;                // bands every 5 ms (measured every 10), pitch every 20 ms
constexpr std::int16_t ungehoert = -32768;                                 // levels are stored in 0.01 dB
double bandMitte (int band);                                               // Hz
double kGewicht (double hz);                                               // K weighting in dB

struct Bereich { double von = 0, bis = 0; };                               // seconds

struct Karte
{
    int ms = 0;
    std::vector<std::int16_t> spitze[2], eff[2];                           // peak and RMS per ms
    std::vector<std::uint8_t> mittel[2];                                   // mean below the RMS, in 0.05 dB: tells how the values are spread inside the ms
    std::vector<std::uint8_t> band;                                        // 0 = nothing, otherwise dB = v / 2 - 128
    std::vector<std::uint16_t> ton;                                        // Hz * 10, 0 = no clear note
    // taken over from Level when it was learned
    double erlaubt = 0, rauschen = -200, zielPegel = -18; bool ausLevel = false; std::vector<Bereich> pausen, atmer, sLaute; std::vector<std::pair<double, int>> teile;
    std::vector<std::int16_t> levelPegel;                                  // 100 per second, to notice what Level changes later

    bool gehoert (int i) const { return i >= 0 && i < ms && eff[0][(size_t) i] != ungehoert; }
    double anteil() const;                                                 // how much of it has been heard
    double pegel (int i) const { return 0.01 * std::max (eff[0][(size_t) i], eff[1][(size_t) i]); }
    double hoechste (int i) const { return 0.01 * std::max (spitze[0][(size_t) i], spitze[1][(size_t) i]); }
    void laenge (int neueMs);
};

void runde (Karte&);                                                       // to what the project stores, so that nothing changes after saving and loading
void verschiebe (Karte&, int ms);
struct Anschlag { int ms = 0; double spitze = -200, danach = -200, anstieg = 0; };       // time, peak, level 50 to 150 ms later, rise time
struct Analyse                                                             // everything that can be read off the map once
{
    double laut = -200, leise = -200, schwankung = 0, langsam = 0;         // dBFS of the sounding parts, 90 % and 10 %; slow part of it (over 0.4 s)
    double tiefsterTon = 0, abstand = 0, abstandKurz = 0, anstieg = 0, ausklang = 0, dichte = 0;      // Hz, s, s, ms, ms, 0..1 how compressed it already is
    double schlagLaut = -200, schlagLeise = -200;                          // peaks of the hits, 90 % and 10 %, without crosstalk
    double bassAnteil = 0; std::vector<Anschlag> anschlaege; std::vector<Bereich> vibrato; std::vector<char> klingt;   // per 100 ms
};
Analyse analysiere (const Karte&);

// ---------------------------------------------------------------- recorder, audio thread
class Schreiber
{
public:
    static constexpr int blockMs = 60000, bloecke = 120;
    ~Schreiber();
    void bereite (double rate);
    void sorge (int vonMs);                                                // provides memory around a place; the audio thread does it itself only in an export
    void rechne (const double* l, const double* r, int n, std::int64_t pos) noexcept;     // song position in samples
    bool uebertrage (Karte&, double* unterschied);                         // message thread, only while nothing is recorded: new things go into the map. false = nothing new
    int letzteMs() const noexcept { return zuletzt.load (std::memory_order_relaxed); }
    double jetzt() const noexcept { return pegelJetzt; }                   // RMS of the last full ms in dB, audio thread
    int jetztMs() const noexcept { return msJetzt; }
    bool neuesDa() const noexcept { return neu.load(); }
private:
    struct Block { std::atomic<std::int16_t> p[2][blockMs], e[2][blockMs]; std::atomic<std::uint8_t> m[2][blockMs], b[blockMs / kSchritt * kBaender]; std::atomic<std::uint16_t> t[blockMs / tonSchritt]; Block(); };
    std::atomic<Block*> block[bloecke] {};
    void fertig() noexcept; void spektrum (int ms) noexcept; void tonhoehe (int ms) noexcept;
    double fs = 48000; std::int64_t naechste = -1; int msJetzt = -1, gezaehlt = 0, soll = 48; double sp[2] {}, en[2] {}, ab[2] {}, pegelJetzt = -200;
    int fftN = 1024; std::unique_ptr<Mess::Fft> fft; std::vector<double> ring, re, im, fenster; int rp = 0; int grenze[kBaender + 1] {}; double eich = 1;
    Biquad tief[2]; Biquad::Speicher tz[2]; int teiler = 8, tn = 0, tp = 0; static constexpr int tonN = 512; std::vector<float> tonRing; std::vector<double> yinD;
    std::atomic<int> zuletzt { -1 }; std::atomic<bool> neu { false };
};

// ---------------------------------------------------------------- calculating ahead
struct Vorschau
{
    int ms = 0; std::vector<float> gr, grM[module], aus, ausSp; bool ungefaehr = false; KettenWerte werte; double tempo = 120;   // dB per ms: sum, every module without "Stärke", RMS and peak of the result
    double schnitt (int modul, const Karte&, const Analyse&) const;                        // average reduction where the track sounds, module -1 = sum
};
bool hoertGefiltert (const ModulWerte&);                                   // the detector does not hear the plain signal: calculated from the 24 bands, only about right
struct Auftrag { bool beste = false; double voraus = 0; const std::atomic<bool>* abbruch = nullptr; int von = 0, bis = 1 << 30; };        // ms
bool rechneVoraus (const Karte&, const Analyse&, const KettenWerte&, double tempo, const Auftrag&, Vorschau&);
std::vector<float> silbenKurve (const Karte&, const ModulWerte&);           // dB per ms, looks both ways
bool kannBesteKurve (const ModulWerte&);                                   // character stays character

// What the plugin needs while playing
bool gleicheRegelung (const KettenWerte&, const KettenWerte&);              // the same movement: only strength, makeup and mix of the last module may differ
struct Gelerntes { bool passt = false; double tempo = 120; int ms = 0; std::vector<float> kurve[module]; bool da[module] {}; KettenWerte werte; int betrieb = 0; std::vector<std::int16_t> pegel; std::vector<std::uint16_t> ton; std::vector<char> vibrato, laute; double grundton = 0; };     // laute: per 10 ms, 1 = breath, 2 = S

// ---------------------------------------------------------------- judging
struct Messwerte { double punch = 0, crest = 0, psr = 0, lra = 0, laut = -200; };
struct Warnung { int nr = 0; std::string text; double sek = -1; int modul = -1, wert = -1; double vorschlag = 0; std::string knopf; };     // wert: fixed place, +1000 = extra value, -1 = no button
struct Eingriff { double sek = 0, db = 0; };
struct Urteil { Messwerte vor, nach; std::vector<Warnung> warnungen; std::vector<Eingriff> staerkste; std::string satz[module]; double schwankungNach = 0, summe = 0; };
Messwerte messe (const Karte&, const Analyse&, const std::vector<float>* rms, const std::vector<float>* spitze);
struct Umstand { double fenster = 6, budget = 10, tempo = 120; bool gemisch = false; std::vector<Bereich> gewollt; double levelFahrt = 0; };       // gemisch: bus, loop, master
Urteil urteile (const Karte&, const Analyse&, const Vorschau&, const Umstand&);

// ---------------------------------------------------------------- suggesting
struct Vorschlagszeile { std::string titel, grund; ModulWerte werte; bool nehmen = true; };
struct Vorschlag { std::vector<Vorschlagszeile> zeilen; std::string kopf; bool nichts = false; };
struct Klangart { const char* id; const char* name; int schnell, dicht; double fenster, attackMin, attackMax, relMin, relMax; bool gemisch; double kleber; bool schlag = false; };   // instrument groups
const std::vector<Klangart>& klangarten();
Vorschlag schlageVor (const Karte&, const Analyse&, const Klangart&, Umstand, const std::atomic<bool>* abbruch = nullptr);
double schwelleFuer (const Karte&, const Analyse&, KettenWerte, int modul, double zielDb, double tempo, const std::atomic<bool>* abbruch = nullptr);   // threshold that takes so much on average

// ---------------------------------------------------------------- project
std::vector<std::uint8_t> packe (const Karte&);                            // not compressed yet, but easy to compress
bool entpacke (const std::uint8_t*, size_t, Karte&);
}
