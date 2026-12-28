#include "LevelProzessor.h"
#include "LevelBedienfeld.h"
#define U8(x) juce::String::fromUTF8 (x)
using namespace Verzeichnis;

namespace
{
    juce::String zahl (double v, int stellen, bool vorzeichen = false)
    {
        auto s = juce::String (std::abs (v), stellen).replaceCharacter ('.', ',');
        const bool null = s.containsOnly ("0,");
        return (v < 0 && ! null ? U8 ("−") : vorzeichen && ! null ? juce::String ("+") : juce::String()) + s;
    }
    float lies (const juce::String& t) { return t.replace (U8 ("−"), "-").replaceCharacter (',', '.').retainCharacters ("-0123456789.").getFloatValue(); }
}

juce::AudioProcessorValueTreeState::ParameterLayout LevelProzessor::parameter()
{
    using F = juce::AudioParameterFloat; using B = juce::AudioParameterBool; using A = juce::AudioParameterChoice;
    using Fa = juce::AudioParameterFloatAttributes;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto f = [&l] (const char* id, const char* name, float von, float bis, float schritt, float start, const char* einheit, int stellen, bool vz)
    {
        const auto e = U8 (einheit);
        l.add (std::make_unique<F> (juce::ParameterID (id, 1), U8 (name), juce::NormalisableRange<float> (von, bis, schritt), start,
               Fa().withStringFromValueFunction ([=] (float v, int) { return zahl (v, stellen, vz) + e; })
                   .withValueFromStringFunction ([] (const juce::String& t) { return lies (t); })));
    };
    f ("gain",     "Fester Gain",             -48, 48, 0.01f, 0,   " dB",   2, true);
    f ("ziel",     "Ziellautstärke",          -40, 0,  0.1f,  -18, " dBFS", 1, false);
    l.add (std::make_unique<A> (juce::ParameterID ("messwert", 1), "Messwert", juce::StringArray { "RMS", "VU", "Peak", "LUFS momentan", "LUFS kurz", "LUFS gesamt" }, 0));
    l.add (std::make_unique<A> (juce::ParameterID ("messart", 1), "Messart", juce::StringArray { "Durchschnitt", "Anschlag", "Gemischt" }, 0));
    f ("anteil",   "Gemessene laute Stellen", 1, 100, 1,     10,  " %",    0, false);
    l.add (std::make_unique<B> (juce::ParameterID ("spitzenAn", 1), "Spitzen-Schutz", true));
    f ("spitzen",  "Spitzen-Grenze",          -20, 0, 0.1f,  -6,  " dBFS", 1, false);
    l.add (std::make_unique<B> (juce::ParameterID ("lowcutAn", 1), "Mess-Low-Cut", false));
    f ("lowcut",   "Mess-Low-Cut Frequenz",   20, 300, 1,    80,  " Hz",   0, false);
    f ("slaute",   "S-Laute ignorieren",      0, 100, 1,     0,   " %",    0, false);
    l.add (std::make_unique<A> (juce::ParameterID ("stereo", 1), "Stereo-Messung", juce::StringArray { "Lauterer Kanal", "Durchschnitt" }, 0));
    f ("toleranz", "Toleranz",                0, 3, 0.1f,    0,   " dB",   1, false);
    l.add (std::make_unique<B> (juce::ParameterID ("raster", 1), "Verlustfrei-Raster", false));
    l.add (std::make_unique<B> (juce::ParameterID ("pregain", 1), "Pre-Gain-Modus", false));
    f ("vunull",   "0 VU entspricht",         -24, -8, 0.1f, -18, " dBFS", 1, false);
    l.add (std::make_unique<B> (juce::ParameterID ("bypass", 1), "Bypass", false));
    return l;
}

LevelProzessor::LevelProzessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo())),
      werte (*this, nullptr, "werte", parameter())
{
    bypass = werte.getParameter ("bypass");
    pGain = werte.getRawParameterValue ("gain"); pRaster = werte.getRawParameterValue ("raster"); pBypass = werte.getRawParameterValue ("bypass");
    platz = belege (besitzer);
    if (platz >= 0)
    {
        auto& p = kopf().plaetze[platz];
        p.art.store (artLevel);
        p.projektId.schreibe (projektId.toRawUTF8()); p.instanzId.schreibe (instanzId.toRawUTF8());
    }
    hostDaten.setzePlatz (platz);
    startTimer (250);
}

LevelProzessor::~LevelProzessor()
{
    stopTimer();
    hostDaten.setzePlatz (-1);
    gibFrei (platz, besitzer);
}

bool LevelProzessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto a = l.getMainOutputChannelSet();
    return a == l.getMainInputChannelSet() && (a == juce::AudioChannelSet::mono() || a == juce::AudioChannelSet::stereo());
}

void LevelProzessor::prepareToPlay (double r, int block)
{
    if (! juce::exactlyEqual (r, rate) && lerner.laeuft()) lerner.stoppe();
    rate = r;
    lerner.vorbereiten (r);
    rampenLaenge = juce::jmax (1, juce::roundToInt (r * 0.02));
    frisch = true;
    if (platz >= 0)
    {
        auto& p = kopf().plaetze[platz];
        p.abtastrate.store (juce::roundToInt (r)); p.blockgroesse.store (block);
        p.bits.store (isUsingDoublePrecision() ? 64 : 32); p.kanaele.store (getMainBusNumInputChannels());
    }
}

void LevelProzessor::reset() { frisch = true; }

double LevelProzessor::sollFaktor (bool umgangen) const noexcept
{
    return umgangen || pBypass->load() > 0.5f ? 1.0 : Pegel::faktor ((double) pGain->load(), pRaster->load() > 0.5f);
}

template <typename T> void LevelProzessor::verarbeite (juce::AudioBuffer<T>& b, bool umgangen)
{
    const int n = b.getNumSamples(), kanaele = juce::jmin (getMainBusNumInputChannels(), b.getNumChannels());
    for (int c = kanaele; c < b.getNumChannels(); ++c) b.clear (c, 0, n);
    if (n == 0 || kanaele == 0) return;

    // broken input: visible silence instead of a loud surprise. x * 0 is only non-zero for NaN and infinity.
    double pruefe = 0;
    for (int c = 0; c < kanaele; ++c) { const T* x = b.getReadPointer (c); T s = 0; for (int i = 0; i < n; ++i) s += x[i] * T (0); pruefe += (double) s; }
    if (! juce::exactlyEqual (pruefe, 0.0)) { b.clear(); ungueltig.store (true); return; }

    bool spielt = false; std::int64_t pos = freieZeit;
    if (auto* k = getPlayHead())
        if (const auto p = k->getPosition())
        {
            spielt = p->getIsPlaying();
            if (const auto t = p->getTimeInSamples()) pos = *t;
        }
    freieZeit = pos + n;
    laeuft.store (spielt, std::memory_order_relaxed);
    if (spielt) letztePosition.store (pos, std::memory_order_relaxed);

    if (spielt && lerner.laeuft()) lerner.verarbeite (b.getArrayOfReadPointers(), kanaele, n, pos);

    const bool zeige = fensterOffen.load (std::memory_order_relaxed);
    const auto miss = [&] (std::atomic<float>* ziel)
    {
        for (int c = 0; c < 2; ++c)
        {
            const float m = (float) b.getMagnitude (juce::jmin (c, kanaele - 1), 0, n);
            if (m > ziel[c].load (std::memory_order_relaxed)) ziel[c].store (m, std::memory_order_relaxed);
        }
    };
    if (zeige)
    {
        miss (pegelEin);
        double q = 0;
        for (int c = 0; c < kanaele; ++c) { const double r = (double) b.getRMSLevel (c, 0, n); q = juce::jmax (q, r * r); }
        const double a = std::exp (-n / (rate * 0.3));
        rmsEin.store ((float) (a * (double) rmsEin.load() + (1 - a) * q), std::memory_order_relaxed);
    }

    const double soll = sollFaktor (umgangen);
    if (frisch.exchange (false)) { faktor = zielFaktor = soll; rampe = 0; }
    if (! juce::exactlyEqual (soll, zielFaktor)) { zielFaktor = soll; rampe = rampenLaenge; schritt = (zielFaktor - faktor) / rampe; }

    int i0 = 0;
    if (rampe > 0)                                   // 20 ms, no click while turning the knob
    {
        const int m = juce::jmin (rampe, n);
        for (int c = 0; c < kanaele; ++c) { T* x = b.getWritePointer (c); for (int i = 0; i < m; ++i) x[i] = (T) ((double) x[i] * (faktor + schritt * (i + 1))); }
        faktor += schritt * m; rampe -= m; i0 = m;
        if (rampe == 0) faktor = zielFaktor;
    }
    if (i0 < n && ! juce::exactlyEqual (faktor, 1.0))     // factor 1: the samples are not touched
        for (int c = 0; c < kanaele; ++c) { T* x = b.getWritePointer (c); const double f = faktor; for (int i = i0; i < n; ++i) x[i] = (T) ((double) x[i] * f); }

    if (zeige) miss (pegelAus);
}

//==============================================================================
void LevelProzessor::timerCallback()
{
    if (lerner.laeuft())
    {
        lerner.pflegeSpeicher();
        const bool s = laeuft.load();
        // stopping the song ends the learning, a short stop between two loops does not
        if (s) { warAmSpielen = true; stillSeit = 0; }
        else if (warAmSpielen && lerner.ende() > 0 && ++stillSeit >= 3) beendeLernen();
    }
    if (platz >= 0)
    {
        auto& p = kopf().plaetze[platz];
        p.herzschlag.store (juce::Time::getMillisecondCounter());
        p.werte[levelGain].store ((double) pGain->load());
        p.werte[levelZiel].store (wert ("ziel"));
        p.werte[levelStatus].store (lerner.laeuft() ? (lerner.ende() > 0 ? 2 : 1) : lerner.ende() > 0 ? 3 : 0);
    }
}

void LevelProzessor::lerneNeu()
{
    gelerntMit.lowCut = wert ("lowcutAn") > 0.5; gelerntMit.lowCutHz = wert ("lowcut"); gelerntMit.sLaute = wert ("slaute") / 100;
    warAmSpielen = false; stillSeit = 0;
    preEingerechnet = 0;                             // what is entered in Cubase now arrives in the signal
    lerner.starte (gelerntMit, juce::jmax (1, getMainBusNumInputChannels()), (double) letztePosition.load());
    ++datenStand;
}
void LevelProzessor::beendeLernen() { lerner.stoppe(); ++datenStand; if (platz >= 0) kopf().plaetze[platz].werte[levelGemessen].store (ergebnis().gemessen); }

bool LevelProzessor::filterGeaendert() const
{
    if (! hatGelernt()) return false;
    const bool an = wert ("lowcutAn") > 0.5;
    return an != gelerntMit.lowCut || (an && std::abs (wert ("lowcut") - gelerntMit.lowCutHz) > 0.5) || std::abs (wert ("slaute") / 100 - gelerntMit.sLaute) > 0.005;
}

Pegel::Ergebnis LevelProzessor::ergebnis() const
{
    Pegel::Vorgaben v;
    v.ziel = wert ("ziel"); v.anteil = wert ("anteil") / 100; v.spitzenSchutz = wert ("spitzenAn") > 0.5; v.spitzenGrenze = wert ("spitzen");
    v.toleranz = wert ("toleranz"); v.jetzigerGain = wert ("pregain") > 0.5 ? 0 : wert ("gain"); v.preGain = preEingerechnet;
    v.raster = wert ("raster") > 0.5; v.lautererKanal = wert ("stereo") < 0.5;
    v.messwert = (Pegel::Messwert) (int) wert ("messwert"); v.messart = (Pegel::Messart) (int) wert ("messart");
    return Pegel::werteAus (lerner, v);
}

static void setze (juce::AudioProcessorValueTreeState& w, const juce::String& id, float wert)
{
    auto* p = w.getParameter (id);
    const auto n = p->convertTo0to1 (wert);
    if (juce::exactlyEqual (p->getValue(), n)) return;
    p->beginChangeGesture(); p->setValueNotifyingHost (n); p->endChangeGesture();
}

bool LevelProzessor::wendeAn()
{
    if (sperre) return false;
    const auto e = ergebnis();
    if (! e.genug) return false;
    merkeStand();
    if (wert ("pregain") > 0.5) { preEingerechnet = preEingerechnet + e.gain; setze (werte, "gain", 0); }
    else setze (werte, "gain", (float) e.gain);
    merkeStand();
    return true;
}

LevelProzessor::Stand LevelProzessor::jetzt() const
{
    Stand s; s.pre = preEingerechnet;
    for (auto* p : getParameters()) if (p != bypass) s.w.push_back (p->getValue());
    return s;
}
void LevelProzessor::stelleHer (const Stand& s)
{
    size_t i = 0;
    for (auto* p : getParameters())
        if (p != bypass) { const float v = s.w[i++]; if (! juce::exactlyEqual (v, p->getValue())) { p->beginChangeGesture(); p->setValueNotifyingHost (v); p->endChangeGesture(); } }
    preEingerechnet = s.pre;
}
void LevelProzessor::merkeStand()
{
    auto s = jetzt();
    if (stelle >= 0 && verlauf[(size_t) stelle] == s) return;
    verlauf.resize ((size_t) (stelle + 1));
    verlauf.push_back (std::move (s));
    if (verlauf.size() > 100) verlauf.erase (verlauf.begin());
    stelle = (int) verlauf.size() - 1;
}
void LevelProzessor::zurueck() { if (! sperre) { merkeStand(); if (kannZurueck()) stelleHer (verlauf[(size_t) --stelle]); } }
void LevelProzessor::vor()     { if (! sperre && kannVor()) stelleHer (verlauf[(size_t) ++stelle]); }
void LevelProzessor::setzeAllesZurueck()
{
    if (sperre) return;
    merkeStand();
    for (auto* p : getParameters()) if (p != bypass && ! juce::exactlyEqual (p->getValue(), p->getDefaultValue())) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
    preEingerechnet = 0;
    merkeStand();
}

void LevelProzessor::rasteEin()
{
    if (! sperre && wert ("raster") > 0.5) setze (werte, "gain", (float) (std::round (wert ("gain") / Pegel::rasterDb) * Pegel::rasterDb));
}

LevelProzessor::Garantie LevelProzessor::garantie() const
{
    if (ungueltig.load()) return Garantie::stumm;
    if (juce::exactlyEqual (sollFaktor (false), 1.0)) return Garantie::bitPerfekt;
    return pRaster->load() > 0.5f ? Garantie::verlustfrei : Garantie::eineRundung;
}

//==============================================================================
void LevelProzessor::getStateInformation (juce::MemoryBlock& m)
{
    const juce::ScopedLock sl (zustandSperre);
    juce::XmlElement x ("SpatzelinoLevel");
    x.setAttribute ("format", 1);
    x.setAttribute ("klangversion", klangversion);
    x.setAttribute ("projektId", projektId); x.setAttribute ("instanzId", instanzId);
    x.setAttribute ("preGain", preEingerechnet.load()); x.setAttribute ("gesperrt", sperre.load());
    // plain values, readable and independent of the range of a control
    auto* w = x.createNewChildElement ("Werte");
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p)) w->setAttribute (r->getParameterID(), (double) r->convertFrom0to1 (r->getValue()));
    if (lerner.ende() > 0 && ! lerner.laeuft())
    {
        if (const int s = datenStand.load(); s != gepacktFuer)       // Cubase asks often, pack only once
        {
            const auto v = Pegel::packe (lerner);
            juce::MemoryOutputStream o (gepackt, false);
            { juce::GZIPCompressorOutputStream z (o, 6); for (auto i : v) z.writeShort (i); }
            o.flush();
            gepacktFuer = s;
        }
        const auto a = lerner.aufnahme();
        auto* d = x.createNewChildElement ("Gelernt");
        d->setAttribute ("kanaele", a.kanaele); d->setAttribute ("uebersteuert", (double) a.uebersteuert); d->setAttribute ("gleichspannung", a.gleichspannung);
        d->setAttribute ("lowCut", gelerntMit.lowCut); d->setAttribute ("lowCutHz", gelerntMit.lowCutHz); d->setAttribute ("sLaute", gelerntMit.sLaute);
        d->setAttribute ("daten", gepackt.toBase64Encoding());
    }
    copyXmlToBinary (x, m);
}

void LevelProzessor::setStateInformation (const void* daten, int n)
{
    auto x = getXmlFromBinary (daten, n);
    if (x == nullptr || ! x->hasTagName ("SpatzelinoLevel")) return;
    const juce::ScopedLock sl (zustandSperre);
    projektId = x->getStringAttribute ("projektId", projektId).substring (0, 39);
    instanzId = x->getStringAttribute ("instanzId", instanzId).substring (0, 39);
    const auto pre = x->getDoubleAttribute ("preGain");
    preEingerechnet = std::isfinite (pre) ? juce::jlimit (-200.0, 200.0, pre) : 0.0;
    sperre = x->getBoolAttribute ("gesperrt");
    if (auto* w = x->getChildByName ("Werte"))
        for (auto* p : getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            {
                const auto v = w->getDoubleAttribute (r->getParameterID(), (double) r->convertFrom0to1 (r->getDefaultValue()));
                r->setValueNotifyingHost (std::isfinite (v) ? r->convertTo0to1 ((float) v) : r->getDefaultValue());
            }
    lerner.stoppe();
    lerner.leere();
    if (auto* d = x->getChildByName ("Gelernt"))
    {
        juce::MemoryBlock b;
        Pegel::Aufnahme a; a.kanaele = d->getIntAttribute ("kanaele", 2); a.uebersteuert = (std::int64_t) d->getDoubleAttribute ("uebersteuert"); a.gleichspannung = d->getDoubleAttribute ("gleichspannung");
        gelerntMit.lowCut = d->getBoolAttribute ("lowCut"); gelerntMit.lowCutHz = d->getDoubleAttribute ("lowCutHz", 80); gelerntMit.sLaute = d->getDoubleAttribute ("sLaute");
        lerner.setzeAufnahme (a);
        if (b.fromBase64Encoding (d->getStringAttribute ("daten")))
        {
            juce::MemoryInputStream roh (b, false);
            juce::GZIPDecompressorInputStream z (roh);
            std::vector<std::int16_t> v;
            const size_t hoechstens = (size_t) (Pegel::proStueck * Pegel::maxStuecke) * 6;
            char zwei[2];
            while (v.size() < hoechstens && z.read (zwei, 2) == 2) v.push_back ((std::int16_t) juce::ByteOrder::littleEndianShort (zwei));
            if (! Pegel::entpacke (lerner, v.data(), v.size())) lerner.leere();
        }
    }
    ++datenStand;
    frisch = true;
    verlauf.clear(); stelle = -1;
    if (platz >= 0)
    {
        auto& p = kopf().plaetze[platz];
        p.projektId.schreibe (projektId.toRawUTF8()); p.instanzId.schreibe (instanzId.toRawUTF8());
        p.ausProjektGeladen.store (1);
    }
}

juce::AudioProcessorEditor* LevelProzessor::createEditor() { return new LevelBedienfeld (*this); }
#ifndef SPATZELINO_TEST
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LevelProzessor(); }
#endif
