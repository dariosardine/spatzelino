#include "Faltung.h"
#include <algorithm>
#include <cmath>
#include <numbers>

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
 #include <emmintrin.h>
 #define KLANGKERN_SSE2 1
#endif

namespace Klangkern::Faltung
{
namespace
{
    // Two doubles at once. SSE2 is part of every x64 processor.
   #ifdef KLANGKERN_SSE2
    struct V { __m128d v; };
    inline V lade (const double* p) noexcept        { return { _mm_loadu_pd (p) }; }
    inline void setzeAb (double* p, V a) noexcept   { _mm_storeu_pd (p, a.v); }
    inline V beide (double x) noexcept              { return { _mm_set1_pd (x) }; }
    inline V operator+ (V a, V b) noexcept          { return { _mm_add_pd (a.v, b.v) }; }
    inline V operator- (V a, V b) noexcept          { return { _mm_sub_pd (a.v, b.v) }; }
    inline V operator* (V a, V b) noexcept          { return { _mm_mul_pd (a.v, b.v) }; }
    inline V erste (V a, V b) noexcept              { return { _mm_unpacklo_pd (a.v, b.v) }; }   // a0 b0
    inline V zweite (V a, V b) noexcept             { return { _mm_unpackhi_pd (a.v, b.v) }; }   // a1 b1
    inline V gedreht (V a) noexcept                 { return { _mm_shuffle_pd (a.v, a.v, 1) }; } // a1 a0
   #else
    struct V { double a, b; };
    inline V lade (const double* p) noexcept        { return { p[0], p[1] }; }
    inline void setzeAb (double* p, V x) noexcept   { p[0] = x.a; p[1] = x.b; }
    inline V beide (double x) noexcept              { return { x, x }; }
    inline V operator+ (V x, V y) noexcept          { return { x.a + y.a, x.b + y.b }; }
    inline V operator- (V x, V y) noexcept          { return { x.a - y.a, x.b - y.b }; }
    inline V operator* (V x, V y) noexcept          { return { x.a * y.a, x.b * y.b }; }
    inline V erste (V x, V y) noexcept              { return { x.a, y.a }; }
    inline V zweite (V x, V y) noexcept             { return { x.b, y.b }; }
    inline V gedreht (V x) noexcept                 { return { x.b, x.a }; }
   #endif

    constexpr int portion = 4096;   // largest number of complex points in one piece of work

    // Complex FFT of M points (power of two, >= 32), split arrays, Stockham radix 4 with one
    // radix 2 pass at the end if needed. Each pass can be computed in ranges of butterflies.
    class Fft
    {
    public:
        struct Pass { int radix, s, n4; size_t tw; };

        void baue (int punkte)
        {
            M = punkte;
            int s = 1;
            for (; M / s >= 4; s *= 4)
            {
                const int n = M / s, n4 = n / 4;
                passe.push_back ({ 4, s, n4, tafel.size() });
                tafel.resize (tafel.size() + 6 * (size_t) n4);
                double* t = tafel.data() + passe.back().tw;
                for (int k = 1; k <= 3; ++k)
                    for (int p = 0; p < n4; ++p)
                    {
                        const double w = -2.0 * std::numbers::pi * (double) (k * p) / (double) n;
                        t[(2 * k - 2) * n4 + p] = std::cos (w);
                        t[(2 * k - 1) * n4 + p] = std::sin (w);
                    }
            }
            if (M / s == 2) passe.push_back ({ 2, s, 0, 0 });
        }

        int stufenZahl() const noexcept          { return (int) passe.size(); }
        int schmetterlinge (int i) const noexcept { return M / passe[(size_t) i].radix; }

        // butterflies von..bis-1 of pass i (von and bis: multiples of the portion or the ends)
        void rechne (int i, int von, int bis, const double* __restrict xr, const double* __restrict xi,
                     double* __restrict yr, double* __restrict yi) const noexcept
        {
            const Pass& a = passe[(size_t) i];
            const int s = a.s;

            if (a.radix == 2)
            {
                for (int q = von; q < bis; q += 2)
                {
                    const V ar = lade (xr + q), ai = lade (xi + q), br = lade (xr + q + s), bi = lade (xi + q + s);
                    setzeAb (yr + q, ar + br);      setzeAb (yi + q, ai + bi);
                    setzeAb (yr + q + s, ar - br);  setzeAb (yi + q + s, ai - bi);
                }
                return;
            }

            const int n4 = a.n4, v = M / 4;
            const double* t = tafel.data() + a.tw;
            const double* w1r = t,          * w1i = t + n4;
            const double* w2r = t + 2 * n4, * w2i = t + 3 * n4;
            const double* w3r = t + 4 * n4, * w3i = t + 5 * n4;

            if (s == 1)      // two butterflies side by side, results interleaved
            {
                for (int p = von; p < bis; p += 2)
                {
                    const V ar = lade (xr + p), ai = lade (xi + p), br = lade (xr + p + v), bi = lade (xi + p + v);
                    const V cr = lade (xr + p + 2 * v), ci = lade (xi + p + 2 * v), dr = lade (xr + p + 3 * v), di = lade (xi + p + 3 * v);
                    const V pr = ar + cr, pi = ai + ci, mr = ar - cr, mi = ai - ci;
                    const V sr = br + dr, si = bi + di, jr = di - bi, ji = br - dr;
                    const V y0r = pr + sr, y0i = pi + si;
                    const V t1r = mr - jr, t1i = mi - ji, t2r = pr - sr, t2i = pi - si, t3r = mr + jr, t3i = mi + ji;
                    const V u1r = lade (w1r + p), u1i = lade (w1i + p), u2r = lade (w2r + p), u2i = lade (w2i + p),
                            u3r = lade (w3r + p), u3i = lade (w3i + p);
                    const V y1r = t1r * u1r - t1i * u1i, y1i = t1r * u1i + t1i * u1r;
                    const V y2r = t2r * u2r - t2i * u2i, y2i = t2r * u2i + t2i * u2r;
                    const V y3r = t3r * u3r - t3i * u3i, y3i = t3r * u3i + t3i * u3r;
                    double* or_ = yr + 4 * p;
                    double* oi_ = yi + 4 * p;
                    setzeAb (or_,     erste (y0r, y1r));  setzeAb (oi_,     erste (y0i, y1i));
                    setzeAb (or_ + 2, erste (y2r, y3r));  setzeAb (oi_ + 2, erste (y2i, y3i));
                    setzeAb (or_ + 4, zweite (y0r, y1r)); setzeAb (oi_ + 4, zweite (y0i, y1i));
                    setzeAb (or_ + 6, zweite (y2r, y3r)); setzeAb (oi_ + 6, zweite (y2i, y3i));
                }
                return;
            }

            for (int j = von; j < bis;)
            {
                const int p = j / s, q0 = j - p * s;
                const int q1 = std::min (s, q0 + (bis - j));
                const V u1r = beide (w1r[p]), u1i = beide (w1i[p]), u2r = beide (w2r[p]), u2i = beide (w2i[p]),
                        u3r = beide (w3r[p]), u3i = beide (w3i[p]);
                for (int q = q0; q < q1; q += 2)
                {
                    const int e = p * s + q, o = 4 * p * s + q;
                    const V ar = lade (xr + e), ai = lade (xi + e), br = lade (xr + e + v), bi = lade (xi + e + v);
                    const V cr = lade (xr + e + 2 * v), ci = lade (xi + e + 2 * v), dr = lade (xr + e + 3 * v), di = lade (xi + e + 3 * v);
                    const V pr = ar + cr, pi = ai + ci, mr = ar - cr, mi = ai - ci;
                    const V sr = br + dr, si = bi + di, jr = di - bi, ji = br - dr;
                    const V t1r = mr - jr, t1i = mi - ji, t2r = pr - sr, t2i = pi - si, t3r = mr + jr, t3i = mi + ji;
                    setzeAb (yr + o, pr + sr);                          setzeAb (yi + o, pi + si);
                    setzeAb (yr + o + s, t1r * u1r - t1i * u1i);        setzeAb (yi + o + s, t1r * u1i + t1i * u1r);
                    setzeAb (yr + o + 2 * s, t2r * u2r - t2i * u2i);    setzeAb (yi + o + 2 * s, t2r * u2i + t2i * u2r);
                    setzeAb (yr + o + 3 * s, t3r * u3r - t3i * u3i);    setzeAb (yi + o + 3 * s, t3r * u3i + t3i * u3r);
                }
                j += q1 - q0;
            }
        }

    private:
        int M = 0;
        std::vector<Pass> passe;
        std::vector<double> tafel;
    };

    // out += x * h (or = for the first partition). Bin 0 holds two real values: DC and Nyquist.
    template <bool erstmals>
    void malnehmen (const double* __restrict xr, const double* __restrict xi, const double* __restrict hr,
                    const double* __restrict hi, double* __restrict yr, double* __restrict yi, int von, int bis) noexcept
    {
        const double alt0r = erstmals ? 0.0 : yr[0], alt0i = erstmals ? 0.0 : yi[0];

        for (int k = von; k < bis; k += 4)
            for (int j = k; j < k + 4; j += 2)
            {
                const V ar = lade (xr + j), ai = lade (xi + j), br = lade (hr + j), bi = lade (hi + j);
                V r = ar * br - ai * bi, i = ar * bi + ai * br;
                if constexpr (! erstmals) { r = r + lade (yr + j); i = i + lade (yi + j); }
                setzeAb (yr + j, r);
                setzeAb (yi + j, i);
            }

        if (von == 0)
        {
            yr[0] = alt0r + xr[0] * hr[0];
            yi[0] = alt0i + xi[0] * hi[0];
        }
    }
}

// One partition size B with FFT size 2B. A "block" job turns the two newest input blocks into the
// next B output samples. It is a fixed list of small pieces; for B > 64 the pieces are spread over
// the B/64 grid steps of one block and the result is used one block later (offset >= 2B).
class Stufe
{
public:
    Stufe (const double* irL, const double* irR, int laenge, int blockLaenge, int versatz, int ende)
        : B (blockLaenge), schritte (blockLaenge / raster),
          teile ((std::min (laenge, ende) - versatz + blockLaenge - 1) / blockLaenge)
    {
        fft.baue (B);
        const size_t n = (size_t) B;

        dreh.resize (2 * n);
        for (int k = 0; k < B; ++k)
        {
            const double w = -std::numbers::pi * (double) k / (double) B;
            dreh[(size_t) k] = std::cos (w);
            dreh[n + (size_t) k] = std::sin (w);
        }

        arbeit.assign (4 * n, 0.0);
        for (int c = 0; c < 2; ++c)
        {
            filter[c].assign (2 * n * (size_t) teile, 0.0);
            fdl[c].assign (2 * n * (size_t) teile, 0.0);
            summe[c].assign (2 * n, 0.0);
            ein[c].assign (3 * n, 0.0);
            aus[c].assign (2 * n, 0.0);
        }

        // filter spectra: [h, 0], scaled by 1/B for the unscaled inverse FFT
        for (int c = 0; c < 2; ++c)
        {
            const double* ir = c == 0 ? irL : irR;
            for (int t = 0; t < teile; ++t)
            {
                std::fill (arbeit.begin(), arbeit.end(), 0.0);
                const int anfang = versatz + t * B;
                const int zahl = std::min (B, std::min (laenge, ende) - anfang);
                for (int i = 0; i < zahl; ++i)
                    arbeit[(size_t) ((i & 1) * B + i / 2)] = ir[anfang + i] / (double) B;

                for (int p = 0; p < fft.stufenZahl(); ++p)
                    durchlauf (p, 0, fft.schmetterlinge (p), false);

                double* ziel = filter[c].data() + 2 * n * (size_t) t;
                nachVorwaerts (ziel, 0, B);
            }
        }
        std::fill (arbeit.begin(), arbeit.end(), 0.0);

        plane();
        leeren();
    }

    void leeren() noexcept
    {
        for (int c = 0; c < 2; ++c)
        {
            std::fill (ein[c].begin(), ein[c].end(), 0.0);
            std::fill (aus[c].begin(), aus[c].end(), 0.0);
        }
        schreib = 0; vorn = 0; fdlPos = 0; gueltig = 0; naechstes = 0;   // old spectra are ignored, not erased
    }

    // the 64 samples of the grid step that just ended
    void fuettere (const double* l, const double* r, long long fertig) noexcept
    {
        const size_t wo = (size_t) (schreib * B) + (size_t) (fertig % schritte) * raster;
        std::copy (l, l + raster, ein[0].data() + wo);
        std::copy (r, r + raster, ein[1].data() + wo);
    }

    // start of grid step number schritt: adds 64 output samples to l and r
    void schrittBeginnt (long long schritt, double* l, double* r) noexcept
    {
        const int i = (int) (schritt % schritte);

        if (i == 0)
        {
            if (schritte > 1) vorn ^= 1;             // the job of the last block is complete
            schreib = (schreib + 1) % 3;
            fdlPos = (fdlPos + 1) % teile;
            gueltig = std::min (gueltig + 1, teile);
            naechstes = 0;
        }

        for (const int grenze = bisStueck[(size_t) i]; naechstes < grenze; ++naechstes)
            fuehreAus (stuecke[(size_t) naechstes]);

        if (schritte == 1) vorn ^= 1;                // no slack: use the result at once

        const double* al = aus[0].data() + (size_t) (vorn * B) + (size_t) i * raster;
        const double* ar = aus[1].data() + (size_t) (vorn * B) + (size_t) i * raster;
        for (int k = 0; k < raster; ++k) { l[k] += al[k]; r[k] += ar[k]; }
    }

private:
    enum class Art { packen, hin, nach, mal, vor, zurueck, entpacken };
    struct Stueck { Art art; int kanal, nr, von, bis; };

    void plane()
    {
        std::vector<double> kosten;
        auto dazu = [&] (Art art, int kanal, int nr, int anzahl, int hoechstens, double jePunkt)
        {
            for (int von = 0; von < anzahl; von += hoechstens)
            {
                const int bis = std::min (anzahl, von + hoechstens);
                stuecke.push_back ({ art, kanal, nr, von, bis });
                kosten.push_back (jePunkt * (double) (bis - von));
            }
        };
        auto fftDazu = [&] (Art art, int kanal)
        {
            for (int p = 0; p < fft.stufenZahl(); ++p)
            {
                const int zahl = fft.schmetterlinge (p), radix = B / zahl;
                dazu (art, kanal, p, zahl, portion / radix, radix == 4 ? 6.0 : 2.0);
            }
        };

        for (int c = 0; c < 2; ++c)
        {
            dazu (Art::packen, c, 0, B, portion, 0.7);
            fftDazu (Art::hin, c);
            dazu (Art::nach, c, 0, B, portion, 2.5);
        }
        for (int c = 0; c < 2; ++c)
            for (int t = 0; t < teile; ++t)
                dazu (Art::mal, c, t, B, portion, 1.5);
        for (int c = 0; c < 2; ++c)
        {
            dazu (Art::vor, c, 0, B, portion, 2.5);
            fftDazu (Art::zurueck, c);
            dazu (Art::entpacken, c, 0, B, portion, 0.7);
        }

        double gesamt = 0;
        for (double k : kosten) gesamt += k;

        bisStueck.resize ((size_t) schritte);
        double bisher = 0;
        size_t j = 0;
        for (int i = 0; i < schritte; ++i)
        {
            const double ziel = gesamt * (double) (i + 1) / (double) schritte;
            while (j < stuecke.size() && bisher + 0.5 * kosten[j] < ziel) bisher += kosten[j++];
            bisStueck[(size_t) i] = (int) (i == schritte - 1 ? stuecke.size() : j);
        }
    }

    // pass p of the FFT in the work buffers; reversed = inverse transform (real and imaginary swapped)
    void durchlauf (int p, int von, int bis, bool umgekehrt) noexcept
    {
        double* a = arbeit.data() + ((p & 1) != 0 ? 2 * B : 0);
        double* b = arbeit.data() + ((p & 1) != 0 ? 0 : 2 * B);
        const int re = umgekehrt ? B : 0, im = umgekehrt ? 0 : B;
        fft.rechne (p, von, bis, a + re, a + im, b + re, b + im);
    }

    const double* ergebnis() const noexcept { return arbeit.data() + ((fft.stufenZahl() & 1) != 0 ? 2 * B : 0); }

    // spectrum of the 2B real samples from the spectrum of the B packed complex ones
    void nachVorwaerts (double* ziel, int von, int bis) const noexcept
    {
        const double* zr = ergebnis();
        const double* zi = zr + B;
        const double* wr = dreh.data();
        const double* wi = wr + B;
        double* xr = ziel;
        double* xi = ziel + B;

        int k = von;
        if (k == 0) { xr[0] = zr[0] + zi[0]; xi[0] = zr[0] - zi[0]; k = 1; }
        const V h = beide (0.5);
        for (; k + 1 < bis; k += 2)
        {
            const V ar = lade (zr + k), ai = lade (zi + k), br = gedreht (lade (zr + B - k - 1)), bi = gedreht (lade (zi + B - k - 1));
            const V er = h * (ar + br), ei = h * (ai - bi), orr = h * (ai + bi), oi = h * (br - ar);
            const V c = lade (wr + k), s = lade (wi + k);
            setzeAb (xr + k, er + (c * orr - s * oi));
            setzeAb (xi + k, ei + (c * oi + s * orr));
        }
        for (; k < bis; ++k)
        {
            const double er = 0.5 * (zr[k] + zr[B - k]), ei = 0.5 * (zi[k] - zi[B - k]);
            const double orr = 0.5 * (zi[k] + zi[B - k]), oi = 0.5 * (zr[B - k] - zr[k]);
            xr[k] = er + (wr[k] * orr - wi[k] * oi);
            xi[k] = ei + (wr[k] * oi + wi[k] * orr);
        }
    }

    // the reverse: packed complex spectrum from the real signal's spectrum, into the first buffer
    void vorRueckwaerts (const double* quelle, int von, int bis) noexcept
    {
        const double* xr = quelle;
        const double* xi = quelle + B;
        const double* wr = dreh.data();
        const double* wi = wr + B;
        double* zr = arbeit.data();
        double* zi = zr + B;

        int k = von;
        if (k == 0) { zr[0] = 0.5 * (xr[0] + xi[0]); zi[0] = 0.5 * (xr[0] - xi[0]); k = 1; }
        const V h = beide (0.5);
        for (; k + 1 < bis; k += 2)
        {
            const V ar = lade (xr + k), ai = lade (xi + k), br = gedreht (lade (xr + B - k - 1)), bi = gedreht (lade (xi + B - k - 1));
            const V er = h * (ar + br), ei = h * (ai - bi), dr = h * (ar - br), di = h * (ai + bi);
            const V c = lade (wr + k), s = lade (wi + k);
            setzeAb (zr + k, er - (c * di - s * dr));
            setzeAb (zi + k, ei + (c * dr + s * di));
        }
        for (; k < bis; ++k)
        {
            const double er = 0.5 * (xr[k] + xr[B - k]), ei = 0.5 * (xi[k] - xi[B - k]);
            const double dr = 0.5 * (xr[k] - xr[B - k]), di = 0.5 * (xi[k] + xi[B - k]);
            zr[k] = er - (wr[k] * di - wi[k] * dr);
            zi[k] = ei + (wr[k] * dr + wi[k] * di);
        }
    }

    void fuehreAus (const Stueck& s) noexcept
    {
        const int c = s.kanal;
        const size_t n = (size_t) B;

        switch (s.art)
        {
            case Art::packen:      // even samples -> real, odd -> imaginary; two oldest complete blocks
            {
                const double* erster = ein[c].data() + (size_t) ((schreib + 1) % 3) * n;
                const double* zweiter = ein[c].data() + (size_t) ((schreib + 2) % 3) * n;
                for (int k = s.von; k < s.bis; k += 2)
                {
                    const double* q = k < B / 2 ? erster + 2 * k : zweiter + 2 * k - B;
                    const V a = lade (q), b = lade (q + 2);
                    setzeAb (arbeit.data() + k, erste (a, b));
                    setzeAb (arbeit.data() + B + k, zweite (a, b));
                }
                break;
            }
            case Art::hin:         durchlauf (s.nr, s.von, s.bis, false); break;
            case Art::nach:        nachVorwaerts (fdl[c].data() + 2 * n * (size_t) fdlPos, s.von, s.bis); break;
            case Art::mal:
            {
                if (s.nr >= gueltig) break;                  // nothing has arrived there yet
                const double* x = fdl[c].data() + 2 * n * (size_t) ((fdlPos - s.nr + teile) % teile);
                const double* h = filter[c].data() + 2 * n * (size_t) s.nr;
                double* y = summe[c].data();
                if (s.nr == 0) malnehmen<true>  (x, x + B, h, h + B, y, y + B, s.von, s.bis);
                else           malnehmen<false> (x, x + B, h, h + B, y, y + B, s.von, s.bis);
                break;
            }
            case Art::vor:         vorRueckwaerts (summe[c].data(), s.von, s.bis); break;
            case Art::zurueck:     durchlauf (s.nr, s.von, s.bis, true); break;
            case Art::entpacken:   // the second half of the 2B results is the valid one
            {
                const double* zr = ergebnis();
                const double* zi = zr + B;
                double* ziel = aus[c].data() + (size_t) ((vorn ^ 1) * B);
                for (int k = s.von; k < s.bis; k += 4)       // von..bis count output samples
                {
                    const V a = lade (zr + (B + k) / 2), b = lade (zi + (B + k) / 2);
                    setzeAb (ziel + k, erste (a, b));
                    setzeAb (ziel + k + 2, zweite (a, b));
                }
                break;
            }
        }
    }

    const int B, schritte, teile;
    Fft fft;
    std::vector<double> dreh, arbeit;
    std::vector<double> filter[2], fdl[2], summe[2], ein[2], aus[2];
    std::vector<Stueck> stuecke;
    std::vector<int> bisStueck;
    int schreib = 0, vorn = 0, fdlPos = 0, gueltig = 0, naechstes = 0;
};

//==============================================================================
Faltung::Faltung() = default;
Faltung::~Faltung() = default;

std::unique_ptr<Faltung> Faltung::baue (const double* irL, const double* irR, int length)
{
    if (irL == nullptr || irR == nullptr || length < 1) return nullptr;

    std::unique_ptr<Faltung> f (new Faltung());
    f->anzahl = length;
    for (int i = 0; i < std::min (length, raster); ++i)
    {
        f->kopf[0][raster - 1 - i] = irL[i];
        f->kopf[1][raster - 1 - i] = irR[i];
    }

    struct Plan { int block, versatz, ende; };
    constexpr Plan plan[] = { { 64, 64, 1024 }, { 512, 1024, 8192 }, { 4096, 8192, 65536 }, { 32768, 65536, 0x7fffffff } };
    for (const auto& p : plan)
        if (length > p.versatz)
            f->stufen.push_back (std::make_unique<Stufe> (irL, irR, length, p.block, p.versatz, p.ende));
    return f;
}

void Faltung::leeren() noexcept
{
    phase = 0;
    schritt = 0;
    for (int c = 0; c < 2; ++c)
    {
        std::fill (std::begin (verlauf[c]), std::end (verlauf[c]), 0.0);
        std::fill (std::begin (schwanz[c]), std::end (schwanz[c]), 0.0);
    }
    for (auto& s : stufen) s->leeren();
}

void Faltung::rasterSchritt() noexcept
{
    for (int c = 0; c < 2; ++c)
        std::fill (std::begin (schwanz[c]), std::end (schwanz[c]), 0.0);

    for (auto& s : stufen)
    {
        if (schritt > 0) s->fuettere (verlauf[0], verlauf[1], schritt - 1);
        s->schrittBeginnt (schritt, schwanz[0], schwanz[1]);
    }
}

void Faltung::rechne (const double* inL, const double* inR, double* outL, double* outR, int n) noexcept
{
    for (int i = 0; i < n;)
    {
        if (phase == 0) rasterSchritt();

        const int ende = i + std::min (n - i, raster - phase);
        for (; i < ende; ++i, ++phase)
        {
            verlauf[0][phase] = verlauf[0][phase + raster] = inL[i];
            verlauf[1][phase] = verlauf[1][phase + raster] = inR[i];

            const double* xl = verlauf[0] + phase + 1;
            const double* xr = verlauf[1] + phase + 1;
            V l0 = beide (0), l1 = beide (0), l2 = beide (0), l3 = beide (0);
            V r0 = beide (0), r1 = beide (0), r2 = beide (0), r3 = beide (0);
            for (int k = 0; k < raster; k += 8)
            {
                l0 = l0 + lade (kopf[0] + k)     * lade (xl + k);
                l1 = l1 + lade (kopf[0] + k + 2) * lade (xl + k + 2);
                l2 = l2 + lade (kopf[0] + k + 4) * lade (xl + k + 4);
                l3 = l3 + lade (kopf[0] + k + 6) * lade (xl + k + 6);
                r0 = r0 + lade (kopf[1] + k)     * lade (xr + k);
                r1 = r1 + lade (kopf[1] + k + 2) * lade (xr + k + 2);
                r2 = r2 + lade (kopf[1] + k + 4) * lade (xr + k + 4);
                r3 = r3 + lade (kopf[1] + k + 6) * lade (xr + k + 6);
            }
            double sl[2], sr[2];
            setzeAb (sl, (l0 + l1) + (l2 + l3));
            setzeAb (sr, (r0 + r1) + (r2 + r3));
            outL[i] = sl[0] + sl[1] + schwanz[0][phase];
            outR[i] = sr[0] + sr[1] + schwanz[1][phase];
        }
        if (phase == raster) { phase = 0; ++schritt; }
    }
}

//==============================================================================
Hall::~Hall()
{
    delete wartend.exchange (nullptr);
    delete neu;
    delete alt;
    aufraeumen();
}

void Hall::vorbereiten (double sampleRate, int, int blende) noexcept
{
    blendeLaenge = blende >= 0 ? blende : (int) std::lround (0.05 * sampleRate);
    blendeStand = std::min (blendeStand, blendeLaenge);
}

void Hall::setze (std::unique_ptr<Faltung> f)
{
    aufraeumen();
    if (f != nullptr)
        delete wartend.exchange (f.release());   // one that was never taken over
}

void Hall::aufraeumen() noexcept
{
    for (auto& p : ablage)
        delete p.exchange (nullptr);
}

void Hall::legeAb() noexcept
{
    if (alt == nullptr) return;
    for (auto& p : ablage)
    {
        Faltung* leer = nullptr;
        if (p.compare_exchange_strong (leer, alt)) { alt = nullptr; return; }
    }
}

void Hall::uebernimm() noexcept
{
    if (blendet || wartend.load() == nullptr) return;

    // only swap if the outgoing filter will have a place to go (only this thread fills places)
    if (neu != nullptr && std::none_of (ablage.begin(), ablage.end(), [] (const auto& p) { return p.load() == nullptr; }))
        return;

    Faltung* f = wartend.exchange (nullptr);
    if (f == nullptr) return;
    alt = neu;
    neu = f;
    blendet = true;
    blendeStand = 0;
    an.store (true);
    lang.store (f->laenge());
}

void Hall::leeren() noexcept
{
    legeAb();
    blendet = false;
    if (neu != nullptr) neu->leeren();
}

void Hall::rechne (const double* inL, const double* inR, double* outL, double* outR, int n) noexcept
{
    uebernimm();

    for (int i = 0; i < n;)
    {
        if (neu == nullptr)
        {
            std::fill (outL + i, outL + n, 0.0);
            std::fill (outR + i, outR + n, 0.0);
            return;
        }
        if (! blendet)
        {
            neu->rechne (inL + i, inR + i, outL + i, outR + i, n - i);
            return;
        }

        const int m = std::min ({ n - i, stueck, std::max (1, blendeLaenge - blendeStand) });
        if (alt != nullptr) alt->rechne (inL + i, inR + i, zwischen[0], zwischen[1], m);   // before out = in is overwritten
        neu->rechne (inL + i, inR + i, outL + i, outR + i, m);

        for (int k = 0; k < m; ++k)
        {
            const double g = blendeStand < blendeLaenge ? (double) blendeStand++ / (double) blendeLaenge : 1.0;
            const double al = alt != nullptr ? zwischen[0][k] : 0.0, ar = alt != nullptr ? zwischen[1][k] : 0.0;
            outL[i + k] = al + g * (outL[i + k] - al);
            outR[i + k] = ar + g * (outR[i + k] - ar);
        }
        i += m;

        if (blendeStand >= blendeLaenge)
        {
            legeAb();
            blendet = false;
            uebernimm();                         // one that arrived during the fade
        }
    }
}
}
