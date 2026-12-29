#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

// Small tools of the measuring core. Plain C++, no JUCE.
namespace Mess
{
constexpr double pi = 3.14159265358979323846;
constexpr double nichts = -200.0;                      // dB value for "nothing"
inline double dbE (double q) noexcept { return q > 1e-20 ? 10 * std::log10 (q) : nichts; }     // from energy
inline double dbA (double a) noexcept { return a > 1e-10 ? 20 * std::log10 (a) : nichts; }     // from amplitude
inline double enDb (double db) noexcept { return db <= nichts ? 0.0 : std::pow (10.0, db / 10); }

struct Bq
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;
    double operator() (double x) noexcept { const double y = b0 * x + s1; s1 = b1 * x - a1 * y + s2; s2 = b2 * x - a2 * y; return y; }
    void leer() noexcept { s1 = s2 = 0; }
    void ruhe() noexcept { if (std::abs (s1) < 1e-30) s1 = 0; if (std::abs (s2) < 1e-30) s2 = 0; }
};
Bq kStufe1 (double rate), kStufe2 (double rate);       // ITU-R BS.1770, for any sample rate
Bq hochpass (double hz, double rate), tiefpass (double hz, double rate);

// Complex FFT in double. Left goes into re, right into im: one transform gives both channels.
class Fft
{
public:
    explicit Fft (int n);
    int groesse() const noexcept { return n; }
    void rechne (double* re, double* im) const noexcept;
private:
    int n; std::vector<double> wr, wi; std::vector<int> um;
};

// True peak: polyphase interpolation to at least 352.8 kHz
class TruePeak
{
public:
    void vorbereiten (double rate);
    void leer() noexcept { std::fill (alt.begin(), alt.end(), 0.0f); pos = 0; }
    float block (const float* x, int n, float bisher) noexcept;      // highest value between the samples, at least "bisher"
    int faktor() const noexcept { return mal; }
private:
    static constexpr int laenge = 48;
    int mal = 8, pos = 0; std::vector<float> h, alt; float schranke = 3;
};

struct Grundton { double hz = 0, sicher = 0; };        // sicher 0..1
Grundton yin (const float* x, int n, double rate, double minHz, double maxHz, double schwelle = 0.15);   // newest sample last
}
