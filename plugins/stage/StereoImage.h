#pragma once
// Exact measurement of a stereo image (where a signal sits and how wide it is).
//
// Definitions (all in the plugin's own pan scale, so a measured value can be compared 1:1
// with the Pan parameter and drawn with the same geometry as the sources):
//   * Spatzelino pans a mono signal with  L = sqrt2 cos(t), R = sqrt2 sin(t), t = (p + 1) pi/4.
//     The exact inverse for any pair of amplitudes is  p = 4/pi * atan2(|R|, |L|) - 1.
//     This depends only on the level RATIO, so it is exact for every constant-power pan law
//     (also Cubase's "Equal Power") and independent of the overall level.
//   * Position ("centre") = that inverse applied to the total energies of L and R
//     (p = 4/pi * atan2(sqrt(E_R), sqrt(E_L)) - 1): exact for a panned mono source.
//   * Distribution = the energy of every FFT bin (Hann, 2048 points, 20 Hz .. 20 kHz) at the
//     pan position of that bin. "Left edge" / "right edge" = the 5 % / 95 % points of that
//     energy distribution; every histogram bin keeps the energy-weighted mean of its pan
//     values, so a source that sits at one place gives its exact position, not a bin edge.
//   * Correlation E_LR / sqrt(E_L E_R) and the share of energy whose L and R are in
//     anti-phase (those parts are heard outside or "inside the head", not on the stage).
// Time weighting: exponential, 100 ms, a new picture every 1024 samples (50 % overlap, ~21 ms
// at 48 kHz); silence (below -90 dBFS) holds the last picture.
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <array>
#include <cmath>
#include <vector>

namespace StereoImage
{
    constexpr int fineBins = 201;       // 1 % steps of the pan scale (for the edges)
    constexpr int drawBins = 64;        // shown distribution
    constexpr float edgeLow = 0.05f, edgeHigh = 0.95f;

    inline float panFromAmplitudes (double l, double r)
    {
        if (l <= 0.0 && r <= 0.0) return 0.0f;
        return (float) (4.0 / juce::MathConstants<double>::pi * std::atan2 (r, l) - 1.0);
    }

    struct Result
    {
        bool valid = false;
        float centre = 0, lo = 0, hi = 0, corr = 1, anti = 0, levelDb = -120;
        std::array<float, drawBins> hist {};   // normalised: max = 1
    };

    class Meter
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            for (int i = 0; i < N; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) N);
            pos = 0; sinceFrame = 0; filled = 0;
            reset();
        }
        void reset()
        {
            sE.fill (0.0); sEP.fill (0.0);
            sL = sR = sLR = sAnti = 0.0;
            haveData.store (false);
            seq.store (seq.load() + 2);
        }

        // audio thread: no allocation, no lock
        template <typename T> void push (const T* l, const T* r, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                // ring of N samples, analysed every hop (the frame = the last N samples in order)
                bufL[(size_t) pos] = (float) l[i];
                bufR[(size_t) pos] = (float) (r != nullptr ? r[i] : l[i]);
                pos = (pos + 1) & (N - 1);
                if (filled < N) ++filled;
                if (++sinceFrame >= hop && filled >= N) { sinceFrame = 0; analyseFrame(); }
            }
        }

        // message thread: the latest picture
        Result read() const
        {
            Result res;
            for (int attempt = 0; attempt < 4; ++attempt)
            {
                const auto s0 = seq.load (std::memory_order_acquire);
                if (s0 & 1u) continue;
                res.valid = haveData.load();
                res.centre = outCentre.load(); res.lo = outLo.load(); res.hi = outHi.load();
                res.corr = outCorr.load(); res.anti = outAnti.load(); res.levelDb = outLevel.load();
                for (int k = 0; k < drawBins; ++k) res.hist[(size_t) k] = outHist[(size_t) k].load();
                if (seq.load (std::memory_order_acquire) == s0) return res;
            }
            return res;
        }

    private:
        static constexpr int order = 11, N = 1 << order;
        juce::dsp::FFT fft { order };
        // on the heap (allocated once, in the constructor): the processor lives on the stack in
        // hosts and tests (Windows: 1 MB stack) - 2 meters x 57 kB inline would be too much
        std::vector<float> window = std::vector<float> (N), bufL = std::vector<float> (N), bufR = std::vector<float> (N),
                           wL = std::vector<float> (2 * N), wR = std::vector<float> (2 * N);
        int pos = 0, sinceFrame = 0, filled = 0;
        static constexpr int hop = N / 2;
        static constexpr double timeConstant = 0.1;   // seconds
        double sr = 48000.0;
        // smoothed state (audio thread)
        std::array<double, fineBins> sE {}, sEP {}, frameE_ {}, frameEP_ {};
        double sL = 0, sR = 0, sLR = 0, sAnti = 0;
        // published (message thread reads)
        std::atomic<std::uint32_t> seq { 0 };
        std::atomic<bool> haveData { false };
        std::atomic<float> outCentre { 0 }, outLo { 0 }, outHi { 0 }, outCorr { 1 }, outAnti { 0 }, outLevel { -120 };
        std::array<std::atomic<float>, drawBins> outHist {};

        void analyseFrame()
        {
            double frameE = 0.0;
            for (int i = 0; i < N; ++i)
            {
                const int j = (pos + i) & (N - 1);   // oldest first
                frameE += (double) bufL[(size_t) j] * bufL[(size_t) j] + (double) bufR[(size_t) j] * bufR[(size_t) j];
            }
            const double meanSq = frameE / (2.0 * N);
            if (! std::isfinite (meanSq) || meanSq < 1.0e-9)   // below -90 dBFS: hold the picture
                return;
            for (int i = 0; i < N; ++i)
            {
                const int j = (pos + i) & (N - 1);
                wL[(size_t) i] = bufL[(size_t) j] * window[(size_t) i];
                wR[(size_t) i] = bufR[(size_t) j] * window[(size_t) i];
            }
            std::fill (wL.begin() + N, wL.end(), 0.0f);
            std::fill (wR.begin() + N, wR.end(), 0.0f);
            fft.performRealOnlyForwardTransform (wL.data(), true);
            fft.performRealOnlyForwardTransform (wR.data(), true);

            const double a = 1.0 - std::exp (-(double) hop / (timeConstant * sr));
            const int kLo = juce::jmax (1, (int) std::ceil (20.0 * N / sr)), kHi = juce::jmin (N / 2 - 1, (int) std::floor (20000.0 * N / sr));
            auto& fE = frameE_, & fEP = frameEP_;
            fE.fill (0.0); fEP.fill (0.0);
            double fL = 0, fR = 0, fLR = 0, fAnti = 0;
            for (int k = kLo; k <= kHi; ++k)
            {
                const double lr = wL[(size_t) (2 * k)], li = wL[(size_t) (2 * k + 1)], rr = wR[(size_t) (2 * k)], ri = wR[(size_t) (2 * k + 1)];
                const double el = lr * lr + li * li, er = rr * rr + ri * ri, cross = lr * rr + li * ri;
                const double e = el + er;
                if (e <= 0.0) continue;
                const float p = panFromAmplitudes (std::sqrt (el), std::sqrt (er));
                const int b = juce::jlimit (0, fineBins - 1, (int) std::lround ((p + 1.0f) * 0.5f * (float) (fineBins - 1)));
                fE[(size_t) b] += e; fEP[(size_t) b] += e * p;
                fL += el; fR += er; fLR += cross;
                if (cross < 0.0) fAnti += e;
            }
            for (int b = 0; b < fineBins; ++b) { sE[(size_t) b] += a * (fE[(size_t) b] - sE[(size_t) b]); sEP[(size_t) b] += a * (fEP[(size_t) b] - sEP[(size_t) b]); }
            sL += a * (fL - sL); sR += a * (fR - sR); sLR += a * (fLR - sLR); sAnti += a * (fAnti - sAnti);

            // ---- publish -----------------------------------------------------------------
            double total = 0.0;
            for (double v : sE) total += v;
            if (total <= 0.0) return;
            auto edge = [this, total] (float q)
            {
                double acc = 0.0;
                for (int b = 0; b < fineBins; ++b)
                {
                    acc += sE[(size_t) b];
                    if (acc >= q * total && sE[(size_t) b] > 0.0) return (float) (sEP[(size_t) b] / sE[(size_t) b]);
                }
                return 1.0f;
            };
            const float lo = edge (edgeLow), hi = edge (edgeHigh);
            std::array<float, drawBins> h {};
            for (int b = 0; b < fineBins; ++b)
            {
                if (sE[(size_t) b] <= 0.0) continue;
                const float p = (float) (sEP[(size_t) b] / sE[(size_t) b]);
                const int d = juce::jlimit (0, drawBins - 1, (int) std::floor ((p + 1.0f) * 0.5f * (float) drawBins));
                h[(size_t) d] += (float) sE[(size_t) b];
            }
            float mx = 0.0f;
            for (float v : h) mx = juce::jmax (mx, v);
            seq.fetch_add (1, std::memory_order_acq_rel);
            outCentre.store (panFromAmplitudes (std::sqrt (sL), std::sqrt (sR)));
            outLo.store (lo); outHi.store (hi);
            outCorr.store (sL > 0.0 && sR > 0.0 ? (float) juce::jlimit (-1.0, 1.0, sLR / std::sqrt (sL * sR)) : 1.0f);
            outAnti.store ((float) juce::jlimit (0.0, 1.0, sAnti / total));
            outLevel.store ((float) (10.0 * std::log10 (juce::jmax (1.0e-12, meanSq))));
            for (int k = 0; k < drawBins; ++k) outHist[(size_t) k].store (mx > 0.0f ? h[(size_t) k] / mx : 0.0f);
            haveData.store (true);
            seq.fetch_add (1, std::memory_order_release);
        }
    };
}
