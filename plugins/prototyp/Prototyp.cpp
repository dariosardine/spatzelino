#include "Prototyp.h"
#include "oberflaeche/Look.h"
#define JUCE_VST3HEADERS_INCLUDE_HEADERS_ONLY 1
#include <juce_audio_processors_headless/format_types/juce_VST3Headers.h>
#undef JUCE_VST3HEADERS_INCLUDE_HEADERS_ONLY
#define U8(x) juce::String::fromUTF8 (x)
using namespace Verzeichnis;
namespace { std::atomic<int> zaehler { 0 }; }

void PrototypHost::spatzelinoProcessData (void* daten, int modus)
{
    HostDaten::spatzelinoProcessData (daten, modus);
    letzterModus.store (modus);
    auto* d = static_cast<Steinberg::Vst::ProcessData*> (daten);
    if (d == nullptr || d->inputParameterChanges == nullptr) return;
    int meiste = 0;
    for (int i = 0; i < d->inputParameterChanges->getParameterCount(); ++i)
        if (auto* q = d->inputParameterChanges->getParameterData (i))
        {
            meiste = std::max (meiste, (int) q->getPointCount());
            for (int k = 0; k < q->getPointCount(); ++k) { Steinberg::int32 o = 0; double v = 0; if (q->getPoint (k, o, v) == Steinberg::kResultTrue && o > 0 && o < d->numSamples - 1) inneresPunkte.fetch_add (1); }
        }
    if (meiste > 0) { bloeckeMitPunkten.fetch_add (1); punkte.fetch_add (meiste); hoechstens.store (std::max (hoechstens.load(), meiste)); }
}

Prototyp::Prototyp()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo())
                                       .withInput ("Sidechain 1", juce::AudioChannelSet::stereo(), false)
                                       .withInput ("Sidechain 2", juce::AudioChannelSet::stereo(), false)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo())
                                       .withOutput ("Hall-Weg", juce::AudioChannelSet::stereo(), false))
{
    nummer = ++zaehler;
    addParameter (betrieb = new juce::AudioParameterChoice ({ "betrieb", 1 }, "Betrieb", { "Durchlauf", "Klick erzeugen", "Latenz", "Detektor", "Kurve schreiben", "Kurve lesen", "MIDI aus", "Abdruck", "Hall-Weg" }, 0));
    addParameter (versatz = new juce::AudioParameterInt ({ "latenz", 1 }, "Latenz", 0, 48000, 0));
    addParameter (kurve = new juce::AudioParameterFloat ({ "kurve", 1 }, "Kurve", 0.0f, 1.0f, 0.5f));
    addParameter (anzeige = new juce::AudioParameterFloat ({ "gr", 1 }, "Gain Reduction", juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f,
                                                           juce::AudioParameterFloatAttributes().withCategory (juce::AudioProcessorParameter::compressorLimiterGainReductionMeter)));
    addParameter (kartengroesse = new juce::AudioParameterInt ({ "karte", 1 }, "Karte in KB", 0, 8000, 0));
    for (int i = 0; i < anzahlRegler; ++i)
        addParameter (new juce::AudioParameterFloat ({ "m" + juce::String (i / 84 + 1) + ".r" + juce::String (i % 84 + 1), 1 }, "Modul " + juce::String (i / 84 + 1) + ": Regler " + juce::String (i % 84 + 1), 0.0f, 1.0f, 0.0f));
    platz = belege (besitzer);
    if (platz >= 0) kopf().plaetze[platz].art.store (artTestplugin);
    host.setzePlatz (platz);
    for (auto& s : spuren) s.resize ((size_t) (minuten * 60 * 100));
    startTimerHz (100);
}
Prototyp::~Prototyp() { stopTimer(); host.setzePlatz (-1); gibFrei (platz, besitzer); }

bool Prototyp::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto a = l.getMainOutputChannelSet(); const auto gut = [] (const juce::AudioChannelSet& s, bool leer) { return s == juce::AudioChannelSet::mono() || s == juce::AudioChannelSet::stereo() || (leer && s.isDisabled()); };
    if (a != l.getMainInputChannelSet() || ! gut (a, false)) return false;
    for (int i = 1; i < l.inputBuses.size(); ++i) if (! gut (l.inputBuses[i], true)) return false;
    for (int i = 1; i < l.outputBuses.size(); ++i) if (! gut (l.outputBuses[i], true)) return false;
    return true;
}

void Prototyp::prepareToPlay (double r, int b)
{
    fs = r; block = b; rahmenlaenge = juce::roundToInt (r / 100);
    schlange.assign (2 * 48001, 0.0); zeiger = 0;
    if (platz >= 0) { auto& p = kopf().plaetze[platz]; p.abtastrate.store (juce::roundToInt (r)); p.blockgroesse.store (b); p.bits.store (isUsingDoublePrecision() ? 64 : 32); p.kanaele.store (getMainBusNumInputChannels()); }
}

template <typename T> void Prototyp::rechne (juce::AudioBuffer<T>& b, juce::MidiBuffer& m)
{
    const int n = b.getNumSamples(), art = betrieb->getIndex();
    for (int i = 0; i < 3; ++i)
    {
        auto* bus = getBus (true, i); const int k = bus != nullptr && bus->isEnabled() ? bus->getNumberOfChannels() : 0; ein[(size_t) i].kanaele.store (k);
        if (k > 0 && n > 0) { auto s = getBusBuffer (b, true, i); float sp = 0; for (int c = 0; c < s.getNumChannels(); ++c) sp = std::max (sp, (float) s.getMagnitude (c, 0, n)); if (sp > ein[(size_t) i].spitze.load()) ein[(size_t) i].spitze.store (sp); }
    }
    std::int64_t pos = 0; bool spielt = false; double ppq = 0, tempo = 120;
    if (auto* ph = getPlayHead()) if (auto p = ph->getPosition()) { pos = p->getTimeInSamples().orFallback (0); spielt = p->getIsPlaying(); ppq = p->getPpqPosition().orFallback (0); tempo = p->getBpm().orFallback (120); }
    position.store (pos); laeuft.store (spielt); if (isNonRealtime()) bloeckeOffline.fetch_add (1);
    for (const auto e : m) if (e.getMessage().isNoteOn()) noten.fetch_add (1);
    m.clear();

    // save the main input: with extra buses the buffer is shared between inputs and outputs
    auto haupt = getBusBuffer (b, false, 0); const int kan = haupt.getNumChannels();
    const std::int64_t periode = juce::roundToInt (fs);
    if (art == klick && spielt)
        for (int i = 0; i < n; ++i) { const bool da = pos + i >= 0 && (pos + i) % periode == 0; for (int c = 0; c < kan; ++c) haupt.setSample (c, i, da ? (T) 0.9 : (T) 0); }
    else if (art == latenz)
    {
        const size_t d = (size_t) versatz->get(), len = schlange.size() / 2;
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < std::min (2, kan); ++c) { schlange[2 * zeiger + (size_t) c] = haupt.getSample (c, i); haupt.setSample (c, i, (T) schlange[2 * ((zeiger + len - d) % len) + (size_t) c]); }
            zeiger = (zeiger + 1) % len;
        }
    }
    else if (art == detektor)
    {
        if (spielt)
            for (int i = 0; i < n; ++i) if (std::abs ((double) haupt.getSample (0, i)) > 0.5)
            {
                int o = (int) ((pos + i) % periode); if (o > periode / 2) o -= (int) periode;
                if (klicks.load() == 0) { klickMin.store (o); klickMax.store (o); }
                klickMin.store (std::min (klickMin.load(), o)); klickMax.store (std::max (klickMax.load(), o)); klickZuletzt.store (o); klicks.fetch_add (1);
            }
        haupt.clear();                                                   // the clicks never reach the speakers
    }
    else if (art == kurveLesen && spielt && n > 0)
    {
        const double e = std::abs ((double) kurve->get() - sollKurve ((double) (pos + n - 1) / fs));
        fehlerSumme.store (fehlerSumme.load() + e * e); fehlerMax.store (std::max (fehlerMax.load(), e)); gelesen.fetch_add (1);
    }
    else if (art == midiAus && spielt && n > 0)
    {
        const double proSample = tempo / 60 / fs; const double naechst = std::ceil (ppq - 1e-9); const int o = (int) std::lround ((naechst - ppq) / proSample);
        if (o >= 0 && o < n) { m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), o); m.addEvent (juce::MidiMessage::noteOff (1, 36), std::min (n - 1, o + 100)); }
    }
    else if (art == abdruck)
    {
        if (spielt && ! liefVorher) { lauf = 1 - lauf; laeufe.fetch_add (1); std::fill (spuren[(size_t) lauf].begin(), spuren[(size_t) lauf].end(), Rahmen {}); }
        if (spielt)
            for (int i = 0; i < n; ++i)
            {
                const auto k = (pos + i) / rahmenlaenge; if (pos + i < 0 || k >= (std::int64_t) spuren[0].size()) continue;
                auto& r = spuren[(size_t) lauf][(size_t) k];
                for (int c = 0; c < kan; ++c) { const float v = (float) haupt.getSample (c, i); std::uint32_t w; std::memcpy (&w, &v, 4); r.energie += (double) v * v; r.pruef = (r.pruef ^ w) * 1099511628211ull; } ++r.n;
            }
        haupt.clear();
    }
    liefVorher = spielt;
    if (auto* h = getBus (false, 1))
    {
        aus[1].kanaele.store (h->isEnabled() ? h->getNumberOfChannels() : 0);
        if (h->isEnabled()) { auto s = getBusBuffer (b, false, 1); if (art == hallWeg) for (int c = 0; c < s.getNumChannels(); ++c) s.copyFrom (c, 0, haupt, std::min (c, kan - 1), 0, n); else s.clear(); }
    }
}

juce::File Prototyp::ordner() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Spatzelino").getChildFile ("Prototyp"); }

void Prototyp::befehl (const juce::String& zeile)
{
    auto w = juce::StringArray::fromTokens (zeile, "\t", ""); if (w.size() < 3) return;
    const juce::String kanal = platz >= 0 ? kopf().plaetze[platz].kanalName.lies() : juce::String();
    if (w[0] != "*" && w[0] != juce::String (nummer) && w[0] != kanal) return;
    if (w[1] == "null")
    {
        for (auto* a : { &klicks, &klickMin, &klickMax, &klickZuletzt, &gelesen, &geschrieben, &noten, &bloeckeOffline, &host.bloeckeMitPunkten, &host.punkte, &host.hoechstens, &host.inneresPunkte }) a->store (0);
        fehlerSumme.store (0); fehlerMax.store (0); for (auto& e : ein) e.spitze.store (0); return;
    }
    for (auto* p : getParameters())
        if (auto* q = dynamic_cast<juce::RangedAudioParameter*> (p); q != nullptr && q->paramID == w[1]) q->setValueNotifyingHost (q->convertTo0to1 (w[2].getFloatValue()));
}

void Prototyp::timerCallback()
{
    if (platz >= 0) kopf().plaetze[platz].herzschlag.store (juce::Time::getMillisecondCounter());
    if (betrieb->getIndex() == kurveSchreiben && laeuft.load())
    {
        if (geschrieben.load() == 0) kurve->beginChangeGesture();
        kurve->setValueNotifyingHost ((float) sollKurve ((double) position.load() / fs)); geschrieben.fetch_add (1);
    }
    else if (betrieb->getIndex() == kurveSchreiben && geschrieben.load() > 0) { kurve->endChangeGesture(); }
    if (++takt % 10 == 0)                                                 // a moving value for the host's gain reduction meter
        anzeige->setValueNotifyingHost ((float) (0.5 + 0.5 * std::sin (takt * 0.02)));
    if (takt % 50 != 0) return;
    if (betrieb->getIndex() == latenz ? getLatencySamples() != versatz->get() : getLatencySamples() != 0) { setLatencySamples (betrieb->getIndex() == latenz ? versatz->get() : 0); latenzWechsel.fetch_add (1); }
    if (! ordner().isDirectory()) return;                                 // only works where the test folder was made on purpose
    const auto f = ordner().getChildFile ("befehle.txt"); const auto zeit = f.getLastModificationTime().toMilliseconds();
    if (befehlZeit == 0) befehlZeit = std::max<juce::int64> (1, zeit);
    if (zeit > befehlZeit) { befehlZeit = zeit; juce::StringArray z; f.readLines (z); for (auto& s : z) befehl (s); }
    if (takt % 100 == 0) { const auto t = bericht(); if (t != letzterBericht) { letzterBericht = t; ordner().getChildFile ("instanz_" + juce::String (nummer) + ".txt").replaceWithText (t); } }
}

juce::String Prototyp::bericht()
{
    juce::String t; const auto z = [&t] (const char* a, const juce::String& b) { t << U8 (a) << ": " << b << "\n"; };
    if (platz >= 0) { auto& p = kopf().plaetze[platz]; const auto r = reihenfolge (p); z ("Kanal", p.kanalName.lies()); z ("Platz in der Kette", juce::String (r.nummer)); z ("Host", p.hostName.lies()); z ("Noten herein (Ereignisse)", juce::String (p.notenEreignisse.load())); }
    z ("Nummer", juce::String (nummer)); z ("Betrieb", betrieb->getCurrentChoiceName());
    z ("Audio", juce::String (fs) + " Hz, Block " + juce::String (block) + ", " + juce::String (isUsingDoublePrecision() ? 64 : 32) + " Bit, Modus " + juce::String (host.letzterModus.load()) + ", offline " + juce::String (bloeckeOffline.load()));
    for (int i = 0; i < 3; ++i) z (i == 0 ? "Eingang" : i == 1 ? "Sidechain 1" : "Sidechain 2", juce::String (ein[(size_t) i].kanaele.load()) + U8 (" Kanäle, Spitze ") + juce::String (juce::Decibels::gainToDecibels (ein[(size_t) i].spitze.load()), 1) + " dBFS");
    z ("Hall-Weg", juce::String (aus[1].kanaele.load()) + U8 (" Kanäle"));
    z ("Latenz gemeldet", juce::String (getLatencySamples()) + ", Wechsel " + juce::String (latenzWechsel.load()));
    z ("Klicks", juce::String (klicks.load()) + ", Versatz " + juce::String (klickMin.load()) + " bis " + juce::String (klickMax.load()) + ", zuletzt " + juce::String (klickZuletzt.load()));
    z ("Automation", juce::String (host.punkte.load()) + U8 (" Punkte in ") + juce::String (host.bloeckeMitPunkten.load()) + U8 (" Blöcken, höchstens ") + juce::String (host.hoechstens.load()) + " je Block, " + juce::String (host.inneresPunkte.load()) + " mitten im Block");
    z ("Kurve", "geschrieben " + juce::String (geschrieben.load()) + ", gelesen " + juce::String (gelesen.load()) + ", Fehler mittel " + juce::String (gelesen.load() > 0 ? std::sqrt (fehlerSumme.load() / gelesen.load()) : 0.0, 5) + U8 (", höchst ") + juce::String (fehlerMax.load(), 5));
    z ("Noten im Block", juce::String (noten.load()));
    if (betrieb->getIndex() == abdruck)
    {
        int aktiv = 0, gleich = 0; std::vector<double> d; double q[2] {};
        for (size_t i = 0; i < spuren[0].size(); ++i)
        {
            const auto &a = spuren[0][i], &b = spuren[1][i]; if (a.n != rahmenlaenge || b.n != rahmenlaenge) continue;
            const double x = 10 * std::log10 (a.energie / a.n / 2 + 1e-20), y = 10 * std::log10 (b.energie / b.n / 2 + 1e-20); q[0] += a.energie; q[1] += b.energie;
            if (std::max (x, y) < -50) continue;
            ++aktiv; gleich += a.pruef == b.pruef; d.push_back (std::abs (x - y));
        }
        std::sort (d.begin(), d.end()); const auto bei = [&] (double p) { return d.empty() ? 0.0 : d[(size_t) (p * (double) (d.size() - 1))]; };
        z ("Abdruck", juce::String (laeufe.load()) + U8 (" Läufe, verglichen ") + juce::String (aktiv) + U8 (" Rahmen, Bit für Bit gleich ") + juce::String (gleich) + ", Unterschied Mitte " + juce::String (bei (0.5), 3) + ", 90 % " + juce::String (bei (0.9), 3) + U8 (", höchst ") + juce::String (bei (1), 3) + " dB");
    }
    z ("Speichern dauert", juce::String (standMs.load(), 2) + " ms bei " + juce::String (kartengroesse->get()) + " KB Karte");
    return t;
}

void Prototyp::getStateInformation (juce::MemoryBlock& m)
{
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    juce::MemoryOutputStream o (m, false); o.writeInt (0x53505032);
    for (auto* p : getParameters()) o.writeFloat (p->getValue());
    juce::Random r (1); for (int i = 0; i < kartengroesse->get() * 256; ++i) o.writeInt (r.nextInt());        // incompressible, like a real map
    o.flush(); standMs.store (juce::Time::getMillisecondCounterHiRes() - t0);
}
void Prototyp::setStateInformation (const void* d, int n)
{
    juce::MemoryInputStream i (d, (size_t) n, false); if (n < 4 || i.readInt() != 0x53505032) return;
    for (auto* p : getParameters()) if (i.getNumBytesRemaining() >= 4) p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, i.readFloat()));
}

struct PrototypFenster final : juce::AudioProcessorEditor, private juce::Timer
{
    explicit PrototypFenster (Prototyp& p) : AudioProcessorEditor (p), pr (p)
    {
        setLookAndFeel (&Look::shared()); addAndMakeVisible (wahl); wahl.addItemList (pr.betrieb->choices, 1);
        wahl.setSelectedItemIndex (pr.betrieb->getIndex(), juce::dontSendNotification); wahl.onChange = [this] { *pr.betrieb = wahl.getSelectedItemIndex(); };
        setSize (760, 460); startTimerHz (4);
    }
    ~PrototypFenster() override { setLookAndFeel (nullptr); }
    void timerCallback() override { wahl.setSelectedItemIndex (pr.betrieb->getIndex(), juce::dontSendNotification); repaint(); }
    void resized() override { wahl.setBounds (getWidth() - 220, 16, 200, 30); }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (Look::C::window); g.setColour (Look::C::text); g.setFont (Look::font (20.0f, 2)); g.drawText ("Prototyp Nr. " + juce::String (pr.nummer), 20, 16, 400, 30, juce::Justification::centredLeft);
        g.setFont (Look::font (13.0f)); g.drawMultiLineText (pr.bericht(), 20, 72, getWidth() - 40);
    }
    Prototyp& pr; juce::ComboBox wahl;
};
juce::AudioProcessorEditor* Prototyp::createEditor() { return new PrototypFenster (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Prototyp(); }
