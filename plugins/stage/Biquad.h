#pragma once

#include <juce_core/juce_core.h>
#include <cmath>
#if defined (__SSE2__) || defined (_M_X64)
 #include <emmintrin.h>
#endif

// Allocation-free biquads in double precision (RBJ Audio EQ Cookbook), safe to design on the
// audio thread. Peaking filters use the pre-warped bandwidth so that the shape is the same at
// every sample rate (44.1 .. 384 kHz). Peaking filters with +g and -g at the same frequency and
// Q are exact inverses.
namespace Dsp
{
    struct Coeffs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };   // normalised, a0 = 1

    inline bool isIdentity (const Coeffs& c) { return c.b0 == 1.0 && c.b1 == 0.0 && c.b2 == 0.0 && c.a1 == 0.0 && c.a2 == 0.0; }

    inline double safeFreq (double f, double sr) { return juce::jlimit (10.0, 0.45 * sr, f); }

    inline Coeffs peaking (double sr, double f, double q, double gainDb)
    {
        if (std::abs (gainDb) < 1.0e-9) return {};
        f = safeFreq (f, sr);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = juce::MathConstants<double>::twoPi * f / sr;
        const double bw = 2.0 * std::asinh (1.0 / (2.0 * q)) / std::log (2.0);
        const double alpha = std::sin (w) * std::sinh (std::log (2.0) / 2.0 * bw * w / std::sin (w));
        const double cw = std::cos (w);
        const double a0 = 1.0 + alpha / A;
        return { (1.0 + alpha * A) / a0, (-2.0 * cw) / a0, (1.0 - alpha * A) / a0, (-2.0 * cw) / a0, (1.0 - alpha / A) / a0 };
    }

    // shelves with S = 1 (Q = 0.707): the classic gentle shelf
    inline Coeffs highShelf (double sr, double f, double gainDb)
    {
        if (std::abs (gainDb) < 1.0e-9) return {};
        f = safeFreq (f, sr);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = juce::MathConstants<double>::twoPi * f / sr;
        const double cw = std::cos (w), sw = std::sin (w);
        const double alpha = sw / 2.0 * std::sqrt (2.0);
        const double sA = 2.0 * std::sqrt (A) * alpha;
        const double a0 = (A + 1) - (A - 1) * cw + sA;
        return { A * ((A + 1) + (A - 1) * cw + sA) / a0,
                 -2.0 * A * ((A - 1) + (A + 1) * cw) / a0,
                 A * ((A + 1) + (A - 1) * cw - sA) / a0,
                 2.0 * ((A - 1) - (A + 1) * cw) / a0,
                 ((A + 1) - (A - 1) * cw - sA) / a0 };
    }

    inline Coeffs lowShelf (double sr, double f, double gainDb)
    {
        if (std::abs (gainDb) < 1.0e-9) return {};
        f = safeFreq (f, sr);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = juce::MathConstants<double>::twoPi * f / sr;
        const double cw = std::cos (w), sw = std::sin (w);
        const double alpha = sw / 2.0 * std::sqrt (2.0);
        const double sA = 2.0 * std::sqrt (A) * alpha;
        const double a0 = (A + 1) + (A - 1) * cw + sA;
        return { A * ((A + 1) - (A - 1) * cw + sA) / a0,
                 2.0 * A * ((A - 1) - (A + 1) * cw) / a0,
                 A * ((A + 1) - (A - 1) * cw - sA) / a0,
                 -2.0 * ((A - 1) + (A + 1) * cw) / a0,
                 ((A + 1) + (A - 1) * cw - sA) / a0 };
    }

    // first-order low-pass by the bilinear transform with pre-warping: exactly -3 dB at fc
    // (as a biquad with b2 = a2 = 0). fc at or above 0.45 * sr = no filter.
    inline Coeffs lowPass1 (double sr, double fc)
    {
        if (fc >= 0.45 * sr) return {};
        const double k = std::tan (juce::MathConstants<double>::pi * juce::jmax (1.0, fc) / sr);
        const double a0 = 1.0 + k;
        return { k / a0, k / a0, 0.0, (k - 1.0) / a0, 0.0 };
    }

    // Transposed direct form II, one channel
    struct Biquad
    {
        double z1 = 0.0, z2 = 0.0;
        void reset() { z1 = z2 = 0.0; }
        inline double process (const Coeffs& c, double x)
        {
            const double y = c.b0 * x + z1;
            z1 = c.b1 * x - c.a1 * y + z2;
            z2 = c.b2 * x - c.a2 * y;
            return y;
        }
        void flush() { if (std::abs (z1) < 1.0e-30) z1 = 0.0; if (std::abs (z2) < 1.0e-30) z2 = 0.0; }
    };

    // magnitude in dB at f (tests, UI curves)
    inline double magnitudeDb (const Coeffs& c, double sr, double f)
    {
        const double w = juce::MathConstants<double>::twoPi * f / sr;
        const double cr1 = std::cos (w), si1 = -std::sin (w), cr2 = std::cos (2 * w), si2 = -std::sin (2 * w);
        const double nr = c.b0 + c.b1 * cr1 + c.b2 * cr2, ni = c.b1 * si1 + c.b2 * si2;
        const double dr = 1.0 + c.a1 * cr1 + c.a2 * cr2, di = c.a1 * si1 + c.a2 * si2;
        return 10.0 * std::log10 (juce::jmax (1.0e-24, (nr * nr + ni * ni) / (dr * dr + di * di)));
    }

    // 4-point, 3rd-order Hermite (Catmull-Rom) interpolation between x0 and x1 (frac 0..1);
    // xm1 is the sample before x0, x2 the one after x1. Exact at frac = 0 (returns x0).
    // Honest numbers at a half-sample fraction: -0.7 dB at 10 kHz and -4.6 dB at 16 kHz
    // (44.1 kHz), linear interpolation: -2.4 / -7.6 dB. Used where content is diffuse
    // (reflections, pre-delay glides); the direct sound uses the windowed sinc below.
    inline double hermite (double xm1, double x0, double x1, double x2, double frac)
    {
        const double c1 = 0.5 * (x1 - xm1);
        const double c2 = xm1 - 2.5 * x0 + 2.0 * x1 - 0.5 * x2;
        const double c3 = 0.5 * (x2 - xm1) + 1.5 * (x0 - x1);
        return ((c3 * frac + c2) * frac + c1) * frac + x0;
    }

    // 2nd-order Butterworth (Q = 1/sqrt(2)); two in series = Linkwitz-Riley 4 (-6 dB at fc,
    // LP + HP sum = all-pass, i.e. flat magnitude)
    inline Coeffs butterLowPass (double sr, double f)
    {
        f = safeFreq (f, sr);
        const double w = juce::MathConstants<double>::twoPi * f / sr, cw = std::cos (w);
        const double alpha = std::sin (w) / std::sqrt (2.0), a0 = 1.0 + alpha;
        return { (1.0 - cw) * 0.5 / a0, (1.0 - cw) / a0, (1.0 - cw) * 0.5 / a0, -2.0 * cw / a0, (1.0 - alpha) / a0 };
    }
    inline Coeffs butterHighPass (double sr, double f)
    {
        f = safeFreq (f, sr);
        const double w = juce::MathConstants<double>::twoPi * f / sr, cw = std::cos (w);
        const double alpha = std::sin (w) / std::sqrt (2.0), a0 = 1.0 + alpha;
        return { (1.0 + cw) * 0.5 / a0, -(1.0 + cw) / a0, (1.0 + cw) * 0.5 / a0, -2.0 * cw / a0, (1.0 - alpha) / a0 };
    }

    // ---- fractional delay for the direct sound: 24-tap Kaiser-windowed sinc ---------------
    // (beta = 8, cut-off 0.95 x Nyquist, 512 phases with linear interpolation between them).
    // Flat within 0.15 dB up to 0.8 x Nyquist for every fraction (16 kHz at 44.1 kHz: -0.001 dB).
    template <int laenge> struct Sinc
    {
        static constexpr int taps = laenge, half = laenge / 2, phases = 512;
        double h[phases + 1][taps];
        Sinc()
        {
            auto besselI0 = [] (double x) { double sum = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); sum += t; } return sum; };
            const double beta = laenge > 16 ? 8.0 : 5.0, fc = laenge > 16 ? 0.95 : 0.97, i0b = besselI0 (beta);
            for (int p = 0; p <= phases; ++p)
            {
                const double frac = (double) p / phases;
                double sum = 0.0, c[taps];
                for (int m = 0; m < taps; ++m)
                {
                    const double x = (double) (m - (half - 1)) - frac;
                    const double wx = x / half;
                    const double w = std::abs (wx) < 1.0 ? besselI0 (beta * std::sqrt (1.0 - wx * wx)) / i0b : 0.0;
                    const double arg = juce::MathConstants<double>::pi * fc * x;
                    c[m] = fc * (std::abs (arg) < 1.0e-12 ? 1.0 : std::sin (arg) / arg) * w;
                    sum += c[m];
                }
                for (int m = 0; m < taps; ++m) h[p][m] = (double) (c[m] / sum);   // DC gain exactly 1
            }
        }
    };
    using SincTable = Sinc<24>;       // direct sound
    using SincKurz = Sinc<12>;        // moving reflections (sound version 2)
    inline const SincTable& sincTable() { static const SincTable t; return t; }
    inline const SincKurz& sincKurz() { static const SincKurz t; return t; }

    // reads buf at (writePos - delay); needs delay >= SincTable::half + 1 samples
    template <typename Tabelle> inline double readSincMit (const Tabelle& T, const double* buf, int mask, int writePos, double delay)
    {
        const double rp = (double) writePos - delay;
        int i0 = (int) rp;
        if ((double) i0 > rp) --i0;               // floor without a library call
        const double frac = rp - (double) i0;
        if (frac == 0.0) return buf[i0 & mask];   // whole samples: exact copy
        const double pos = frac * (double) Tabelle::phases;
        const int pi = juce::jmin (Tabelle::phases - 1, (int) pos);
        const double pf = pos - (double) pi;
        const double* h0 = T.h[pi];
        const double* h1 = T.h[pi + 1];
        const int first = (i0 - (Tabelle::half - 1)) & mask;
       #if defined (__SSE2__) || defined (_M_X64)
        if (first + Tabelle::taps <= mask + 1)    // the usual case: the piece does not wrap around
        {
            const double* x = buf + first;
            const __m128d vf = _mm_set1_pd (pf);
            __m128d a = _mm_setzero_pd(), b = _mm_setzero_pd();
            for (int m = 0; m < Tabelle::taps; m += 4)
            {
                const __m128d p0 = _mm_loadu_pd (h0 + m), p1 = _mm_loadu_pd (h0 + m + 2);
                a = _mm_add_pd (a, _mm_mul_pd (_mm_add_pd (p0, _mm_mul_pd (_mm_sub_pd (_mm_loadu_pd (h1 + m), p0), vf)), _mm_loadu_pd (x + m)));
                b = _mm_add_pd (b, _mm_mul_pd (_mm_add_pd (p1, _mm_mul_pd (_mm_sub_pd (_mm_loadu_pd (h1 + m + 2), p1), vf)), _mm_loadu_pd (x + m + 2)));
            }
            a = _mm_add_pd (a, b);
            return _mm_cvtsd_f64 (_mm_add_sd (a, _mm_unpackhi_pd (a, a)));
        }
       #endif
        double acc = 0.0;
        for (int m = 0; m < Tabelle::taps; ++m)
            acc += (h0[m] + (h1[m] - h0[m]) * pf) * buf[(first + m) & mask];
        return acc;
    }
    inline double readSinc (const double* buf, int mask, int writePos, double delay) { return readSincMit (sincTable(), buf, mask, writePos, delay); }

    // ---- air absorption -------------------------------------------------------------------
    // ISO 9613-1:1993, eq. (3)-(5): pure-tone attenuation coefficient in dB per metre.
    // Default climate 20 degC, 50 % relative humidity, 101.325 kPa (values: 1 kHz 4.7 dB/km,
    // 4 kHz 29.7 dB/km, 8 kHz 105 dB/km, 16 kHz 365 dB/km).
    inline double isoAirDbPerMetre (double f, double tempC = 20.0, double humidity = 50.0, double kPa = 101.325)
    {
        const double pr = 101.325, T0 = 293.15, T01 = 273.16, T = tempC + 273.15;
        const double C = -6.8346 * std::pow (T01 / T, 1.261) + 4.6151;
        const double h = humidity * std::pow (10.0, C) * (pr / kPa);
        const double frO = (kPa / pr) * (24.0 + 4.04e4 * h * (0.02 + h) / (0.391 + h));
        const double frN = (kPa / pr) * std::pow (T / T0, -0.5) * (9.0 + 280.0 * h * std::exp (-4.170 * (std::pow (T / T0, -1.0 / 3.0) - 1.0)));
        const double f2 = f * f;
        return 8.686 * f2 * (1.84e-11 * (pr / kPa) * std::sqrt (T / T0)
                             + std::pow (T / T0, -2.5) * (0.01275 * std::exp (-2239.1 / T) / (frO + f2 / frO)
                                                          + 0.1068 * std::exp (-3352.0 / T) / (frN + f2 / frN)));
    }
    // energy attenuation coefficient 4m (1/m) as used in the reverberation formulas
    inline double isoAirFourM (double f) { return 4.0 * isoAirDbPerMetre (f) / 4.3429448; }

    // First-order low-pass magnitude-matched to an analog one-pole at DC, at fm and at Nyquist
    // (exact |H|^2 at these three points, no bilinear warping near Nyquist).
    inline void matchedOnePole (double sr, double attenDbAtFm, double fm, double& b0, double& b1, double& a1)
    {
        b0 = 1.0; b1 = 0.0; a1 = 0.0;
        if (attenDbAtFm < 1.0e-6 || fm >= 0.49 * sr) return;
        const double fc = fm / std::sqrt (std::pow (10.0, attenDbAtFm / 10.0) - 1.0);
        const double Gm = std::pow (10.0, -attenDbAtFm / 10.0);
        const double fn = 0.5 * sr, Gp = 1.0 / (1.0 + (fn / fc) * (fn / fc));
        const double cm = std::cos (juce::MathConstants<double>::twoPi * fm / sr);
        const double P = 0.5 * (1.0 + cm), Q = 0.5 * Gp * (1.0 - cm);
        const double A = P + Q - Gm, B = 2.0 * P - 2.0 * Q - 2.0 * Gm * cm;
        double a = 0.0;
        if (std::abs (A) > 1.0e-15)
        {
            a = (-B + std::sqrt (juce::jmax (0.0, B * B - 4.0 * A * A))) / (2.0 * A);
            if (std::abs (a) > 1.0) a = 1.0 / a;     // the two roots are reciprocal: take the stable one
        }
        a1 = a;
        const double sg = std::sqrt (Gp);
        b0 = 0.5 * ((1.0 + a) + sg * (1.0 - a));
        b1 = 0.5 * ((1.0 + a) - sg * (1.0 - a));
    }

    // Air absorption of 'metres' as one biquad (two identical matched one-poles in series,
    // matched at 10 kHz). Deviation from ISO 9613-1: < 0.5 dB up to 16 kHz for <= 16 m,
    // the same at 44.1 .. 384 kHz. 0 m = exact identity.
    inline Coeffs airAbsorption (double sr, double metres)
    {
        if (metres <= 0.0) return {};
        const double fm = juce::jmin (10000.0, 0.4 * sr);
        double b0, b1, a1;
        matchedOnePole (sr, 0.5 * isoAirDbPerMetre (fm) * metres, fm, b0, b1, a1);
        if (b0 == 1.0 && b1 == 0.0 && a1 == 0.0) return {};
        return { b0 * b0, 2.0 * b0 * b1, b1 * b1, 2.0 * a1, a1 * a1 };
    }
}
