#pragma once
#include "Rechnen.h"
#include <array>
#include <map>
#include <memory>
#include <mutex>
#include <string>

// The measuring core of Spatzelino Messen. It gets the sound in pieces, on a worker thread (in an
// export: on the audio thread). Everything is guarded by one mutex; the live audio thread never sees it.
namespace Mess
{
constexpr int spalten = 672;                           // log columns: 48 per octave, 10 Hz .. 164 kHz, A4 lies exactly on one
constexpr int proBand = 6, baender = spalten / proBand;// song map: 1/8 octave
constexpr int terzen = 34;                             // third octaves 16 Hz .. 31.5 kHz (IEC 61260, base 10)
inline double spalteHz (double c) noexcept { return 440.0 * std::pow (2.0, (c - 262) / 48.0); }
inline double hzSpalte (double hz) noexcept { return 262 + 48 * std::log2 (std::max (hz, 1e-3) / 440.0); }
inline double bandHz (double b) noexcept { return spalteHz ((b + 0.5) * proBand - 0.5); }
inline double terzHz (int t) noexcept { return std::pow (10.0, (t - 18 + 30) / 10.0); }             // t = 18 -> 1000 Hz

struct Stueck                                          // a piece of sound with its place in the song
{
    static constexpr int maxLaenge = 256;
    int n = 0; std::int64_t pos = 0; bool laeuft = false, anfang = false;
    double bpm = 0, ppq = -1; int takt = 4, nenner = 4;
    float x[2][maxLaenge];
};

struct Kurz                                            // 100 ms, only the levels
{
    float k = 0, q[2] {}, lr = 0, tp[2] {}, sp[2] {};  // K-weighted energy, mean squares, mean product, peaks (linear)
    std::uint16_t clips = 0; bool da = false;
};
struct Zelle : Kurz                                    // 100 ms of the song map
{
    float hz = 0, sicher = 0;                          // pitch
    std::int8_t phase[8] {};                           // correlation of eight ranges, -100 .. 100
    std::uint8_t band[baender] {};                     // energy of both channels, 0.5 dB steps: v / 2 - 127.5, 0 = nothing
    std::uint8_t seite[baender] {};                    // energy of the side signal, the same way
    std::uint8_t links[baender] {};                    // energy of the left channel, the same way
    std::uint8_t chroma[12] {};
    float bpm = 0;
};
inline float bandDb (std::uint8_t v) noexcept { return v == 0 ? -200.0f : v * 0.5f - 127.5f; }
inline std::uint8_t dbBand (double db) noexcept { return db <= -127 ? 0 : (std::uint8_t) std::clamp ((int) std::lround ((db + 127.5) * 2), 1, 255); }

struct Welle { std::int16_t tief = 0, hoch = 0; std::uint8_t farbe[3] {}; bool da = false; };        // 10 ms: lowest, highest sample, energy low/mid/high
struct Anschlag { double t = 0; float db = -200, hz = 0, ppq = -1, bpm = 0, ausklang = 0; };         // t in s of the song, ppq = place in quarters
enum class Fehler { clip, knackser, aussetzer, gleichspannung, ungueltig, spitze };
struct Ereignis { Fehler art; double t; float wert; };

struct Werte                                           // numbers of a section or of everything
{
    double sekunden = 0, aktiv = 0;
    double i = nichts, lra = 0, mMax = nichts, sMax = nichts, lraTief = nichts, lraHoch = nichts;
    double tp[2] { nichts, nichts }, sp[2] { nichts, nichts }, rms[2] { nichts, nichts }, rmsLaut = nichts;
    double plr = 0, dr = 0, crest = 0, drK[2] { 0, 0 }, rmsBeide = nichts, psrMin = 0, korrelation = 1, balance = 0, monoVerlust = 0, breite = 0;
    std::int64_t clips = 0; double tpBei = -1, spBei = -1, mMaxBei = -1, sMaxBei = -1;
    double spitze() const { return std::max (tp[0], tp[1]); }
};

// picture of the frequencies, average over a section: energy per band, relative to the loudness
struct Klangbild
{
    bool da = false; double lufs = nichts;
    std::array<float, baender> mittel, tief, hoch, breite;                                           // dB (10 % .. 90 % of the time), width 0..1
};

class Spektrum                                         // three transforms: long for the bass, short for the treble
{
public:
    struct Bild { std::array<double, spalten> ll {}, rr {}, lr {}; };                                // display: power of a tone, sine at full scale = 1
    void vorbereiten (double rate, int stufe, bool einzeln);                                         // stufe 0..3
    // hands over finished ranges of columns
    template <typename F> void rechne (const float* l, const float* r, int n, F&& fertig);
    void leer();
    struct Teil { std::unique_ptr<Fft> fft; std::vector<double> fenster, re, im; std::vector<float> ringL, ringR; int pos = 0, bis = 0, schritt = 0, von = 0, bisSp = 0; double skala = 1, dichte = 1; std::vector<double> pl, pr, px; int ab = 0, ende = 0; std::array<double, spalten> cl {}, cr {}, cx {}; };
    std::vector<Teil> teile;
    double rate = 48000; int stufe = 1; bool einzeln = false;
    void holeSpalten (Teil&, Bild&) const;
    double energie (const Teil&, const std::vector<double>& p, double von, double bis) const;        // true energy between two frequencies
private:
    void transformiere (Teil&);
};

struct Vorgabe                                         // what the window asks for
{
    int stufe = 1; bool einzeln = false;               // resolution
    double mittelung = 1.0;                            // s, <= 0 = everything since reset
    double tpGrenze = -1; bool beimStartNeu = false, haelt = false; double stimmtonA = 440;
};

class Messwerk
{
public:
    Messwerk() { vorbereiten (48000); }
    void vorbereiten (double rate);
    void setze (const Vorgabe&);
    void verarbeite (const Stueck&);
    void ruecksetzen();                                // since reset
    void vergissSong();                                // the song map
    std::mutex schloss;                                // hold it for everything below

    double rate = 48000; Vorgabe v;
    // now
    double m = nichts, s = nichts, mitte300[2] { 0, 0 }, rms600[2] { 0, 0 }, vu[2] { 0, 0 }, ppm1[2] { 0, 0 }, ppm2[2] { 0, 0 }, spitzeJetzt[2] { 0, 0 }, tpJetzt[2] { 0, 0 };
    double korr = 1, psr = 0, gleich[2] { 0, 0 };
    std::int64_t position = 0; bool laeuft = false; double bpm = 0, ppq = -1; int takt = 4, nenner = 4; std::int64_t verloren = 0;
    std::uint32_t bitsBenutzt = 0; bool ueberVoll = false;
    std::int64_t digitalStill = 0;                     // samples of exact zeros at the moment
    // spectra
    Spektrum::Bild live, summe, halt; double summenGewicht = 0; std::array<double, terzen> terz {}, terzMax {};
    std::array<float, spalten> ruhe {};                // quietest spectrum, for noise and hum
    std::uint32_t bildNr = 0; bool wirdGezeigt = true, nurPegel = false;       // nurPegel: only levels and loudness, about ten times faster
    // memories
    std::vector<Kurz> strom;                           // since reset, one after the other
    std::vector<Zelle> song;                           // by position
    std::vector<Welle> wellen;                         // by position, 100 per second
    std::vector<Anschlag> anschlaege;
    std::vector<Ereignis> ereignisse;
    std::vector<float> rohL, rohR; std::int64_t rohPos = 0;                                          // ring of samples, rohPos = number written so far
    static constexpr int rohLaenge = 1 << 18;
    std::array<double, 2> stimmung { 0, 0 };           // vector sum of the deviations from equal temperament
    Grundton ton; int stand = 0;

    int zelleJetzt() const noexcept { return (int) (position / zellenLaenge()); }
    double zellenLaenge() const noexcept { return rate / 10; }
    void hoere (float* l, float* r, int n) const;      // the newest n samples

private:
    void zelleFertig(); void welleFertig(); void sucheAnschlag (double fluss); void tonhoehe();
    void neuerOrt(); void melde (Fehler, double t, float w);
    Bq k1[2], k2[2], wt[2], wh[2]; TruePeak tpr[2];
    Kurz akt; double sk = 0, sq[2] {}, slr = 0; int gezaehlt = 0; std::int64_t erwartet = -1, zelleNr = -1; int soll = 4800;
    std::int64_t zeitSamples = 0;                      // samples since the last jump
    int wGez = 0, wSoll = 480; std::int64_t wNr = -1; float wMin = 0, wMax = 0; double wE[3] {};
    float alt[2][3] {}; int clipLauf[2] {}, nullLauf = 0; std::int64_t knackSperre = 0; struct Knack { double lang = 0, kurz = 0, wert = 0, summe = 0, nah = 0; std::int64_t bei = -1; } knack[2];
    Spektrum fuerKarte, fuerBild; bool gleicheAufloesung = true;
    double kb[baender] {}, ks[baender] {}, kl[baender] {}, kp[8][3] {}; double kGew[baender] {}, kgP[8] {}, chromaSumme[12] {};
    std::vector<double> flussAlt; std::array<double, 64> flussReihe {}; int flussPos = 0; std::int64_t letzterAnschlag = -1000000;
    std::vector<float> puffer; 
    std::array<double, 30> tpReihe {}; int tpReihePos = 0;
    double dc[2] {}, korrS[3] {}; bool liefVorher = false, zelleVoll = false;
    std::int64_t rohPosJetzt = 0, posJetzt = 0, stueckPos = 0; double lautestes = nichts; double vorNull = 0;
    Spektrum::Bild zwischen; std::uint32_t bildZaehler = 0; std::array<float, spalten> ruheLauf {};
    void noten (const Spektrum::Teil&);
};

// Evaluations. Cells are read in place, so hold the mutex.
Werte werteAus (const std::vector<Kurz>&, size_t von, size_t bis);
Werte werteAus (const std::vector<Zelle>&, size_t von, size_t bis);
template <class Z> std::vector<float> verlauf (const std::vector<Z>&, size_t von, size_t bis, int zellen);      // loudness over 4 or 30 cells
Klangbild klangbild (const std::vector<Zelle>&, size_t von, size_t bis);
}
