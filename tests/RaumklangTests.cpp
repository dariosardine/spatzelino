// Measures Klangkern::Raumklang and the old noise reverb of Spatzelino Stage with the same tools.
// g++ -std=c++20 -O2 -I libs/klangkern tests/RaumklangTests.cpp libs/klangkern/Raumklang.cpp
// Prints numbers only; writes no files. Exit code 1 if a limit is violated.
#include "Raumklang.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <vector>

namespace rk = Klangkern::Raumklang;
using Reihe = std::vector<double>;
using C = std::complex<double>;
static constexpr double pi = 3.14159265358979323846;
static int fehler = 0;
static void pruefe (bool gut, const char* was, double wert) { if (! gut) { ++fehler; std::printf ("  FEHLER: %s (%.4g)\n", was, wert); } }

// ---- independent tools (not the ones of the library) --------------------------------------
static void fft (std::vector<C>& x, bool zurueck = false)
{
    const std::size_t n = x.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) { std::size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (x[i], x[j]); }
    std::vector<C> w (n / 2);
    for (std::size_t k = 0; k < n / 2; ++k) w[k] = std::polar (1.0, (zurueck ? 2 : -2) * pi * (double) k / (double) n);
    for (std::size_t m = 2; m <= n; m *= 2)
        for (std::size_t s = 0; s < n; s += m)
            for (std::size_t k = 0; k < m / 2; ++k)
            {
                const C a = x[s + k], b = x[s + k + m / 2], d = w[k * (n / m)];
                const C t (b.real() * d.real() - b.imag() * d.imag(), b.real() * d.imag() + b.imag() * d.real());
                x[s + k] = a + t; x[s + k + m / 2] = a - t;
            }
}
static std::vector<C> spektrum (const Reihe& h)
{
    std::size_t n = 1; while (n < h.size() + 8192) n *= 2;
    std::vector<C> x (n);
    for (std::size_t i = 0; i < h.size(); ++i) x[i] = h[i];
    fft (x);
    return x;
}
static double db (double q) { return 10.0 * std::log10 (std::max (1e-300, q)); }

// squared band signal (3rd-order Butterworth band-pass, zero phase)
static Reihe bandEnergie (const std::vector<C>& X, double sr, double mitte, std::size_t laenge)
{
    const std::size_t n = X.size();
    std::vector<C> y (n);
    for (std::size_t k = 1; k < n / 2; ++k)
    {
        const double f = (double) k * sr / (double) n, u = (f / mitte - mitte / f) / (std::sqrt (2.0) - 1.0 / std::sqrt (2.0));
        y[k] = X[k] * (2.0 / std::sqrt (1.0 + std::pow (u * u, 3.0)) / (double) n);
    }
    fft (y, true);
    Reihe e (laenge);
    for (std::size_t i = 0; i < laenge; ++i) e[i] = y[i].real() * y[i].real();
    return e;
}
static double t30 (const Reihe& e, double sr)
{
    double summe = 0; for (double v : e) summe += v;
    double rest = summe, n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (std::size_t i = 0; i < e.size(); ++i)
    {
        const double d = db (rest / summe), t = (double) i / sr;
        if (d < -35) break;
        if (d <= -5) { ++n; sx += t; sy += d; sxx += t * t; sxy += t * d; }
        rest -= e[i];
    }
    return -60.0 * (n * sxx - sx * sx) / (n * sxy - sx * sy);
}
// normalised echo density (Abel & Huang 2006), 20 ms Hann window
static double echodichte (const Reihe& h, double sr, double t)
{
    const int w = (int) (0.01 * sr), m = (int) (t * sr);
    double q = 0, g = 0, z = 0;
    for (int i = -w; i <= w; ++i) if (m + i >= 0 && m + i < (int) h.size()) { const double f = 0.5 + 0.5 * std::cos (pi * i / w); q += f * h[(size_t) (m + i)] * h[(size_t) (m + i)]; g += f; }
    const double s = std::sqrt (q / g);
    for (int i = -w; i <= w; ++i) if (m + i >= 0 && m + i < (int) h.size() && std::abs (h[(size_t) (m + i)]) > s) z += 0.5 + 0.5 * std::cos (pi * i / w);
    return z / g / 0.3173105;
}
static Reihe terzen (const std::vector<C>& X, double sr)     // dB per Hz, 31.5 Hz .. 16 kHz
{
    Reihe t;
    for (int i = 0; i < 28; ++i)
    {
        const double m = 1000.0 * std::pow (2.0, (i - 15) / 3.0), b = sr / (double) X.size();
        double e = 0, n = 0;
        for (auto k = (std::size_t) (m * std::pow (2.0, -1.0 / 6) / b) + 1; k <= (std::size_t) (m * std::pow (2.0, 1.0 / 6) / b); ++k) { e += std::norm (X[k]); ++n; }
        t.push_back (db (e / n));
    }
    return t;
}
// roughness: largest deviation from a quadratic fitted to the neighbours (+/- 4 thirds)
static double rauheit (const Reihe& t, double& wo)
{
    double schlimm = 0;
    for (int i = 0; i < (int) t.size(); ++i)
    {
        double S[5] {}, B[3] {};
        for (int j = std::max (0, i - 4); j <= std::min ((int) t.size() - 1, i + 4); ++j)
        {
            const double x = j - i, y = t[(size_t) j];
            double p = 1; for (int k = 0; k < 5; ++k) { S[k] += p; if (k < 3) B[k] += p * y; p *= x; }
        }
        const auto det = [] (double a, double b, double c, double d, double e, double f, double g, double h, double k) { return a * (e * k - f * h) - b * (d * k - f * g) + c * (d * h - e * g); };
        const double c0 = det (B[0], S[1], S[2], B[1], S[2], S[3], B[2], S[3], S[4]) / det (S[0], S[1], S[2], S[1], S[2], S[3], S[2], S[3], S[4]);
        if (std::abs (t[(size_t) i] - c0) > std::abs (schlimm)) { schlimm = t[(size_t) i] - c0; wo = 1000.0 * std::pow (2.0, (i - 15) / 3.0); }
    }
    return schlimm;
}
// highest autocorrelation peak of the late part, whitened in third octaves and decay-compensated
static double periodik (const Reihe& h, double sr, double von, double dauer, double& lagMs, double& zufall)
{
    const auto a = (std::size_t) (von * sr), n = std::min (h.size() - a, (std::size_t) (dauer * sr));
    double e1 = 0, e2 = 0;
    for (std::size_t i = 0; i < n; ++i) (i < n / 2 ? e1 : e2) += h[a + i] * h[a + i];
    const double steig = std::log (e1 / e2) / (double) n;    // amplitude slope per sample (energy halves are n/2 apart)
    Reihe x (n);
    for (std::size_t i = 0; i < n; ++i) x[i] = h[a + i] * std::exp (steig * (double) i) * std::sqrt (0.5 - 0.5 * std::cos (2 * pi * (double) i / (double) n));
    std::size_t N = 1; while (N < 2 * n) N *= 2;
    std::vector<C> X (N);
    for (std::size_t i = 0; i < n; ++i) X[i] = x[i];
    fft (X);
    Reihe p (N / 2 + 1);
    for (std::size_t k = 0; k < N / 2; ++k) p[k + 1] = p[k] + std::norm (X[k]);
    std::vector<C> A (N);
    double breite = 0;
    for (std::size_t k = 1; k < N / 2; ++k)
    {
        const double f = (double) k * sr / (double) N;
        if (f < 200 || f > 6000) continue;
        const auto u = (std::size_t) ((double) k * 0.891), o = std::min (N / 2, (std::size_t) ((double) k * 1.122) + 1);
        A[k] = A[N - k] = std::norm (X[k]) * (double) (o - u) / (p[o] - p[u]);
        breite += sr / (double) N;
    }
    fft (A, true);
    double m = 0;
    for (auto i = (std::size_t) (0.005 * sr); i < n / 2; ++i) if (std::abs (A[i].real()) > m) { m = std::abs (A[i].real()); lagMs = 1000.0 * (double) i / sr; }
    // expected maximum for ideal noise: sigma * sqrt (2 ln (number of independent lags))
    const double dof = 2.0 * breite * (double) n / sr;
    zufall = std::sqrt (1.5 / dof) * std::sqrt (2.0 * std::log (dof * 0.5));
    return m / A[0].real();
}

// ---- the old reverb (RoomModel::synthesiseImpulse), noise from another generator -----------
struct Dreier { double tief, mitte, hoch; };
static rk::Antwort alt (const rk::Raum& raum, Dreier a, double sr)
{
    struct K { double b0, b1, b2, a1, a2; };
    struct B { double s1 = 0, s2 = 0; double operator() (const K& c, double x) { const double y = c.b0 * x + s1; s1 = c.b1 * x - c.a1 * y + s2; s2 = c.b2 * x - c.a2 * y; return y; } };
    const auto tp = [sr] (double f, bool hoch) { const double w = 2 * pi * f / sr, c = std::cos (w), al = std::sin (w) / std::sqrt (2.0), n = 1 + al, q = hoch ? 1 + c : 1 - c; return K { q / 2 / n, (hoch ? -q : q) / n, q / 2 / n, -2 * c / n, (1 - al) / n }; };
    const double v = raum.breite * raum.tiefe * raum.hoehe, s = 2 * (raum.breite * raum.tiefe + raum.breite * raum.hoehe + raum.tiefe * raum.hoehe);
    const auto rt = [&] (double al, double m4) { return std::clamp (0.161 * v / (-s * std::log (1 - al) + m4 * v), 0.1, 30.0); };
    const double T[3] { rt (a.tief, 0.00041), rt (a.mitte, 0.0043), rt (a.hoch, 0.0273) };
    const auto n = (std::size_t) (std::clamp (1.1 * std::max ({ T[0], T[1], T[2] }), 0.3, 8.0) * sr);
    const K l1 = tp (300, false), h1 = tp (300, true), l2 = tp (3000, false), h2 = tp (3000, true);
    std::uint64_t z = 4711;
    rk::Antwort r;
    for (auto* aus : { &r.l, &r.r })
    {
        B f[8];
        double e[3] { 1, 1, 1 };
        for (std::size_t i = 0; i < n; ++i)
        {
            z ^= z << 13; z ^= z >> 7; z ^= z << 17;
            const double x = (double) (z >> 11) / 4503599627370496.0 - 1.0;
            const double t = f[1] (l1, f[0] (l1, x)), rest = f[3] (h1, f[2] (h1, x)), m = f[5] (l2, f[4] (l2, rest)), o = f[7] (h2, f[6] (h2, rest));
            double y = t * e[0] + m * e[1] + o * e[2];
            for (int k = 0; k < 3; ++k) e[k] *= std::exp (-6.907755 / (T[k] * sr));
            if ((double) i < 0.008 * sr) y *= (double) i / (0.008 * sr);
            if (i > n * 8 / 10) y *= 0.5 + 0.5 * std::cos (pi * (double) (i - n * 8 / 10) / (double) (n - n * 8 / 10));
            aus->push_back (y);
        }
    }
    double q = 0; for (auto* k : { &r.l, &r.r }) for (double y : *k) q += y * y;
    for (auto* k : { &r.l, &r.r }) for (double& y : *k) y /= std::sqrt (q / 2);
    return r;
}

static double zwischen (const Reihe& h, double sr, double t)   // long windowed sinc at any time
{
    const double p = t * sr; const auto m = (std::int64_t) std::floor (p); double s = 0;
    for (std::int64_t k = m - 150; k <= m + 150; ++k)
        if (k >= 0 && k < (std::int64_t) h.size())
        {
            const double d = p - (double) k, w = 0.42 + 0.5 * std::cos (pi * d / 151) + 0.08 * std::cos (2 * pi * d / 151);
            s += h[(size_t) k] * w * (std::abs (d) < 1e-12 ? 1.0 : std::sin (pi * d) / (pi * d));
        }
    return s;
}

static void miss (const rk::Antwort& a, const std::array<double, 9>& ziel, const rk::Raum& raum, double sr, bool neu)
{
    const auto L = spektrum (a.l), R = spektrum (a.r);
    const std::size_t n = a.l.size(), N = L.size();
    const double b = sr / (double) N;
    double el = 0, er = 0, sl = 0, sr2 = 0; bool endlich = true;
    for (std::size_t i = 0; i < n; ++i) { el += a.l[i] * a.l[i]; er += a.r[i] * a.r[i]; sl += a.l[i]; sr2 += a.r[i]; endlich = endlich && std::isfinite (a.l[i]) && std::isfinite (a.r[i]); }

    std::printf ("  T30  "); double maxT = 0, maxK = 0;
    for (std::size_t o = 0; o < 9; ++o)
    {
        auto e = bandEnergie (L, sr, rk::mitten[o], n); const auto f = bandEnergie (R, sr, rk::mitten[o], n);
        const double tl = t30 (e, sr), tr = t30 (f, sr);
        for (std::size_t i = 0; i < n; ++i) e[i] += f[i];
        const double d = 100 * (t30 (e, sr) / ziel[o] - 1);
        maxT = std::max (maxT, std::abs (d)); maxK = std::max ({ maxK, std::abs (100 * (tl / ziel[o] - 1)), std::abs (100 * (tr / ziel[o] - 1)) });
        std::printf (" %.2f(%+.1f%%)", ziel[o], d);
    }
    std::printf ("  max %.1f%%, je Kanal %.1f%%\n", maxT, maxK);

    { double q = 0, m = 0; for (auto k = (std::size_t) (500 / b); k < (std::size_t) (2000 / b); ++k) { q += std::norm (L[k]) + std::norm (R[k]); m += 2; }
      std::printf ("  Lautheit 0.5-2 kHz nach der Faltung %+.1f dB, mit Ausgleich %+.1f dB\n", db (q / m), db (q / m) + 20 * std::log10 (a.lautheitsAusgleich)); }
    double t9 = -1; std::printf ("  Echodichte");
    for (double t = 0.002; t < 0.4; t += 0.001) if (t9 < 0 && 0.5 * (echodichte (a.l, sr, t) + echodichte (a.r, sr, t)) >= 0.9) t9 = t;
    for (double t : { 0.005, 0.01, 0.02, 0.04, 0.08, 0.15 }) std::printf (" %g:%.2f", t * 1000, 0.5 * (echodichte (a.l, sr, t) + echodichte (a.r, sr, t)));
    std::printf ("  0.9 ab %.0f ms", t9 * 1000);
    double e80 = 0, spitze = 0, halb = -1, s = 0;
    for (std::size_t i = 0; i < n; ++i) { s += a.l[i] * a.l[i]; if ((double) i < 0.08 * sr) e80 += a.l[i] * a.l[i]; if (halb < 0 && s > 0.1 * el) halb = (double) i / sr; spitze = std::max (spitze, std::abs (a.l[i])); }
    std::printf (" | 10%% der Energie nach %.0f ms, C80 %+.1f dB\n", halb * 1000, db (e80 / (el - e80)));

    const auto tl = terzen (L, sr), tr = terzen (R, sr);
    double wo = 0, wo2 = 0; const double r1 = rauheit (tl, wo), r2 = rauheit (tr, wo2);
    std::printf ("  Terzen Rauheit L %+.1f dB (%.0f Hz) R %+.1f dB (%.0f Hz)", r1, wo, r2, wo2);
    double maxZ = 0, maxLR = 0;
    for (std::size_t i = 0; i < tl.size(); ++i) maxLR = std::max (maxLR, std::abs (tl[i] - tr[i]));
    if (neu)
    {
        Reihe z; const double misch = a.mischzeit, D = (double) n / sr;
        for (int i = 0; i < 28; ++i)
        {
            double e = 0, g = 0;
            for (int j = -8; j <= 8; ++j)
            {
                const double f = 1000 * std::pow (2.0, (i - 15) / 3.0 + j / 48.0), T = rk::nachhallzeit (raum, f), lp = std::clamp ((f / 21500 - 0.93) / 0.07, 0.0, 1.0);
                double q = 0;
                for (double t = 0.0005; t < D; t += 0.001) { const double u = std::clamp ((D - t) / (0.2 * D), 0.0, 1.0), w = 0.5 - 0.5 * std::cos (pi * u); q += (1 - std::exp (-3 * t * t / misch / misch)) * std::exp (-13.8155 * t / T) * w * w; }
                e += f * q / (1 + std::pow (f / 5000, 1.3)) / (1 + std::pow (25 / f, 4.0)) * std::pow (0.5 + 0.5 * std::cos (pi * lp), 2.0); g += f;
            }
            z.push_back (db (e / g));
        }
        double m = 0; for (std::size_t i = 0; i < 28; ++i) m += (0.5 * (tl[i] + tr[i]) - z[i]) / 28;
        for (std::size_t i = 0; i < 28; ++i) maxZ = std::max ({ maxZ, std::abs (tl[i] - z[i] - m), std::abs (tr[i] - z[i] - m) });
        std::printf (", gegen Ziel max %.2f dB", maxZ);
    }
    std::printf (", L-R je Terz max %.2f dB\n", maxLR);

    std::printf ("  Kohaerenz");
    double maxKoh = 0;
    const auto band = [&] (double u, double o, double& ll, double& rr, double& lr) { ll = rr = lr = 0; for (auto k = (std::size_t) (u / b) + 1; k < std::min (N / 2, (std::size_t) (o / b)); ++k) { ll += std::norm (L[k]); rr += std::norm (R[k]); lr += (L[k] * std::conj (R[k])).real(); } };
    double ll, rr, lr;
    for (double f : { 40., 80., 125., 250., 500., 1000., 2000., 4000., 8000. })
    {
        band (f / 1.19, f * 1.19, ll, rr, lr); const double k = lr / std::sqrt (ll * rr);
        std::printf (" %g:%.2f", f, k);
        if (neu && f >= 1000) maxKoh = std::max (maxKoh, std::abs (k));
        if (neu && f <= 125) pruefe (k > 0.8, "Bass nicht monotauglich", k);
    }
    band (20, 150, ll, rr, lr); const double mt = db ((ll + rr + 2 * lr) / (2 * (ll + rr)));
    band (1000, 20000, ll, rr, lr); const double mh = db ((ll + rr + 2 * lr) / (2 * (ll + rr)));
    band (20, 20000, ll, rr, lr); std::printf (" | Mono-Verlust <150 Hz %.2f, >1 kHz %.2f, gesamt %.2f dB\n", mt, mh, db ((ll + rr + 2 * lr) / (2 * (ll + rr))));

    double lag = 0, zuf = 0, per = 0, lagM = 0;
    const double T1 = ziel[4], von = std::max (0.05, a.mischzeit * 1.5);
    for (auto* k : { &a.l, &a.r }) { const double p = periodik (*k, sr, von, std::min (3.0, T1 * 0.6), lag, zuf); if (p > per) { per = p; lagM = lag; } }
    const double gleich = std::max (db (sl * sl), db (sr2 * sr2));
    std::printf ("  Autokorrelation spaet max %.3f bei %.0f ms (ideales Rauschen etwa %.3f) | L-R %+.3f dB | DC %.0f dB | letzter Wert %.1e, letzte 50 ms %.0f dB | Spitze %.3f\n",
                 per, lagM, zuf, db (el / er), gleich, std::abs (a.l.back()), db ([&] { double q = 0; for (auto i = n - (std::size_t) (0.05 * sr); i < n; ++i) q += a.l[i] * a.l[i]; return q; }()), spitze);
    if (neu)
    {
        pruefe (endlich, "NaN", 0); pruefe (maxT < 5, "Nachhall > 5 %", maxT); pruefe (maxK < 8, "Nachhall je Kanal > 8 %", maxK); pruefe (maxZ < 2, "Terz > 2 dB vom Ziel", maxZ);
        pruefe (std::abs (db (el / er)) < 0.3, "Balance", db (el / er)); pruefe (std::abs (0.5 * (el + er) - 1) < 1e-9, "Energie", el + er);
        pruefe (gleich < -60, "Gleichanteil", gleich); pruefe (per < 1.4 * zuf, "Periodik", per); pruefe (maxKoh < (ziel[4] < 0.5 ? 0.25 : 0.15), "Kohaerenz Hoehen", maxKoh);
        pruefe (t9 > 0.2 * a.mischzeit && t9 < 1.5 * a.mischzeit + 0.01, "Mischzeit", t9);
    }
}

int main (int argc, char**)
{
    struct P { const char* name; double b, t, h; Dreier a; };
    const P presets[] { { "Studio", 6, 5, 3, { 0.15, 0.45, 0.60 } }, { "Club", 15, 12, 5, { 0.12, 0.15, 0.25 } },
                        { "Saal", 30, 22, 14, { 0.19, 0.22, 0.26 } }, { "Kirche", 45, 20, 22, { 0.09, 0.08, 0.10 } } };
    for (const auto& p : presets)
    {
        const auto raum = rk::raumAusDrei (p.b, p.t, p.h, p.a.tief, p.a.mitte, p.a.hoch);
        std::printf ("\n==== %s  alpha", p.name); for (double a : raum.alpha) std::printf (" %.2f", a);
        rk::Antwort bezug;
        for (double sr : { 48000., 44100., 96000., 192000., 384000., 768000. })
        {
            const auto t0 = std::chrono::steady_clock::now(); const auto c0 = std::clock();
            auto a = rk::berechne (raum, sr);
            const double zeit = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count(), cpu = (double) (std::clock() - c0) / CLOCKS_PER_SEC;
            std::printf ("\n-- neu %.1f kHz: %.2f s lang, Rechenzeit %.2f s (CPU %.2f s), Mischzeit %.0f ms\n", sr / 1000, (double) a.l.size() / sr, zeit, cpu, a.mischzeit * 1000);
            if (sr == 48000) { pruefe (cpu < 1.5, "Rechenzeit", cpu); bezug = a; std::printf ("  Formel bei der Mittenfrequenz:"); for (double t : a.nachhallMitte) std::printf (" %.2f", t); std::printf ("\n"); }
            else
            {
                double xx = 0, yy = 0, xy = 0; std::uint64_t z = 99;
                for (int i = 0; i < 4000; ++i)
                {
                    z = z * 6364136223846793005ull + 1442695040888963407ull;
                    const double t = 0.004 + (double) (z >> 40) / 16777216.0 * 0.4 * (double) bezug.l.size() / 48000;
                    const double x = zwischen (bezug.l, 48000, t), y = zwischen (a.l, sr, t); xx += x * x; yy += y * y; xy += x * y;
                }
                const double k = xy / std::sqrt (xx * yy), pegel = db (yy / xx) + 20 * std::log10 (sr / 48000 * a.lautheitsAusgleich);
                std::printf ("  Gleichheit mit 48 kHz: Korrelation %.7f, Pegel (mit Ausgleich) %+.4f dB\n", k, pegel);
                pruefe (k > 0.9999, "andere Realisation", k); pruefe (std::abs (pegel) < 0.01, "Pegel", pegel);
            }
            if (sr <= 192000 && (argc > 1 || sr == 48000 || sr == 192000 || sr == 44100 || sr == 96000)) miss (a, bezug.nachhall, raum, sr, true);
        }
        for (double sr : { 48000., 192000. })
        {
            std::printf ("-- ALT %.1f kHz (gegen dasselbe Ziel)\n", sr / 1000);
            miss (alt (raum, p.a, sr), bezug.nachhall, raum, sr, false);
        }
    }
    // ---- edges: strange rooms, rates and lengths; repeatable; a small change stays small
    const auto quer = [] (const Reihe& a, const Reihe& b) { double x = 0, y = 0, z = 0; for (std::size_t i = 0; i < std::min (a.size(), b.size()); ++i) { x += a[i] * a[i]; y += b[i] * b[i]; z += a[i] * b[i]; } return z / std::sqrt (x * y); };
    std::printf ("\n==== Grenzfaelle\n");
    struct G { double b, t, h, a1, a2, a3, sr, max; };
    for (const G& g : { G { 1, 1, 1, .95, .95, .95, 48000, 8 }, { 0, 0, 0, 0, 0, 0, 48000, 8 }, { 100, 100, 50, .01, .01, .01, 48000, 8 }, { 20, 15, 6, .18, .03, .02, 48000, 8 }, { 20, 15, 6, .02, .03, .05, 32000, 8 },
                        { 20, 15, 6, .2, .1, .09, 47999, 8 }, { 20, 15, 6, .2, .1, .09, 88200, 0.05 }, { 20, 15, 6, .2, .1, .09, 176400, 2 }, { 20, 15, 6, .2, .1, .09, 8000, 8 } })
    {
        const auto a = rk::berechne (rk::raumAusDrei (g.b, g.t, g.h, g.a1, g.a2, g.a3), g.sr, g.max);
        double e = 0, m = 0; for (std::size_t i = 0; i < a.l.size(); ++i) { e += a.l[i] * a.l[i] + a.r[i] * a.r[i]; m = std::max ({ m, std::abs (a.l[i]), std::abs (a.r[i]) }); }
        std::printf ("  %gx%gx%g m, %g Hz: %.2f s, Energie %.6f, Spitze %.3f, T30 1 kHz %.2f\n", g.b, g.t, g.h, g.sr, (double) a.l.size() / g.sr, e / 2, m, a.nachhall[4]);
        pruefe (std::isfinite (e) && std::abs (e / 2 - 1) < 1e-9 && m < 0.5, "Grenzfall", e);
    }
    const auto a = rk::berechne (rk::raumAusDrei (30, 22, 14, .19, .22, .26), 48000), b = rk::berechne (rk::raumAusDrei (30, 22, 14, .19, .22, .26), 48000), c = rk::berechne (rk::raumAusDrei (30.3, 22, 14, .19, .22, .26), 48000);
    pruefe (a.l == b.l && a.r == b.r, "nicht wiederholbar", 0);
    std::printf ("  Saal 1 %% breiter: Korrelation %.4f | Stichprobe %.12e %.12e\n", quer (a.l, c.l), a.l[5000], a.r[60000]);

    std::printf ("\n%s: %d Fehler\n", fehler == 0 ? "ALLES GUT" : "NICHT GUT", fehler);
    return fehler == 0 ? 0 : 1;
}
