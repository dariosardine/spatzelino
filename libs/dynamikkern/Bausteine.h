#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>
#ifdef __GNUC__
 #pragma GCC diagnostic ignored "-Wfloat-equal"
#endif

// Small parts of the dynamics core. Everything is double, no allocation after "bereite".
namespace Dyn
{
constexpr double nep = 0.11512925464970229;      // ln(10)/20
inline double faktor (double db) noexcept { return db == 0 ? 1.0 : std::exp (db * nep); }
inline double inDb (double x) noexcept { return std::log (std::max (x, 1e-10)) / nep; }      // -200 dB is the bottom
inline double koeff90 (double samples) noexcept { return samples < 0.5 ? 1.0 : 1 - std::exp (-2.302585092994046 / samples); }   // 90 % after this many samples

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    struct Speicher { double s1 = 0, s2 = 0; };
    double operator() (double x, Speicher& s) const noexcept { const double y = b0 * x + s.s1; s.s1 = b1 * x - a1 * y + s.s2; s.s2 = b2 * x - a2 * y; return y; }
    double betrag (double w) const noexcept       // magnitude at w = 2 pi f / fs
    {
        const double c = std::cos (w), s = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
        const double zr = b0 + b1 * c + b2 * c2, zi = b1 * s + b2 * s2, nr = 1 + a1 * c + a2 * c2, ni = a1 * s + a2 * s2;
        return std::sqrt ((zr * zr + zi * zi) / (nr * nr + ni * ni));
    }
    Biquad mal (double g) const { auto b = *this; b.b0 *= g; b.b1 *= g; b.b2 *= g; return b; }

    enum Form { tiefpass, hochpass, bandpass, sperre, allpass, glocke, tiefShelf, hochShelf };
    static Biquad baue (Form f, double fs, double hz, double q, double db = 0)
    {
        const double w = 2 * std::numbers::pi * std::clamp (hz, 1.0, fs * 0.49) / fs, c = std::cos (w), al = std::sin (w) / (2 * q), A = std::pow (10.0, db / 40), r = 2 * std::sqrt (A) * al;
        double b0 = 1, b1 = 0, b2 = 0, a0 = 1 + al, a1 = -2 * c, a2 = 1 - al;
        switch (f)
        {
            case tiefpass: b1 = 1 - c; b0 = b2 = b1 / 2; break;
            case hochpass: b0 = b2 = (1 + c) / 2; b1 = -1 - c; break;
            case bandpass: b0 = al; b2 = -al; break;
            case sperre: b1 = -2 * c; b2 = 1; break;
            case allpass: b0 = 1 - al; b1 = -2 * c; b2 = 1 + al; break;
            case glocke: b0 = 1 + al * A; b1 = -2 * c; b2 = 1 - al * A; a0 = 1 + al / A; a2 = 1 - al / A; break;
            case tiefShelf: b0 = A * (A + 1 - (A - 1) * c + r); b1 = 2 * A * (A - 1 - (A + 1) * c); b2 = A * (A + 1 - (A - 1) * c - r);
                            a0 = A + 1 + (A - 1) * c + r; a1 = -2 * (A - 1 + (A + 1) * c); a2 = A + 1 + (A - 1) * c - r; break;
            case hochShelf: b0 = A * (A + 1 + (A - 1) * c + r); b1 = -2 * A * (A - 1 + (A + 1) * c); b2 = A * (A + 1 + (A - 1) * c - r);
                            a0 = A + 1 - (A - 1) * c + r; a1 = 2 * (A - 1 - (A + 1) * c); a2 = A + 1 - (A - 1) * c - r; break;
        }
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }
    static Biquad ersterOrdnung (bool hoch, double fs, double hz)
    {
        const double k = std::tan (std::numbers::pi * std::clamp (hz, 1.0, fs * 0.49) / fs), n = 1 / (1 + k);
        return hoch ? Biquad { n, -n, 0, (k - 1) * n, 0 } : Biquad { k * n, k * n, 0, (k - 1) * n, 0 };
    }
    static Biquad sanftesShelf (double fs, double hz, double db)      // first order high shelf, centre at hz
    {
        const double g = faktor (db), r = std::sqrt (g), k = std::tan (std::numbers::pi * std::min (hz, fs * 0.49) / fs), n = 1 / (1 + r * k);
        return { (g + r * k) * n, (r * k - g) * n, 0, (r * k - 1) * n, 0 };
    }
};

// Filters in front of the detector. They never touch the sound.
class SteuerFilter
{
public:
    void leere() { n = 0; }
    int anzahl() const { return n; }
    void fuege (const Biquad& b, int kanal = 0) { if (n < (int) stufen.size()) { stufen[(size_t) n].b = b; stufen[(size_t) n++].kanal = kanal; } }
    void schnitt (bool hoch, double fs, double hz, int ordnung, int kanal = 0)          // Butterworth, 6 dB/oct per order
    {
        if (ordnung & 1) fuege (Biquad::ersterOrdnung (hoch, fs, hz), kanal);
        for (int k = 0; k < ordnung / 2; ++k)
            fuege (Biquad::baue (hoch ? Biquad::hochpass : Biquad::tiefpass, fs, hz, 1 / (2 * std::cos (std::numbers::pi * ((ordnung & 1) ? k + 1.0 : k + 0.5) / ordnung))), kanal);
    }
    void neigung (double fs, double dbProOktave, double mitte = 1000, int kanal = 0)
    {
        Biquad s[5]; double g = 1; const double hz[5] = { 62.5, 250, 1000, 4000, 16000 };
        for (int i = 0; i < 5; ++i) { s[i] = Biquad::sanftesShelf (fs, hz[i], 2 * dbProOktave); g *= s[i].betrag (2 * std::numbers::pi * std::min (mitte, fs * 0.45) / fs); }
        s[0] = s[0].mal (1 / g);
        for (auto& b : s) fuege (b, kanal);
    }
    void lautheit (double fs)                                                            // K curve of BS.1770, for every sample rate
    {
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196, K = std::tan (std::numbers::pi * f0 / fs), Vh = std::pow (10.0, G / 20), Vb = std::pow (Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K;
            fuege ({ (Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 });
        }
        const double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan (std::numbers::pi * f0 / fs), a0 = 1 + K / Q + K * K;
        fuege ({ 1, -2, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 });
    }
    void rechne (double& a, double& b, bool ms) noexcept      // ms: a and b are already middle and side
    {
        for (int i = 0; i < n; ++i)
        {
            auto& s = stufen[(size_t) i];
            if (s.kanal == 0) { a = s.b (a, s.z[0]); b = s.b (b, s.z[1]); }
            else if (ms) { auto& x = s.kanal == 1 ? a : b; x = s.b (x, s.z[0]); }
            else { double m = (a + b) * 0.5, d = (a - b) * 0.5; auto& x = s.kanal == 1 ? m : d; x = s.b (x, s.z[0]); a = m + d; b = m - d; }
        }
    }
    void still() { for (auto& s : stufen) s.z[0] = s.z[1] = {}; }
    double betragDb (double fs, double hz, int kanal = 0) const
    {
        double g = 1; for (int i = 0; i < n; ++i) if (stufen[(size_t) i].kanal == 0 || stufen[(size_t) i].kanal == kanal) g *= stufen[(size_t) i].b.betrag (2 * std::numbers::pi * hz / fs);
        return inDb (g);
    }
private:
    struct Stufe { Biquad b; int kanal = 0; Biquad::Speicher z[2]; };
    std::array<Stufe, 160> stufen; int n = 0;
};

// Highest value between the samples: 8 positions, 16 samples of context
class ZwischenSpitze
{
public:
    double operator() (double x) noexcept
    {
        r[(size_t) p] = r[(size_t) p + 16] = x; p = (p + 1) & 15;
        const double* v = r.data() + p; double h = 0;
        const auto& t = tafel();
        for (const auto& f : t) { double s = 0; for (int i = 0; i < 16; ++i) s += f[(size_t) i] * v[i]; h = std::max (h, std::abs (s)); }
        return h;
    }
    void still() { r = {}; }
private:
    using Tafel = std::array<std::array<double, 16>, 8>;
    static const Tafel& tafel()
    {
        static const Tafel t = [] { Tafel k {}; for (int ph = 0; ph < 8; ++ph) { double s = 0; for (int i = 0; i < 16; ++i) { const double d = i - 7 - ph / 8.0, x = std::numbers::pi * d; const double w = std::cos (std::numbers::pi * d / 17); k[(size_t) ph][(size_t) i] = (d == 0 ? 1 : std::sin (x) / x) * w * w; s += k[(size_t) ph][(size_t) i]; } for (auto& v : k[(size_t) ph]) v /= s; } return k; }();
        return t;
    }
    std::array<double, 32> r {}; int p = 0;
};

// ---------------------------------------------------------------- static curve
struct Kennlinie
{
    enum Knee { bogen, hart, sKurve, ungleich };
    double schwelle = 0, k = 0, kEnde = 0, knee = 6; int form = bogen;    // k = slope, 1 - 1/ratio
    static constexpr double gleitweg = 20;                                // dB over the threshold until the end ratio is reached

    double operator() (double L) const noexcept                           // level in dB, gain in dB
    {
        const double u = L - schwelle; if (k == 0 && kEnde <= k) return 0;
        const double w = form == hart ? 0 : knee, ab = form == ungleich ? w * 0.75 : w * 0.5;
        if (u <= -ab) return 0;
        double f;                                                         // "effective" dB over the threshold
        if (u >= w - ab) f = u;
        else { const double t = (u + ab) / w; f = form == sKurve ? w * (t * t * t - t * t * t * t * 0.5) : form == ungleich ? w * t * t * t * t * 0.25 : w * t * t * 0.5; }
        if (kEnde > k) { const double s = std::min (f, gleitweg); return -(k * f + (kEnde - k) * (s * s / (2 * gleitweg) + (f - s))); }
        return -k * f;
    }
    double steigung() const noexcept { return std::max (k, kEnde); }
};

// The curve for a detector that listens behind the gain: level behind the gain in, gain out, so that input to output still is the curve above.
class RueckKurve
{
public:
    void baue (Kennlinie c, double h)
    {
        const double grenze = 0.97 / h; c.k = std::min (c.k, grenze); c.kEnde = std::min (c.kEnde, grenze);
        double L = von, weite = 0.05; size_t i = 0; double vorL = von, vorG = 0;
        for (; i < g.size();)
        {
            const double G = c (L), y = L + h * G, ziel = von + schritt * (double) i;
            if (y >= ziel) { const double t = y > vorL ? (ziel - vorL) / (y - vorL) : 1; g[i++] = vorG + (G - vorG) * std::clamp (t, 0.0, 1.0); }
            else { if (y > vorL && L > von) weite = std::clamp (0.05 * weite / (y - vorL), 0.05, 1.5); vorL = y; vorG = G; L += weite; }     // flat parts in longer steps
        }
    }
    double operator() (double L) const noexcept
    {
        const double x = (L - von) / schritt; if (x <= 0) return g.front(); if (x >= (double) g.size() - 1) return g.back();
        const auto i = (size_t) x; return g[i] + (g[i + 1] - g[i]) * (x - (double) i);
    }
private:
    static constexpr double von = -120, schritt = 0.1; std::array<double, 1401> g {};
};

// ---------------------------------------------------------------- movement of the gain in dB
struct Zeitform
{
    enum Form { exponentiell, gleichmaessig, sKurve, erstLangsam };
    int form = 0; double samples = 1;                 // 90 % after this many samples, for the two constant shapes 9 dB
    double c = 1, c2 = 1, rate = 9, tempo = 1, ct = 1, c2t = 1;
    void schneller (double t) noexcept { if (t == tempo) return; tempo = t; ct = t == 1 || c >= 1 ? c : 1 - std::pow (1 - c, t); c2t = t == 1 || c2 >= 1 ? c2 : 1 - std::pow (1 - c2, t); }   // above 1 = faster
    void setze (int f, double n) { form = f; samples = n; c = koeff90 (n); c2 = n < 0.5 ? 1 : 1 - std::exp (-3.889720169867429 / n); rate = 9 / std::max (n, 0.09); tempo = 0; schneller (1); }
};
struct Bewegung
{
    double g = 0, y1 = 0, v = 0; int richtung = 0; double warte = 0;
    void still() { *this = {}; }
    double schritt (double z, const Zeitform& a, const Zeitform& r, double hold) noexcept
    {
        const bool mehr = z < g;                      // more reduction
        if (mehr) warte = hold;
        else if (warte >= 1) { warte -= 1; return g; }
        const int neu = mehr ? 1 : -1; const auto& t = mehr ? a : r;
        if (neu != richtung) { richtung = neu; y1 = g; v = 0; }
        switch (t.form)
        {
            case Zeitform::exponentiell: g += t.ct * (z - g); break;
            case Zeitform::gleichmaessig: g = mehr ? std::max (z, g - t.rate * t.tempo) : std::min (z, g + t.rate * t.tempo); break;
            case Zeitform::sKurve: { const double c = t.c2t; y1 += c * (z - y1); g += c * (y1 - g); break; }
            default: v += 2 * t.rate / std::max (t.samples, 1.0) * t.tempo * t.tempo; g = mehr ? std::max (z, g - v) : std::min (z, g + v); break;
        }
        if (g == z) v = 0;                            // arrived: the next way starts slowly again
        if (z == 0 && g > -1e-6) { g = 0; y1 = 0; }
        return g;
    }
};

// Lookahead: the lowest gain of the next samples, started so late that the attack ends exactly at the peak
class Fenster
{
public:
    void bereite (int hoechstens) { groesse = 1; while (groesse < hoechstens + 2) groesse <<= 1; ring.assign ((size_t) groesse, 0.0); folge.assign ((size_t) groesse, 0); still(); }
    void still() { std::fill (ring.begin(), ring.end(), 0.0); i = 0; gelegt = 0; kopf = ende = 0; }
    double schritt (double z, int verzoegert, int breite) noexcept
    {
        const int maske = groesse - 1; ring[(size_t) (i & maske)] = z;
        const std::int64_t jetzt = i - verzoegert;
        for (gelegt = std::max (gelegt, i - groesse + 1); gelegt <= jetzt; ++gelegt)
        {
            const double v = ring[(size_t) (gelegt & maske)];
            while (ende > kopf && ring[(size_t) (folge[(size_t) ((ende - 1) & maske)] & maske)] >= v) --ende;
            folge[(size_t) (ende++ & maske)] = gelegt;
        }
        while (ende > kopf && folge[(size_t) (kopf & maske)] < jetzt - breite) ++kopf;
        ++i;
        return ende > kopf ? ring[(size_t) (folge[(size_t) (kopf & maske)] & maske)] : 0;
    }
private:
    std::vector<double> ring; std::vector<std::int64_t> folge; int groesse = 1; std::int64_t i = 0, gelegt = 0, kopf = 0, ende = 0;
};

class Verzoegerung
{
public:
    void bereite (int hoechstens) { r.assign ((size_t) hoechstens + 1, 0.0); p = 0; }
    void still() { std::fill (r.begin(), r.end(), 0.0); }
    double schritt (double x, int n) noexcept
    {
        if (n <= 0) { return x; }
        r[p] = x; const size_t l = r.size(); const double y = r[(p + l - (size_t) n) % l]; p = p + 1 == l ? 0 : p + 1; return y;
    }
private:
    std::vector<double> r; size_t p = 0;
};

// Value that glides within about 10 ms and then is exactly the target
struct Gleiter
{
    double ist = 0, ziel = 0, c = 1; bool frisch = true;
    void bereite (double fs) { c = koeff90 (0.01 * fs); frisch = true; }
    void setze (double z) { ziel = z; if (frisch) { ist = z; frisch = false; } }
    double schritt() noexcept { if (ist != ziel) { ist += c * (ziel - ist); if (std::abs (ist - ziel) < 1e-7) ist = ziel; } return ist; }
    bool steht() const noexcept { return ist == ziel; }
};

// Gated loudness of two signals over the same blocks (BS.1770), for an honest comparison
class LautPaar
{
public:
    void bereite (double fs) { f[0].leere(); f[1].leere(); f[0].lautheit (fs); f[1].lautheit (fs); laenge = (int) (fs * 0.1); reihe.reserve (36000); neu(); }
    void neu() { reihe.clear(); n = 0; e[0] = e[1] = 0; f[0].still(); f[1].still(); }
    void rechne (double al, double ar, double bl, double br) noexcept
    {
        f[0].rechne (al, ar, false); f[1].rechne (bl, br, false);
        e[0] += al * al + ar * ar; e[1] += bl * bl + br * br;
        if (++n == laenge) { if (reihe.size() < reihe.capacity()) reihe.push_back ({ e[0] / laenge, e[1] / laenge }); n = 0; e[0] = e[1] = 0; }
    }
    bool genug() const { return reihe.size() >= 10; }
    size_t bloecke() const { return reihe.size(); }
    double unterschied (size_t hoechstens = 1u << 30) const            // dB, second minus first; the gate follows the first one
    {
        const size_t m = reihe.size(), ab = m > hoechstens ? m - hoechstens : 0; if (m < ab + 4) return 0;
        const auto mittel = [&] (double tor, double* aus) { double a = 0, b = 0; int z = 0; for (size_t i = ab; i + 3 < m; ++i) { double x = 0, y = 0; for (size_t k = i; k < i + 4; ++k) { x += reihe[k].a; y += reihe[k].b; } x /= 4; y /= 4; if (x > tor) { a += x; b += y; ++z; } } if (z) { a /= z; b /= z; } aus[0] = a; aus[1] = b; };
        double r[2]; mittel (std::pow (10.0, -6.9309), r); if (r[0] <= 0) return 0;
        mittel (r[0] * 0.1, r); return r[0] > 0 && r[1] > 0 ? 10 * std::log10 (r[1] / r[0]) : 0;
    }
private:
    struct Paar { double a, b; };
    SteuerFilter f[2]; std::vector<Paar> reihe; double e[2] {}; int n = 0, laenge = 4800;
};
}
