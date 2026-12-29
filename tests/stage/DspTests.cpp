// Offline checks of the audio engine (built only with -DSPATZELINO_TESTS=ON)
#include "../../plugins/stage/SetupAssistant.h"
#include "PluginProcessor.h"
#include "SharedStage.h"
#include "StageTemplates.h"
#include "PluginEditor.h"
#include "RoomModel.h"
#include "Motion.h"
#include "HeightModel.h"
#include "Biquad.h"
#include "Keywords.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <thread>
#include <chrono>
#include <cstdio>

static int failures = 0, checks = 0;
static void check (bool ok, const juce::String& what, double value)
{
    ++checks;
    std::printf ("%s  %-66s %.6g\n", ok ? "OK  " : "FAIL", what.toRawUTF8(), value);
    if (! ok) ++failures;
}

static void setP (SpatzelinoStageProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    if (prm == nullptr) { std::printf ("FAIL  unbekannter Parameter %s\n", id); ++failures; return; }
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

struct FakeHead : juce::AudioPlayHead
{
    juce::int64 time = 0;
    bool playing = true;
    double bpm = 120.0, sampleRate = 48000.0;
    bool withBeats = false;
    int sigNum = 4, sigDen = 4;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (playing);
        info.setTimeInSamples (time);
        if (withBeats)
        {
            info.setBpm (bpm);
            const double ppq = (double) time / sampleRate * bpm / 60.0;
            info.setPpqPosition (ppq);
            info.setTimeSignature (juce::AudioPlayHead::TimeSignature { sigNum, sigDen });
            const double bar = sigNum * 4.0 / sigDen;
            info.setBarCount ((juce::int64) std::floor (ppq / bar));
            info.setPpqPositionOfLastBarStart (std::floor (ppq / bar) * bar);
        }
        return info;
    }
};

// lets the message thread run (SharedStage service timer: identity, commands, scenes, MIDI, OSC, IR jobs)
static void pump (int ms)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}

struct Result { double eL = 0, eR = 0, eMono = 0, eMonoIn = 0; };

static Result run (SpatzelinoStageProcessor& p, int blocks, int bs, bool monoSource = false)
{
    juce::Random rng (42);
    juce::AudioBuffer<float> buf (2, bs);
    juce::MidiBuffer midi;
    Result r;
    for (int b = 0; b < blocks; ++b)
    {
        double eIn = 0;
        for (int i = 0; i < bs; ++i)
        {
            const float common = rng.nextFloat() * 2 - 1, a = rng.nextFloat() * 2 - 1, c = rng.nextFloat() * 2 - 1;
            const float l = monoSource ? common : 0.5f * common + 0.5f * a;
            const float rr = monoSource ? common : 0.5f * common + 0.5f * c;
            buf.setSample (0, i, 0.25f * l); buf.setSample (1, i, 0.25f * rr);
            eIn += std::pow (0.125f * (l + rr), 2);
        }
        p.processBlock (buf, midi);
        if (b < blocks / 2) continue; // settling
        r.eMonoIn += eIn;
        for (int i = 0; i < bs; ++i)
        {
            const float L = buf.getSample (0, i), R = buf.getSample (1, i);
            r.eL += L * L; r.eR += R * R; r.eMono += std::pow (0.5f * (L + R), 2);
        }
    }
    return r;
}

static void coreTests (double sr, int bs)
{
    const juce::String at = " @ " + juce::String (sr / 1000.0, 1) + " kHz";
    const int blocks = juce::jmax (60, (int) (sr * 1.0 / bs)); // ~1 s

    for (float dist : { 0.0f, 50.0f, 100.0f })
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (sr, bs);
        setP (p, "pan", 100.0f); setP (p, "distance", dist); setP (p, "width", 200.0f); setP (p, "direction", 120.0f);
        auto r = run (p, blocks, bs);
        check (r.eL < 1.0e-12, "Pan +100 %, Distanz " + juce::String (dist, 0) + " %, Widener, Ausrichtung: links still" + at, r.eL);
    }
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (sr, bs);
        setP (p, "pan", -100.0f); setP (p, "distance", 70.0f); setP (p, "monoBassOn", 1.0f);
        auto r = run (p, blocks, bs);
        check (r.eR < 1.0e-12, "Pan -100 %, Distanz 70 %, Mono-Bass: rechts still" + at, r.eR);
    }
    {
        SpatzelinoStageProcessor a, b;
        for (auto* p : { &a, &b }) { p->prepareToPlay (sr, bs); setP (*p, "erOn", 0.0f); }
        setP (b, "width", 200.0f);
        auto ra = run (a, blocks, bs), rb = run (b, blocks, bs);
        check (std::abs (10.0 * std::log10 (rb.eMono / ra.eMono)) < 0.01, "Widener 200 %: Mono-Summe unveraendert (dB)" + at, 10.0 * std::log10 (rb.eMono / ra.eMono));
    }
    {
        SpatzelinoStageProcessor a, b;
        for (auto* p : { &a, &b }) { p->prepareToPlay (sr, bs); setP (*p, "erOn", 0.0f); setP (*p, "width", 150.0f); }
        setP (b, "monoBassOn", 1.0f); setP (b, "monoBassFreq", 300.0f);
        auto ra = run (a, blocks, bs), rb = run (b, blocks, bs);
        check (std::abs (10.0 * std::log10 (rb.eMono / ra.eMono)) < 0.01, "Mono-Bass: Mono-Summe unveraendert (dB)" + at, 10.0 * std::log10 (rb.eMono / ra.eMono));
        const double sideA = ra.eL + ra.eR - 2 * ra.eMono, sideB = rb.eL + rb.eR - 2 * rb.eMono;
        check (sideB < sideA, "Mono-Bass: weniger Seitenanteil" + at, sideB / sideA);
    }
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (sr, bs);
        for (auto* id : { "erOn", "airOn", "proximityOn", "presenceOn", "transientOn", "narrowOn" }) setP (p, id, 0.0f);
        auto r = run (p, blocks, bs);
        check (std::abs (10.0 * std::log10 (r.eMono / r.eMonoIn)) < 0.05, "Neutralstellung transparent (dB)" + at, 10.0 * std::log10 (r.eMono / r.eMonoIn));
    }
    {
        SpatzelinoStageProcessor n, f;
        for (auto* p : { &n, &f })
        {
            p->prepareToPlay (sr, bs); setP (*p, "profile", 2.0f);
            for (auto* id : { "erOn", "airOn", "proximityOn", "presenceOn", "transientOn", "narrowOn" }) setP (*p, id, 0.0f);
        }
        setP (f, "distance", 100.0f);
        auto rn = run (n, blocks, bs), rf = run (f, blocks, bs);
        const double db = 10.0 * std::log10 (rf.eMono / rn.eMono);
        // reference club (12 m deep): 100 % = 10.2 m from the listener -> inverse distance law
        const double expected = -20.0 * std::log10 (RoomModel::metresAt (RoomModel::preset (1), 1.0f));
        check (std::abs (db - expected) < 0.3, "Entfernung 100 % Realistisch im Club: 1/r (10,2 m = -20,2 dB)" + at, db);
    }
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (sr, bs);
        setP (p, "pan", 30.0f); setP (p, "distance", 60.0f); setP (p, "direction", 90.0f);
        auto r = run (p, blocks, bs, true);
        const double ratioDb = 10.0 * std::log10 (r.eMono / (0.5 * (r.eL + r.eR)));
        check (ratioDb > -3.5 && std::isfinite (ratioDb), "Mono-Quelle, alle Effekte an: Mono vs. Stereo (dB)" + at, ratioDb);
    }
    {
        SpatzelinoStageProcessor a, b;
        for (auto* p : { &a, &b }) { p->prepareToPlay (sr, bs); setP (*p, "erOn", 0.0f); }
        setP (b, "direction", 180.0f);
        auto ra = run (a, blocks, bs), rb = run (b, blocks, bs);
        check (rb.eMono < ra.eMono, "Ausrichtung 180 deg: leiser/dumpfer" + at, 10.0 * std::log10 (rb.eMono / ra.eMono));
    }
}

// Impulse on the timeline -> where does it land in the Room output?
static juce::int64 syncTest (double sr, int bs, int order, int prefetchBlocks)
{
    SpatzelinoStageProcessor track, room;
    FakeHead headT, headR;
    track.setPlayHead (&headT); room.setPlayHead (&headR);
    track.prepareToPlay (sr, bs); room.prepareToPlay (sr, bs);
    setP (room, "mode", 1.0f);
    setP (room, "preDelayNear", 0.0f); setP (room, "preDelayFar", 0.0f);
    setP (track, "erOn", 0.0f);
    room.prepareToPlay (sr, bs); // latency for room mode

    const juce::int64 start = 1000000, impulseAt = start + (juce::int64) (sr * 0.5) + 37;
    juce::AudioBuffer<float> tb (2, bs), rb (2, bs);
    juce::MidiBuffer midi;
    juce::int64 peakPos = -1; float peak = 0.0f;

    auto runTrackBlock = [&] (juce::int64 t)
    {
        headT.time = t;
        tb.clear();
        if (impulseAt >= t && impulseAt < t + bs) { tb.setSample (0, (int) (impulseAt - t), 1.0f); tb.setSample (1, (int) (impulseAt - t), 1.0f); }
        track.processBlock (tb, midi);
    };

    rb.clear(); headR.time = start; room.processBlock (rb, midi); // room alive
    juce::int64 trackTime = start;
    for (int i = 0; i < prefetchBlocks; ++i) { runTrackBlock (trackTime); trackTime += bs; } // ASIO-Guard: track ahead

    for (juce::int64 t = start; t < start + (juce::int64) sr; t += bs)
    {
        if (order == 0) { runTrackBlock (trackTime); trackTime += bs; }
        headR.time = t; rb.clear(); room.processBlock (rb, midi);
        for (int i = 0; i < bs; ++i)
            if (std::abs (rb.getSample (0, i)) > peak) { peak = std::abs (rb.getSample (0, i)); peakPos = t + i; }
        if (order == 1) { runTrackBlock (trackTime); trackTime += bs; }
    }
    return peakPos - impulseAt - room.getLatencySamples(); // 0 = exactly aligned after latency compensation
}

// Bit-perfect check: front centre, default settings -> output identical to input, bit for bit
static void bitPerfectTests (double sr, int bs)
{
    const juce::String at = " @ " + juce::String (sr / 1000.0, 1) + " kHz";
    for (int variant = 0; variant < 4; ++variant)
    {
        // 0 stereo, 1 mono input, 2 stereo with Hall-Return connected, 3 stereo after moving away and back
        SpatzelinoStageProcessor p, room;
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (variant == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        p.setBusesLayout (layout);
        p.prepareToPlay (sr, bs);
        if (variant == 2) { room.prepareToPlay (sr, bs); setP (room, "mode", 1.0f); }
        juce::Random rng (7);
        juce::AudioBuffer<float> buf (2, bs), ref (2, bs), rb (2, bs);
        juce::MidiBuffer midi;
        bool exact = true;
        long long differing = 0;
        const int blocks = (int) (sr * 2.0 / bs);
        for (int b = 0; b < blocks; ++b)
        {
            if (variant == 3 && b == 10) setP (p, "distance", 40.0f);
            if (variant == 3 && b == 30) setP (p, "distance", 0.0f);
            for (int i = 0; i < bs; ++i)
            {
                float l = (rng.nextFloat() * 2 - 1) * (b % 7 == 0 ? 1.0f : 0.3f);
                float r = (rng.nextFloat() * 2 - 1) * 0.3f;
                if (i % 97 == 0) l = 1.0e-39f;        // denormal
                if (i % 131 == 0) r = -1.0f;          // full scale
                buf.setSample (0, i, l); buf.setSample (1, i, variant == 1 ? l : r);
            }
            ref.makeCopyOf (buf);
            if (variant == 2) { rb.clear(); room.processBlock (rb, midi); }
            p.processBlock (buf, midi);
            if (variant == 3 && b < 30 + (int) (0.2 * sr / bs)) continue; // moving: not neutral
            if (std::memcmp (buf.getReadPointer (0), ref.getReadPointer (0), sizeof (float) * (size_t) bs) != 0
                || std::memcmp (buf.getReadPointer (1), ref.getReadPointer (1), sizeof (float) * (size_t) bs) != 0)
            { exact = false; ++differing; }
        }
        static const char* names[] = { "Stereo", "Mono-Eingang", "Stereo + Hall-Return aktiv", "Stereo nach Hin- und Zurueckbewegen" };
        check (exact, "Bit-perfekt Mitte vorne (" + juce::String (names[variant]) + ")" + at, (double) differing);
    }

    // Leaving the neutral position is seamless: no jump at the switch
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (sr, bs);
        juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer midi;
        float maxJump = 0.0f, last = 0.0f;
        for (int b = 0; b < 40; ++b)
        {
            if (b == 20) setP (p, "distance", 1.0f);
            for (int i = 0; i < bs; ++i) { const float v = std::sin ((float) (b * bs + i) * 0.01f) * 0.5f; buf.setSample (0, i, v); buf.setSample (1, i, v); }
            p.processBlock (buf, midi);
            for (int i = 0; i < bs; ++i) { maxJump = juce::jmax (maxJump, std::abs (buf.getSample (0, i) - last)); last = buf.getSample (0, i); }
        }
        check (maxJump < 0.02f, "Uebergang aus der Neutralstellung ohne Knacken (max. Sprung)" + at, maxJump);
    }
}

// Front position: only panning may change the signal
static void frontPanTests (double sr, int bs)
{
    const juce::String at = " @ " + juce::String (sr / 1000.0, 1) + " kHz";
    auto lawMono = [] (double pos, double& l, double& r)
    {
        const double a = (pos + 1.0) * juce::MathConstants<double>::pi * 0.25;
        l = pos >= 1.0 ? 0.0 : std::cos (a) * juce::MathConstants<double>::sqrt2;
        r = pos <= -1.0 ? 0.0 : std::sin (a) * juce::MathConstants<double>::sqrt2;
    };
    for (int mono = 0; mono < 2; ++mono)
        for (float panPct : { -100.0f, -63.0f, -20.0f, 35.0f, 80.0f, 100.0f })
        {
            SpatzelinoStageProcessor p;
            juce::AudioProcessor::BusesLayout layout;
            layout.inputBuses.add (mono ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
            layout.outputBuses.add (juce::AudioChannelSet::stereo());
            p.setBusesLayout (layout);
            p.prepareToPlay (sr, bs);
            setP (p, "pan", panPct);
            const double pan = (double) p.apvts.getRawParameterValue ("pan")->load() / 100.0;
            double ml, mr; lawMono (pan, ml, mr);
            juce::Random rng (3);
            juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer midi;
            long long wrong = 0;
            // stereo: fit L and R as a*M + b*S (pure level matrix, no filter, no delay)
            double sMM = 0, sSS = 0, sMS = 0, sLM = 0, sLS = 0, sRM = 0, sRS = 0, sLL = 0, sRR = 0, worstRes = 0;
            const int blocks = (int) (sr * 1.0 / bs);
            for (int b = 0; b < blocks; ++b)
            {
                float inL[4096], inR[4096];
                for (int i = 0; i < bs; ++i)
                {
                    inL[i] = rng.nextFloat() * 2 - 1; inR[i] = mono ? inL[i] : rng.nextFloat() * 2 - 1;
                    buf.setSample (0, i, inL[i]); buf.setSample (1, i, inR[i]);
                }
                p.processBlock (buf, midi);
                if (b < (int) (0.6 * sr / bs)) continue; // settle (smoothing, width measurement)
                sMM = sSS = sMS = sLM = sLS = sRM = sRS = sLL = sRR = 0; // fit per block (the constant-power gain adapts slowly)
                for (int i = 0; i < bs; ++i)
                {
                    if (mono)
                    {
                        if (buf.getSample (0, i) != (float) (inL[i] * ml) || buf.getSample (1, i) != (float) (inL[i] * mr)) ++wrong;   // rounded exactly once
                        continue;
                    }
                    const double M = 0.5 * (inL[i] + inR[i]), S = 0.5 * (inL[i] - inR[i]);
                    const double L = buf.getSample (0, i), R = buf.getSample (1, i);
                    sMM += M * M; sSS += S * S; sMS += M * S; sLM += L * M; sLS += L * S; sRM += R * M; sRS += R * S; sLL += L * L; sRR += R * R;
                }
                if (! mono)
                {
                    const double det = sMM * sSS - sMS * sMS;
                    auto residual = [&] (double sXM, double sXS, double sXX)
                    {
                        const double a = (sXM * sSS - sXS * sMS) / det, c = (sXS * sMM - sXM * sMS) / det;
                        return (sXX - a * sXM - c * sXS) / juce::jmax (sXX, 1.0e-12);
                    };
                    worstRes = juce::jmax (worstRes, juce::jmax (residual (sLM, sLS, sLL), residual (sRM, sRS, sRR)));
                }
            }
            if (mono)
            {
                check (wrong == 0, "Ganz vorne, Pan " + juce::String (panPct, 0) + " % (Mono): nur Panorama, bit-genau" + at, (double) wrong);
                continue;
            }
            const double res = worstRes;
            check (res < 1.0e-6, "Ganz vorne, Pan " + juce::String (panPct, 0) + " % (Stereo): nur Pegel-Matrix, kein Filter" + at, res);
        }
}

// Power stays constant while panning (constant-power law for mid AND side)
static void panPowerTests (double sr, int bs)
{
    for (int kind = 0; kind < 3; ++kind) // 0 decorrelated stereo, 1 correlated (dual mono), 2 half/half
    {
        double ref = 0, worst = 0;
        for (float panPct : { 0.0f, 30.0f, 60.0f, 90.0f, 100.0f, -100.0f })
        {
            SpatzelinoStageProcessor p; p.prepareToPlay (sr, bs);
            setP (p, "pan", panPct);
            juce::Random rng (11);
            juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer midi;
            double e = 0;
            const int blocks = (int) (3.0 * sr / bs);
            for (int b = 0; b < blocks; ++b)
            {
                for (int i = 0; i < bs; ++i)
                {
                    const float c = rng.nextFloat() * 2 - 1, l = rng.nextFloat() * 2 - 1, r = rng.nextFloat() * 2 - 1;
                    const float L = kind == 0 ? l : kind == 1 ? c : 0.7f * c + 0.7f * l;
                    const float R = kind == 0 ? r : kind == 1 ? c : 0.7f * c + 0.7f * r;
                    buf.setSample (0, i, 0.3f * L); buf.setSample (1, i, 0.3f * R);
                }
                p.processBlock (buf, midi);
                if (b < blocks / 2) continue;
                for (int i = 0; i < bs; ++i) e += buf.getSample (0, i) * buf.getSample (0, i) + buf.getSample (1, i) * buf.getSample (1, i);
            }
            if (panPct == 0.0f) ref = e;
            else worst = juce::jmax (worst, std::abs (10.0 * std::log10 (e / ref)));
        }
        static const char* names[] = { "dekorreliertes Stereo", "korreliertes Stereo", "gemischtes Stereo" };
        check (worst < 0.5, "Pannen haelt die Lautstaerke konstant (" + juce::String (names[kind]) + ", max. Abweichung dB)", worst);
    }
}

// Impulse response of one output channel
static std::vector<float> impulseResponse (SpatzelinoStageProcessor& p, int channel, int length, int bs)
{
    std::vector<float> ir;
    juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer midi;
    for (int b = 0; b * bs < length; ++b)
    {
        buf.clear();
        if (b == 0) { buf.setSample (0, 0, 1.0f); buf.setSample (1, 0, 1.0f); }
        p.processBlock (buf, midi);
        for (int i = 0; i < bs; ++i) ir.push_back (buf.getSample (channel, i));
    }
    ir.resize ((size_t) length);
    return ir;
}

static void qualityTests()
{
    const double sr = 48000; const int bs = 512;
    // Mono widening: magnitude response of EACH channel stays within +/-2 dB (300 Hz - 16 kHz)
    for (int ch = 0; ch < 2; ++ch)
    {
        SpatzelinoStageProcessor p;
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (juce::AudioChannelSet::mono());
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        p.setBusesLayout (layout);
        p.prepareToPlay (sr, bs);
        setP (p, "pseudoStereo", 100.0f);
        { juce::AudioBuffer<float> warm (2, bs); juce::MidiBuffer midi; warm.clear(); for (int k = 0; k < 20; ++k) p.processBlock (warm, midi); }
        constexpr int order = 15, size = 1 << order;
        auto ir = impulseResponse (p, ch, size, bs);
        std::vector<float> fftData ((size_t) size * 2, 0.0f);
        std::copy (ir.begin(), ir.end(), fftData.begin());
        juce::dsp::FFT fft (order);
        fft.performFrequencyOnlyForwardTransform (fftData.data());
        float hi = -100.0f, lo = 100.0f;
        for (int bin = 1; bin < size / 2; ++bin)
        {
            const double f = bin * sr / size;
            if (f < 300.0 || f > 16000.0) continue;
            const float db = juce::Decibels::gainToDecibels (fftData[(size_t) bin], -200.0f);
            hi = juce::jmax (hi, db); lo = juce::jmin (lo, db);
        }
        check (hi <= 2.0f && lo >= -2.0f, "Mono-Verbreiterung 100 %: Frequenzgang Kanal " + juce::String (ch == 0 ? "L" : "R")
                                            + " innerhalb +/-2 dB (max/min " + juce::String (hi, 2) + " / " + juce::String (lo, 2) + " dB)", hi - lo);
    }
    // Reflections: dense pattern, mono-safe, hard pan silent
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (sr, bs);
        setP (p, "distance", 50.0f); setP (p, "erAmount", 100.0f);
        for (auto* id : { "airOn", "proximityOn", "presenceOn", "transientOn" }) setP (p, id, 0.0f);
        { juce::AudioBuffer<float> warm (2, bs); juce::MidiBuffer midi; warm.clear(); for (int k = 0; k < 40; ++k) p.processBlock (warm, midi); }
        auto irL = impulseResponse (p, 0, 8192, bs);
        float peak = 0.0f; for (size_t i = 1; i < irL.size(); ++i) peak = juce::jmax (peak, std::abs (irL[i]));
        int peaks = 0;
        for (size_t i = 2; i + 1 < irL.size(); ++i)
            if (std::abs (irL[i]) > peak * 0.01f && std::abs (irL[i]) >= std::abs (irL[i - 1]) && std::abs (irL[i]) > std::abs (irL[i + 1])) ++peaks;
        check (peaks >= 32, "Reflexionen: dichtes Muster (Anzahl Spitzen > -40 dB)", peaks);
    }
}

static void newFeatureTests()
{
    const double sr = 48000; const int bs = 512;
    // Mono widening: mono sum stays the mono source, stereo gets wide
    for (int mono = 0; mono < 2; ++mono)
    {
        SpatzelinoStageProcessor p;
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (mono ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        p.setBusesLayout (layout);
        p.prepareToPlay (sr, bs);
        setP (p, "pseudoStereo", 100.0f);
        juce::Random rng (5);
        juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer midi;
        double maxErr = 0, eSide = 0, eMid = 0;
        for (int b = 0; b < 200; ++b)
        {
            float in[512];
            for (int i = 0; i < bs; ++i) { in[i] = rng.nextFloat() - 0.5f; buf.setSample (0, i, in[i]); buf.setSample (1, i, in[i]); }
            p.processBlock (buf, midi);
            if (b < 20) continue;
            for (int i = 0; i < bs; ++i)
            {
                const double L = buf.getSample (0, i), R = buf.getSample (1, i);
                maxErr = juce::jmax (maxErr, std::abs (0.5 * (L + R) - in[i]));
                eSide += 0.25 * (L - R) * (L - R); eMid += 0.25 * (L + R) * (L + R);
            }
        }
        const juce::String w = mono ? " (Mono-Eingang)" : " (Dual-Mono-Stereo)";
        check (maxErr < 1.0e-6, "Mono-Verbreiterung: Mono-Summe = Original (max. Fehler)" + w, maxErr);
        check (eSide > 0.01 * eMid, "Mono-Verbreiterung: Signal wird breit (Seite/Mitte)" + w, eSide / eMid);
        check (p.displaySpread.load() > 0.1f, "Mono-Verbreiterung: Anzeige wird zum Oval" + w, p.displaySpread.load());
    }
    // Band width: mono sum unchanged, highs wider than lows
    {
        SpatzelinoStageProcessor a, b;
        for (auto* p : { &a, &b }) { p->prepareToPlay (sr, bs); setP (*p, "erOn", 0.0f); }
        setP (b, "bandWidthOn", 1.0f); setP (b, "widthLow", 0.0f); setP (b, "widthHigh", 200.0f);
        auto ra = run (a, 200, bs), rb = run (b, 200, bs);
        check (std::abs (10.0 * std::log10 (rb.eMono / ra.eMono)) < 0.01, "Breite pro Band: Mono-Summe unveraendert (dB)", 10.0 * std::log10 (rb.eMono / ra.eMono));
        const double sideA = ra.eL + ra.eR - 2 * ra.eMono, sideB = rb.eL + rb.eR - 2 * rb.eMono;
        check (std::abs (sideB / sideA - 1.0) > 0.05, "Breite pro Band: Seitenanteil veraendert", sideB / sideA);
    }
    // A/B: original exactly (no level match), level-matched otherwise
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (sr, bs);
        setP (p, "distance", 80.0f); setP (p, "pan", 40.0f);
        juce::Random rng (9);
        juce::AudioBuffer<float> buf (2, bs), ref (2, bs); juce::MidiBuffer midi;
        for (int b = 0; b < 400; ++b) { for (int i = 0; i < bs; ++i) { buf.setSample (0, i, rng.nextFloat() - 0.5f); buf.setSample (1, i, rng.nextFloat() - 0.5f); } p.processBlock (buf, midi); }
        setP (p, "compare", 1.0f); setP (p, "compareMatch", 0.0f);
        bool exact = true;
        for (int b = 0; b < 20; ++b)
        {
            for (int i = 0; i < bs; ++i) { buf.setSample (0, i, rng.nextFloat() - 0.5f); buf.setSample (1, i, rng.nextFloat() - 0.5f); }
            ref.makeCopyOf (buf); p.processBlock (buf, midi);
            for (int ch = 0; ch < 2; ++ch) exact = exact && std::memcmp (buf.getReadPointer (ch), ref.getReadPointer (ch), sizeof (float) * bs) == 0;
        }
        check (exact, "A/B ohne Angleichung: Original bit-genau", exact);
        setP (p, "compareMatch", 1.0f);
        for (int b = 0; b < 40; ++b) { for (int i = 0; i < bs; ++i) { buf.setSample (0, i, rng.nextFloat() - 0.5f); buf.setSample (1, i, rng.nextFloat() - 0.5f); } p.processBlock (buf, midi); }
        check (p.compareGainDb.load() < -5.0f, "A/B mit Angleichung: Original leiser wie bearbeitetes Signal (dB)", p.compareGainDb.load());
        check (! p.sendingToRoom.load(), "A/B: kein Hall-Feed waehrend Original", 0);
    }
    // Presets
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (sr, bs);
        setP (p, "pan", -40.0f);
        const auto names = SpatzelinoStageProcessor::builtInPresetNames();
        p.applyBuiltInPreset (names.indexOf (juce::String::fromUTF8 ("Bass – eng & mittig")));
        check (std::abs (p.apvts.getRawParameterValue ("width")->load() - 30.0f) < 0.5f && p.apvts.getRawParameterValue ("monoBassOn")->load() > 0.5f
               && std::abs (p.apvts.getRawParameterValue ("pan")->load() + 40.0f) < 0.5f, "Preset: Werte gesetzt, Position bleibt", 1);
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("t.spzpreset");
        p.savePreset (f, false);
        p.applyBuiltInPreset (0);
        p.loadPreset (f);
        check (std::abs (p.apvts.getRawParameterValue ("width")->load() - 30.0f) < 0.5f, "Preset speichern/laden", p.apvts.getRawParameterValue ("width")->load());
    }
}

#include "FeatureTests.inc"
#include "PhysicsTests.inc"
#include "UiTests.inc"
#include "InstrumentDbTests.inc"
#include "AutoSetup.h"
#include "AutoSetupTests.inc"
#include <thread>
#include <map>
#include "AutomationTests.inc"
#include "StereoImageTests.inc"
#include "Phase13Tests.inc"
#include "Umbau64Tests.inc"

int stageTests (int argc, char** argv);
int stageTests (int argc, char** argv)
{
    const juce::String arg1 = argc > 1 ? juce::String (argv[1]) : juce::String();
    if (arg1 == "--shm-child")
        return childMain();
    juce::ScopedJuceInitialiser_GUI init;
    if (arg1 == "--stress")   // for the ThreadSanitizer build
    {
        stressTest (64, 6.0);
        std::printf ("\n%d von %d Tests bestanden, %d Fehler\n", checks - failures, checks, failures);
        return failures == 0 ? 0 : 1;
    }
    const bool onlyNew = arg1 == "--new";

    if (arg1 == "--ui") { uiTests(); std::printf ("%d Fehler\n", failures); return failures; }
    if (arg1 == "--cpu") { cpuMeasure(); return 0; }
    if (arg1 == "--umbau") { umbauTests(); std::printf ("\n%d von %d Tests bestanden, %d Fehler\n", checks - failures, checks, failures); return failures == 0 ? 0 : 1; }
    umbauTests();
    instrumentDbTests();
    autoSetupTests();
    automationTests();
    stereoImageTests();
    phase13Tests();
    heightTests();
    perspectiveTests();
    busTests();
    busTests2();
    roomTests();
    convolutionTests();
    motionTests();
    dopplerTests();
    muteSoloTests();
    midiOscUndoTests();
    groupSceneTests();
    directivitySizeTests();
    analysisTests();
    phaseGuardTests();
    overlapTests();
    crossProcessTests (argv[0]);
    stressTest (64, 4.0);
    cpuMeasure();
    if (onlyNew)
    {
        std::printf ("\n%d von %d Tests bestanden, %d Fehler\n", checks - failures, checks, failures);
        return failures == 0 ? 0 : 1;
    }

    for (double sr : { 44100.0, 384000.0 })
        frontPanTests (sr, sr > 100000.0 ? 1024 : 512);
    panPowerTests (48000.0, 512);
    newFeatureTests();
    qualityTests();
    physicsTests();
    uiTests();

    for (double sr : { 44100.0, 96000.0, 384000.0 })
        bitPerfectTests (sr, sr > 100000.0 ? 1024 : 512);

    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0, 384000.0 })
        coreTests (sr, sr > 100000.0 ? 1024 : 512);

    for (double sr : { 48000.0, 384000.0 })
        for (int order : { 0, 1 })
            for (int prefetch : { 0, 4 })
            {
                const auto err = syncTest (sr, 512, order, prefetch);
                check (std::abs ((double) err) <= 2.0,
                       "Sync sample-genau: " + juce::String (order == 0 ? "Spur zuerst" : "Return zuerst") + ", ASIO-Guard-Vorlauf "
                         + juce::String (prefetch) + " Bloecke @ " + juce::String (sr / 1000.0, 0) + " kHz (Abweichung Samples)", (double) err);
            }

    // Free-running (transport stopped): feed still arrives
    {
        SpatzelinoStageProcessor track, room;
        track.prepareToPlay (48000, 512); room.prepareToPlay (48000, 512);
        setP (room, "mode", 1.0f); room.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> tb (2, 512), rb (2, 512); juce::MidiBuffer midi;
        juce::Random rng (1); double e = 0;
        rb.clear(); room.processBlock (rb, midi);
        for (int b = 0; b < 200; ++b)
        {
            for (int i = 0; i < 512; ++i) { const float v = rng.nextFloat() - 0.5f; tb.setSample (0, i, v); tb.setSample (1, i, v); }
            track.processBlock (tb, midi);
            rb.clear(); room.processBlock (rb, midi);
            if (b > 100) for (int i = 0; i < 512; ++i) e += rb.getSample (0, i) * rb.getSample (0, i);
        }
        check (e > 1.0e-3, "Hall-Return bei gestopptem Transport: Feed kommt an", e);
        check (room.roomDropouts.load() == 0, "Hall-Return gestoppt: keine Resyncs", room.roomDropouts.load());
    }

    // Preview mode changes the signal (crossfeed), room passes FX input through
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (48000, 512); setP (p, "mode", 2.0f);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
        for (int k = 0; k < 20; ++k) { b.clear(); for (int i = 0; i < 512; ++i) b.setSample (0, i, std::sin ((float) i * 0.05f)); p.processBlock (b, midi); }
        double eR = 0; for (int i = 0; i < 512; ++i) eR += b.getSample (1, i) * b.getSample (1, i);
        check (eR > 1.0e-3, "Kopfhoerer-Vorschau: linkes Signal auch rechts (Crossfeed)", eR);
    }

    // Templates: keyword matching
    {
        SpatzelinoStageProcessor v, gl, gr, bass, drums;
        v.updateTrackProperties ({ juce::String ("Lead Vocal"), {} });
        gl.updateTrackProperties ({ juce::String ("Gitarre L"), {} });
        gr.updateTrackProperties ({ juce::String ("Gitarre R"), {} });
        bass.updateTrackProperties ({ juce::String ("Bassgitarre"), {} });
        drums.updateTrackProperties ({ juce::String ("Drums"), {} });
        auto res = StageTemplates::apply (0);
        check (res.matched == 5 && res.unmatched.isEmpty(), "Vorlage Band: alle 5 Spuren zugeordnet", res.matched);
        check (std::abs (gl.apvts.getRawParameterValue ("pan")->load() + 60.0f) < 0.5f, "Vorlage Band: Gitarre L links", gl.apvts.getRawParameterValue ("pan")->load());
        check (std::abs (bass.apvts.getRawParameterValue ("pan")->load()) < 0.5f, "Vorlage Band: Bassgitarre = Bass (Mitte)", bass.apvts.getRawParameterValue ("pan")->load());
        check (bass.getIconCategory() == 3 && drums.getIconCategory() == 4 && v.getIconCategory() == 1, "Symbole automatisch erkannt", bass.getIconCategory());
        StageTemplates::undo();
        check (std::abs (gl.apvts.getRawParameterValue ("pan")->load()) < 0.5f, "Rueckgaengig stellt Positionen wieder her", gl.apvts.getRawParameterValue ("pan")->load());
        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("test.spzstage");
        StageTemplates::apply (0);
        StageTemplates::save (file);
        StageTemplates::apply (1);
        auto loaded = StageTemplates::load (file);
        check (loaded.matched == 5 && std::abs (gl.apvts.getRawParameterValue ("pan")->load() + 60.0f) < 0.5f, "Buehne speichern/laden", loaded.matched);
    }

    std::printf ("\n%d von %d Tests bestanden, %d Fehler\n", checks - failures, checks, failures);
    return failures == 0 ? 0 : 1;
}
