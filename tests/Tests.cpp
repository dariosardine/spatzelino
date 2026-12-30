// Offline tests. Call: SpatzelinoTests [path of the built .vst3] [folder for pictures]
#include "Prozessor.h"
#include "Bedienfeld.h"
#include <cstring>
#define JUCE_VST3HEADERS_INCLUDE_HEADERS_ONLY 1
#include <juce_audio_processors_headless/format_types/juce_VST3Headers.h>
#undef JUCE_VST3HEADERS_INCLUDE_HEADERS_ONLY
using namespace Steinberg;
using namespace Verzeichnis;

static int fehler = 0, geprueft = 0;
static void pruefe (bool ok, const juce::String& was)
{
    ++geprueft;
    if (! ok) ++fehler;
    std::cout << (ok ? "  ok      " : "  FEHLER  ") << was << std::endl;
}

struct Kanal final : Vst::IAttributeList
{
    juce::String name, uid; int64 ort = 0;
    tresult PLUGIN_API queryInterface (const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API setInt (AttrID, int64) override { return kResultFalse; }
    tresult PLUGIN_API getInt (AttrID id, int64& v) override
    {
        if (std::strcmp (id, Vst::ChannelContext::kChannelPluginLocationKey) == 0) { v = ort; return kResultTrue; }
        if (std::strcmp (id, Vst::ChannelContext::kChannelColorKey) == 0) { v = 0xff8040ff; return kResultTrue; }
        return kResultFalse;
    }
    tresult PLUGIN_API setFloat (AttrID, double) override { return kResultFalse; }
    tresult PLUGIN_API getFloat (AttrID, double&) override { return kResultFalse; }
    tresult PLUGIN_API setString (AttrID, const Vst::TChar*) override { return kResultFalse; }
    tresult PLUGIN_API getString (AttrID id, Vst::TChar* t, uint32 bytes) override
    {
        const juce::String* s = std::strcmp (id, Vst::ChannelContext::kChannelNameKey) == 0 ? &name : std::strcmp (id, Vst::ChannelContext::kChannelUIDKey) == 0 && uid.isNotEmpty() ? &uid : nullptr;
        if (s == nullptr) return kResultFalse;
        s->copyToUTF16 (reinterpret_cast<juce::CharPointer_UTF16::CharType*> (t), bytes);
        return kResultTrue;
    }
    tresult PLUGIN_API setBinary (AttrID, const void*, uint32) override { return kResultFalse; }
    tresult PLUGIN_API getBinary (AttrID, const void*&, uint32&) override { return kResultFalse; }
};

struct Ereignisse final : Vst::IEventList
{
    std::vector<Vst::Event> e;
    tresult PLUGIN_API queryInterface (const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    int32 PLUGIN_API getEventCount() override { return (int32) e.size(); }
    tresult PLUGIN_API getEvent (int32 i, Vst::Event& x) override { x = e[(size_t) i]; return kResultOk; }
    tresult PLUGIN_API addEvent (Vst::Event&) override { return kResultFalse; }
};

static const Platz& platzVon (TestProzessor& p) { return kopf().plaetze[p.platzNummer()]; }

static void block (TestProzessor& p, int64 pos, bool laeuft, Vst::IEventList* ev = nullptr, bool akkord = false)
{
    Vst::ProcessContext c {}; Vst::ProcessData d {};
    c.state = Vst::ProcessContext::kTempoValid | Vst::ProcessContext::kTimeSigValid | (laeuft ? Vst::ProcessContext::kPlaying : 0u) | (akkord ? Vst::ProcessContext::kChordValid : 0u);
    c.tempo = 120.5; c.timeSigNumerator = 6; c.timeSigDenominator = 8; c.projectTimeSamples = pos;
    c.chord.keyNote = 60; c.chord.rootNote = 48; c.chord.chordMask = 0x48;
    d.numSamples = 256; d.processContext = &c; d.inputEvents = ev;
    p.getVST3ClientExtensions()->spatzelinoProcessData (&d, 0);
}

template <typename T> static void bitgenau (const char* name)
{
    TestProzessor p;
    p.setProcessingPrecision (sizeof (T) == 8 ? juce::AudioProcessor::doublePrecision : juce::AudioProcessor::singlePrecision);
    p.prepareToPlay (768000.0, 512);
    juce::AudioBuffer<T> a (2, 512), b;
    juce::Random r (7);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) a.setSample (c, i, (T) ((r.nextDouble() * 2 - 1) * std::pow (10.0, r.nextInt (20) - 17)));
    a.setSample (0, 3, std::numeric_limits<T>::denorm_min()); a.setSample (1, 4, (T) -0.0);
    b.makeCopyOf (a);
    juce::MidiBuffer m;
    p.processBlock (b, m);
    bool gleich = true;
    for (int c = 0; c < 2; ++c) gleich = gleich && std::memcmp (a.getReadPointer (c), b.getReadPointer (c), sizeof (T) * 512) == 0;
    pruefe (gleich, juce::String (name) + ": Ausgang gleich Eingang, Bit fuer Bit");
    pruefe (platzVon (p).bits.load() == (int) sizeof (T) * 8, juce::String (name) + ": Genauigkeit wird gemeldet");
}

static void reihenfolgeTest()
{
    TestProzessor a, b, c, fremd;
    Kanal k; k.name = juce::String::fromUTF8 ("Gesang ü 🎤"); k.uid = "uid-1";
    for (auto* p : { &a, &b, &c }) p->getVST3ClientExtensions()->spatzelinoChannelContext (&k);
    Kanal f; f.name = k.name; f.uid = "uid-2"; f.ort = 1;
    fremd.getVST3ClientExtensions()->spatzelinoChannelContext (&f);
    pruefe (platzVon (a).kanalName.lies() == k.name && platzVon (a).kanalUid.lies() == "uid-1", "Name mit Sonderzeichen und Kanal-Kennung kommen an");
    pruefe (platzVon (a).kanalHash.load() != platzVon (fremd).kanalHash.load(), "Zwei gleich benannte Spuren bleiben getrennt");
    for (int i = 0; i < 100; ++i) for (auto* p : { &c, &fremd, &a, &b }) block (*p, 5000, false);
    pruefe (reihenfolge (platzVon (a)).stimmen == 0, "Im Stillstand wird keine Reihenfolge geraten");
    for (int runde = 0; runde < 3; ++runde)              // looped playback
        for (int i = 0; i < 200; ++i) for (auto* p : { &c, &fremd, &a, &b }) block (*p, i * 256, true);
    const auto ra = reihenfolge (platzVon (a)), rb = reihenfolge (platzVon (b)), rc = reihenfolge (platzVon (c));
    pruefe (rc.nummer == 1 && ra.nummer == 2 && rb.nummer == 3, "Reihenfolge in der Kette erkannt, auch im Loop");
    pruefe (ra.prozent == 100 && rb.prozent == 100 && rc.prozent == 100, "Reihenfolge ohne Ausreisser");
    pruefe (reihenfolge (platzVon (fremd)).nummer == 1, "Andere Spur zaehlt nicht mit");

    TestProzessor vor, hinter, ende; Kanal l; l.name = "Latenz"; l.uid = "uid-3";
    for (auto* p : { &vor, &hinter, &ende }) p->getVST3ClientExtensions()->spatzelinoChannelContext (&l);
    for (int runde = 0; runde < 3; ++runde)              // an insert with 4800 samples latency after the first one
        for (int i = 0; i < 200; ++i) { block (vor, 100000 + i * 256, true); block (hinter, 95200 + i * 256, true); block (ende, 95200 + i * 256, true); }
    const auto lv = reihenfolge (platzVon (vor)), lh = reihenfolge (platzVon (hinter)), le = reihenfolge (platzVon (ende));
    pruefe (lv.nummer == 1 && lh.nummer == 2 && le.nummer == 3 && lv.prozent == 100 && lh.prozent == 100 && le.prozent == 100, "Reihenfolge stimmt auch hinter einem Insert mit Latenz");
}

static void akkordTest()
{
    TestProzessor p;
    Ereignisse e;
    const auto t = juce::String::fromUTF8 ("F♯m7/E");
    Vst::Event ev {}; ev.type = Vst::Event::kChordEvent; ev.chord.root = 66; ev.chord.bassNote = 52; ev.chord.mask = 0x489;
    ev.chord.text = reinterpret_cast<const Vst::TChar*> (t.toUTF16().getAddress()); ev.chord.textLen = (uint16) t.length();
    e.e.push_back (ev);
    block (p, 0, true, &e, true);
    auto& s = platzVon (p);
    pruefe (s.akkordText.lies() == t && s.akkordEreignisse.load() == 1 && s.akkordGrundton.load() == 66, "Akkord-Ereignis kommt an");
    pruefe (s.akkordFeldBloecke.load() == 1, "Akkord-Feld kommt an");
    pruefe (juce::approximatelyEqual (s.tempo.load(), 120.5) && s.taktZaehler.load() == 6, "Tempo und Takt kommen an");
}

static void zustandTest()
{
    juce::MemoryBlock m; juce::String id;
    { TestProzessor p; p.getStateInformation (m); id = platzVon (p).projektId.lies(); }
    TestProzessor q;
    pruefe (platzVon (q).projektId.lies() != id && platzVon (q).ausProjektGeladen.load() == 0, "Neue Instanz hat eine eigene Kennung");
    q.setStateInformation (m.getData(), (int) m.getSize());
    pruefe (platzVon (q).projektId.lies() == id && platzVon (q).ausProjektGeladen.load() == 1, "Projekt-Kennung wird gespeichert und geladen");
    q.setStateInformation ("kaputt", 6);
    pruefe (platzVon (q).projektId.lies() == id, "Kaputte Daten aendern nichts");
}

static void vieleTest()
{
    int belegt = 0;
    for (auto& p : kopf().plaetze) belegt += lebt (p) ? 1 : 0;
    {
        juce::OwnedArray<TestProzessor> v;
        for (int i = 0; i < maxPlaetze + 3; ++i) v.add (new TestProzessor);
        pruefe (v.getLast()->platzNummer() == -1, "Mehr als 256 Instanzen: laeuft ohne Platz weiter");
        juce::AudioBuffer<float> b (2, 64); juce::MidiBuffer m;
        v.getLast()->prepareToPlay (48000, 64); v.getLast()->processBlock (b, m); block (*v.getLast(), 0, true);
        pruefe (Bericht::antworten (-1).size() == 1, "Anzeige ohne Platz");
    }
    int danach = 0;
    for (auto& p : kopf().plaetze) danach += lebt (p) ? 1 : 0;
    pruefe (danach == belegt, "Alle Plaetze werden wieder frei");
}

// Loads the real .vst3 like a DAW: proves that the hooks in JUCE's wrapper work.
static void echtesPlugin (const juce::String& pfad)
{
    juce::VST3PluginFormat f;
    juce::OwnedArray<juce::PluginDescription> d;
    f.findAllTypesForFile (d, pfad);
    pruefe (d.size() == 1, "VST3 wird gefunden");
    if (d.isEmpty()) return;
    juce::String grund;
    auto i = f.createInstanceFromDescription (*d[0], 48000, 256, grund);
    pruefe (i != nullptr, "VST3 laesst sich laden " + grund);
    if (i == nullptr) return;
    pruefe (i->supportsDoublePrecisionProcessing(), "VST3 meldet 64 Bit");
    i->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
    juce::AudioProcessor::TrackProperties t; t.name = "Hosttest";
    i->updateTrackProperties (t);
    i->prepareToPlay (48000, 256);
    juce::AudioBuffer<double> b (2, 256); juce::MidiBuffer m;
    b.clear(); b.setSample (0, 5, 0.1);
    for (int n = 0; n < 20; ++n) i->processBlock (b, m);
    const Platz* s = nullptr;
    for (auto& p : kopf().plaetze) if (lebt (p) && p.kanalName.lies() == "Hosttest") s = &p;
    pruefe (s != nullptr, "Kanaldaten kommen durch die VST3-Huelle an");
    pruefe (s != nullptr && s->bloecke.load() == 20 && s->bits.load() == 64, "Audiodaten kommen durch die VST3-Huelle an (64 Bit)");
    pruefe (s != nullptr && s->hostName.lies().isNotEmpty(), "Hostname kommt an");
    pruefe (juce::exactlyEqual (b.getSample (0, 5), 0.1), "Ton durch die VST3-Huelle unveraendert");
}

static void bild (const juce::File& ordner)
{
    TestProzessor a, b;
    Kanal k; k.name = "Lead Vocal"; k.uid = "8F3A-21C7";
    for (auto* p : { &a, &b }) { p->setProcessingPrecision (juce::AudioProcessor::doublePrecision); p->prepareToPlay (48000, 512); p->getVST3ClientExtensions()->spatzelinoChannelContext (&k); }
    for (int i = 0; i < 100; ++i) for (auto* p : { &a, &b }) block (*p, i * 256, true);
    std::unique_ptr<juce::AudioProcessorEditor> e (b.createEditor());
    juce::PNGImageFormat png;
    ordner.createDirectory();
    auto f = ordner.getChildFile ("testplugin.png"); f.deleteFile();
    juce::FileOutputStream o (f);
    png.writeImageToStream (e->createComponentSnapshot (e->getLocalBounds(), true, 1.5f), o);
    std::cout << Bericht::text (b.platzNummer()) << std::endl;
}

int main (int n, char** v)
{
    juce::ScopedJuceInitialiser_GUI init;
    std::cout << "Gemeinsamer Speicher: " << (wirklichGeteilt() ? "ja" : "nein") << ", " << sizeof (Kopf) / 1024 << " KB" << std::endl;
    pruefe (wirklichGeteilt(), "Gemeinsamer Speicher verfuegbar");
    bitgenau<float> ("32 Bit"); bitgenau<double> ("64 Bit");
    reihenfolgeTest(); akkordTest(); zustandTest(); vieleTest();
    if (n > 1) echtesPlugin (juce::String::fromUTF8 (v[1]));
    if (n > 2) bild (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (v[2])));
    std::cout << geprueft << " Pruefungen, " << fehler << " Fehler" << std::endl;
    return fehler == 0 ? 0 : 1;
}
