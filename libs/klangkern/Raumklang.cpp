#include "Raumklang.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>

namespace Klangkern::Raumklang
{
namespace
{
    constexpr double pi = 3.14159265358979323846;
    constexpr double schall = 343.0;                 // m/s
    constexpr double takt = 48000.0;                 // internal rate
    constexpr double abfall60 = 13.815510557964274;  // ln (10^6): energy decay by 60 dB
    // One geometric echo is split up by furniture and rough walls. The factor puts the end of the
    // sparse phase near the mixing time sqrt (V) ms.
    constexpr double streuung = 16.0;

    // ---- random numbers (splitmix64), the same on every compiler ---------------------------
    struct Zufall
    {
        std::uint64_t s;
        std::uint64_t roh() noexcept
        {
            std::uint64_t z = (s += 0x9E3779B97F4A7C15ull);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            return z ^ (z >> 31);
        }
        double eins() noexcept { return ((double) (roh() >> 12) + 0.5) / 4503599627370496.0; }   // 0 < x < 1
    };

    // ---- FFT, power of two, depth first (cache friendly) -----------------------------------
    struct Z { double r = 0, i = 0; };

    class Fft
    {
    public:
        explicit Fft (std::size_t groesse) : n (groesse), dreh (groesse / 2 + 1)
        {
            for (std::size_t k = 0; k < dreh.size(); ++k)
            {
                const double w = 2.0 * pi * (double) k / (double) n;
                dreh[k] = { std::cos (w), -std::sin (w) };
            }
        }
        // m = 0: full size, otherwise any smaller power of two with the same table
        void vor (Z* x, std::size_t m = 0) const noexcept { if (m == 0) m = n; sortiere (x, m); lauf (x, m, n / m); }
        void zurueck (Z* x, std::size_t m = 0) const noexcept   // without 1/m
        {
            if (m == 0) m = n;
            for (std::size_t k = 0; k < m; ++k) x[k].i = -x[k].i;
            vor (x, m);
            for (std::size_t k = 0; k < m; ++k) x[k].i = -x[k].i;
        }
        std::size_t groesse() const noexcept { return n; }

    private:
        static void sortiere (Z* x, std::size_t m) noexcept
        {
            for (std::size_t i = 1, j = 0; i < m; ++i)
            {
                std::size_t bit = m >> 1;
                for (; (j & bit) != 0; bit >>= 1) j ^= bit;
                j ^= bit;
                if (i < j) std::swap (x[i], x[j]);
            }
        }
        void lauf (Z* x, std::size_t m, std::size_t schritt) const noexcept
        {
            if (m == 1) return;
            if (m == 2)
            {
                const Z a = x[0], b = x[1];
                x[0] = { a.r + b.r, a.i + b.i };
                x[1] = { a.r - b.r, a.i - b.i };
                return;
            }
            const std::size_t q = m / 4;
            if (q == 1)
            {
                viertel (x, 1, 0, x[0], x[1], x[2], x[3], schritt);
                return;
            }
            lauf (x, q, schritt * 4); lauf (x + q, q, schritt * 4); lauf (x + 2 * q, q, schritt * 4); lauf (x + 3 * q, q, schritt * 4);
            for (std::size_t k = 0; k < q; ++k) viertel (x + k, q, k, x[k], x[k + q], x[k + 2 * q], x[k + 3 * q], schritt);
        }
        // two radix-2 stages in one; bit-reversed input: blocks are 0, 2, 1, 3 (mod 4)
        void viertel (Z* x, std::size_t q, std::size_t k, Z a, Z c, Z b, Z d, std::size_t s) const noexcept
        {
            const Z w1 = dreh[k * s], w2 = dreh[2 * k * s];
            const Z w3 { w1.r * w2.r - w1.i * w2.i, w1.r * w2.i + w1.i * w2.r };
            b = mal (b, w1); c = mal (c, w2); d = mal (d, w3);
            const Z ac { a.r + c.r, a.i + c.i }, am { a.r - c.r, a.i - c.i };
            const Z bd { b.r + d.r, b.i + d.i }, bm { b.r - d.r, b.i - d.i };
            x[0]     = { ac.r + bd.r, ac.i + bd.i };
            x[q]     = { am.r + bm.i, am.i - bm.r };
            x[2 * q] = { ac.r - bd.r, ac.i - bd.i };
            x[3 * q] = { am.r - bm.i, am.i + bm.r };
        }
        static Z mal (Z a, Z b) noexcept { return { a.r * b.r - a.i * b.i, a.r * b.i + a.i * b.r }; }

        std::size_t n;
        std::vector<Z> dreh;
    };

    std::size_t zweierpotenz (std::size_t n) { std::size_t p = 1; while (p < n) p *= 2; return p; }

    // ---- acoustics -------------------------------------------------------------------------
    // ISO 9613-1:1993 eq. (3)-(5) at 20 degC, 50 %, 101.325 kPa, as energy coefficient 4m (1/m)
    double luft (double f)
    {
        const double T = 293.15, C = -6.8346 * std::pow (273.16 / T, 1.261) + 4.6151;
        const double h = 50.0 * std::pow (10.0, C);
        const double frO = 24.0 + 4.04e4 * h * (0.02 + h) / (0.391 + h), frN = 9.0 + 280.0 * h, f2 = f * f;
        const double db = 8.686 * f2 * (1.84e-11 + 0.01275 * std::exp (-2239.1 / T) / (frO + f2 / frO)
                                                 + 0.1068 * std::exp (-3352.0 / T) / (frN + f2 / frN));
        return 4.0 * db / 4.3429448;
    }

    // monotone cubic (Fritsch-Carlson, harmonic mean slopes), constant outside
    template <std::size_t N>
    double glatt (const std::array<double, N>& x, const std::array<double, N>& y, double u)
    {
        if (u <= x.front()) return y.front();
        if (u >= x.back())  return y.back();
        std::size_t k = 0;
        while (u > x[k + 1]) ++k;
        const auto sekante = [&] (std::size_t j) { return (y[j + 1] - y[j]) / (x[j + 1] - x[j]); };
        const auto steigung = [&] (std::size_t j)
        {
            if (j == 0)     return sekante (0);
            if (j == N - 1) return sekante (N - 2);
            const double a = sekante (j - 1), b = sekante (j);
            return a * b <= 0.0 ? 0.0 : 2.0 * a * b / (a + b);
        };
        const double h = x[k + 1] - x[k], t = (u - x[k]) / h, t2 = t * t, t3 = t2 * t;
        return (2 * t3 - 3 * t2 + 1) * y[k] + (t3 - 2 * t2 + t) * h * steigung (k)
             + (3 * t2 - 2 * t3) * y[k + 1] + (t3 - t2) * h * steigung (k + 1);
    }

    std::array<double, baender> oktaven()
    {
        std::array<double, baender> o {};
        for (int b = 0; b < baender; ++b) o[(std::size_t) b] = std::log2 (mitten[(std::size_t) b]);
        return o;
    }

    // Power of the sources radiated into the room relative to their sound on axis: instruments and
    // voices beam at high frequencies, so the diffuse field starts softer than the dry signal.
    double quelle (double f) { return 1.0 / (1.0 + std::pow (f / 5000.0, 1.3)); }

    constexpr double tiefHz = 25.0;                  // Butterworth high-pass, 12 dB/oct: no rumble, no DC
    double hochpass (double f) { const double q = f / tiefHz, q4 = q * q * q * q; return q4 / (1.0 + q4); }

    // octave filter, energy response of a 6th-order Butterworth band-pass (-3 dB at the edges);
    // zero from 2.8 x centre
    double oktavfilter (double f, double mitte)
    {
        if (f <= 0.0 || f > 2.8 * mitte) return 0.0;
        const double u = (f / mitte - mitte / f) * 1.4142135623730951, u2 = u * u;
        return 1.0 / (1.0 + u2 * u2 * u2);
    }

    // T30 from energy per time step (backward integration, regression from -5 to -35 dB)
    double t30 (const std::vector<double>& e, double dt)
    {
        double gesamt = 0;
        for (double v : e) gesamt += v;
        double rest = gesamt, n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
        for (std::size_t i = 0; i < e.size() && rest > 0; ++i)
        {
            const double db = 10.0 * std::log10 (rest / gesamt), t = (double) i * dt;
            if (db < -35.0) break;
            if (db <= -5.0) { n += 1; sx += t; sy += db; sxx += t * t; sxy += t * db; }
            rest -= e[i];
        }
        const double nenner = n * sxx - sx * sx;
        const double m = nenner > 0 ? (n * sxy - sx * sy) / nenner : 0.0;
        return m < 0 ? -60.0 / m : 0.0;
    }

    // ---- synthesis -------------------------------------------------------------------------
    struct Bau
    {
        std::size_t laenge = 0;
        double misch = 0, bandEnde = 21500, volumen = 0;
        std::vector<double> huelle;                  // build-up and final fade
        std::vector<Z> erregung;                     // two independent sequences

        void erzeuge()
        {
            huelle.resize (laenge);
            const std::size_t blende = laenge / 5;
            for (std::size_t i = 0; i < laenge; ++i)
            {
                const double u = (double) i / (takt * misch);
                double h = std::sqrt (1.0 - std::exp (-3.0 * u * u));
                if (i + blende >= laenge) h *= 0.5 * (1.0 - std::cos (pi * (double) (laenge - 1 - i) / (double) blende));
                huelle[i] = h;
            }
            // the noise belongs to the sample position, not to the room: only the sparse echoes
            // move when the room changes a little
            Zufall rausch { 4711 };
            erregung.resize (laenge);
            for (auto& z : erregung)
            {
                const double a = std::sqrt (-2.0 * std::log (rausch.eins())), w = 2.0 * pi * rausch.eins();
                z = { a * std::cos (w), a * std::sin (w) };
            }
            // echoes per sample: 4 pi c^3 t^2 / V, one echo at a random place in each cell
            const double dichte = streuung * 4.0 * pi * schall * schall * schall / (volumen * takt * takt * takt);
            const auto voll = std::min (laenge, (std::size_t) std::ceil (std::sqrt (0.25 / dichte)));
            for (int kanal = 0; kanal < 2; ++kanal)
            {
                Zufall wurf { kanal == 0 ? 815ull : 1893ull };
                double zelle = 0, naechstes = wurf.eins();
                for (std::size_t i = 0; i < voll; ++i)
                {
                    const double t = (double) i, bisher = dichte * t * t * t / 3.0;
                    double wert = 0;
                    while (naechstes <= bisher)
                    {
                        const double a = 0.6 + 0.8 * wurf.eins();
                        wert += wurf.eins() < 0.5 ? -a : a;
                        zelle += 1.0;
                        naechstes = zelle + wurf.eins();
                    }
                    if (wert != 0) wert /= std::sqrt (1.0533 * dichte * t * t);   // energy 1 per sample on average
                    (kanal == 0 ? erregung[i].r : erregung[i].i) = wert;
                }
            }
            for (std::size_t i = 0; i < laenge; ++i) { erregung[i].r *= huelle[i]; erregung[i].i *= huelle[i]; }
        }

        // Time-varying filter: overlapping windows of the excitation, each with the spectrum the
        // decay has reached at its centre. rate = energy decay per second, channel and bin.
        static constexpr std::size_t fenster = 1024, sprung = 256, block = 2048;
        std::vector<Z> filtere (const Fft& fft, const std::array<std::vector<double>, 2>& rate, const std::vector<double>& farbe,
                                const std::vector<double>& eigen, const std::vector<double>& quer) const
        {
            std::vector<Z> aus (laenge), x (block);
            std::vector<double> w (fenster);
            for (std::size_t i = 0; i < fenster; ++i)
                w[i] = (1.0 - std::cos (2.0 * pi * (double) i / (double) fenster)) * 0.25 / (double) block;   // sums to 1 / block
            for (std::ptrdiff_t start = -(std::ptrdiff_t) (fenster - sprung); start < (std::ptrdiff_t) laenge; start += (std::ptrdiff_t) sprung)
            {
                std::fill (x.begin(), x.end(), Z {});
                for (std::size_t i = 0; i < fenster; ++i)
                {
                    const auto p = start + (std::ptrdiff_t) i;
                    if (p >= 0 && p < (std::ptrdiff_t) laenge) x[i] = { erregung[(std::size_t) p].r * w[i], erregung[(std::size_t) p].i * w[i] };
                }
                fft.vor (x.data());
                const double t = ((double) start + (double) fenster * 0.5) / takt;
                x[0] = {}; x[block / 2] = {};
                for (std::size_t k = 1; k < block / 2; ++k)
                {
                    if (farbe[k] <= 0) { x[k] = {}; x[block - k] = {}; continue; }
                    const double gl = farbe[k] * std::exp (-0.5 * rate[0][k] * t), gr = farbe[k] * std::exp (-0.5 * rate[1][k] * t);
                    // both channels are real: split, mix symmetrically (coherence), pack again
                    const Z p = x[k], q = x[block - k];
                    const Z a { 0.5 * (p.r + q.r), 0.5 * (p.i - q.i) }, b { 0.5 * (p.i + q.i), 0.5 * (q.r - p.r) };
                    const double e = eigen[k], u = quer[k];
                    const Z l { gl * (e * a.r + u * b.r), gl * (e * a.i + u * b.i) }, r { gr * (u * a.r + e * b.r), gr * (u * a.i + e * b.i) };
                    x[k]         = { l.r - r.i, l.i + r.r };
                    x[block - k] = { l.r + r.i, r.r - l.i };
                }
                fft.zurueck (x.data());
                constexpr auto halb = (std::ptrdiff_t) (block - fenster) / 2;   // zero-phase filter: half before, half behind
                for (std::ptrdiff_t i = -halb; i < (std::ptrdiff_t) fenster + halb; ++i)
                {
                    const auto p = start + i;
                    if (p < 0 || p >= (std::ptrdiff_t) laenge) continue;
                    const Z& v = x[(std::size_t) (i + (std::ptrdiff_t) block) % block];
                    aus[(std::size_t) p].r += v.r; aus[(std::size_t) p].i += v.i;
                }
            }
            for (std::size_t i = 0; i < 12 && i < laenge; ++i)      // the filters ring before 0: soft start
            {
                const double g = 0.5 * (1.0 - std::cos (pi * (double) i / 12.0));
                aus[i].r *= g; aus[i].i *= g;
            }
            // high-pass (bilinear Butterworth), both channels
            const double k = std::tan (pi * tiefHz / takt), n = 1.0 / (1.0 + std::sqrt (2.0) * k + k * k);
            const double a1 = 2.0 * (k * k - 1.0) * n, a2 = (1.0 - std::sqrt (2.0) * k + k * k) * n;
            Z s1, s2;
            for (auto& v : aus)
            {
                const Z y { n * v.r + s1.r, n * v.i + s1.i };
                s1 = { -2.0 * n * v.r - a1 * y.r + s2.r, -2.0 * n * v.i - a1 * y.i + s2.i };
                s2 = { n * v.r - a2 * y.r, n * v.i - a2 * y.i };
                v = y;
            }
            return aus;
        }
    };

    // windowed sinc, 80 taps, about 120 dB; content ends at 21.5 kHz so the skirt may pass 24 kHz
    std::vector<double> resample (const std::vector<double>& x, double sr)
    {
        const auto ziel = (std::int64_t) std::llround (sr), quell = (std::int64_t) takt;
        if (ziel == quell) return x;
        constexpr int taps = 80, halb = taps / 2;
        const auto g = std::gcd (ziel, quell);
        const std::int64_t L = ziel / g, M = quell / g;             // position of sample n = n M / L
        const auto phasen = (std::size_t) std::min<std::int64_t> (L, 1024);
        const bool genau = (std::int64_t) phasen == L;
        const auto bessel = [] (double v) { double s = 1, t = 1; for (int k = 1; k < 60; ++k) { t *= v * v / (4.0 * k * k); s += t; } return s; };
        const double beta = 11.0, unten = bessel (beta);
        std::vector<double> h ((phasen + 1) * taps);
        for (std::size_t p = 0; p <= phasen; ++p)
            for (int m = 0; m < taps; ++m)
            {
                const double d = (double) (m - (halb - 1)) - (double) p / (double) phasen, q = d / halb;
                const double w = std::abs (q) < 1.0 ? bessel (beta * std::sqrt (1.0 - q * q)) / unten : 0.0;
                h[p * taps + (std::size_t) m] = w * (std::abs (d) < 1e-12 ? 1.0 : std::sin (pi * d) / (pi * d));
            }
        std::vector<double> rand (x.size() + 2 * taps);             // zeros around, no edge cases below
        std::copy (x.begin(), x.end(), rand.begin() + taps);
        std::vector<double> y ((std::size_t) (((std::int64_t) x.size() * L + M - 1) / M));
        std::int64_t ganz = 0, rest = 0;
        for (auto& v : y)
        {
            const double* q = rand.data() + taps + ganz - (halb - 1);
            const double lage = genau ? 0.0 : (double) rest * (double) phasen / (double) L;
            const auto p = genau ? (std::size_t) rest : std::min (phasen - 1, (std::size_t) lage);
            const double* a = h.data() + p * taps;
            const auto falte = [q] (const double* f)
            {
                double s0 = 0, s1 = 0, s2 = 0, s3 = 0;
                for (int m = 0; m < taps; m += 4) { s0 += f[m] * q[m]; s1 += f[m + 1] * q[m + 1]; s2 += f[m + 2] * q[m + 2]; s3 += f[m + 3] * q[m + 3]; }
                return s0 + s1 + s2 + s3;
            };
            v = falte (a);
            if (! genau) v += (falte (a + taps) - v) * (lage - (double) p);
            rest += M;
            ganz += rest / L;
            rest %= L;
        }
        return y;
    }
}

std::array<double, baender> absorptionAusDrei (double tief, double mitte, double hoch)
{
    // interpolate the Eyring exponent -ln (1 - alpha): this is what the decay is proportional to
    const auto ex = [] (double a) { return -std::log (1.0 - std::clamp (a, 0.01, 0.95)); };
    const std::array<double, 3> x { std::log2 (125.0), std::log2 (1000.0), std::log2 (4000.0) }, y { ex (tief), ex (mitte), ex (hoch) };
    std::array<double, baender> a {};
    const auto o = oktaven();
    for (std::size_t b = 0; b < (std::size_t) baender; ++b) a[b] = glatt (x, y, o[b]);
    // outside the table: half the slope of the neighbouring octave, then half again
    const double unten = 0.5 * (a[1] - a[2]), oben = 0.5 * (a[6] - a[5]);
    a[0] = a[1] + std::clamp (unten, -0.3 * a[1], 0.3 * a[1]);
    a[7] = a[6] + std::clamp (oben, -0.3 * a[6], 0.3 * a[6]);
    a[8] = a[7] + 0.5 * (a[7] - a[6]);
    for (auto& v : a) v = std::clamp (1.0 - std::exp (-v), 0.01, 0.95);
    return a;
}

Raum raumAusDrei (double breite, double tiefe, double hoehe, double alphaTief, double alphaMitte, double alphaHoch)
{
    return { breite, tiefe, hoehe, absorptionAusDrei (alphaTief, alphaMitte, alphaHoch) };
}

double nachhallzeit (const Raum& raum, double hz)
{
    static const auto o = oktaven();
    std::array<double, baender> e {};
    for (std::size_t b = 0; b < (std::size_t) baender; ++b) e[b] = -std::log (1.0 - std::clamp (raum.alpha[b], 0.01, 0.95));
    const double b = std::max (1.0, raum.breite), t = std::max (1.0, raum.tiefe), h = std::max (1.0, raum.hoehe);
    const double v = b * t * h, s = 2.0 * (b * t + b * h + t * h);
    return std::clamp (0.161 * v / (s * glatt (o, e, std::log2 (std::max (1.0, hz))) + luft (hz) * v), 0.1, 30.0);
}

double kohaerenz (double hz)
{
    // diffuse field between two points 28 cm apart: sin (x) / x, damped above 700 Hz
    // so that the mono sum gets no broad negative region
    const double x = 2.0 * pi * hz * 0.28 / schall, d = hz / 700.0;
    return (x < 1e-6 ? 1.0 : std::sin (x) / x) / std::sqrt (1.0 + d * d * d * d);
}

Antwort berechne (const Raum& raum, double samplerate, double maxSekunden)
{
    samplerate = std::clamp (samplerate, 8000.0, 1536000.0);
    Antwort antwort;
    Bau bau;
    bau.volumen = std::max (1.0, raum.breite) * std::max (1.0, raum.tiefe) * std::max (1.0, raum.hoehe);
    bau.misch = std::clamp (std::sqrt (bau.volumen) * 0.001, 0.005, 0.16);
    bau.bandEnde = std::min (21500.0, 0.4875 * samplerate);
    antwort.mischzeit = bau.misch;
    antwort.lautheitsAusgleich = std::sqrt (takt / samplerate);

    double laengstes = 0;
    for (std::size_t b = 0; b < (std::size_t) baender; ++b)
        laengstes = std::max (laengstes, antwort.nachhallMitte[b] = nachhallzeit (raum, mitten[b]));
    // -75 dB, the last fifth fades out completely
    const double dauer = std::min (std::max (0.3, bau.misch + 1.25 * laengstes), std::max (0.3, maxSekunden));
    bau.laenge = (std::size_t) (dauer * takt);
    bau.erzeuge();
    const std::size_t laenge = bau.laenge;

    // ---- target: energy over time and frequency on a coarse grid (24 points per octave)
    constexpr int feinProOktave = 24, fein = 270;    // 10 Hz .. 24 kHz
    const auto feinHz = [] (double i) { return 10.0 * std::exp2 (i / feinProOktave); };
    const auto bandgrenze = [&] (double f)           // amplitude 1 -> 0 over the last 7 %
    {
        const double u = std::clamp ((f / bau.bandEnde - 0.93) / 0.07, 0.0, 1.0);
        return 0.5 * (1.0 + std::cos (pi * u));
    };
    constexpr std::size_t schritt = 48;              // 1 ms
    const std::size_t zeiten = laenge / schritt;
    std::vector<double> h2 (zeiten), zielspektrum (fein);
    for (std::size_t i = 0; i < zeiten; ++i) h2[i] = bau.huelle[i * schritt + schritt / 2] * bau.huelle[i * schritt + schritt / 2];
    std::array<std::vector<double>, baender> zielBand;
    for (auto& z : zielBand) z.assign (zeiten, 0.0);
    for (int i = 0; i < fein; ++i)
    {
        const double f = feinHz (i), grenze = bandgrenze (f);
        const double farbe = quelle (f) * grenze * grenze * hochpass (f), abfall = std::exp (-abfall60 * 0.001 / nachhallzeit (raum, f));
        std::array<double, baender> g {};
        for (std::size_t b = 0; b < (std::size_t) baender; ++b) g[b] = oktavfilter (f, mitten[b]) * f;   // log grid: width ~ f
        double e = farbe * std::sqrt (abfall), summe = 0;
        for (std::size_t k = 0; k < zeiten && e > 1e-30; ++k, e *= abfall)
        {
            const double v = e * h2[k];
            summe += v;
            for (std::size_t b = 0; b < (std::size_t) baender; ++b) if (g[b] > 1e-6 * f) zielBand[b][k] += g[b] * v;
        }
        zielspektrum[(std::size_t) i] = summe;
    }
    for (std::size_t b = 0; b < (std::size_t) baender; ++b) antwort.nachhall[b] = t30 (zielBand[b], 0.001);

    // ---- synthesis, measured and corrected: a single random realisation of a short room is
    //      off by 10-20 % in the bass, so the decay is steered to what is really measured
    const Fft klein (Bau::block);
    constexpr std::size_t kern = 16384;              // length of the colour correction
    constexpr std::size_t cepstrum = 65536;
    const Fft gross (std::max (cepstrum, zweierpotenz (laenge + kern)));
    const std::size_t N = gross.groesse();
    const double binHz = takt / (double) N;
    constexpr std::size_t bins = Bau::block / 2;
    std::vector<double> rate0 (bins), farbe (bins), eigen (bins), quer (bins);
    for (std::size_t k = 0; k < bins; ++k)
    {
        const double f = (double) k * takt / (double) Bau::block, c = kohaerenz (f);
        rate0[k] = abfall60 / nachhallzeit (raum, f);
        farbe[k] = std::sqrt (quelle (f)) * bandgrenze (f);
        eigen[k] = 0.5 * (std::sqrt (1.0 + c) + std::sqrt (1.0 - c));
        quer[k]  = 0.5 * (std::sqrt (1.0 + c) - std::sqrt (1.0 - c));
    }
    // colour: every channel follows the smooth target in third octaves (minimum phase)
    const auto faerbe = [&] (std::vector<Z>& spektrum)
    {
        constexpr int punkte = 60;                   // centres 22 Hz .. 20 kHz, 6 per octave
        const auto punktHz = [] (double i) { return 22.0 * std::exp2 (i / 6.0); };
        const auto zielBei = [&] (double f)
        {
            const double u = std::clamp (std::log2 (f / 10.0) * feinProOktave, 0.0, (double) fein - 1.001);
            const auto k = (std::size_t) u;
            return zielspektrum[k] + (zielspektrum[k + 1] - zielspektrum[k]) * (u - (double) k);
        };
        std::array<std::array<double, punkte>, 2> korrektur {};
        double mittel = 0;
        for (int i = 0; i < punkte; ++i)
        {
            const double m = punktHz (i);
            double el = 0, er = 0, soll = 0;
            const auto von = (std::size_t) (m * std::exp2 (-0.25) / binHz) + 1, bis = std::min (N / 2 - 1, (std::size_t) (m * std::exp2 (0.25) / binHz));
            for (std::size_t k = von; k <= bis; ++k)
            {
                const double f = (double) k * binHz, c = std::cos (2.0 * pi * std::log2 (f / m)), w = c * c;
                const Z p = spektrum[k], q = spektrum[N - k];
                el += w * 0.25 * ((p.r + q.r) * (p.r + q.r) + (p.i - q.i) * (p.i - q.i));
                er += w * 0.25 * ((p.i + q.i) * (p.i + q.i) + (q.r - p.r) * (q.r - p.r));
                soll += w * zielBei (f);
            }
            korrektur[0][(std::size_t) i] = soll > 0 && el > 0 ? std::log (soll / el) : 0.0;
            korrektur[1][(std::size_t) i] = soll > 0 && er > 0 ? std::log (soll / er) : 0.0;
            mittel += korrektur[0][(std::size_t) i] + korrektur[1][(std::size_t) i];
        }
        mittel /= 2.0 * punkte;                      // the overall level is set at the end
        constexpr std::size_t C = cepstrum;
        std::vector<Z> filter (N);
        for (std::size_t kanal = 0; kanal < 2; ++kanal)
        {
            std::vector<Z> z (C);
            for (std::size_t k = 0; k <= C / 2; ++k)
            {
                const double u = std::clamp (6.0 * std::log2 (std::max (1.0, (double) k * takt / (double) C) / 22.0), 0.0, (double) punkte - 1.001);
                const auto j = (std::size_t) u;
                const auto& q = korrektur[kanal];
                const double wert = std::clamp (q[j] + (q[j + 1] - q[j]) * (u - (double) j) - mittel, -2.3, 2.3);   // +/- 10 dB
                z[k].r = 0.5 * wert;                 // ln amplitude
                if (k > 0 && k < C / 2) z[C - k] = z[k];
            }
            gross.zurueck (z.data(), C);
            for (std::size_t k = 0; k < C; ++k)
                z[k] = { z[k].r / (double) C * (k == 0 || k == C / 2 ? 1.0 : k < C / 2 ? 2.0 : 0.0), 0.0 };
            gross.vor (z.data(), C);
            for (auto& v : z) { const double a = std::exp (v.r); v = { a * std::cos (v.i), a * std::sin (v.i) }; }
            gross.zurueck (z.data(), C);
            for (std::size_t k = 0; k < kern; ++k)
            {
                const double w = k < kern / 2 ? 1.0 : 0.5 * (1.0 + std::cos (pi * (double) (k - kern / 2) / (double) (kern / 2)));
                (kanal == 0 ? filter[k].r : filter[k].i) = z[k].r * w / (double) C;
            }
        }
        gross.vor (filter.data());
        const auto mal = [] (Z a, Z b) { return Z { a.r * b.r - a.i * b.i, a.r * b.i + a.i * b.r }; };
        spektrum[0] = {}; spektrum[N / 2] = {};
        for (std::size_t k = 1; k < N / 2; ++k)
        {
            const auto teile = [k, N] (const std::vector<Z>& v, Z& a, Z& b)
            {
                const Z p = v[k], q = v[N - k];
                a = { 0.5 * (p.r + q.r), 0.5 * (p.i - q.i) };
                b = { 0.5 * (p.i + q.i), 0.5 * (q.r - p.r) };
            };
            Z l, r, fl, fr;
            teile (spektrum, l, r);
            teile (filter, fl, fr);
            l = mal (l, fl); r = mal (r, fr);
            spektrum[k]     = { l.r - r.i, l.i + r.r };
            spektrum[N - k] = { l.r + r.i, r.r - l.i };
        }
    };

    std::array<std::array<double, baender>, 2> faktor {};
    for (auto& f : faktor) f.fill (1.0);
    std::array<std::vector<double>, 2> rate { rate0, rate0 };
    const auto o = oktaven();
    std::vector<Z> spektrum, bestes;
    double besterFehler = 1e9;
    for (int runde = 0; runde < 6 && besterFehler > 0.02; ++runde)
    {
        for (std::size_t kanal = 0; kanal < 2; ++kanal)
            for (std::size_t k = 1; k < bins; ++k)
                rate[kanal][k] = rate0[k] * glatt (o, faktor[kanal], std::log2 ((double) k * takt / (double) Bau::block));
        spektrum = bau.filtere (klein, rate, farbe, eigen, quer);
        spektrum.resize (N);
        gross.vor (spektrum.data());
        faerbe (spektrum);
        double fehler = 0;
        for (std::size_t b = 0; b < (std::size_t) baender; ++b)
        {
            // band-pass and decimation in one: inverse FFT of the lowest M bins only
            const std::size_t M = std::min (N, zweierpotenz ((std::size_t) (5.6 * mitten[b] / binHz)));
            std::vector<Z> z (M);
            for (std::size_t k = 1; k < M / 2; ++k)
            {
                const double g = std::sqrt (oktavfilter ((double) k * binHz, mitten[b]));
                z[k]     = { spektrum[k].r * g, spektrum[k].i * g };
                z[M - k] = { spektrum[N - k].r * g, spektrum[N - k].i * g };
            }
            gross.zurueck (z.data(), M);
            std::array<std::vector<double>, 2> e { std::vector<double> (zeiten), std::vector<double> (zeiten) };
            const double proMs = (double) M / (double) N * (double) schritt;
            for (std::size_t i = 0; i < M; ++i)
            {
                const auto k = (std::size_t) ((double) i / proMs);
                if (k < zeiten) { e[0][k] += z[i].r * z[i].r; e[1][k] += z[i].i * z[i].i; }
            }
            for (std::size_t kanal = 0; kanal < 2; ++kanal)
            {
                const double q = t30 (e[kanal], 0.001) / antwort.nachhall[b];
                if (! (q > 0)) continue;
                fehler = std::max (fehler, std::abs (q - 1.0));
                faktor[kanal][b] = std::clamp (faktor[kanal][b] * q, 0.6, 1.6);
            }
        }
        if (fehler < besterFehler) { besterFehler = fehler; bestes = spektrum; }
    }
    spektrum = std::move (bestes);
    gross.zurueck (spektrum.data());

    // ---- last 5 ms to exactly zero, other sample rate, energy 1 per channel
    std::vector<double> l (laenge), r (laenge);
    constexpr std::size_t ende = 240;
    for (std::size_t i = 0; i < laenge; ++i)
    {
        const double g = i + ende < laenge ? 1.0 : 0.5 * (1.0 - std::cos (pi * (double) (laenge - 1 - i) / (double) ende));
        l[i] = spektrum[i].r * g;
        r[i] = spektrum[i].i * g;
    }
    antwort.l = resample (l, samplerate);
    antwort.r = resample (r, samplerate);
    for (auto* k : { &antwort.l, &antwort.r })
    {
        double e = 0;
        for (double v : *k) e += v * v;
        const double g = e > 0 ? 1.0 / std::sqrt (e) : 0.0;
        for (double& v : *k) v *= g;
    }
    return antwort;
}
}
