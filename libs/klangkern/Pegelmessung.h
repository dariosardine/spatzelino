#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Level measurement of Spatzelino Level. Plain C++, no JUCE, so that it can be tested alone.
// The audio thread writes 100 points per second, sorted by song position: a loop overwrites
// itself and never counts twice. The evaluation runs on another thread and never touches audio.
namespace Pegel
{
    constexpr int    proSekunde   = 100;
    constexpr int    proStueck    = 6000;    // one minute
    constexpr int    maxStuecke   = 180;     // three hours
    constexpr double stille       = -200.0;  // dB value for "nothing"

    inline double inDb (double linear) noexcept   { return linear > 1.0e-10 ? 20.0 * std::log10 (linear) : stille; }
    inline double energieDb (double q) noexcept   { return q > 1.0e-20 ? 10.0 * std::log10 (q) : stille; }
    inline double inFaktor (double db) noexcept   { return std::pow (10.0, db / 20.0); }

    enum class Messwert { rms, vu, spitze, lufsMomentan, lufsKurz, lufsGesamt };
    enum class Messart  { durchschnitt, anschlag, gemischt };

    struct Punkt                                 // 10 ms
    {
        std::atomic<float> quadrat[2], betrag[2]; // mean square and mean absolute value per channel
        std::atomic<float> spitze;                // highest sample of both channels, unfiltered
        std::atomic<float> k;                     // K-weighted mean square, sum of the channels
        std::atomic<float> hoch;                  // mean square above 5 kHz (S sounds)
        std::atomic<float> tief;                  // mean square below 200 Hz (closeness to the microphone)
        std::atomic<float> ton;                   // 0 noise .. 1 clear pitch, looks about 30 ms back
        std::atomic<float> hz;                    // pitch 30..500 Hz, 0 = none
        std::atomic<std::uint8_t> gueltig;
    };

    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;
        double operator() (double x) noexcept { const double y = b0 * x + s1; s1 = b1 * x - a1 * y + s2; s2 = b2 * x - a2 * y; return y; }
        void leer() noexcept { s1 = s2 = 0; }
        void entrauschen() noexcept { if (std::abs (s1) < 1e-30) s1 = 0; if (std::abs (s2) < 1e-30) s2 = 0; }
    };

    // Everything found while learning that is not tied to a song position
    struct Aufnahme { std::int64_t uebersteuert = 0; double gleichspannung = 0; int kanaele = 0; };

    class Lerner
    {
    public:
        struct Filter { bool lowCut = false; double lowCutHz = 80; double sLaute = 0; };   // sLaute 0..1

        ~Lerner();
        void vorbereiten (double abtastrate);                    // not while audio runs
        void starte (const Filter&, int kanaele, double abPosition, bool behalten = false);   // other thread; behalten = only a section is learned again
        void stoppe() noexcept { lernt.store (false); }
        bool laeuft() const noexcept { return lernt.load(); }
        void pflegeSpeicher();                                   // other thread, a few times per second
        void leere();

        // Audio thread. position = project position of the first sample.
        template <typename T> void verarbeite (const T* const* ein, int kanaele, int samples, std::int64_t position) noexcept;

        Punkt* punkt (int i) const noexcept
        {
            if (i < 0 || i >= proStueck * maxStuecke) return nullptr;
            auto* s = stuecke[(size_t) (i / proStueck)].load (std::memory_order_acquire);
            return s != nullptr ? s + i % proStueck : nullptr;
        }
        int ende() const noexcept { return letzter.load(); }     // index after the last point
        void skaliere (double g);                                // other thread, not while learning: as if the recording had been louder
        void setzeEnde (int e) noexcept { letzter.store (e); }
        Punkt* erzwinge (int i);                                 // other thread: creates the memory
        Aufnahme aufnahme() const noexcept;
        void setzeAufnahme (const Aufnahme&) noexcept;

    private:
        void neuerPunkt() noexcept;
        void setzeFilterZurueck() noexcept;
        std::array<std::atomic<Punkt*>, maxStuecke> stuecke {};
        std::atomic<bool> lernt { false };
        std::atomic<int> epoche { 0 }, letzter { 0 }, wunsch { 0 };
        std::atomic<std::int64_t> uebersteuert { 0 }, anzahl { 0 };
        std::atomic<double> summe[2] {};
        std::atomic<int> kanalzahl { 0 };
        double rate = 48000;
        Filter filter;

        // audio thread only
        int meineEpoche = -1;
        std::int64_t erwartet = -1, index = -1, grenze = 0;
        int gezaehlt = 0, sollLaenge = 0;
        double q[2] {}, b[2] {}, kq = 0, sp = 0, dc[2] {}, vorher[2] {};
        int gleich[2] {};
        Biquad tief[2], scharf[2], k1[2], k2[2], hp[2], lp[2], dezi1, dezi2;
        double hq = 0, tq = 0;
        std::array<float, 512> ring {}; int ringPos = 0, teiler = 11, teilZaehler = 0;
        void tonhoehe (float& staerke, float& hz) const noexcept;
        double sAnteil = 0; bool lowAn = false;
    };

    struct Vorgaben
    {
        double ziel = -18, anteil = 0.1, spitzenGrenze = -6, toleranz = 0, jetzigerGain = 0, preGain = 0;
        double von = 0, bis = 0;         // s, measure only this section; bis <= von = the whole song
        bool spitzenSchutz = true, raster = false, lautererKanal = true;
        Messwert messwert = Messwert::rms;
        Messart messart = Messart::durchschnitt;
    };

    struct Ergebnis
    {
        bool genug = false;              // false = "not enough heard", nothing is proposed
        double aktivSekunden = 0, gehoertSekunden = 0;
        int schlaege = 0;
        double schlagStreuung = 0;       // dB between soft and strong hits (10 % to 90 % of the strong ones)
        double gemessen = stille;        // the value that is put on the target
        double hoechsteSpitze = stille;
        double leise = stille, laut = stille;   // 10 % and 95 % of the active time (RMS 300 ms)
        double grundrauschen = stille;   // level in the pauses, silence = no pause heard
        double gain = 0;                 // proposal
        bool nurRauschen = false;        // too soft to be a recording: nothing is proposed
        double spitzeBei = -1;           // s, position of the highest peak
        double ohneSpitze = 0;           // proposal if the few highest moments were repaired (single peak)
        bool einzelneSpitze = false;
        bool spitzeBremst = false, inToleranz = false, amAnschlag = false;
        double fehltZumZiel = 0;         // how far below the target because of the protection
        bool uebersteuert = false, gleichspannung = false, rauscht = false, zuLeise = false;
        std::int64_t uebersteuertStellen = 0;
        double gleichspannungDb = stille;
    };
    Ergebnis werteAus (const Lerner&, const Vorgaben&);

    // Integrated loudness and friends of a finished recording, for tests and displays
    double lufs (const Lerner&, Messwert, double anteil);

    // Compact form for the project file: 16 bit in steps of 0.01 dB
    std::vector<std::int16_t> packe (const Lerner&);
    int spalten (const Lerner&, bool alt = false);
    bool entpacke (Lerner&, const std::int16_t*, size_t, bool alt = false);   // alt = format of phase 1, without pitch and bands

    // The gain itself
    constexpr double rasterDb = 6.020599913279624;               // factor 2
    inline double faktor (double db, bool raster) noexcept
    {
        if (raster) return std::ldexp (1.0, (int) std::lround (db / rasterDb));
        return db < 0 || db > 0 ? inFaktor (db) : 1.0;
    }
}
