// Renders fixed scenarios of Spatzelino Stage into raw files. Built once with the version of
// 10.11.2026 (32 bit) and once with the current one: "Vergleich" shows the difference.
//   Referenz <folder>            render
//   Referenz <old> <new>         compare, exit code 1 if a scenario differs by more than allowed
#include "PluginProcessor.h"
#include "SharedStage.h"
#include "Motion.h"
#include <cstdio>
#include <functional>

namespace
{
struct Kopf : juce::AudioPlayHead
{
    juce::int64 zeit = 0; double rate = 48000, bpm = 123;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i; i.setIsPlaying (true); i.setTimeInSamples (zeit); i.setBpm (bpm);
        const double q = (double) zeit / rate * bpm / 60.0;
        i.setPpqPosition (q); i.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        i.setBarCount ((juce::int64) std::floor (q / 4)); i.setPpqPositionOfLastBarStart (std::floor (q / 4) * 4);
        return i;
    }
};
using P = SpatzelinoStageProcessor;
void setze (P& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); jassert (q); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
void pumpe (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

struct Fall
{
    const char* name; double rate; int block; bool mono; double sekunden;
    std::function<void (P&)> vorher;
    std::function<void (P&, int)> waehrend;                 // called before every block
    int hall = -1;                                          // 0 external, 1 computed
};
// drum-like and tonal test signal, the same in every run
void signal (juce::AudioBuffer<float>& b, juce::int64 t, double rate, juce::Random& z)
{
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double s = (double) (t + i) / rate, takt = std::fmod (s, 0.25);
        const double huelle = std::exp (-takt * 18), r = z.nextFloat() * 2 - 1, r2 = z.nextFloat() * 2 - 1;
        const double ton = 0.2 * std::sin (6.283185307 * 110 * s) + 0.1 * std::sin (6.283185307 * 1234.5 * s);
        b.setSample (0, i, (float) (0.35 * huelle * r + ton));
        b.setSample (1, i, (float) (0.35 * huelle * (0.6 * r + 0.4 * r2) + 0.7 * ton));
    }
}
std::vector<Fall> faelle()
{
    auto alles = [] (P& p) { setze (p, "pan", 35); setze (p, "distance", 45); setze (p, "width", 130); setze (p, "direction", 70); setze (p, "height", 20); };
    std::vector<Fall> f;
    f.push_back ({ "neutral", 48000, 256, false, 1, [] (P&) {}, {} });
    f.push_back ({ "pan", 48000, 256, false, 1, [] (P& p) { setze (p, "pan", -62); }, {} });
    for (double r : { 44100.0, 48000.0, 96000.0, 192000.0 })
        f.push_back ({ r == 44100.0 ? "alles44" : r == 48000.0 ? "alles48" : r == 96000.0 ? "alles96" : "alles192", r, 480, false, 1.2, alles, {} });
    f.push_back ({ "mono", 48000, 333, true, 1, alles, {} });
    f.push_back ({ "fahrt", 48000, 128, false, 2, alles, [] (P& p, int b) { setze (p, "distance", 50 + 45 * std::sin ((float) b * 0.03f)); setze (p, "pan", 80 * std::sin ((float) b * 0.021f)); } });
    f.push_back ({ "doppler", 48000, 256, false, 2, [] (P& p) { setze (p, "dopplerOn", 1); setze (p, "distance", 30); }, [] (P& p, int b) { setze (p, "distance", 50 + 45 * std::sin ((float) b * 0.03f)); } });
    f.push_back ({ "lfo", 48000, 256, false, 2, [] (P& p) { setze (p, "lfoOn", 1); setze (p, "lfoPanDepth", 60); setze (p, "lfoDistDepth", 40); setze (p, "lfoHeightDepth", 50); setze (p, "lfoSeed", 7); }, {} });
    f.push_back ({ "pfad", 48000, 256, false, 2, [] (P& p) { p.setPath ({ { 0, -0.8f, 0.1f, 0 }, { 0.5f, 0.7f, 0.9f, 0 }, { 1, -0.2f, 0.4f, 0 } }); setze (p, "pathOn", 1); }, {} });
    f.push_back ({ "breite", 48000, 256, false, 1, [] (P& p) { setze (p, "bandWidthOn", 1); setze (p, "widthLow", 20); setze (p, "widthHigh", 170); setze (p, "monoBassOn", 1); setze (p, "pseudoStereo", 40); }, {} });
    f.push_back ({ "phase", 48000, 256, false, 1, [] (P& p) { setze (p, "phaseGuardOn", 1); setze (p, "inputBalance", 25); setze (p, "panLaw", 1); }, {} });
    f.push_back ({ "folger", 48000, 256, false, 1, [] (P& p) { setze (p, "followOn", 1); setze (p, "distance", 60); setze (p, "size", 50); }, {} });
    f.push_back ({ "kopfhoerer", 48000, 256, false, 1, [] (P& p) { setze (p, "mode", 2); }, {} });
    f.push_back ({ "hallExtern", 48000, 256, false, 2, [alles] (P& p) { alles (p); setze (p, "sendA", -6); }, {}, 0 });
    f.push_back ({ "hallBerechnet", 48000, 256, false, 3, [alles] (P& p) { alles (p); setze (p, "sendA", -6); }, {}, 1 });
    f.push_back ({ "hallBerechnet96", 96000, 512, false, 2, [alles] (P& p) { alles (p); setze (p, "sendA", -6); }, {}, 1 });
    return f;
}
// 'von': folder with project states of the old version; they are loaded instead of setting parameters
void zustand (P& p, const juce::File& ziel, const juce::File& von, const juce::String& name, const std::function<void()>& sonst)
{
    juce::MemoryBlock m;
    if (von != juce::File() && von.getChildFile (name).loadFileAsData (m)) { p.setStateInformation (m.getData(), (int) m.getSize()); return; }
    sonst(); p.getStateInformation (m); ziel.getChildFile (name).replaceWithData (m.getData(), m.getSize());
}
void rendere (const Fall& f, const juce::File& ziel, const juce::File& von)
{
    std::unique_ptr<P> raum; Kopf kr, ks; juce::MidiBuffer midi;
    P spur; kr.rate = ks.rate = f.rate;
    if (f.mono) { P::BusesLayout l; l.inputBuses.add (juce::AudioChannelSet::mono()); l.outputBuses.add (juce::AudioChannelSet::stereo()); spur.setBusesLayout (l); }
    spur.setPlayHead (&ks); spur.setRateAndBufferSizeDetails (f.rate, f.block); 
    zustand (spur, ziel, von, juce::String (f.name) + ".spur", [&] { f.vorher (spur); }); spur.prepareToPlay (f.rate, f.block);
    if (f.hall >= 0)
    {
        raum = std::make_unique<P>(); raum->setPlayHead (&kr); zustand (*raum, ziel, von, juce::String (f.name) + ".raum", [&]
        {
            setze (*raum, "mode", 1); setze (*raum, "reverbEngine", (float) f.hall);
            if (raum->apvts.getParameter ("reverbSound") != nullptr) setze (*raum, "reverbSound", 0);     // compare with the old sound
        });
        raum->setRateAndBufferSizeDetails (f.rate, f.block); raum->prepareToPlay (f.rate, f.block);
    }
    const juce::int64 start = 480000;
    juce::AudioBuffer<float> b (2, f.block), c (2, f.block);
    if (raum)      // let the impulse response arrive and the fades end
        for (int runde = 0; runde < (f.hall == 1 ? 60 : 10); ++runde)
        {
            pumpe (f.hall == 1 ? 60 : 20);
            for (int k = 0; k < 40; ++k) { kr.zeit = ks.zeit = 1000 + (runde * 40 + k) * f.block; b.clear(); c.clear(); spur.processBlock (b, midi); raum->processBlock (c, midi); }
        }
    pumpe (50);
    juce::Random z (99); juce::MemoryOutputStream aus;
    const int bloecke = (int) (f.sekunden * f.rate / f.block);
    for (int k = 0; k < bloecke; ++k)
    {
        if (f.waehrend) f.waehrend (spur, k);
        ks.zeit = kr.zeit = start + (juce::int64) k * f.block;
        signal (b, ks.zeit, f.rate, z); spur.processBlock (b, midi);
        if (raum) { c.clear(); raum->processBlock (c, midi); }
        for (auto* q : { &b, &c }) if (q == &b || raum) for (int ch = 0; ch < 2; ++ch) aus.write (q->getReadPointer (ch), sizeof (float) * (size_t) f.block);
    }
    ziel.getChildFile (juce::String (f.name) + ".f32").replaceWithData (aus.getData(), aus.getDataSize());
}
}
#ifndef REFERENZ_MAIN
 #define REFERENZ_MAIN main
#endif
int REFERENZ_MAIN (int, char**);
int REFERENZ_MAIN (int n, char** a)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (n >= 3 && juce::String (a[1]) == "werte")       // werte <state files>: every stored value must be there after loading
    {
        int falsch = 0, zahl = 0;
        for (int i = 2; i < n; ++i)
        {
            juce::MemoryBlock m; juce::File::getCurrentWorkingDirectory().getChildFile (a[i]).loadFileAsData (m);
            const auto x = juce::AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize());
            if (x == nullptr) { std::printf ("FAIL %s: kein Zustand\n", a[i]); ++falsch; continue; }
            P p; p.setStateInformation (m.getData(), (int) m.getSize());
            for (auto* c : x->getChildWithTagNameIterator ("PARAM"))
            {
                ++zahl; auto* w = p.apvts.getRawParameterValue (c->getStringAttribute ("id"));
                if (w == nullptr || std::abs (w->load() - (float) c->getDoubleAttribute ("value")) > 1e-4f) { std::printf ("FAIL %s: %s\n", a[i], c->getStringAttribute ("id").toRawUTF8()); ++falsch; }
            }
        }
        std::printf ("%d Werte geprueft, %d falsch\n", zahl, falsch); return falsch ? 1 : 0;
    }
    const bool laden = n == 4 && juce::String (a[1]) == "laden";      // laden <old folder> <new folder>
    if (n == 2 || laden)
    {
        const auto o = juce::File::getCurrentWorkingDirectory().getChildFile (a[laden ? 3 : 1]); o.createDirectory();
        const auto von = laden ? juce::File::getCurrentWorkingDirectory().getChildFile (a[2]) : juce::File();
        for (auto& f : faelle()) { rendere (f, o, von); std::printf ("%s\n", f.name); std::fflush (stdout); }
        return 0;
    }
    int schlecht = 0;
    for (auto& f : faelle())
    {
        juce::MemoryBlock x, y; const auto d = juce::File::getCurrentWorkingDirectory();
        d.getChildFile (a[1]).getChildFile (juce::String (f.name) + ".f32").loadFileAsData (x); d.getChildFile (a[2]).getChildFile (juce::String (f.name) + ".f32").loadFileAsData (y);
        double e = 0, s = 0, m = 0; const auto* p = (const float*) x.getData(); const auto* q = (const float*) y.getData(); const size_t k = x.getSize() / 4;
        if (x.getSize() != y.getSize() || k == 0) { std::printf ("FAIL %s: Groesse\n", f.name); ++schlecht; continue; }
        for (size_t i = 0; i < k; ++i) { const double u = (double) p[i] - q[i]; e += u * u; s += (double) p[i] * p[i]; m = std::max (m, std::abs (u)); }
        const double db = e > 0 ? 10 * std::log10 (e / s) : -999, sp = m > 0 ? 20 * std::log10 (m) : -999;
        // The 32-bit version lost very small gain steps (width compensation, long ramps at high rates):
        // up to 0.006 dB. The limit is 0.01 dB in level and -55 dB for the difference signal.
        double s2 = 0; for (size_t i = 0; i < k; ++i) s2 += (double) q[i] * q[i];
        const double pegel = s > 0 && s2 > 0 ? 10 * std::log10 (s2 / s) : 0;
        const bool gut = db < -55 && std::abs (pegel) < 0.01;
        std::printf ("%s %-16s Unterschied %7.1f dB relativ, Spitze %7.1f dBFS, Pegel %+.5f dB\n", gut ? "OK  " : "FAIL", f.name, db, sp, pegel); if (! gut) ++schlecht;
    }
    return schlecht ? 1 : 0;
}
