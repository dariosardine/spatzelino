// The test bench itself is tested first: against devices whose exact answer follows from theory.
#include "messkern/Pruefstand.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
using namespace Pruefstand;
static int fehler = 0;
static void pruefe (bool ok, const char* was, double ist, double soll) { printf ("%s  %-62s gemessen %12.5f  erwartet %12.5f\n", ok ? "ok    " : "FEHLER", was, ist, soll); if (! ok) ++fehler; }
static void nahe (const char* was, double ist, double soll, double tol) { pruefe (std::abs (ist - soll) <= tol, was, ist, soll); }
static double lin (double d) { return std::pow (10.0, d / 20); }

struct Durchlauf : Geraet { void start (double, int) override {} void rechne (double*, double*, int) override {} };
struct Leiser : Geraet { void start (double, int) override {} void rechne (double* l, double* r, int n) override { for (int i = 0; i < n; ++i) { l[i] *= 0.5; r[i] *= 0.5; } } };
struct Verzoegert : Geraet
{
    int n0; int gemeldet; std::vector<double> p; size_t z = 0; Verzoegert (int n, int m) : n0 (n), gemeldet (m) {}
    void start (double, int) override { p.assign ((size_t) n0, 0.0); z = 0; } int latenz() const override { return gemeldet; }
    void rechne (double* l, double* r, int n) override { for (int i = 0; i < n; ++i) { std::swap (l[i], p[z]); z = (z + 1) % p.size(); r[i] = l[i]; } }
};
// textbook compressor: peak, smoothing of the gain in dB, one time constant each way
struct Lehrbuch : Geraet
{
    double T, R, a, r, aa = 0, ar = 0, g = 0, fs = 0; Lehrbuch (double t, double ra, double at, double re) : T (t), R (ra), a (at), r (re) {}
    void start (double f, int) override { fs = f; aa = std::exp (-1000 / (a * f)); ar = std::exp (-1000 / (r * f)); g = 0; }
    void rechne (double* l, double* rr, int n) override
    {
        for (int i = 0; i < n; ++i) { const double x = 20 * std::log10 (std::max (1e-10, std::max (std::abs (l[i]), std::abs (rr[i])))), z = x > T ? (T - x) * (1 - 1 / R) : 0;
            const double k = z < g ? aa : ar; g = k * g + (1 - k) * z; const double v = lin (g); l[i] *= v; rr[i] *= v; }
    }
};
struct Kubik : Geraet { void start (double, int) override {} void rechne (double* l, double* r, int n) override { for (int i = 0; i < n; ++i) { l[i] = l[i] - 0.2 * l[i] * l[i] * l[i]; r[i] = l[i]; } } };
struct Tiefpass : Geraet { double z = 0, a = 0; void start (double f, int) override { a = 1 - std::exp (-2 * std::numbers::pi * 1000 / f); z = 0; } void rechne (double* l, double* r, int n) override { for (int i = 0; i < n; ++i) r[i] = l[i] = z += a * (l[i] - z); } };

int main()
{
    const double fs = 48000;
    { Durchlauf d; Leiser l; nahe ("Durchlauf: Bits verschieden", (double) ungleicheBits (d, fs), 0, 0); pruefe (ungleicheBits (l, fs) > 199000, "Leiser: Bits verschieden (Test schlaegt wirklich an)", (double) ungleicheBits (l, fs), 200000); }
    { Verzoegert v (777, 777); nahe ("Latenz gemessen", gemesseneLatenz (v, fs), 777, 0); nahe ("Verzoegerung wird abgezogen: Bits verschieden", (double) ungleicheBits (v, fs), 0, 0); Verzoegert f (777, 700); pruefe (ungleicheBits (f, fs) > 0, "Falsch gemeldete Latenz faellt auf", (double) ungleicheBits (f, fs), 1); }
    {
        Lehrbuch c (-20, 4, 10, 100); const auto z = sprung (c, fs, -40, -8);
        nahe ("Sprung: Tiefe in dB", z.tiefe, 9, 1e-6);
        nahe ("Attack 63 % in ms", z.attack63, 10, 0.03); nahe ("Attack 90 % in ms", z.attack90, 10 * std::log (10.0), 0.03);
        nahe ("Release 63 % in ms", z.release63, 100, 0.03); nahe ("Release 90 % in ms", z.release90, 100 * std::log (10.0), 0.03);
        Lehrbuch s (-20, 4, 0.05, 1); nahe ("Sehr schneller Attack 0,05 ms", sprung (s, fs, -40, -8).attack63, 0.05, 0.021);
        Lehrbuch h (-20, 4, 10, 100); nahe ("Attack bei 192 kHz", sprung (h, 192000, -40, -8).attack63, 10, 0.03);
    }
    { struct Statisch : Lehrbuch { Statisch() : Lehrbuch (-20, 4, 1, 1) {} void rechne (double* l, double* r, int n) override { for (int i = 0; i < n; ++i) { const double x = pegel, z = x > T ? (T - x) * (1 - 1 / R) : 0; l[i] *= lin (z); r[i] = l[i]; } } double pegel = 0; } s;
      double m = 0; for (double p = -60; p <= 0; p += 5) { s.pegel = p; const auto k = kennlinie (s, fs, p, p, 1); m = std::max (m, std::abs (k[0].aus - (p > -20 ? -20 + (p + 20) / 4 : p))); } nahe ("Kennlinie: groesster Fehler in dB", m, 0, 1e-6); }
    { Kubik k; const double a = 1, k3 = 0.2 * a * a * a / 4, k1 = a - 0.75 * 0.2 * a * a * a; nahe ("Klirr einer kubischen Kennlinie in %", klirr (k, fs, 100, 0), 100 * k3 / k1, 1e-6);
      nahe ("Spiegelfrequenz (3 x 15 kHz faellt auf 3 kHz) in dB", spiegel (k, fs, 15000, 0), 20 * std::log10 (k3 / k1), 1e-6); pruefe (spiegel (k, fs, 5000, 0) < -220, "Ohne Faltung bleibt nur Rechenrauschen", spiegel (k, fs, 5000, 0), -230); }
    { Tiefpass t; const double w = 2 * std::numbers::pi * 5000 / fs, a = 1 - std::exp (-2 * std::numbers::pi * 1000 / fs); const double soll = 20 * std::log10 (a / std::sqrt (1 + (1 - a) * (1 - a) - 2 * (1 - a) * std::cos (w))); nahe ("Frequenzgang eines Tiefpasses bei 5 kHz in dB", frequenzgang (t, fs, 5000, -20), soll, 1e-6); }
    { Signal s (4000); for (size_t i = 0; i < s.size(); ++i) s[i] = std::sin (std::numbers::pi / 2 * (double) i + std::numbers::pi / 4) * std::min (1.0, std::min ((double) i, 3999.0 - (double) i) / 800); nahe ("Wahre Spitze: Sinus fs/4 um 45 Grad, 3 dB ueber den Samples", wahreSpitze (s), 0, 0.02); }
    { Signal a (5000), b (5000); for (size_t i = 0; i < 5000; ++i) { a[i] = std::sin ((double) i * 0.01); b[i] = i >= 7 ? std::sin ((double) (i - 7) * 0.01) : 0; } nahe ("Kurvenvergleich findet den Versatz", vergleiche (a, b, 20).versatz, 7, 0); }
    // numbers of the plan, now measured with the bench
    printf ("\nBassverzerrung bei 41 Hz, 4:1, Attack 2 ms:\n");
    for (double re : { 30.0, 60.0, 100.0, 200.0 }) { Lehrbuch c (-20, 4, 2 , re); printf ("  Release %5.0f ms: %.2f %%\n", re, klirr (c, fs, 41.2, -8)); }
    { Lehrbuch c (-20, 4, 2, 100); printf ("Rechenzeit des Lehrbuch-Kompressors: %.3f %% eines Kerns\n", rechenzeit (c, fs)); }
    printf ("\n%s\n", fehler == 0 ? "PRUEFSTAND: ALLES OK" : "PRUEFSTAND: FEHLER"); return fehler;
}
