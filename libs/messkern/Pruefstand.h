#pragma once
#include <cstdint>
#include <functional>
#include <vector>

// Test bench for dynamics modules. Pure C++, works on anything that turns samples into samples.
// Every number it prints is checked against devices whose behaviour is known exactly (tests/PruefstandTests.cpp).
namespace Pruefstand
{
struct Geraet
{
    virtual ~Geraet() = default;
    virtual void start (double rate, int block) = 0;                    // also clears all memory
    virtual void rechne (double* links, double* rechts, int n) = 0;     // in place
    virtual int latenz() const { return 0; }
};

struct Punkt { double ein, aus; };                                       // dBFS, sine peak
struct Zeiten { double attack90, attack63, release90, release63, tiefe; };   // ms, ms, ms, ms, dB
struct Vergleich { double mittel, hoechst; int versatz; };               // dB, dB, samples

using Signal = std::vector<double>;
Signal sinus (double rate, double hz, double dbfs, int n);
Signal rauschen (double dbfs, int n, std::uint32_t saat = 1);
Signal spiele (Geraet&, Signal ein, double rate, int block = 512);       // stereo in, left out, latency removed

std::vector<Punkt> kennlinie (Geraet&, double rate, double von, double bis, double schritt, double hz = 1000, double einschwingen = 1.0);
// A carrier of constant size (+a, -a, ...) shows the gain of every single sample.
Signal regelkurve (Geraet&, const Signal& huelle, double rate);          // gain in dB per sample for a given level curve (dBFS)
Zeiten sprung (Geraet&, double rate, double leise, double laut, double sekunden = 2.0);
double klirr (Geraet&, double rate, double hz, double dbfs);             // THD in percent, harmonics 2 to 20
double spiegel (Geraet&, double rate, double hz, double dbfs, double bis = 1e9);   // strongest tone up to "bis" Hz that is no harmonic, dB below the fundamental
double frequenzgang (Geraet&, double rate, double hz, double dbfs);      // dB, relative to the input
std::int64_t ungleicheBits (Geraet&, double rate, int n = 200000);       // 0 = output equals input exactly
double wahreSpitze (const Signal&);                                      // dBTP, 16 times oversampled
double rechenzeit (Geraet&, double rate, double sekunden = 20);          // percent of one core in real time
Vergleich vergleiche (const Signal& a, const Signal& b, int suche = 0);  // two gain curves in dB
int gemesseneLatenz (Geraet&, double rate);
}
