#include "RoomModel.h"
#include "Biquad.h"
#include "klangkern/Raumklang.h"
#include <atomic>

namespace RoomModel
{

juce::StringArray materialNames()
{
    return { "Holz", "Stein / Beton", "Gemischt", juce::String::fromUTF8 ("Vorhang / Teppich"), "Glas",
             "Konzertsaal (Holz, Publikum)", juce::String::fromUTF8 ("Kirche (Stein, Bänke)") };
}

Absorption absorption (int material)
{
    // random-incidence absorption coefficients at 125 Hz / 1 kHz / 4 kHz.
    // Single materials: typical textbook values (Everest & Pohlmann, Master Handbook of Acoustics;
    // Kuttruff, Room Acoustics). The two room materials are AVERAGES over all surfaces, chosen
    // so that the presets give measured-like reverb times (concert hall ~2 s at 1 kHz with
    // audience and a bass ratio ~1.25; large stone church ~6-7 s).
    switch (juce::jlimit (0, numMaterials - 1, material))
    {
        case wood:        return { 0.20, 0.10, 0.09 };   // wooden panels absorb lows
        case stone:       return { 0.02, 0.03, 0.05 };   // concrete / stone: very reflective
        case mixed:       return { 0.12, 0.15, 0.25 };   // furnished room (club)
        case curtain:     return { 0.15, 0.45, 0.60 };   // heavy curtains, carpet
        case glass:       return { 0.18, 0.03, 0.02 };   // large panes
        case concertHall: return { 0.19, 0.22, 0.26 };   // wood, upholstered seats, audience
        default:          return { 0.09, 0.08, 0.10 };   // church: stone, wooden pews, a few people
    }
}

juce::StringArray roomTypeNames() { return { "Studio", "Club", "Saal", "Kirche", "Eigener Raum" }; }

Room preset (int type)
{
    switch (juce::jlimit (0, 3, type))
    {
        case 0:  return { 6.0, 5.0, 3.0, curtain };
        case 1:  return { 15.0, 12.0, 5.0, mixed };
        case 2:  return { 30.0, 22.0, 14.0, concertHall };
        default: return { 45.0, 20.0, 22.0, church };
    }
}

double airFourM (int band)
{
    static const double m[3] = { (double) Dsp::isoAirFourM (125.0), (double) Dsp::isoAirFourM (1000.0), (double) Dsp::isoAirFourM (4000.0) };
    return m[juce::jlimit (0, 2, band)];
}

Rt60 reverbTime (const Room& r)
{
    const double v = r.w * r.d * r.h;
    const double s = 2.0 * (r.w * r.d + r.w * r.h + r.d * r.h);
    const auto a = absorption (r.material);
    // Eyring with air absorption
    auto rt = [&] (double alpha, double fourM)
    {
        const double area = -s * std::log (1.0 - juce::jlimit (0.01, 0.95, alpha));
        return juce::jlimit (0.1, 30.0, 0.161 * v / (area + fourM * v));
    };
    return { rt (a.low, airFourM (0)), rt (a.mid, airFourM (1)), rt (a.high, airFourM (2)) };
}

double maxSourceDistance (const Room& room)
{
    return juce::jmax (1.5, room.d - listenerFromBackWall - 0.3);
}

double metresAt (const Room& room, double d01)
{
    return 1.0 + juce::jlimit (0.0, 1.0, d01) * (maxSourceDistance (room) - 1.0);
}

double distance01At (const Room& room, double metres)
{
    return juce::jlimit (0.0, 1.0, (metres - 1.0) / juce::jmax (0.01, maxSourceDistance (room) - 1.0));
}

double distanceInRoom (const Room& room, double metres)
{
    return juce::jlimit (1.0, maxSourceDistance (room), metres);
}

static Pattern reflectionsRaw (const Room& room, double pan, double dist, double listenerX, double listenerY, double elevationDeg, double& rawEnergyOut)
{
    Pattern p;
    const double w = room.w, d = room.d, h = room.h;
    const auto a = absorption (room.material);
    const double beta = std::sqrt (1.0 - a.mid);  // pressure reflection factor at 1 kHz

    // listener near the front of the room (1.5 m from the wall behind him), stage in front
    const double lx = juce::jlimit (0.5, w - 0.5, w * 0.5 + listenerX * w * 0.35);
    const double ly = juce::jlimit (0.5, d - 1.0, listenerFromBackWall + listenerY * d * 0.4);
    const double lz = juce::jmin ((double) listenerEarHeight, h - 0.3);
    // stereo stage: pan +/-1 = +/-90 degrees seen from the listener (the 180 degree semicircle)
    const double halfPiF = juce::MathConstants<double>::halfPi;
    const double az = pan * halfPiF;
    const double el = juce::degreesToRadians (juce::jlimit (-45.0, 45.0, elevationDeg));
    const double horiz = dist * std::cos (el);
    const double sx = juce::jlimit (0.3, w - 0.3, lx + horiz * std::sin (az));
    const double sy = juce::jlimit (0.3, d - 0.3, ly + horiz * std::cos (az));
    const double sz = juce::jlimit (0.3, juce::jmax (0.4, h - 0.3), lz + dist * std::sin (el));   // 0 deg = ear height

    const double direct = juce::jmax (0.3, std::sqrt ((sx - lx) * (sx - lx) + (sy - ly) * (sy - ly) + (sz - lz) * (sz - lz)));

    auto mirror = [] (int n, double s, double len) { return (double) n * len + ((std::abs (n) % 2) == 0 ? s : len - s); };

    double rawEnergy = 0.0, e = 0.0;
    double orderE[3] {}, orderD[3] {};
    int t = 0;
    for (int nx = -3; nx <= 3; ++nx)
        for (int ny = -3; ny <= 3; ++ny)
            for (int nz = -3; nz <= 3; ++nz)
            {
                const int order = std::abs (nx) + std::abs (ny) + std::abs (nz);
                if (order == 0 || order > 3)
                    continue;
                const double ix = mirror (nx, sx, w), iy = mirror (ny, sy, d), iz = mirror (nz, sz, h);
                const double dx = ix - lx, dy = iy - ly, dz = iz - lz;
                const double dd = std::sqrt (dx * dx + dy * dy + dz * dz);
                const double delayMs = (dd - direct) / speedOfSound * 1000.0;
                // soft time window 0.3 .. 150 ms: a tap fades in / out instead of switching
                const double window = juce::jlimit (0.0, 1.0, (delayMs - 0.2) / 0.4) * juce::jlimit (0.0, 1.0, (150.0 - delayMs) / 25.0);
                const double g = window * std::pow (beta, (double) order) * direct / juce::jmax (dd, 0.01);   // relative to the direct sound
                double theta = std::atan2 (dx, dy);                                   // 0 = straight ahead
                const double halfPi = juce::MathConstants<double>::halfPi;
                if (theta > halfPi)  theta = juce::MathConstants<double>::pi - theta;  // fold rear to front
                if (theta < -halfPi) theta = -juce::MathConstants<double>::pi - theta;
                p.refl[(size_t) t] = { juce::jmax (0.0, delayMs), g, juce::jlimit (-1.0, 1.0, theta / halfPiF), dd, order };
                rawEnergy += (double) g * g;
                orderE[order - 1] += (double) g * g;
                orderD[order - 1] += (double) g * g * dd;
                ++t;
            }
    p.count = t;   // always maxReflections
    e = rawEnergy;
    const double norm = e > 0.0 ? (double) (1.0 / std::sqrt (e)) : 0.0;
    for (int i = 0; i < p.count; ++i) p.refl[(size_t) i].gain *= norm;
    for (int k = 0; k < 3; ++k)
        p.orderDistanceM[k] = orderE[k] > 0.0 ? (double) (orderD[k] / orderE[k]) : direct;

    // colour of one wall hit relative to the mid band (energy ratio (1 - alpha_band) / (1 - alpha_mid))
    p.lowDbPerReflection  = 10.0 * std::log10 ((1.0 - a.low)  / (1.0 - a.mid));
    p.highDbPerReflection = 10.0 * std::log10 ((1.0 - a.high) / (1.0 - a.mid));
    rawEnergyOut = rawEnergy;
    return p;
}

// Calibration: reflection energy of the reference room (Club, source centred 5 m away) = 0 dB.
static std::atomic<double> referenceDb { 1.0e9 };
static double referenceLevelDb()
{
    double ref = referenceDb.load (std::memory_order_relaxed);
    if (ref > 1.0e8)
    {
        double raw = 0.0;
        reflectionsRaw (preset (1), 0.0, 5.0, 0.0, 0.0, 0.0, raw);   // no allocation, a few microseconds
        ref = 10.0 * std::log10 ((double) juce::jmax (1.0e-6, raw));
        referenceDb.store (ref, std::memory_order_relaxed);
    }
    return ref;
}

void warmUp() { referenceLevelDb(); airFourM (0); }

Pattern reflections (const Room& room, double pan, double dist, double listenerX, double listenerY, double elevationDeg)
{
    double raw = 0.0;
    auto p = reflectionsRaw (room, pan, dist, listenerX, listenerY, elevationDeg, raw);
    // more reflection energy in reflective rooms, less in damped ones (relative to the reference)
    p.levelDb = juce::jlimit (-9.0, 6.0, 10.0 * std::log10 ((double) juce::jmax (1.0e-6, raw)) - referenceLevelDb());
    return p;
}

juce::AudioBuffer<double> synthesiseImpulse (const Room& room, double sr, double maxSeconds)
{
    const auto rt = reverbTime (room);
    // full decay to -60 dB (+10 %), at most maxSeconds; a raised-cosine fade over the last
    // 20 % avoids an audible cut when a very long tail has to be shortened
    const double len = juce::jlimit (0.3, maxSeconds, 1.1 * juce::jmax (rt.low, rt.mid, rt.high));
    const int n = (int) (len * sr);
    juce::AudioBuffer<double> ir (2, n);
    juce::Random rng (4711);

    // Linkwitz-Riley 4 band split of white noise at 300 Hz and 3 kHz (24 dB/oct, the band
    // energies add up to the white spectrum), each band with its own exponential decay. The
    // phase between the bands does not matter for noise.
    const auto lp1 = Dsp::butterLowPass (sr, 300.0), hp1 = Dsp::butterHighPass (sr, 300.0);
    const auto lp2 = Dsp::butterLowPass (sr, 3000.0), hp2 = Dsp::butterHighPass (sr, 3000.0);
    const double dLow = std::exp (-6.907755 / (rt.low * sr)), dMid = std::exp (-6.907755 / (rt.mid * sr)), dHigh = std::exp (-6.907755 / (rt.high * sr));
    const int fadeIn = (int) (0.008 * sr);
    const int fadeOutStart = (int) (0.8 * n);
    double energy = 0.0;
    for (int ch = 0; ch < 2; ++ch)
    {
        Dsp::Biquad l1a, l1b, h1a, h1b, l2a, l2b, h2a, h2b;
        double eL = 1.0, eM = 1.0, eH = 1.0;   // recursive envelopes (no exp() per sample)
        auto* out = ir.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
        {
            const double x = rng.nextDouble() * 2.0 - 1.0;   // independent per channel -> decorrelated
            const double low  = l1b.process (lp1, l1a.process (lp1, x));
            const double rest = h1b.process (hp1, h1a.process (hp1, x));
            const double mid  = l2b.process (lp2, l2a.process (lp2, rest));
            const double high = h2b.process (hp2, h2a.process (hp2, rest));
            double v = low * eL + mid * eM + high * eH;
            eL *= dLow; eM *= dMid; eH *= dHigh;
            if (i < fadeIn)
                v *= (double) i / (double) fadeIn;
            if (i > fadeOutStart)
                v *= 0.5 * (1.0 + std::cos (juce::MathConstants<double>::pi * (double) (i - fadeOutStart) / (double) juce::jmax (1, n - fadeOutStart)));
            out[i] = (double) v;
            energy += v * v;
        }
    }
    const double norm = energy > 0.0 ? (double) (1.0 / std::sqrt (energy / 2.0)) : 1.0;
    ir.applyGain (norm);
    return ir;
}

juce::AudioBuffer<double> natuerlicherImpuls (const Room& r, double sampleRate)
{
    const auto a = absorption (r.material);
    const auto w = Klangkern::Raumklang::berechne (Klangkern::Raumklang::raumAusDrei (r.w, r.d, r.h, a.low, a.mid, a.high), sampleRate);
    juce::AudioBuffer<double> ir (2, (int) w.l.size());
    std::copy (w.l.begin(), w.l.end(), ir.getWritePointer (0));
    std::copy (w.r.begin(), w.r.end(), ir.getWritePointer (1));
    return ir;
}

juce::AudioBuffer<double> wandleRate (const juce::AudioBuffer<double>& ein, double von, double nach)
{
    const double schritt = von / nach, fc = 0.96 * juce::jmin (1.0, nach / von), beta = 10.06;
    const int halb = (int) std::ceil (40.0 / fc), n = ein.getNumSamples();
    const int laenge = juce::jmax (1, (int) std::lround (n / schritt));
    auto i0 = [] (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 60 && t > s * 1e-18; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; } return s; };
    constexpr int stufen = 1024;                    // table per zero crossing side, linear interpolation in between
    std::vector<double> tab ((size_t) (halb * stufen + 2));
    for (size_t i = 0; i < tab.size(); ++i)
    {
        const double x = (double) i / stufen, w = x / halb, a = juce::MathConstants<double>::pi * fc * x;
        tab[i] = w >= 1.0 ? 0.0 : fc * (a < 1e-12 ? 1.0 : std::sin (a) / a) * i0 (beta * std::sqrt (1.0 - w * w)) / i0 (beta);
    }
    juce::AudioBuffer<double> aus (ein.getNumChannels(), laenge);
    for (int ch = 0; ch < ein.getNumChannels(); ++ch)
    {
        const auto* q = ein.getReadPointer (ch); auto* z = aus.getWritePointer (ch);
        for (int i = 0; i < laenge; ++i)
        {
            const double p = i * schritt; const int m = (int) p; double s = 0.0;
            for (int k = juce::jmax (0, m - halb + 1); k <= juce::jmin (n - 1, m + halb); ++k)
            {
                const double x = std::abs (p - k) * stufen; const auto j = (size_t) x;
                if (j + 1 < tab.size()) s += q[k] * (tab[j] + (tab[j + 1] - tab[j]) * (x - (double) j));
            }
            z[i] = s;
        }
    }
    return aus;
}
}
