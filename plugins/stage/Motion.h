#pragma once

#include <juce_core/juce_core.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// Movement of a source: a tempo-synced path (drawn or recorded) and an LFO.
// Positions are normalised: pan -1..1, distance 0..1.
namespace Motion
{
    // t = 0..1 along the path length; height in degrees (-45..45)
    struct PathPoint { float t, pan, dist; float height = 0.0f; };

    // which axes a path controls (drawn in the bird's-eye view: pan + distance,
    // drawn in the first-person view: pan + height, recorded: what was moved)
    enum PathAxes { axisPan = 1, axisDistance = 2, axisHeight = 4, axesBird = 3, axesFirstPerson = 5, axesAll = 7 };

    enum PathMode { loop = 0, pingPong, once };

    // Evaluates a path at phase 0..1 (linear interpolation, points sorted by t)
    inline bool evalPath (const std::vector<PathPoint>& pts, float phase, float& pan, float& dist, float& height)
    {
        if (pts.empty())
            return false;
        if (pts.size() == 1 || phase <= pts.front().t) { pan = pts.front().pan; dist = pts.front().dist; height = pts.front().height; return true; }
        if (phase >= pts.back().t) { pan = pts.back().pan; dist = pts.back().dist; height = pts.back().height; return true; }
        auto it = std::upper_bound (pts.begin(), pts.end(), phase, [] (float v, const PathPoint& p) { return v < p.t; });
        const auto& b = *it;
        const auto& a = *(it - 1);
        const float f = b.t > a.t ? (phase - a.t) / (b.t - a.t) : 0.0f;
        pan = a.pan + (b.pan - a.pan) * f;
        dist = a.dist + (b.dist - a.dist) * f;
        height = a.height + (b.height - a.height) * f;
        return true;
    }

    inline bool evalPath (const std::vector<PathPoint>& pts, float phase, float& pan, float& dist)
    {
        float h = 0.0f;
        return evalPath (pts, phase, pan, dist, h);
    }

    // Phase 0..1 from the position in beats
    inline float pathPhase (double beats, double lengthBeats, int mode)
    {
        if (lengthBeats <= 0.0)
            return 0.0f;
        const double cycles = beats / lengthBeats;
        if (mode == once)
            return (float) juce::jlimit (0.0, 1.0, cycles);
        double frac = cycles - std::floor (cycles);
        if (mode == pingPong)
        {
            const double c2 = cycles * 0.5 - std::floor (cycles * 0.5);
            frac = c2 < 0.5 ? c2 * 2.0 : 2.0 - c2 * 2.0;
        }
        return (float) frac;
    }

    enum LfoShape { sine = 0, triangle, softSquare, sampleHold, circle, numShapes };

    // Returns x (for pan) and y (for distance) in -1..1. The circle shape moves
    // pan with sine and distance with cosine.
    inline void lfo (int shape, double phase, float& x, float& y, std::uint32_t seed = 0)
    {
        const double p = phase - std::floor (phase);
        const double tp = juce::MathConstants<double>::twoPi * p;
        switch (shape)
        {
            case triangle:   x = y = (float) (p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p); break;
            case softSquare: x = y = (float) std::tanh (4.0 * std::sin (tp)) / (float) std::tanh (4.0); break;
            case sampleHold:
            {
                // new random value per cycle, deterministic (same on every playback)
                const auto cycle = (std::uint32_t) (std::int64_t) std::floor (phase);
                juce::Random r ((juce::int64) (cycle * 2654435761u + seed));
                x = r.nextFloat() * 2.0f - 1.0f;
                y = r.nextFloat() * 2.0f - 1.0f;
                break;
            }
            case circle:     x = (float) std::sin (tp); y = (float) std::cos (tp); break;
            default:         x = y = (float) std::sin (tp); break;
        }
    }

    // Musical lengths in beats (quarter notes). Bar-based lengths follow the host's time
    // signature: beatsPerBar = numerator * 4 / denominator (4/4 -> 4, 3/4 -> 3, 6/8 -> 3).
    inline double rateBeats (int choice, double beatsPerBar = 4.0)
    {
        static const double beats[] = { 0.25, 0.5, 1.0, 2.0 };
        static const double bars[]  = { 1.0, 2.0, 4.0, 8.0 };
        // appended (old projects keep their choice): dotted values = the pulse of 6/8 and 12/8, triplets
        static const double extra[] = { 0.75, 1.5, 3.0, 1.0 / 3.0, 2.0 / 3.0, 4.0 / 3.0 };
        const int c = juce::jlimit (0, 13, choice);
        if (c >= 8) return extra[c - 8];
        return c < 4 ? beats[c] : bars[c - 4] * juce::jmax (0.25, beatsPerBar);
    }
    inline juce::StringArray rateNames()
    {
        return { "1/16", "1/8", "1/4", "1/2", "1 Takt", "2 Takte", "4 Takte", "8 Takte",
                 juce::String::fromUTF8 ("1/8 punktiert"), juce::String::fromUTF8 ("1/4 punktiert (6/8-Puls)"), juce::String::fromUTF8 ("1/2 punktiert"),
                 "1/8 Triole", "1/4 Triole", "1/2 Triole" };
    }
    inline juce::StringArray pathLengthNames() { return { "1 Takt", "2 Takte", "4 Takte", "8 Takte", "16 Takte", "32 Takte" }; }
    inline double pathLengthBeats (int choice, double beatsPerBar = 4.0)
    {
        static const double bars[] = { 1.0, 2.0, 4.0, 8.0, 16.0, 32.0 };
        return bars[juce::jlimit (0, 5, choice)] * juce::jmax (0.25, beatsPerBar);
    }

    // ---- path templates and grid (message thread) ----
    enum PathTemplate { tplCircle = 0, tplPendulum, tplFlyBy, tplFromBack, tplFigureEight, tplSpiral, tplZigZag, numTemplates };
    inline juce::StringArray templateNames()
    {
        return { juce::String::fromUTF8 ("Kreis um die Bühnenmitte"), juce::String::fromUTF8 ("Pendel links ↔ rechts"),
                 juce::String::fromUTF8 ("Vorbeiflug links → rechts (einmal)"), juce::String::fromUTF8 ("Anflug von hinten nach vorne (einmal)"),
                 juce::String::fromUTF8 ("Acht"), juce::String::fromUTF8 ("Spirale nach vorne"), juce::String::fromUTF8 ("Zickzack (Stufen links/rechts)") };
    }
    inline bool templatePlaysOnce (int which) { return which == tplFlyBy || which == tplFromBack; }
    inline int templateAxes (int which) { return which == tplFromBack ? axesAll : axesBird; }

    // centre: the current position of the track (pan -1..1, distance 0..1)
    inline std::vector<PathPoint> makeTemplate (int which, float cPan, float cDist)
    {
        std::vector<PathPoint> pts;
        const int n = which == tplZigZag ? -1 : 64;   // the zigzag is built below (held steps)
        const float tp = juce::MathConstants<float>::twoPi;
        const float d0 = juce::jlimit (0.25f, 0.75f, cDist);
        for (int i = 0; i <= n; ++i)
        {
            const float t = (float) i / (float) n;
            PathPoint p { t, 0.0f, 0.0f, 0.0f };
            switch (which)
            {
                case tplCircle:      p.pan = 0.55f * std::sin (tp * t); p.dist = d0 + 0.22f * std::cos (tp * t); break;
                case tplPendulum:    p.pan = 0.8f * std::sin (tp * t); p.dist = cDist; break;
                case tplFlyBy:       p.pan = -1.0f + 2.0f * t; p.dist = 0.05f + 0.6f * std::abs (2.0f * t - 1.0f); break;
                case tplFromBack:    p.pan = cPan; p.dist = 1.0f - 0.9f * t; p.height = 20.0f * (1.0f - t); break;
                case tplFigureEight: p.pan = 0.6f * std::sin (tp * t); p.dist = d0 + 0.2f * std::sin (2.0f * tp * t); break;
                case tplSpiral:      p.pan = (1.0f - 0.85f * t) * 0.8f * std::sin (2.0f * tp * t); p.dist = 0.1f + (1.0f - t) * 0.6f * (0.5f + 0.5f * std::cos (2.0f * tp * t)); break;
                default: break;
            }
            p.pan = juce::jlimit (-1.0f, 1.0f, p.pan);
            p.dist = juce::jlimit (0.0f, 1.0f, p.dist);
            pts.push_back (p);
        }
        if (which == tplZigZag)
            for (int k = 0; k < 8; ++k)   // 8 steps, hard left / hard right, held
            {
                const float pan = (k % 2 == 0 ? -0.7f : 0.7f), t0 = (float) k / 8.0f, t1 = (float) (k + 1) / 8.0f - 0.002f;
                pts.push_back ({ t0, pan, cDist, 0.0f });
                pts.push_back ({ t1, pan, cDist, 0.0f });
            }
        return pts;
    }

    // Puts a path on a musical grid: 'steps' points per path length (gliding), or held steps
    inline std::vector<PathPoint> quantisePath (const std::vector<PathPoint>& src, int steps, bool held)
    {
        std::vector<PathPoint> out;
        if (src.empty() || steps < 1) return src;
        auto sorted = src;
        std::sort (sorted.begin(), sorted.end(), [] (const PathPoint& a, const PathPoint& b) { return a.t < b.t; });
        for (int k = 0; k <= steps; ++k)
        {
            const float t = (float) k / (float) steps;
            PathPoint p { t, 0.0f, 0.0f, 0.0f };
            evalPath (sorted, t, p.pan, p.dist, p.height);
            if (held && k < steps)
            {
                out.push_back (p);
                auto q = p; q.t = juce::jmax (t, (float) (k + 1) / (float) steps - 0.002f);
                out.push_back (q);
            }
            else
                out.push_back (p);   // gliding: every grid point; held: the end point
        }
        return out;
    }
}
