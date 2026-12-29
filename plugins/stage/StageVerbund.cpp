#include "StageVerbund.h"
#include "PluginProcessor.h"
#include "SharedStage.h"
#include "InstrumentDb.h"
#include "fundament/Spurdaten.h"
#include "messkern/Rechnen.h"

namespace StageVerbund
{
namespace
{
    std::vector<Vorschlag> vorschlaege;
    Karte songkarte;
    juce::Time balanceZeit, karteZeit;
    std::vector<Spurdaten::Daten> spuren;
    juce::uint32 spurenMs = 0;
    juce::String buehneAlt;
}

juce::File ordner() { return Spurdaten::ordner().getParentDirectory(); }
const std::vector<Vorschlag>& balance() { return vorschlaege; }
const Karte& karte() { return songkarte; }

juce::String Karte::text() const
{
    juce::String s = ton;
    if (bpm > 0) s << (s.isEmpty() ? "" : ", ") << juce::String (bpm, 1).replaceCharacter ('.', ',') << " BPM";
    return s;
}

void tick()
{
    const auto b = ordner().getChildFile ("Balance.xml"), k = ordner().getChildFile ("Songkarte.xml");
    const auto jetzt = juce::Time::getCurrentTime();
    auto frisch = [&jetzt] (const juce::File& f) { return f.existsAsFile() && jetzt - f.getLastModificationTime() < juce::RelativeTime::days (1); };
    if (! frisch (b)) { vorschlaege.clear(); balanceZeit = {}; }
    else if (b.getLastModificationTime() != balanceZeit)
        if (const auto x = juce::parseXML (b); x != nullptr && x->hasTagName ("Balance") && x->getIntAttribute ("fassung") == 1)
        {
            balanceZeit = b.getLastModificationTime();
            vorschlaege.clear();
            for (auto* c : x->getChildWithTagNameIterator ("Spur"))
            {
                Vorschlag v;
                v.name = c->getStringAttribute ("name"); v.rolle = c->getStringAttribute ("rolle");
                v.lufs = c->getDoubleAttribute ("lufs", -200.0); v.hatWeg = c->hasAttribute ("wegInDenMix"); v.weg = c->getDoubleAttribute ("wegInDenMix");
                v.vorschlag = juce::jlimit (-12.0, 12.0, c->getDoubleAttribute ("vorschlag"));
                if (std::isfinite (v.vorschlag) && std::isfinite (v.lufs)) vorschlaege.push_back (v);
            }
        }
    if (! frisch (k)) { songkarte = {}; karteZeit = {}; }
    else if (k.getLastModificationTime() != karteZeit)
        if (const auto x = juce::parseXML (k); x != nullptr && x->hasTagName ("Songkarte"))
        {
            karteZeit = k.getLastModificationTime();
            songkarte.ton = x->getStringAttribute ("tonart");
            songkarte.bpm = juce::jlimit (0.0, 400.0, x->getDoubleAttribute ("bpm"));
        }
    if (Shm::msSince (juce::Time::getMillisecondCounter(), spurenMs) > 5000)
    {
        spurenMs = juce::Time::getMillisecondCounter();
        spuren = Spurdaten::ordner().isDirectory() ? Spurdaten::alle() : std::vector<Spurdaten::Daten>();
        for (auto& s : spuren) s.pegel = {};             // only the head is used here
    }
    schreibeBuehne();
}

bool eindeutig (const juce::String& spur, Vorschlag& out)
{
    int treffer = 0;
    for (auto& v : vorschlaege) if (v.name == spur) { out = v; ++treffer; }
    return treffer == 1;
}

Lage lage (SpatzelinoStageProcessor& p, Vorschlag& out)
{
    const auto name = p.getHostTrackName();
    if (! p.isTrackMode() || ! eindeutig (name, out)) return Lage::keine;
    int gleiche = 0;                                     // two Stage tracks with the same name: whose is it?
    SharedStage::get().forEach ([&] (SpatzelinoStageProcessor* q) { if (q->isTrackMode() && q->getHostTrackName() == name) ++gleiche; });
    if (gleiche != 1) return Lage::keine;
    if (p.apvts.state.getProperty ("balanceMarke").toString() == out.marke()) return Lage::uebernommen;
    return std::abs (out.vorschlag) < 0.05 ? Lage::nichtsZuTun : Lage::offen;
}

bool uebernimm (SpatzelinoStageProcessor& p)
{
    Vorschlag v;
    if (lage (p, v) != Lage::offen) return false;
    const float jetzt = p.apvts.getRawParameterValue ("level")->load();
    if (jetzt <= -80.0f) return false;                   // the track is switched off on purpose
    p.setParameterValue ("level", juce::jlimit (-79.0f, 12.0f, jetzt + (float) v.vorschlag));
    p.apvts.state.setProperty ("balanceMarke", v.marke(), nullptr);
    return true;
}

int uebernimmAlle()
{
    SharedStage::get().commitUndoPoint();
    int n = 0;
    SharedStage::get().forEach ([&n] (SpatzelinoStageProcessor* p) { if (uebernimm (*p)) ++n; });
    SharedStage::get().commitUndoPoint();
    return n;
}

AusLevel level (SpatzelinoStageProcessor& p)
{
    const auto uid = p.getKanalUid(), name = p.getHostTrackName();
    const Spurdaten::Daten* d = nullptr; int nachName = 0;
    for (auto& s : spuren) if (uid.isNotEmpty() && s.kanalUid == uid) d = &s;
    if (d == nullptr)
    {
        const Spurdaten::Daten* k = nullptr;
        for (auto& s : spuren) if (s.kanalUid.isEmpty() && s.spurname == name) { k = &s; ++nachName; }
        if (nachName == 1) d = k;
    }
    if (d == nullptr) return {};
    return { true, d->instrument, d->gain, d->laut };
}

void schreibeBuehne()
{
    // one writer per computer is enough: every process lists its own instances in its own file
    juce::XmlElement x ("Buehne"); x.setAttribute ("fassung", 1);
    SharedStage::get().forEach ([&x] (SpatzelinoStageProcessor* p)
    {
        if (p->isRoomMode())
        {
            auto* r = x.createNewChildElement ("Raum");
            r->setAttribute ("bus", (int) p->apvts.getRawParameterValue ("bus")->load());
            for (auto* id : { "roomW", "roomD", "roomH" }) r->setAttribute (id, juce::String (p->apvts.getRawParameterValue (id)->load(), 1));
            r->setAttribute ("nachhall", juce::String (p->getRt60Mid(), 2));
            return;
        }
        if (! p->isTrackMode()) return;
        auto* c = x.createNewChildElement ("Spur");
        const auto name = p->getHostTrackName();
        c->setAttribute ("name", name); c->setAttribute ("kanal", p->getKanalUid());
        if (const auto m = InstrumentDb::recognise (name); m.profile != nullptr) c->setAttribute ("instrument", juce::String::fromUTF8 (m.profile->display));
        c->setAttribute ("art", SpatzelinoStageProcessor::iconNames()[p->getIconCategory()]);
        if (p->getGroup() > 0) c->setAttribute ("gruppe", Shm::groupName (p->getGroup()));
        c->setAttribute ("pan", juce::String (p->apvts.getRawParameterValue ("pan")->load(), 1));
        c->setAttribute ("entfernung", juce::String (p->apvts.getRawParameterValue ("distance")->load(), 1));
        c->setAttribute ("meter", juce::String (p->meterJetzt.load(), 2));
        c->setAttribute ("hoehe", juce::String (p->apvts.getRawParameterValue ("height")->load(), 1));
        c->setAttribute ("breite", juce::String (p->apvts.getRawParameterValue ("width")->load(), 1));
        c->setAttribute ("pegel", juce::String (p->apvts.getRawParameterValue ("level")->load(), 1));
    });
    if (x.getNumChildElements() == 0) return;
    const auto text = x.toString();
    if (text == buehneAlt) return;
    const auto f = ordner().getChildFile ("Buehne.xml");
    if (f.getParentDirectory().createDirectory() && f.replaceWithText (text)) buehneAlt = text;
}

//==============================================================================
Stuetze findeStuetze (const std::vector<float>& s, const std::vector<float>& l, const std::vector<float>& r, double rate)
{
    Stuetze aus;
    const int n = (int) juce::jmin (s.size(), l.size(), r.size());
    if (n < (int) rate) return aus;
    int gross = 1; while (gross < n * 2) gross <<= 1;
    const Mess::Fft fft (gross);
    std::vector<double> sr ((size_t) gross), si ((size_t) gross), mr ((size_t) gross), mi ((size_t) gross);
    double eS = 0, eM = 0;
    for (int i = 0; i < n; ++i) { const auto k = (size_t) i; sr[k] = s[k]; mr[k] = l[k]; mi[k] = r[k]; eS += sr[k] * sr[k]; eM += mr[k] * mr[k] + mi[k] * mi[k]; }
    if (eS / n < 1e-9 || eM / n < 1e-9) return aus;     // silence
    fft.rechne (sr.data(), si.data()); fft.rechne (mr.data(), mi.data());
    // transfer path spot -> main, whitened by the spot spectrum (regularised), 150 Hz - 8 kHz
    double mittel = 0; for (int k = 0; k < gross / 2; ++k) mittel += sr[(size_t) k] * sr[(size_t) k] + si[(size_t) k] * si[(size_t) k];
    const double reg = 0.05 * mittel / (gross / 2);
    std::vector<double> hr ((size_t) gross), hi ((size_t) gross);
    for (int k = 0; k < gross; ++k)
    {
        const auto i = (size_t) k; const double f = rate * juce::jmin (k, gross - k) / gross;
        if (f < 150 || f > juce::jmin (8000.0, 0.45 * rate)) continue;
        const double q = sr[i] * sr[i] + si[i] * si[i] + reg;
        // conj (S) * M / |S|^2 ; swapped re/im on purpose: the forward transform then acts as inverse
        const double a = (mr[i] * sr[i] + mi[i] * si[i]) / q, b = (mi[i] * sr[i] - mr[i] * si[i]) / q;
        hr[i] = b; hi[i] = a;
    }
    fft.rechne (hr.data(), hi.data());                   // now hi = left response, hr = right response
    const int bis = (int) (0.06 * rate), vor = (int) (0.005 * rate);
    auto wert = [&] (const std::vector<double>& v, int t) { return v[(size_t) ((t + gross) % gross)] / gross; };
    int spitze[2] {}; double hoch[2] {}, summe = 0; int zahl = 0;
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto& v = ch == 0 ? hi : hr;
        for (int t = -vor; t < bis; ++t) { const double a = std::abs (wert (v, t)); summe += a * a; ++zahl; if (a > hoch[ch]) { hoch[ch] = a; spitze[ch] = t; } }
    }
    double e[2] {};
    const int um = juce::jmax (2, (int) (0.0004 * rate));
    for (int ch = 0; ch < 2; ++ch) for (int t = -um; t <= um; ++t) { const double a = wert (ch == 0 ? hi : hr, spitze[ch] + t); e[ch] += a * a; }
    const double grund = std::sqrt (summe / juce::jmax (1, zahl)), hoechste = juce::jmax (hoch[0], hoch[1]);
    aus.sicher = grund > 0 ? hoechste / grund : 0;       // peak against the noise of the estimate
    const double dt = 1000.0 * (spitze[0] - spitze[1]) / rate;     // > 0: right is earlier
    const bool beide = juce::jmin (hoch[0], hoch[1]) > 3.0 * grund && std::abs (dt) < 12.0;
    // 1.1 ms of time difference moves a phantom source as far as 15 dB (stereo localisation curves)
    const double dL = 10.0 * std::log10 (juce::jmax (1e-12, e[1]) / juce::jmax (1e-12, e[0]));
    const double wirksam = juce::jlimit (-60.0, 60.0, dL + (beide ? 15.0 * juce::jlimit (-1.0, 1.0, dt / 1.1) : 0.0));
    aus.pan = juce::jlimit (-100.0, 100.0, 100.0 * (4.0 / juce::MathConstants<double>::pi * std::atan (std::pow (10.0, wirksam / 20.0)) - 1.0));
    aus.abstandMs = 1000.0 * spitze[hoch[1] > hoch[0] ? 1 : 0] / rate;
    aus.gut = aus.sicher > 6.0;
    return aus;
}
}

//==============================================================================
void Mitschnitt::starte (int samples)
{
    an.store (false, std::memory_order_release);
    juce::Thread::sleep (2);                              // a block that is still writing ends
    soll = juce::jmax (0, samples);
    for (auto& t : ton) t.assign ((size_t) soll, 0.0f);
    stand.store (0); voll.store (false);
    an.store (soll > 0, std::memory_order_release);
}

void Mitschnitt::nimm (const double* l, const double* r, int n, juce::int64 zeit) noexcept
{
    if (! an.load (std::memory_order_acquire)) return;
    int s = stand.load (std::memory_order_relaxed);
    if (s > 0 && zeit != anfang + s) s = 0;               // a jump: start again
    if (s == 0) anfang = zeit;
    const int k = juce::jmin (n, soll - s);
    for (int i = 0; i < k; ++i) { ton[0][(size_t) (s + i)] = (float) l[i]; ton[1][(size_t) (s + i)] = (float) r[i]; }
    stand.store (s + k, std::memory_order_relaxed);
    if (s + k >= soll) { an.store (false, std::memory_order_release); voll.store (true, std::memory_order_release); }
}
