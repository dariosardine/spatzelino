#pragma once

#include <juce_core/juce_core.h>
#include <cmath>

// Perceived height (elevation) for stereo, as a RELATIVE pinna filter.
//
// The listener's own outer ear already hears the loudspeakers / headphones "at ear height".
// We therefore only apply the DIFFERENCE between ear height (0 deg) and the target height:
//   H_rel(e) = H_pinna(e) / H_pinna(0)
// so at 0 deg the filter is exactly 1 (and the processor bypasses it bit-perfectly).
//
// Model (literature: Blauert 1969/70 directional bands; Hebrank & Wright 1974;
// Iida et al. N1/N2 notches; Bloom 1977; Rajendran & Gamper 2019):
//   1. first pinna notch N1: ~8 kHz at ear height, moves up with elevation (~10 kHz at +45 deg,
//      ~6.4 kHz at -45 deg), deep near the horizon, shallower above
//      -> "fill" the own notch at f0 and cut a new one at f(e) (two exactly inverse peaking
//         filters at e = 0)
//   2. "above" directional band around 8 kHz: gentle boost for e > 0
//   3. 13 kHz notch biases upwards (Rajendran 2019) for e > 0
//   4. pitch-height (Pratt): slight brightness tilt, brighter above, darker below
// The SAME filter runs on L and R -> no interchannel phase or level difference, the mono sum
// is the filtered signal (no cancellation), a silent channel stays silent.
// exact double comparisons are intentional here (bit-exact neutral position)
JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wfloat-equal")
namespace HeightModel
{
    constexpr float minDeg = -45.0f, maxDeg = 45.0f;
    constexpr int numStages = 5;

    struct Design
    {
        double notchFillHz, notchFillDb;   // stage 1: +depth at the own notch frequency
        double notchHz, notchDb;           // stage 2: new notch
        double bandHz, bandDb;             // stage 3: 8 kHz "above" band
        double notch2Hz, notch2Db;         // stage 4: 13 kHz notch
        double tiltHz, tiltDb;             // stage 5: high shelf (pitch-height)
    };

    constexpr double n1Hz = 8000.0;       // N1 at ear height (population average)
    constexpr double n1DepthDb = 8.0;     // depth at ear height
    constexpr double n1Q = 5.0;
    constexpr double n1OctavesAt45 = 0.32;// +45 deg -> x1.25 (10 kHz), -45 deg -> x0.8 (6.4 kHz)
    constexpr double bandMaxDb = 3.0, bandQ = 1.4;
    constexpr double notch2Hz13 = 13000.0, notch2MaxDb = 6.0, notch2Q = 6.0;   // Q 6 as in Rajendran & Gamper
    constexpr double tiltHz3 = 3000.0, tiltMaxDb = 1.5;

    // e: degrees (-45..45), amount: 0..2 (1 = model), earScale: 0.85..1.15 (bigger ear = lower notches)
    inline Design design (double e, double amount, double earScale)
    {
        e = juce::jlimit ((double) minDeg, (double) maxDeg, e);
        const double x = e / 45.0;                 // -1 .. 1
        const double up = juce::jmax (0.0, x);
        const double sc = 1.0 / juce::jlimit (0.85, 1.15, earScale);
        Design d;
        d.notchFillHz = n1Hz * sc;
        d.notchFillDb = n1DepthDb * amount;
        d.notchHz     = n1Hz * sc * std::pow (2.0, n1OctavesAt45 * x);
        d.notchDb     = -n1DepthDb * (1.0 - 0.5 * x) * amount;   // -45: 12 dB, 0: 8 dB, +45: 4 dB
        d.bandHz      = n1Hz * sc;
        d.bandDb      = bandMaxDb * up * amount;
        d.notch2Hz    = notch2Hz13 * sc;
        d.notch2Db    = -notch2MaxDb * up * amount;
        d.tiltHz      = tiltHz3;
        d.tiltDb      = tiltMaxDb * x * amount;
        return d;
    }

    // RBJ biquads in double precision (normalised, a0 = 1). Peaking filters with gains +g and -g
    // at the same frequency and Q are exact inverses.
    struct Coeffs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

    inline double safeFreq (double f, double sr) { return juce::jlimit (20.0, 0.45 * sr, f); }

    inline Coeffs peaking (double sr, double f, double q, double gainDb)
    {
        if (std::abs (gainDb) < 1.0e-9) return {};
        f = safeFreq (f, sr);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = juce::MathConstants<double>::twoPi * f / sr;
        // bandwidth pre-warped (RBJ, BW in octaves): the same filter shape at every sample rate
        const double bw = 2.0 * std::asinh (1.0 / (2.0 * q)) / std::log (2.0);
        const double alpha = std::sin (w) * std::sinh (std::log (2.0) / 2.0 * bw * w / std::sin (w));
        const double cw = std::cos (w);
        const double a0 = 1.0 + alpha / A;
        return { (1.0 + alpha * A) / a0, (-2.0 * cw) / a0, (1.0 - alpha * A) / a0, (-2.0 * cw) / a0, (1.0 - alpha / A) / a0 };
    }

    inline Coeffs highShelf (double sr, double f, double gainDb)
    {
        if (std::abs (gainDb) < 1.0e-9) return {};
        f = safeFreq (f, sr);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = juce::MathConstants<double>::twoPi * f / sr;
        const double cw = std::cos (w), sw = std::sin (w);
        const double alpha = sw / 2.0 * std::sqrt (2.0);            // S = 1 (Q = 0.707)
        const double sA = 2.0 * std::sqrt (A) * alpha;
        const double a0 = (A + 1) - (A - 1) * cw + sA;
        return { A * ((A + 1) + (A - 1) * cw + sA) / a0,
                 -2.0 * A * ((A - 1) + (A + 1) * cw) / a0,
                 A * ((A + 1) + (A - 1) * cw - sA) / a0,
                 2.0 * ((A - 1) - (A + 1) * cw) / a0,
                 ((A + 1) - (A - 1) * cw - sA) / a0 };
    }

    inline void makeStages (const Design& d, double sr, Coeffs out[numStages])
    {
        out[0] = peaking (sr, d.notchFillHz, n1Q, d.notchFillDb);
        out[1] = peaking (sr, d.notchHz, n1Q, d.notchDb);
        out[2] = peaking (sr, d.bandHz, bandQ, d.bandDb);
        out[3] = peaking (sr, d.notch2Hz, notch2Q, d.notch2Db);
        out[4] = highShelf (sr, d.tiltHz, d.tiltDb);
    }

    // Magnitude (dB) of the whole relative filter at frequency f (for tests and the UI curve)
    inline double magnitudeDb (const Coeffs c[numStages], double sr, double f)
    {
        const double w = juce::MathConstants<double>::twoPi * f / sr;
        double mag = 1.0;
        for (int k = 0; k < numStages; ++k)
        {
            const double cr1 = std::cos (w), si1 = -std::sin (w), cr2 = std::cos (2 * w), si2 = -std::sin (2 * w);
            const double nr = c[k].b0 + c[k].b1 * cr1 + c[k].b2 * cr2, ni = c[k].b1 * si1 + c[k].b2 * si2;
            const double dr = 1.0 + c[k].a1 * cr1 + c[k].a2 * cr2, di = c[k].a1 * si1 + c[k].a2 * si2;
            mag *= std::sqrt ((nr * nr + ni * ni) / (dr * dr + di * di));
        }
        return 20.0 * std::log10 (juce::jmax (1.0e-12, mag));
    }

    // Loudness compensation: the broadband level of the relative filter is measured like a
    // loudness meter (ITU-R BS.1770 K-weighting: +4 dB shelf above ~1.7 kHz, high-pass 38 Hz)
    // on pink noise (equal energy per octave, 20 Hz .. 20 kHz). The filter is scaled so that
    // this K-weighted level stays constant: height changes the timbre, not the loudness.
    constexpr int compPoints = 120;   // ~0.083 octave spacing (narrow peaks are resolved)
    struct CompGrid { double c1[compPoints], s1[compPoints], c2[compPoints], s2[compPoints], weight[compPoints]; double weightSum = 0; int count = 0; };

    inline double kWeight (double f)
    {
        // magnitude^2 of the analogue K-weighting prototype
        const double shelfDb = 4.0 / (1.0 + std::pow (1681.0 / f, 2.0));          // smooth +4 dB shelf
        const double hp = std::pow (f / 38.0, 4.0) / (1.0 + std::pow (f / 38.0, 4.0)); // 2nd-order HP (power)
        return std::pow (10.0, shelfDb / 10.0) * hp;
    }

    inline void makeGrid (CompGrid& g, double sr)
    {
        g.count = 0; g.weightSum = 0;
        for (int i = 0; i < compPoints; ++i)
        {
            const double f = 20.0 * std::pow (1000.0, (i + 0.5) / compPoints);   // 20 Hz .. 20 kHz, log spaced
            if (f > 0.45 * sr) break;
            const double w = juce::MathConstants<double>::twoPi * f / sr;
            g.c1[g.count] = std::cos (w); g.s1[g.count] = -std::sin (w);
            g.c2[g.count] = std::cos (2 * w); g.s2[g.count] = -std::sin (2 * w);
            g.weight[g.count] = kWeight (f);
            g.weightSum += g.weight[g.count];
            ++g.count;
        }
    }
    inline double compensationGain (const Coeffs c[numStages], const CompGrid& g)
    {
        if (g.count == 0 || g.weightSum <= 0) return 1.0;
        double sum = 0.0;
        for (int i = 0; i < g.count; ++i)
        {
            double p = 1.0;
            for (int k = 0; k < numStages; ++k)
            {
                const double nr = c[k].b0 + c[k].b1 * g.c1[i] + c[k].b2 * g.c2[i], ni = c[k].b1 * g.s1[i] + c[k].b2 * g.s2[i];
                const double dr = 1.0 + c[k].a1 * g.c1[i] + c[k].a2 * g.c2[i], di = c[k].a1 * g.s1[i] + c[k].a2 * g.s2[i];
                p *= (nr * nr + ni * ni) / (dr * dr + di * di);
            }
            sum += p * g.weight[i];
        }
        return 1.0 / std::sqrt (juce::jmax (1.0e-12, sum / g.weightSum));
    }

    // Stereo filter: identical cascade on both channels, coefficients updated in small
    // sub-blocks while the height moves (no zipper noise, always stable designs).
    class Filter
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            reset();
            for (auto& c : coeffs) c = {};
            makeGrid (grid, sr);
            gain = 1.0;
            current = target = 0.0;
            lastAmount = -1.0; lastEar = -1.0;
            // coefficient update every ~0.5 ms (16 samples at 32 kHz, 24 at 48 kHz, 192 at 384 kHz):
            // the same time resolution at every sample rate, constant CPU per second
            interval = juce::jmax (16, (int) std::lround (sampleRate * 0.0005));
            subCounter = 0; dirty = true;
        }
        void reset() { for (auto& ch : z) for (auto& st : ch) st[0] = st[1] = 0.0; }

        // smoothing over ~40 ms
        void setTarget (double degrees, double amount, double earScale)
        {
            target = juce::jlimit ((double) minDeg, (double) maxDeg, degrees);
            if (amount != lastAmount || earScale != lastEar) { lastAmount = amount; lastEar = earScale; dirty = true; }
        }
        void snap() { current = target; dirty = true; }
        bool isNeutral() const { return current == 0.0 && target == 0.0; }
        bool isMoving() const { return current != target; }
        double getCurrent() const { return current; }

        // one stereo sample; the coefficients follow the height in steps of ~0.5 ms
        // (~40 ms for the full range). 'apply' = false keeps the state running but leaves the
        // samples untouched (bit-perfect bypass at 0 deg without a click when leaving it).
        inline void processSample (double& l, double& r, bool apply)
        {
            if (subCounter == 0)
            {
                if (current != target)
                {
                    const double step = 45.0 * (double) interval / (double) (0.04 * sr);
                    const double diff = target - current;
                    current = std::abs (diff) <= step ? target : current + (diff > 0 ? step : -step);
                    dirty = true;
                }
                if (dirty)
                {
                    makeStages (design (current, lastAmount < 0 ? 1.0 : lastAmount, lastEar < 0 ? 1.0 : lastEar), sr, coeffs);
                    gain = current == 0.0 ? 1.0 : compensationGain (coeffs, grid);
                    dirty = false;
                }
            }
            if (++subCounter >= interval) subCounter = 0;
            double vl = (double) l, vr = (double) r;
            for (int k = 0; k < numStages; ++k)
            {
                const auto& c = coeffs[k];
                const double yl = c.b0 * vl + z[0][k][0];
                z[0][k][0] = c.b1 * vl - c.a1 * yl + z[0][k][1];
                z[0][k][1] = c.b2 * vl - c.a2 * yl;
                const double yr = c.b0 * vr + z[1][k][0];
                z[1][k][0] = c.b1 * vr - c.a1 * yr + z[1][k][1];
                z[1][k][1] = c.b2 * vr - c.a2 * yr;
                vl = yl; vr = yr;
            }
            if (apply) { l = (double) (vl * gain); r = (double) (vr * gain); }
        }

        void flushDenormals()
        {
            for (auto& ch : z) for (auto& st : ch) for (auto& v : st) if (std::abs (v) < 1.0e-30) v = 0.0;
        }

        void process (double* l, double* r, int n, bool apply)
        {
            for (int i = 0; i < n; ++i) processSample (l[i], r[i], apply);
            flushDenormals();
        }

        const Coeffs* getCoeffs() const { return coeffs; }
        double getGain() const { return gain; }

    private:
        double sr = 48000.0;
        Coeffs coeffs[numStages];
        CompGrid grid;
        double gain = 1.0;
        double z[2][numStages][2] {};
        double current = 0.0, target = 0.0, lastAmount = -1.0, lastEar = -1.0;
        bool dirty = true;
        int subCounter = 0, interval = 16;
    };
}
JUCE_END_IGNORE_WARNINGS_GCC_LIKE
