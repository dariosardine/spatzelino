#include "Pruefstand.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstring>
#include <numbers>

namespace Pruefstand
{
namespace
{
constexpr double pi = std::numbers::pi;
double lin (double db) { return std::pow (10.0, db / 20); }
double dB (double x) { return 20 * std::log10 (std::max (std::abs (x), 1e-20)); }

// amplitude of one frequency, exact for whole periods
double ton (const double* x, int n, double hz, double rate)
{
    std::complex<double> s = 0; const double w = 2 * pi * hz / rate;
    for (int i = 0; i < n; ++i) s += x[i] * std::polar (1.0, -w * i);
    return 2 * std::abs (s) / n;
}
void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (a[i], a[j]); }
    for (size_t l = 2; l <= n; l <<= 1)
    {
        std::vector<std::complex<double>> w (l / 2);
        for (size_t k = 0; k < l / 2; ++k) w[k] = std::polar (1.0, -2 * pi * (double) k / (double) l);
        for (size_t i = 0; i < n; i += l) for (size_t k = 0; k < l / 2; ++k) { const auto u = a[i + k], v = a[i + k + l / 2] * w[k]; a[i + k] = u + v; a[i + k + l / 2] = u - v; }
    }
}
}

Signal sinus (double rate, double hz, double dbfs, int n)
{
    Signal s ((size_t) n); const double a = lin (dbfs), w = 2 * pi * hz / rate;
    for (int i = 0; i < n; ++i) s[(size_t) i] = a * std::sin (w * i);
    return s;
}
Signal rauschen (double dbfs, int n, std::uint32_t x)
{
    Signal s ((size_t) n); const double a = lin (dbfs);
    for (auto& v : s) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; v = a * ((double) x / 2147483648.0 - 1); }
    return s;
}
Signal spiele (Geraet& g, Signal l, double rate, int block)
{
    g.start (rate, block);
    const int lat = g.latenz(), n = (int) l.size();
    l.resize ((size_t) (n + lat), 0.0); Signal r = l;
    for (int i = 0; i < n + lat; i += block) g.rechne (l.data() + i, r.data() + i, std::min (block, n + lat - i));
    l.erase (l.begin(), l.begin() + lat);
    return l;
}
std::vector<Punkt> kennlinie (Geraet& g, double rate, double von, double bis, double schritt, double hz, double ein)
{
    std::vector<Punkt> k; const int perioden = 100, m = (int) std::lround (perioden * rate / hz);
    const double f = perioden * rate / m;                                // whole periods in the window
    for (double p = von; p <= bis + 1e-9; p += schritt)
    {
        const int vor = (int) (ein * rate); const auto y = spiele (g, sinus (rate, f, p, vor + m), rate);
        k.push_back ({ p, dB (ton (y.data() + vor, m, f, rate)) });
    }
    return k;
}
Signal regelkurve (Geraet& g, const Signal& h, double rate)
{
    Signal x (h.size());
    for (size_t i = 0; i < h.size(); ++i) x[i] = (i & 1 ? -1 : 1) * lin (h[i]);
    auto y = spiele (g, x, rate);
    for (size_t i = 0; i < y.size(); ++i) y[i] = dB (y[i]) - h[i];
    return y;
}
Zeiten sprung (Geraet& g, double rate, double leise, double laut, double sek)
{
    const int n = (int) (sek * rate); Signal h ((size_t) (3 * n), leise);
    std::fill (h.begin() + n, h.begin() + 2 * n, laut);
    const auto k = regelkurve (g, h, rate);
    const double a = k[(size_t) n - 1], b = k[(size_t) (2 * n) - 1], c = k.back();
    // first sample at or beyond the share, with the point between two samples; the step itself counts as time 0
    const auto zeit = [&] (int ab, double von, double nach, double teil)
    {
        const double ziel = von + (nach - von) * teil; const double r = nach > von ? 1 : -1; double vor = von;
        for (int i = 0; i < n; ++i)
        {
            const double v = k[(size_t) (ab + i)];
            if ((v - ziel) * r >= 0) return (i + (v == vor ? 1.0 : std::clamp ((ziel - vor) / (v - vor), 0.0, 1.0))) * 1000 / rate;
            vor = v;
        }
        return -1.0;
    };
    return { zeit (n, a, b, 0.9), zeit (n, a, b, 1 - std::exp (-1.0)), zeit (2 * n, b, c, 0.9), zeit (2 * n, b, c, 1 - std::exp (-1.0)), a - b };
}
double klirr (Geraet& g, double rate, double hz, double dbfs)
{
    const int per = std::max (4, (int) (hz * 0.5)), m = (int) std::lround (per * rate / hz); const double f = per * rate / m;
    const int vor = (int) (3 * rate); const auto y = spiele (g, sinus (rate, f, dbfs, vor + m), rate);
    double s = 0; for (int k = 2; k <= 20 && k * f < rate / 2; ++k) { const double a = ton (y.data() + vor, m, k * f, rate); s += a * a; }
    return 100 * std::sqrt (s) / ton (y.data() + vor, m, f, rate);
}
double spiegel (Geraet& g, double rate, double hz, double dbfs, double bis)
{
    constexpr int N = 65536; int b = (int) std::lround (hz * N / rate) | 1;    // odd: every folded harmonic gets a line of its own
    const int vor = (int) (2 * rate) / N * N + N;
    const auto y = spiele (g, sinus (rate, b * rate / N, dbfs, vor + N), rate);
    std::vector<std::complex<double>> a ((size_t) N); for (int i = 0; i < N; ++i) a[(size_t) i] = y[(size_t) (vor + i)];
    fft (a);
    double h = 0; for (int i = 1; i <= std::min (N / 2, (int) std::min (1e6, bis * N / rate)); ++i) if (i % b != 0) h = std::max (h, std::abs (a[(size_t) i]));
    return dB (h) - dB (std::abs (a[(size_t) b]));
}
double frequenzgang (Geraet& g, double rate, double hz, double dbfs)
{
    const int per = std::max (20, (int) (hz * 0.2)), m = (int) std::lround (per * rate / hz); const double f = per * rate / m;
    const int vor = (int) rate; const auto x = sinus (rate, f, dbfs, vor + m); const auto y = spiele (g, x, rate);
    return dB (ton (y.data() + vor, m, f, rate)) - dB (ton (x.data() + vor, m, f, rate));
}
std::int64_t ungleicheBits (Geraet& g, double rate, int n)
{
    auto x = rauschen (-6, n); x[10] = -0.0; x[11] = 1e-310; x[12] = 3.5;      // also: minus zero, tiny numbers, above full scale
    const auto y = spiele (g, x, rate, 333); std::int64_t z = 0;
    for (size_t i = 0; i < x.size(); ++i) z += std::memcmp (&x[i], &y[i], sizeof (double)) != 0;
    return z;
}
double wahreSpitze (const Signal& s)
{
    constexpr int over = 16, halb = 32; static const auto h = []
    {
        std::vector<double> t ((size_t) (over * 2 * halb));
        for (int p = 0; p < over; ++p) for (int k = 0; k < 2 * halb; ++k)
        {
            const double x = k - halb + 1 - (double) p / over, z = x / halb;
            t[(size_t) (p * 2 * halb + k)] = (x == 0 ? 1 : std::sin (pi * x) / (pi * x)) * (std::abs (z) >= 1 ? 0 : 0.42 + 0.5 * std::cos (pi * z) + 0.08 * std::cos (2 * pi * z));
        }
        return t;
    }();
    double m = 0; const int n = (int) s.size();
    for (int i = 0; i < n; ++i)
    {
        m = std::max (m, std::abs (s[(size_t) i]));
        for (int p = 1; p < over; ++p) { double v = 0; for (int k = 0; k < 2 * halb; ++k) { const int j = i + k - halb + 1; if (j >= 0 && j < n) v += s[(size_t) j] * h[(size_t) (p * 2 * halb + k)]; } m = std::max (m, std::abs (v)); }
    }
    return dB (m);
}
double rechenzeit (Geraet& g, double rate, double sek)
{
    const auto x = rauschen (-12, (int) (sek * rate));
    const auto t = std::chrono::steady_clock::now(); const auto y = spiele (g, x, rate);
    const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count();
    return y.empty() ? 0 : 100 * s / sek;
}
Vergleich vergleiche (const Signal& a, const Signal& b, int suche)
{
    Vergleich best { 1e9, 1e9, 0 }; const int n = (int) std::min (a.size(), b.size());
    for (int v = -suche; v <= suche; ++v)
    {
        double q = 0, m = 0; int z = 0;
        for (int i = std::max (0, -v); i < std::min (n, n - v); ++i, ++z) { const double d = std::abs (a[(size_t) i] - b[(size_t) (i + v)]); q += d * d; m = std::max (m, d); }
        q = z > 0 ? std::sqrt (q / z) : 0;
        if (q < best.mittel - 1e-15 || (q <= best.mittel && std::abs (v) < std::abs (best.versatz))) best = { q, m, v };
    }
    return best;
}
int gemesseneLatenz (Geraet& g, double rate)
{
    Signal l (200000, 0.0), r = l; l[1000] = r[1000] = 0.5; g.start (rate, 512);
    for (size_t i = 0; i < l.size(); i += 512) g.rechne (l.data() + i, r.data() + i, (int) std::min<size_t> (512, l.size() - i));
    return (int) (std::max_element (l.begin(), l.end(), [] (double a, double b) { return std::abs (a) < std::abs (b); }) - l.begin()) - 1000;
}
}
