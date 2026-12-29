#pragma once
#include <array>
#include <atomic>
#include <memory>
#include <vector>

// Zero-latency stereo convolution in double (L with irL, R with irR). Plain C++, no JUCE.
// Taps 0..63 run as direct FIR, the rest as uniformly partitioned overlap-save with block sizes
// 64 / 512 / 4096 / 32768. All work follows a 64 sample grid counted from the last reset, so the
// output does not depend on how the host cuts the stream. No allocation and no locks while running.
namespace Klangkern::Faltung
{
    constexpr int raster = 64;   // grid and length of the direct part

    class Stufe;                 // one partition size (Faltung.cpp)

    class Faltung                // one immutable filter plus its running state
    {
    public:
        // Background thread; all memory is allocated here. length >= 1, otherwise nullptr.
        static std::unique_ptr<Faltung> baue (const double* irL, const double* irR, int length);
        ~Faltung();

        // Audio thread, any n, out == in allowed
        void rechne (const double* inL, const double* inR, double* outL, double* outR, int n) noexcept;
        void leeren() noexcept;                  // audio thread
        int  laenge() const noexcept { return anzahl; }

        Faltung (const Faltung&) = delete;
        Faltung& operator= (const Faltung&) = delete;

    private:
        Faltung();
        void rasterSchritt() noexcept;

        int anzahl = 0, phase = 0;
        long long schritt = 0;                   // grid steps since reset
        double kopf[2][raster] = {};             // taps 0..63, reversed
        double verlauf[2][2 * raster] = {};      // input history, every sample written twice
        double schwanz[2][raster] = {};          // output of all partitions for the current grid block
        std::vector<std::unique_ptr<Stufe>> stufen;
    };

    class Hall                   // owns the running filter and fades over to new ones
    {
    public:
        Hall() = default;
        ~Hall();                                 // not while any thread still uses the object

        // Not while rechne() runs. blende < 0: 50 ms. Any block length works, maxBlock is not needed.
        void vorbereiten (double sampleRate, int maxBlock, int blende = -1) noexcept;
        void setze (std::unique_ptr<Faltung>);   // any non-audio thread; replaces one still waiting
        void aufraeumen() noexcept;              // any non-audio thread; frees retired filters

        // Audio thread. Silence until the first filter arrives, which fades in from zero.
        void rechne (const double* inL, const double* inR, double* outL, double* outR, int n) noexcept;
        void leeren() noexcept;                  // audio thread; ends a running fade

        bool aktiv() const noexcept  { return an.load(); }      // the audio thread has a filter
        int  laenge() const noexcept { return lang.load(); }    // of the newest filter taken over

        Hall (const Hall&) = delete;
        Hall& operator= (const Hall&) = delete;

    private:
        static constexpr int stueck = 256;
        static constexpr int plaetze = 8;
        void uebernimm() noexcept;
        void legeAb() noexcept;                  // alt -> ablage, never frees

        std::atomic<Faltung*> wartend { nullptr };
        std::array<std::atomic<Faltung*>, plaetze> ablage {};
        Faltung* neu = nullptr;                  // audio thread only
        Faltung* alt = nullptr;                  // fading out
        int blendeLaenge = 2400, blendeStand = 0;
        bool blendet = false;
        std::atomic<bool> an { false };
        std::atomic<int> lang { 0 };
        double zwischen[2][stueck] = {};
    };
}
