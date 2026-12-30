#include "DynProzessor.h"
#include "DynBedienfeld.h"
#include "fundament/Spurdaten.h"
#define JUCE_VST3HEADERS_INCLUDE_HEADERS_ONLY 1
#include <juce_audio_processors_headless/format_types/juce_VST3Headers.h>
#undef JUCE_VST3HEADERS_INCLUDE_HEADERS_ONLY

using namespace Dyn;
namespace Dynamik
{
// ---------------------------------------------------------------- fixed parameters
juce::String reglerKennung (int i)
{
    static const char* g[] = { "ein", "aus", "bypass", "betrieb", "vorausschau", "staerke", "mix", "budget", "oversampling", "weichheit", "dichte", "anschlag", "ausklang", "ruhe", "schaerfe", "faerbung", "lautheit", "differenz", "seite", "balance", "obergrenze", "res1", "res2", "res3" };
    static const char* m[] = { "an", "art", "mix", "staerke", "makeup", "wirkbereich", "low", "high" };
    const auto zwei = [] (int n) { return juce::String (n).paddedLeft ('0', 2); };
    if (i < ersterModul) return juce::String ("g.") + g[i];
    if (i < ersterFreier) { const int k = (i - ersterModul) % festeJeModul; return "m" + zwei ((i - ersterModul) / festeJeModul + 1) + "." + (k < 8 ? juce::String (m[k]) : "wert" + juce::String (k - 7)); }
    if (i < anzeigeGr) return "frei." + zwei (i - ersterFreier + 1);
    return "anzeige.gr";
}
Regler::Regler (Prozessor& pr, int i)
    : AudioProcessorParameterWithID (juce::ParameterID { reglerKennung (i), 1 }, reglerKennung (i),
          juce::AudioProcessorParameterWithIDAttributes().withCategory (i == anzeigeGr ? juce::AudioProcessorParameter::compressorLimiterGainReductionMeter : juce::AudioProcessorParameter::genericParameter)), index (i), p (pr)
{
    if (i < ersterModul) { if (globalBenutzt (i)) n = (float) globalSkala (i).norm (globalSkala (i).start); }
    else if (i < ersterFreier)
    {
        const int m = (i - ersterModul) / festeJeModul, k = (i - ersterModul) % festeJeModul; const auto& s = festeSkala (artKompressor, k);
        if (festBenutzt (artKompressor, k)) n = (float) s.norm (k == rArt ? (m == 0 ? artKompressor : artLeer) : s.start);
    }
}
const Skala* Regler::skala() const
{
    if (index < ersterModul) return globalBenutzt (index) ? &globalSkala (index) : nullptr;
    if (index < ersterFreier) { const int m = (index - ersterModul) / festeJeModul, k = (index - ersterModul) % festeJeModul; const int a = k == rArt ? (int) artKompressor : p.art (m); return festBenutzt (a, k) ? &festeSkala (a, k) : nullptr; }
    if (index < anzeigeGr) { const int z = p.freiZiel (index - ersterFreier); return z >= 0 ? &zusatzSkala (z % 256) : nullptr; }
    return nullptr;
}
double Regler::wert() const
{
    if (index >= ersterModul && index < ersterFreier) { const int k = (index - ersterModul) % festeJeModul; return festeSkala (k == rArt ? (int) artKompressor : p.skalenArt ((index - ersterModul) / festeJeModul), k).wert (n.load (std::memory_order_relaxed)); }
    auto* s = skala(); return s ? s->wert (n.load (std::memory_order_relaxed)) : 0;
}
float Regler::getDefaultValue() const
{
    if (index >= ersterModul && index < ersterFreier) { const int m = (index - ersterModul) / festeJeModul, k = (index - ersterModul) % festeJeModul, a = k == rArt ? (int) artKompressor : p.skalenArt (m); if (! festBenutzt (a, k)) return 0; const auto& s = festeSkala (a, k); return (float) s.norm (k == rArt ? (m == 0 ? artKompressor : artLeer) : s.start); }
    auto* s = skala(); return s ? (float) s->norm (s->start) : 0;
}
juce::String Regler::getName (int l) const
{
    juce::String t;
    if (index < ersterModul) t = skala() ? u (skala()->name) : juce::String ("(") + getParameterID() + ")";
    else if (index < ersterFreier) t = "M" + juce::String ((index - ersterModul) / festeJeModul + 1) + ": " + (skala() ? u (skala()->name) : juce::String ("(frei)"));
    else if (index < anzeigeGr) { const int nr = index - ersterFreier, z = p.freiZiel (nr); t = z >= 0 ? "M" + juce::String (z / 256 + 1) + ": " + (istEq (z % 256) ? "EQ" + juce::String ((z % 256 - zEq) / 6 + 1) + " " : juce::String()) + u (zusatzSkala (z % 256).name) : "Frei " + juce::String (nr + 1); }
    else t = "Anzeige Gain Reduction";
    return t.substring (0, l);
}
juce::String Regler::getText (float v, int l) const
{
    if (index == anzeigeGr) return juce::String (-60 * (1 - v), 1) + " dB";
    auto* s = skala(); return s ? u (s->text (s->wert (v))).substring (0, l > 0 ? l : 100) : juce::String (v, 3);
}
float Regler::getValueForText (const juce::String& t) const
{
    if (index == anzeigeGr) return juce::jlimit (0.0f, 1.0f, 1 + t.getFloatValue() / 60);
    auto* s = skala(); double v = 0; return s ? (s->lies (t.toStdString(), v) ? (float) s->norm (v) : getValue()) : juce::jlimit (0.0f, 1.0f, t.replaceCharacter (',', '.').getFloatValue());
}
bool Regler::isAutomatable() const
{
    if (index == anzeigeGr || index == gVorausschau || index == gOversampling) return false;       // the first is read only, the others change the latency
    return index < ersterModul || index >= ersterFreier || (index - ersterModul) % festeJeModul != rArt;
}

void Prozessor::Host::spatzelinoProcessData (void* daten, int modus)
{
    HostDaten::spatzelinoProcessData (daten, modus);
    punkte.clear();
    auto* d = static_cast<Steinberg::Vst::ProcessData*> (daten); if (d == nullptr || d->inputParameterChanges == nullptr) return;
    for (int i = 0; i < d->inputParameterChanges->getParameterCount(); ++i)
        if (auto* q = d->inputParameterChanges->getParameterData (i))
            if (const auto it = nummern.find (q->getParameterId()); it != nummern.end())
                for (int k = 0; k < q->getPointCount() && punkte.size() < punkte.capacity(); ++k) { Steinberg::int32 o = 0; double v = 0; if (q->getPoint (k, o, v) == Steinberg::kResultTrue) punkte.push_back ({ it->second, (int) o, (float) v }); }
}

// ---------------------------------------------------------------- life
Prozessor::Prozessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withInput ("Sidechain 1", juce::AudioChannelSet::stereo(), false).withInput ("Sidechain 2", juce::AudioChannelSet::stereo(), false).withOutput ("Output", juce::AudioChannelSet::stereo()))
{
    for (auto& c : ccZiel) c = -1;
    for (auto& c : ccWert) c = -1;
    for (auto& x : freie) x = -1;
    const ModulWerte s; for (int m = 0; m < module; ++m) { for (int i = 0; i < zEnde; ++i) zusatz_[(size_t) m][(size_t) i] = s.z[(size_t) i]; ordnung[(size_t) m] = m; }
    for (auto& x : weg) x = -6;
    host.punkte.reserve (8192);
    for (int i = 0; i < reglerZahl; ++i)
    {
        regler[(size_t) i] = new Regler (*this, i); addParameter (regler[(size_t) i]);
        host.nummern[(std::uint32_t) (reglerKennung (i).hashCode() & 0x7fffffff)] = i;
    }
    platz = Verzeichnis::belege (besitzer);
    if (platz >= 0) { auto& q = Verzeichnis::kopf().plaetze[platz]; q.art.store (Verzeichnis::artDynamik); q.projektId.schreibe (projektId.toRawUTF8()); q.instanzId.schreibe (instanzId.toRawUTF8()); }
    host.setzePlatz (platz);
    lern = std::make_unique<Lernwerk> ([this] { return lernQuelle(); }); uebernimmAlles(); merkeStand(); startTimer (50);
}
Prozessor::~Prozessor() { stopTimer(); lern.reset(); Spurdaten::loescheRegelung (instanzId); host.setzePlatz (-1); Verzeichnis::gibFrei (platz, besitzer); }
bool Prozessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto a = l.getMainOutputChannelSet(); if (a != l.getMainInputChannelSet() || (a != juce::AudioChannelSet::mono() && a != juce::AudioChannelSet::stereo())) return false;
    for (int i = 1; i < l.inputBuses.size(); ++i) { const auto& s = l.inputBuses.getReference (i); if (! s.isDisabled() && s != juce::AudioChannelSet::mono() && s != juce::AudioChannelSet::stereo()) return false; }
    return true;
}
juce::AudioProcessorEditor* Prozessor::createEditor() { return new Bedienfeld (*this); }

int Prozessor::stufen (int wahl, bool ex) const
{
    if (einsingen.load()) return 0;
    int s = wahl - 1;
    if (wahl == 0)
    {
        // automatic: only when a compressor moves so fast that it makes wrong tones, or with colour
        s = 0;
        for (int m = 0; m < module; ++m)
            if (art (m) == artKompressor && f (m, rAn) > 0.5 && f (m, rRatio) > 0 && (f (m, rAttack) < 0.5 || f (m, rRelease) < 10)) s = std::max (s, ex ? 3 : 1);
            else if (art (m) == artFaerbung && f (m, rAn) > 0.5 && (f (m, fDrive) > 0 || f (m, fEisen) > 0)) s = std::max (s, f (m, fDrive) > 20 ? (ex ? 4 : 3) : (ex ? 3 : 2));      // new overtones must not fold back
    }
    while (s > 0 && fs * (1 << s) > 1700000) --s;
    return s;
}
Kette::Bau Prozessor::sollBau (bool ex) const
{
    Kette::Bau b; const int wahl = (int) g (gOversampling), e = exportQualitaet.load(), live = stufen (wahl, false), fertig = stufen (e == 0 ? wahl : e, true);
    b.voraus = einsingen.load() ? 0 : (int) std::lround (g (gVorausschau) * fs / 1000); b.stufen = ex ? fertig : live;
    b.latenz = b.voraus + std::max (Kette::feinLatenz (live), Kette::feinLatenz (fertig)); return b;
}
void Prozessor::baueNeu()
{
    bauExport = isNonRealtime(); bau = sollBau (bauExport); kette.bereite (fs, bau); spaltenLaenge = std::max (1, (int) (fs / jeSekunde));
}
void Prozessor::pruefeBau()
{
    const auto b = sollBau (bauExport); if (b.voraus == bau.voraus && b.stufen == bau.stufen && b.latenz == bau.latenz) return;
    { const juce::ScopedLock sl (getCallbackLock()); baueNeu(); }
    setLatencySamples (bau.latenz);
}
void Prozessor::prepareToPlay (double r, int block)
{
    fs = r; lern->schreiber.bereite (r); if (isNonRealtime() && (int) g (gBetrieb) != bLive && lern->hatKarte()) lern->rechneSofort(); baueNeu(); setLatencySamples (bau.latenz); standGelesen = 0; uebernimmAlles();
    if (platz >= 0) { auto& p = Verzeichnis::kopf().plaetze[platz]; p.abtastrate.store (juce::roundToInt (r)); p.blockgroesse.store (block); p.bits.store (isUsingDoublePrecision() ? 64 : 32); p.kanaele.store (getMainBusNumInputChannels()); }
}

// ---------------------------------------------------------------- audio
void Prozessor::uebernimm (int i, float n)
{
    gelesen[(size_t) i] = n;
    if (i < ersterModul) { if (globalBenutzt (i)) w.g[(size_t) i] = globalSkala (i).wert (n); }
    else if (i < ersterFreier) { const int m = (i - ersterModul) / festeJeModul, k = (i - ersterModul) % festeJeModul; const int a = k == rArt ? (int) artKompressor : skalenFuer ((int) w.m[(size_t) m].f[rArt]); w.m[(size_t) m].f[(size_t) k] = festBenutzt (a, k) ? festeSkala (a, k).wert (n) : festeSkala (a, k).start; if (k == rArt) for (int j = rArt + 1; j < festeJeModul; ++j) gelesen[(size_t) modulRegler (m, j)] = -1; }      // another kind reads the same places with other scales
    else if (i < anzeigeGr) { const int z = freie[(size_t) (i - ersterFreier)].load (std::memory_order_relaxed); if (z >= 0) { const double v = zusatzSkala (z % 256).wert (n); w.m[(size_t) (z / 256)].z[(size_t) (z % 256)] = v; zusatz_[(size_t) (z / 256)][(size_t) (z % 256)].store (v, std::memory_order_relaxed); } }
}
void Prozessor::uebernimmAlles()
{
    const auto s = stand.load (std::memory_order_acquire);
    if (s != standGelesen)
    {
        standGelesen = s; bool da[module] {}; bool gut = true;
        for (int m = 0; m < module; ++m) { for (int i = 0; i < zEnde; ++i) w.m[(size_t) m].z[(size_t) i] = zusatz_[(size_t) m][(size_t) i].load (std::memory_order_relaxed); const int o = ordnung[(size_t) m].load(); if (o < 0 || o >= module || da[o]) gut = false; else da[o] = true; }
        if (gut) for (int m = 0; m < module; ++m) w.ordnung[(size_t) m] = ordnung[(size_t) m].load();        // half written order: next block
        else standGelesen = 0;
        for (int i = 0; i < wege; ++i) w.weg[(size_t) i] = weg[(size_t) i].load();
        w.polaritaet[0] = polLinks.load(); w.polaritaet[1] = polRechts.load();
        for (int i = 0; i < reglerZahl - 1; ++i) uebernimm (i, regler[(size_t) i]->getValue());
        return;
    }
    for (int i = 0; i < reglerZahl - 1; ++i) if (const float n = regler[(size_t) i]->getValue(); n != gelesen[(size_t) i]) uebernimm (i, n);
}
template <typename T> void Prozessor::verarbeite (juce::AudioBuffer<T>& b, juce::MidiBuffer& midi, bool aus)
{
    juce::ScopedNoDenormals keine;
    const int n = b.getNumSamples(), kan = getMainBusNumInputChannels(); if (n == 0 || kan == 0) return;
    if (isNonRealtime()) { kette.setzeHoeren (Kette::normal, 0); kette.lupe = false; }     // listening aids never reach an export
    if (isNonRealtime() != bauExport) { if (isNonRealtime() && (int) g (gBetrieb) != bLive && lern->hatKarte()) lern->rechneSofort(); baueNeu(); }                                   // the reported latency stays
    if (neustart.exchange (false)) kette.still();
    auto& punkte = host.punkte;
    // values that move inside this block start where they were
    float vorher[64]; int welche[64], wieViele = 0;
    if (! punkte.empty()) { int letzter = -1; for (auto& p : punkte) if (p.regler != letzter && p.regler != anzeigeGr && wieViele < 64) { letzter = p.regler; welche[wieViele] = letzter; vorher[wieViele++] = gelesen[(size_t) letzter]; } }
    uebernimmAlles();
    if (aus) w.g[gBypass] = 1; else w.g[gBypass] = globalSkala (gBypass).wert (gelesen[gBypass]);

    Takt takt; takt.notenZahl = notenZahl; takt.notenStaerke = notenStaerke; double tempoJetzt = tempo.load(), ppq = 0; std::int64_t pos = -1;
    if (auto* ph = getPlayHead()) if (const auto o = ph->getPosition())
    {
        takt.laeuft = o->getIsPlaying(); if (o->getBpm()) tempoJetzt = *o->getBpm(); if (o->getPpqPosition()) ppq = *o->getPpqPosition(); if (o->getTimeInSamples()) pos = *o->getTimeInSamples();
    }
    laeuft.store (takt.laeuft); tempo.store (tempoJetzt); takt.tempo = tempoJetzt; takt.ppqJeSample = tempoJetzt / 60 / fs; if (pos >= 0) sekunde.store ((double) pos / fs);

    T* c[2] { b.getWritePointer (0), kan > 1 ? b.getWritePointer (1) : nullptr };
    bool kaputt = false; for (int k = 0; k < kan; ++k) for (int i = 0; i < n; ++i) if (! std::isfinite (c[k][i])) { kaputt = true; break; }
    if (kaputt) { for (int k = 0; k < kan; ++k) juce::FloatVectorOperations::clear (c[k], n); kette.still(); ungueltig.store (true); return; }
    // sidechain channels
    const T* s[4] {}; for (int q = 0; q < 2; ++q) if (auto* bus = getBus (true, q + 1); bus != nullptr && bus->isEnabled()) { const int z = bus->getNumberOfChannels(), ab = getChannelIndexInProcessBlockBuffer (true, q + 1, 0); if (z > 0 && ab < b.getNumChannels()) { s[q * 2] = b.getReadPointer (ab); s[q * 2 + 1] = z > 1 ? b.getReadPointer (ab + 1) : s[q * 2]; } }

    // ---- the learned song. A new map waits for the next stop; new settings may take over at once, because the live detection has already stepped in.
    const bool sprung = pos >= 0 && pos != letztePos; if (sprung) vgl = {}; letztePos = takt.laeuft && pos >= 0 ? pos + n : -1; const bool schreibt = takt.laeuft && pos >= 0 && ! aus;
    {
        // an export knows the real tempo only now, and a project may have been loaded after the preparation
        if (isNonRealtime() && sprung && (int) w.g[gBetrieb] != bLive && lern->hatKarte()) { const auto* da = lern->gelerntes(); if (da == nullptr || std::abs (da->tempo - tempoJetzt) > 0.01) lern->rechneSofort(); }
        const auto* l = lern->gelerntes(); regelungPasst = l != nullptr && l->betrieb == (int) w.g[gBetrieb] && gleicheRegelung (l->werte, w);
        if (lern->wartetAufTausch() && (! takt.laeuft || ! regelungPasst || (isNonRealtime() && sprung))) { lern->tausche (isNonRealtime()); l = lern->gelerntes(); regelungPasst = l != nullptr && l->betrieb == (int) w.g[gBetrieb] && gleicheRegelung (l->werte, w); }
        if (auto* q = const_cast<Gelerntes*> (l)) q->passt = regelungPasst;
    }
    if (schreibt && isNonRealtime()) lern->schreiber.sorge ((int) ((double) pos * 1000 / fs));

    auto ereignis = midi.begin(); double spE[2] {}, spA[2] {};
    for (int an = 0; an < n;)
    {
        int l = std::min (stueck, n - an); if (wieViele > 0) l = std::min (l, 32);
        for (; ereignis != midi.end() && (*ereignis).samplePosition <= an; ++ereignis)
        {
            const auto m = (*ereignis).getMessage();
            if (m.isNoteOn()) { ++notenZahl[m.getNoteNumber()]; notenStaerke[m.getNoteNumber()] = m.getFloatVelocity(); }
            else if (m.isController()) { const int nr = m.getControllerNumber(); if (const int ziel = lerntCc.exchange (-1); ziel >= 0) { for (auto& z : ccZiel) if (z.load() == ziel) z.store (-1); ccZiel[(size_t) nr].store (ziel); } if (ccZiel[(size_t) nr].load() >= 0) ccWert[(size_t) nr].store (m.getControllerValue()); }
        }
        if (ereignis != midi.end()) l = std::clamp ((*ereignis).samplePosition - an, 1, l);
        for (int a = 0; a < wieViele; ++a)
        {
            const int wo = an + l - 1; int s0 = 0; float v0 = vorher[a], v = v0; bool fertig = false;
            for (auto& p : punkte) if (p.regler == welche[a]) { if (wo < p.sample) { v = v0 + (p.wert - v0) * (float) (wo - s0) / (float) std::max (1, p.sample - s0); fertig = true; break; } s0 = p.sample; v0 = p.wert; }
            if (! fertig) v = v0;
            if (auto* sk = regler[(size_t) welche[a]]->skala(); sk != nullptr && sk->form == Skala::wahl) v = v0;          // choices jump
            if (v != gelesen[(size_t) welche[a]]) uebernimm (welche[a], v);
        }
        double x[2][stueck], sc[4][stueck]; const double* sp[4] { sc[0], sc[1], sc[2], sc[3] }; bool hatSc = false;
        for (int k = 0; k < 2; ++k) for (int i = 0; i < l; ++i) { x[k][i] = (double) c[k < kan ? k : 0][an + i]; spE[k] = std::max (spE[k], std::abs (x[k][i])); }
        for (int q = 0; q < 4; ++q) if (s[q]) { hatSc = true; for (int i = 0; i < l; ++i) { const double v = (double) s[q][an + i]; sc[q][i] = std::isfinite (v) ? v : 0; } } else std::fill (sc[q], sc[q] + l, 0.0);
        const double einH = std::max (*std::max_element (x[0], x[0] + l), -*std::min_element (x[0], x[0] + l)), einH2 = std::max (*std::max_element (x[1], x[1] + l), -*std::min_element (x[1], x[1] + l));
        if (schreibt)
        {
            lern->schreiber.rechne (x[0], x[1], l, pos + an);
            if (const auto* gl = lern->gelerntes(); gl != nullptr && gl->ms > 0) { vergleicheKarte (*gl); kette.fuehre (gl, (double) (pos + an) * 1000 / fs, 1000 / fs, vgl.stimmt, gl->betrieb == bGemischt ? vgl.db : 0); } else kette.fuehre (nullptr, 0, 0, false, 0);
        }
        else kette.fuehre (nullptr, 0, 0, false, 0);
        takt.ppq = ppq + an * takt.ppqJeSample;
        kette.rechne (x[0], x[1], l, w, hatSc ? sp : nullptr, takt);
        double ausH = 0; for (int k = 0; k < kan; ++k) for (int i = 0; i < l; ++i) { const double v = x[k][i]; ausH = std::max (ausH, std::abs (v)); spA[k] = std::max (spA[k], std::abs (v)); c[k][an + i] = (T) v; }
        // picture
        auto& q = sammel; q.ein = std::max (q.ein, std::max (einH, einH2)); q.aus = std::max (q.aus, ausH); q.gr = std::min (q.gr, (double) kette.grGesamt.load (std::memory_order_relaxed)); for (int m = 0; m < module; ++m) if ((int) w.m[(size_t) m].f[rArt] == artKompressor) q.m[m] = std::min (q.m[m], (double) kette.modulKern[m].anzeige.gr.load (std::memory_order_relaxed)); else if ((int) w.m[(size_t) m].f[rArt] == artStimme) q.m[m] = std::min (q.m[m], (double) std::min (kette.stimmKern[m].gr.load (std::memory_order_relaxed), kette.stimmKern[m].plosiv.load (std::memory_order_relaxed))); else if ((int) w.m[(size_t) m].f[rArt] == artFaerbung) q.m[m] = std::min (q.m[m], (double) kette.farbKern[m].gr.load (std::memory_order_relaxed));
        q.n += l;
        if (q.n >= spaltenLaenge)
        {
            const auto nr = spalte.load (std::memory_order_relaxed);
            if (auto* bild = verlaufBild.load()) { auto& v = bild[nr % spalten]; v.ein.store ((float) inDb (q.ein)); v.aus.store ((float) inDb (q.aus)); v.gr.store ((float) q.gr); v.sek.store (takt.laeuft ? (float) ((double) (pos + an) / fs) : -1.0f); for (int m = 0; m < module; ++m) v.m[m].store ((float) q.m[m]); }
            spalte.store (nr + 1, std::memory_order_release);
            if (takt.laeuft && pos >= 0) { const int sn = (int) std::min<std::int64_t> ((pos + an) * 10 / (std::int64_t) fs, songSpalten - 1); if (sn != songNr) { songNr = sn; songEin = 0; songGr = 0; } songEin = std::max (songEin, q.ein); songGr = std::min (songGr, q.gr); song[(size_t) sn].ein.store ((float) inDb (songEin)); song[(size_t) sn].gr.store ((float) songGr); }
            q = {};
        }
        an += l;
    }
    for (auto e = ereignis; e != midi.end(); ++e) { const auto m = (*e).getMessage(); if (m.isNoteOn()) { ++notenZahl[m.getNoteNumber()]; notenStaerke[m.getNoteNumber()] = m.getFloatVelocity(); } }
    punkte.clear();
    for (int k = 0; k < 2; ++k) { spitzeEin[k].store (std::max (spitzeEin[k].load(), (float) inDb (spE[k]))); spitzeAus[k].store (std::max (spitzeAus[k].load(), (float) inDb (spA[kan > 1 ? k : 0]))); }
    for (int k = kan; k < getMainBusNumOutputChannels(); ++k) b.clear (k, 0, n);
}

void Prozessor::vergleicheKarte (const Gelerntes& l) noexcept
{
    const int ms = lern->schreiber.jetztMs() - 1; if (ms == vgl.ms || ms < 0) return; if (vgl.ms >= 0 && (ms < vgl.ms || ms > vgl.ms + 5)) { vgl.live = vgl.karte = 0; } vgl.ms = ms;      // about once per ms
    if (ms >= l.ms || l.pegel[(size_t) ms] == ungehoert) { vgl.stimmt = false; karteStimmt.store (false, std::memory_order_relaxed); vgl.gut = 0; return; }
    constexpr double c = 0.02; const auto e = [] (double db) { return std::exp (2 * db * nep); }; vgl.live += c * (e (lern->schreiber.jetzt()) - vgl.live); vgl.karte += c * (e (l.pegel[(size_t) ms] * 0.01) - vgl.karte);
    const double grenze = l.betrieb == bGemischt ? 6 : 1.5, db = 10 * std::log10 ((vgl.live + 1e-7) / (vgl.karte + 1e-7)); vgl.db += 0.02 * (db - vgl.db);        // -70 dB counts as silence
    if (std::abs (db) > grenze) { ++vgl.schlecht; vgl.gut = 0; } else { ++vgl.gut; vgl.schlecht = 0; } if (vgl.schlecht > 40) vgl.stimmt = false; else if (! vgl.stimmt && vgl.gut > 400) vgl.stimmt = true;
    karteStimmt.store (vgl.stimmt, std::memory_order_relaxed);
}

// ---------------------------------------------------------------- learned song, message thread
KettenWerte Prozessor::kettenWerte() const
{
    KettenWerte k; for (int i = 0; i < ersterModul; ++i) if (globalBenutzt (i)) k.g[(size_t) i] = globalSkala (i).wert (regler[(size_t) i]->getValue());
    for (int m = 0; m < module; ++m) { k.m[(size_t) m] = modulWerte (m); k.ordnung[(size_t) m] = ordnung[(size_t) m].load(); } for (int i = 0; i < wege; ++i) k.weg[(size_t) i] = weg[(size_t) i].load(); k.polaritaet[0] = polLinks.load(); k.polaritaet[1] = polRechts.load(); return k;
}
void Prozessor::liesLevel() const
{
    const std::scoped_lock l (levelSchloss); const auto j = juce::Time::getMillisecondCounter(); if (levelGelesen != 0 && j - levelGelesen < 3000) return; levelGelesen = juce::jmax (1u, j); levelErlaubt = 0; if (platz < 0) return;
    const auto uid = Verzeichnis::kopf().plaetze[platz].kanalUid.lies(); if (uid.isNotEmpty()) for (auto& d : Spurdaten::alle()) if (d.kanalUid == uid) { levelInstrument = d.instrument; levelErlaubt = d.erlaubt; }
}
int Prozessor::klangartJetzt() const { if (const int k = klangart.load(); k >= 0) return juce::jmin (k, (int) klangarten().size() - 1); liesLevel(); const std::scoped_lock l (levelSchloss); return klangartFuer (levelInstrument); }
double Prozessor::fensterJetzt (bool& aus) const { aus = false; if (const double f1 = eigenesFenster.load(); f1 > 0) return f1; liesLevel(); { const std::scoped_lock l (levelSchloss); if (levelErlaubt > 0.5) { aus = true; return levelErlaubt; } } return klangarten()[(size_t) klangartJetzt()].fenster; }
Lernwerk::Quelle Prozessor::lernQuelle() const
{
    Lernwerk::Quelle q; q.werte = kettenWerte(); q.tempo = std::round (tempo.load() * 100) / 100; q.instanzId = instanzId; if (platz >= 0) q.kanalUid = Verzeichnis::kopf().plaetze[platz].kanalUid.lies(); bool l = false; q.umstand.fenster = fensterJetzt (l); q.umstand.budget = g (gBudget); q.umstand.tempo = q.tempo; q.umstand.gemisch = klangarten()[(size_t) klangartJetzt()].gemisch; return q;
}
void Prozessor::passeSchwelleAn (int m) { if (f (m, rRatio) > 0 || f (m, rThreshold) < 0) return; bool l = false; const double p1 = arbeitspegel (l); setzeRegler (modulRegler (m, rThreshold), std::round (p1)); }

// ---------------------------------------------------------------- values
void Prozessor::setzeZ (int m, int z, double v)
{
    if (const int fr = freiFuer (m, z); fr >= 0) { const auto& s = zusatzSkala (z); v = s.wert ((float) s.norm (v)); setzeRegler (ersterFreier + fr, v); }     // exactly what the automation place can hold
    zusatz_[(size_t) m][(size_t) z].store (v); geaendert();
}
void Prozessor::setzeRegler (int i, double v) { auto* r = regler[(size_t) i]; if (auto* s = r->skala()) { const auto n = (float) s->norm (v); if (n != r->getValue()) r->setValueNotifyingHost (n); } }
ModulWerte Prozessor::modulWerte (int m) const
{
    const int a = skalenArt (m); ModulWerte w1 (a); for (int k = 0; k < festeJeModul; ++k) if (festBenutzt (a, k)) w1.f[(size_t) k] = f (m, k);
    for (int i = 0; i < zEnde; ++i) w1.z[(size_t) i] = z (m, i); return w1;
}
void Prozessor::waehleVerhalten (int m, int v)
{
    if ((int) f (m, rVerhalten) == vEigen && v != vEigen) { setzeRegler (modulRegler (m, rErkennung), 0); setzeRegler (modulRegler (m, rHoerpunkt), -1); }
    setzeRegler (modulRegler (m, rVerhalten), v);
}
void Prozessor::oeffneVerhalten (int m)
{
    auto w1 = modulWerte (m); const int v = (int) w1.f[rVerhalten]; if (v == vEigen) return;
    verhaltenEinsetzen (v, w1); for (int i = 0; i < zEq; ++i) if (gehoertZumVerhalten (i)) setzeZ (m, i, w1.z[(size_t) i]);
    setzeRegler (modulRegler (m, rErkennung), w1.f[rErkennung]); setzeRegler (modulRegler (m, rHoerpunkt), w1.f[rHoerpunkt]); setzeRegler (modulRegler (m, rVerhalten), vEigen);
}
std::vector<int> Prozessor::reihe() const { std::vector<int> r; for (auto& o : ordnung) if (art (o.load()) != artLeer) r.push_back (o.load()); return r; }
int Prozessor::neuesModul (int welche)
{
    for (int m = 0; m < module; ++m)
        if (art (m) == artLeer)
        {
            const ModulWerte s (welche); for (int i = 0; i < zEnde; ++i) setzeZ (m, i, s.z[(size_t) i]);
            // to the end of the row
            std::vector<int> o; for (auto& x : ordnung) if (x.load() != m) o.push_back (x.load()); size_t hinter = 0; for (size_t i = 0; i < o.size(); ++i) if (art (o[i]) != artLeer) hinter = i + 1; o.insert (o.begin() + (std::ptrdiff_t) hinter, m);
            for (int i = 0; i < module; ++i) ordnung[(size_t) i].store (o[(size_t) i]);
            for (int k = rMix; k < festeJeModul; ++k) if (auto* r = regler[(size_t) modulRegler (m, k)]; ! festBenutzt (welche, k) && festBenutzt (artKompressor, k)) { const auto n0 = (float) festeSkala (artKompressor, k).norm (festeSkala (artKompressor, k).start); if (n0 != r->getValue()) r->setValueNotifyingHost (n0); }      // nothing of the module that was here before
            setzeRegler (modulRegler (m, rArt), welche); for (int k = 0; k < festeJeModul; ++k) if (k != rArt && festBenutzt (welche, k)) setzeRegler (modulRegler (m, k), festeSkala (welche, k).start);
            geaendert(); updateHostDisplay (ChangeDetails().withParameterInfoChanged (true)); return m;
        }
    return -1;
}
void Prozessor::loescheModul (int m)
{
    if (makeup == m) beendeMakeup (false);
    for (int i = 0; i < frei; ++i) if (freiZiel (i) >= 0 && freiZiel (i) / 256 == m) loeseFrei (i);
    for (int k = 0; k < module; ++k) if ((int) z (k, zQuelle) == qModul + m) setzeZ (k, zQuelle, qEigen);
    regler[(size_t) modulRegler (m, rArt)]->setValueNotifyingHost (0); geaendert(); updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
}
void Prozessor::verdoppleModul (int m)
{
    const auto w1 = modulWerte (m); const int a = skalenArt (m), neu = neuesModul (a); if (neu < 0) return;
    setzeRegler (modulRegler (neu, rAn), w1.f[rAn]); for (int k = rMix; k < festeJeModul; ++k) if (festBenutzt (a, k)) setzeRegler (modulRegler (neu, k), w1.f[(size_t) k]);
    for (int i = 0; i < zEnde; ++i) setzeZ (neu, i, w1.z[(size_t) i]);
    const auto r = reihe(); verschiebe (neu, (int) (std::find (r.begin(), r.end(), m) - r.begin()) + 1);
}
void Prozessor::verschiebe (int m, int vor)
{
    auto r = reihe(); const int alt = (int) (std::find (r.begin(), r.end(), m) - r.begin()); if (alt >= (int) r.size()) return;
    r.erase (r.begin() + alt); if (vor > alt) --vor; r.insert (r.begin() + std::clamp (vor, 0, (int) r.size()), m);
    std::vector<int> o = r; for (int i = 0; i < module; ++i) if (std::find (o.begin(), o.end(), i) == o.end()) o.push_back (i);
    for (int i = 0; i < module; ++i) ordnung[(size_t) i].store (o[(size_t) i]); geaendert();
}
int Prozessor::freiFuer (int m, int z) const { for (int i = 0; i < frei; ++i) if (freie[(size_t) i].load() == m * 256 + z) return i; return -1; }
int Prozessor::belegeFrei (int m, int z1)
{
    if (const int da = freiFuer (m, z1); da >= 0) return da;
    if (gehoertZumVerhalten (z1)) oeffneVerhalten (m);                             // otherwise the behaviour would overrule the automation
    for (int i = 0; i < frei; ++i) if (freie[(size_t) i].load() < 0) { const double v = z (m, z1); regler[(size_t) (ersterFreier + i)]->setValue ((float) zusatzSkala (z1).norm (v)); freie[(size_t) i].store (m * 256 + z1); setzeRegler (ersterFreier + i, v); geaendert(); updateHostDisplay (ChangeDetails().withParameterInfoChanged (true)); return i; }
    return -1;
}
void Prozessor::loeseFrei (int i) { freie[(size_t) i].store (-1); geaendert(); updateHostDisplay (ChangeDetails().withParameterInfoChanged (true)); }

// ---------------------------------------------------------------- memory
Prozessor::Stand Prozessor::jetzt() const
{
    Stand s; for (int i = 0; i < anzeigeGr; ++i) s.n[(size_t) i] = regler[(size_t) i]->getValue();
    for (int m = 0; m < module; ++m) { for (int i = 0; i < zEnde; ++i) s.z[(size_t) m][(size_t) i] = z (m, i); s.ordnung[(size_t) m] = ordnung[(size_t) m].load(); }
    for (int i = 0; i < wege; ++i) s.weg[(size_t) i] = weg[(size_t) i].load(); for (int i = 0; i < frei; ++i) s.frei[(size_t) i] = freie[(size_t) i].load();
    s.pol[0] = polLinks.load(); s.pol[1] = polRechts.load(); s.exportQ = exportQualitaet.load(); return s;
}
Prozessor::Stand Prozessor::start()
{
    Stand s; const ModulWerte w1;
    for (int i = 0; i < ersterModul; ++i) if (globalBenutzt (i)) s.n[(size_t) i] = (float) globalSkala (i).norm (globalSkala (i).start);
    for (int m = 0; m < module; ++m)
    {
        for (int k = 0; k < festeJeModul; ++k) if (festBenutzt (artKompressor, k)) { const auto& q = festeSkala (artKompressor, k); s.n[(size_t) modulRegler (m, k)] = (float) q.norm (k == rArt ? (m == 0 ? artKompressor : artLeer) : q.start); }
        for (int i = 0; i < zEnde; ++i) s.z[(size_t) m][(size_t) i] = w1.z[(size_t) i];
        s.ordnung[(size_t) m] = m;
    }
    s.weg.fill (-6); s.frei.fill (-1); return s;
}
bool Prozessor::quelleErreichbar (int m) const
{
    const int q = (int) z (m, zQuelle) - qModul; if (q < 0 || q >= module) return true; if (q == m || art (q) == artLeer) return false;
    const int wq = (int) z (q, zWeg), wm = (int) z (m, zWeg); if (wq != wm) return wm == 0 || (wq != 0 && wq < wm);       // parallel ways come first, in their order
    for (int o : reihe()) { if (o == q) return true; if (o == m) return false; } return false;
}
void Prozessor::lade (const Stand& neu, bool globales)
{
    auto s = neu;
    if (! globales)                              // a preset keeps the automation places of this instance
        for (int i = 0; i < frei; ++i) { const int x = freie[(size_t) i].load(); s.frei[(size_t) i] = x; s.n[(size_t) (ersterFreier + i)] = x >= 0 ? (float) zusatzSkala (x % 256).norm (s.z[(size_t) (x / 256)][(size_t) (x % 256)]) : 0.0f; }
    if (makeup >= 0) beendeMakeup (false);
    for (int i = 0; i < frei; ++i) freie[(size_t) i].store (s.frei[(size_t) i]);
    for (int m = 0; m < module; ++m) { for (int i = 0; i < zEnde; ++i) zusatz_[(size_t) m][(size_t) i].store (s.z[(size_t) m][(size_t) i]); ordnung[(size_t) m].store (s.ordnung[(size_t) m]); }
    for (int i = 0; i < wege; ++i) weg[(size_t) i].store (s.weg[(size_t) i]);
    if (globales) { polLinks = s.pol[0]; polRechts = s.pol[1]; exportQualitaet = s.exportQ; }
    for (int i = globales ? 0 : ersterModul; i < anzeigeGr; ++i) if (s.n[(size_t) i] != regler[(size_t) i]->getValue()) regler[(size_t) i]->setValueNotifyingHost (s.n[(size_t) i]);
    geaendert(); updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
}
juce::String Prozessor::alsText (const Stand& s)
{
    const auto n = start(); juce::XmlElement x ("Dynamik"); x.setAttribute ("fassung", 1);
    juce::String o, wg, fr; for (int v : s.ordnung) o << v << " "; for (double v : s.weg) wg << v << " "; for (int v : s.frei) fr << v << " ";
    x.setAttribute ("ordnung", o.trim()); x.setAttribute ("wege", wg.trim()); x.setAttribute ("frei", fr.trim()); x.setAttribute ("pol", (s.pol[0] ? 1 : 0) + (s.pol[1] ? 2 : 0)); x.setAttribute ("export", s.exportQ);
    // only what differs from the start values; numbers of extra values are fixed (docs/DYNAMIK-REGLER.md)
    for (int i = 0; i < anzeigeGr; ++i) if (s.n[(size_t) i] != n.n[(size_t) i]) x.setAttribute (reglerKennung (i), juce::String ((double) s.n[(size_t) i], 9));
    for (int m = 0; m < module; ++m) for (int i = 0; i < zEnde; ++i) if (s.z[(size_t) m][(size_t) i] != n.z[(size_t) m][(size_t) i]) x.setAttribute ("m" + juce::String (m + 1).paddedLeft ('0', 2) + ".z" + juce::String (i), juce::String (s.z[(size_t) m][(size_t) i], 12));
    return x.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
}
bool Prozessor::ausText (const juce::String& t, Stand& s)
{
    const auto x = juce::parseXML (t); if (x == nullptr || ! x->hasTagName ("Dynamik")) return false;
    s = start(); const auto teile = [&] (const char* a) { return juce::StringArray::fromTokens (x->getStringAttribute (a), " ", ""); };
    if (const auto o = teile ("ordnung"); o.size() == module) { std::array<int, module> neu {}; bool da[module] {}, gut = true; for (int i = 0; i < module; ++i) { const int v = o[i].getIntValue(); if (v < 0 || v >= module || da[v]) { gut = false; break; } da[v] = true; neu[(size_t) i] = v; } if (gut) s.ordnung = neu; }
    if (const auto o = teile ("wege"); o.size() == wege) for (int i = 0; i < wege; ++i) s.weg[(size_t) i] = juce::jlimit (-60.0, 12.0, o[i].getDoubleValue());
    if (const auto o = teile ("frei"); o.size() == frei) for (int i = 0; i < frei; ++i) { const int v = o[i].getIntValue(); s.frei[(size_t) i] = v >= 0 && v / 256 < module && v % 256 < zEnde ? v : -1; }
    s.pol[0] = (x->getIntAttribute ("pol") & 1) != 0; s.pol[1] = (x->getIntAttribute ("pol") & 2) != 0; s.exportQ = juce::jlimit (0, 6, x->getIntAttribute ("export"));
    const auto zahl = [&] (const juce::String& id, double alt) { const double v = x->getDoubleAttribute (id, alt); return std::isfinite (v) ? v : alt; };
    for (int i = 0; i < anzeigeGr; ++i) if (const auto id = reglerKennung (i); x->hasAttribute (id)) s.n[(size_t) i] = juce::jlimit (0.0f, 1.0f, (float) zahl (id, s.n[(size_t) i]));
    for (int m = 0; m < module; ++m) for (int i = 0; i < zEnde; ++i) if (const auto id = "m" + juce::String (m + 1).paddedLeft ('0', 2) + ".z" + juce::String (i); x->hasAttribute (id)) { const auto& q = zusatzSkala (i); const double v = zahl (id, q.start); s.z[(size_t) m][(size_t) i] = q.form == Skala::ratio ? juce::jlimit (0.0, 4.4, v) : q.form == Skala::wahl ? juce::jlimit (0.0, q.anzahl() - 1.0, std::round (v)) : q.form == Skala::logNull && v <= 0 ? 0 : juce::jlimit (q.lo, q.hi, v); }
    return true;
}
void Prozessor::merkeStand()
{
    const auto s = jetzt(); if (stelle >= 0 && verlauf[(size_t) stelle] == s) return;
    verlauf.resize ((size_t) (stelle + 1)); verlauf.push_back (s); if (verlauf.size() > 100) verlauf.erase (verlauf.begin()); stelle = (int) verlauf.size() - 1;
}
void Prozessor::zurueck() { merkeStand(); if (kannZurueck()) lade (verlauf[(size_t) --stelle]); }
void Prozessor::vor() { if (kannVor()) lade (verlauf[(size_t) ++stelle]); }
void Prozessor::wechsleAB() { merkeStand(); const auto j = jetzt(); if (anderer) lade (*anderer); anderer = j; ab ^= 1; merkeStand(); }
void Prozessor::kopiereAB() { anderer = jetzt(); }

static constexpr int karteMarke = 0x4b444e53;   // "SNDK"
void Prozessor::getStateInformation (juce::MemoryBlock& b)
{
    juce::XmlElement x ("SpatzelinoDynamik"); x.setAttribute ("fassung", 1); x.setAttribute ("klangversion", klangversion); x.setAttribute ("projektId", projektId); x.setAttribute ("instanzId", instanzId);
    x.setAttribute ("fenster", (double) fensterMass.load()); x.setAttribute ("ansicht", ansicht.load()); x.setAttribute ("kompakt", kompakt.load()); x.setAttribute ("einsingen", einsingen.load()); x.setAttribute ("ton", tiefsterTon.load()); x.setAttribute ("ab", ab);
    juce::String cc; for (int i = 0; i < 128; ++i) if (ccZiel[(size_t) i].load() >= 0) cc << i << ":" << ccZiel[(size_t) i].load() << " "; x.setAttribute ("cc", cc.trim());
    x.createNewChildElement ("Jetzt")->addTextElement (alsText (jetzt())); if (anderer) x.createNewChildElement ("Anderer")->addTextElement (alsText (*anderer));
    x.setAttribute ("klangart", klangart.load()); x.setAttribute ("tempo", tempo.load()); x.setAttribute ("eigenesFenster", eigenesFenster.load()); juce::String gw; for (int i : gewollteWarnungen) gw << i << " "; x.setAttribute ("gewollt", gw.trim());
    copyXmlToBinary (x, b);
    // the map behind it: older versions simply do not read it
    if (const auto k = lern->gepackt(); k.getSize() > 0) { b.append (k.getData(), k.getSize()); juce::MemoryOutputStream o; o.writeInt ((int) k.getSize()); o.writeInt (karteMarke); b.append (o.getData(), o.getDataSize()); }
}
void Prozessor::setStateInformation (const void* d, int n)
{
    const auto x = getXmlFromBinary (d, n); if (x == nullptr || ! x->hasTagName ("SpatzelinoDynamik")) return;
    projektId = x->getStringAttribute ("projektId", projektId).substring (0, 39); const auto alteId = instanzId; instanzId = x->getStringAttribute ("instanzId", instanzId).substring (0, 39); const bool gleicheInstanz = alteId == instanzId; tempo = juce::jlimit (20.0, 400.0, x->getDoubleAttribute ("tempo", 120));
    if (platz >= 0) for (int i = 0; i < Verzeichnis::maxPlaetze; ++i) { auto& q = Verzeichnis::kopf().plaetze[i]; if (i != platz && q.besitzer.load() != 0 && q.prozess.load() == Verzeichnis::eigenerProzess() && Verzeichnis::lebt (q) && q.instanzId.lies() == instanzId) { instanzId = juce::Uuid().toString(); break; } }      // copied track
    fensterMass = juce::jlimit (0.5f, 3.0f, (float) x->getDoubleAttribute ("fenster", 1)); ansicht = juce::jlimit (0, 4, x->getIntAttribute ("ansicht")); kompakt = x->getBoolAttribute ("kompakt"); einsingen = x->getBoolAttribute ("einsingen"); tiefsterTon = juce::jlimit (0.0, 2000.0, x->getDoubleAttribute ("ton")); ab = x->getIntAttribute ("ab") & 1;
    for (auto& c : ccZiel) c = -1; for (auto& t : juce::StringArray::fromTokens (x->getStringAttribute ("cc"), " ", "")) { const int c = t.upToFirstOccurrenceOf (":", false, false).getIntValue(), z1 = t.fromFirstOccurrenceOf (":", false, false).getIntValue(); if (t.contains (":") && c >= 0 && c < 128 && z1 >= 0 && z1 < anzeigeGr) ccZiel[(size_t) c] = z1; }
    Stand s; if (auto* e = x->getChildByName ("Jetzt"); e != nullptr && ausText (e->getAllSubText(), s)) lade (s);
    anderer.reset(); if (auto* e = x->getChildByName ("Anderer"); e != nullptr && ausText (e->getAllSubText(), s)) anderer = s;
    klangart = juce::jlimit (-1, (int) klangarten().size() - 1, x->getIntAttribute ("klangart", -1)); eigenesFenster = juce::jlimit (0.0, 24.0, x->getDoubleAttribute ("eigenesFenster")); gewollteWarnungen.clear(); for (auto& t : juce::StringArray::fromTokens (x->getStringAttribute ("gewollt"), " ", "")) if (t.isNotEmpty()) gewollteWarnungen.insert (t.getIntValue());
    { const auto* c = static_cast<const char*> (d); int laenge = 0; if (n > 16 && (int) juce::ByteOrder::littleEndianInt (c + n - 4) == karteMarke) { laenge = (int) juce::ByteOrder::littleEndianInt (c + n - 8); if (laenge > 0 && laenge <= n - 16 && (! lern->hatKarte() || gleicheInstanz)) lern->lade (c + n - 8 - laenge, (size_t) laenge); } }       // a preset of another track must not replace what this one has learned
    verlauf.clear(); stelle = -1; merkeStand(); pruefeBau();
    if (platz >= 0) { auto& p = Verzeichnis::kopf().plaetze[platz]; p.ausProjektGeladen.store (1); p.projektId.schreibe (projektId.toRawUTF8()); p.instanzId.schreibe (instanzId.toRawUTF8()); }
}

// ---------------------------------------------------------------- the rest
void Prozessor::starteMakeup (int m)
{
    const juce::ScopedLock sl (getCallbackLock()); kette.lautModul.neu(); makeup = m; makeupDb = 0; kette.misst.store (m);
}
void Prozessor::beendeMakeup (bool nehmen)
{
    if (makeup < 0) return; double db = 0; bool genug;
    { const juce::ScopedLock sl (getCallbackLock()); kette.misst.store (-1); genug = kette.lautModul.genug(); db = -kette.lautModul.unterschied(); }
    if (nehmen && genug) setzeRegler (modulRegler (makeup, rMakeup), std::round (db * 10) / 10);
    makeup = -1;
}
juce::String Prozessor::feinText() const
{
    const auto t = [] (int s) { return s == 0 ? juce::String ("aus") : juce::String (1 << s) + "-fach"; }; const int wahl = (int) g (gOversampling), e = exportQualitaet.load();
    return t (stufen (wahl, false)) + ", im Export " + t (stufen (e == 0 ? wahl : e, true));
}
juce::String Prozessor::spurname() const { return platz >= 0 ? Verzeichnis::kopf().plaetze[platz].kanalName.lies() : juce::String(); }
double Prozessor::arbeitspegel (bool& ausLevel) const
{
    ausLevel = false; if (platz < 0) return -18; auto& k = Verzeichnis::kopf(); const auto h = k.plaetze[platz].kanalHash.load();
    if (h != 0) for (auto& p : k.plaetze) if (p.art.load() == Verzeichnis::artLevel && p.kanalHash.load() == h && p.prozess.load() == Verzeichnis::eigenerProzess() && Verzeichnis::lebt (p) && p.werte[Verzeichnis::levelStatus].load() >= 3) { ausLevel = true; return p.werte[Verzeichnis::levelZiel].load(); }
    return -18;
}
double Prozessor::tonFuerBass (juce::String& woher) const
{
    if (const double t = tiefsterTon.load(); t > 0) { woher = "eingetippt"; return t; }
    if (platz >= 0) { const auto uid = Verzeichnis::kopf().plaetze[platz].kanalUid.lies(); if (uid.isNotEmpty()) for (auto& d : Spurdaten::alle()) if (d.kanalUid == uid && d.tiefsterTon > 0) { woher = "aus Level"; return d.tiefsterTon; } }
    woher = "Annahme: E der Bassgitarre"; return 41.2;
}
void Prozessor::timerCallback()
{
    for (int i = 0; i < 128; ++i) if (const int v = ccWert[(size_t) i].exchange (-1); v >= 0) if (const int z1 = ccZiel[(size_t) i].load(); z1 >= 0) regler[(size_t) z1]->setValueNotifyingHost ((float) v / 127.0f);
    // values that live on a free place follow the automation, everything else follows the window
    if (laeuft.load()) lern->schreiber.sorge ((int) (sekunde.load() * 1000)); else lern->schreiber.sorge (juce::jmax (0, (int) (sekunde.load() * 1000)));
    if (++uhr % 4 != 0) return;
    { bool regelt = false; for (int m : reihe()) regelt |= art (m) == artStimme || art (m) == artFaerbung || f (m, rRatio) > 0; lern->takt (laeuft.load(), isNonRealtime(), regelt || fensterOffen.load() || (int) g (gBetrieb) != bLive); }
    // the latency changes only while the song stands still; otherwise Cubase would drop out in the middle
    if (! laeuft.load() && ! isNonRealtime()) pruefeBau();
    if (makeup >= 0) { const juce::ScopedTryLock sl (getCallbackLock()); if (sl.isLocked() && kette.lautModul.genug()) makeupDb = -kette.lautModul.unterschied(); }
    if (fensterOffen.load() != kette.lautMessen.load()) { const juce::ScopedLock sl (getCallbackLock()); kette.lautGesamt.neu(); kette.lautMessen = fensterOffen.load(); if (! fensterOffen.load()) { kette.setzeHoeren (Kette::normal, 0); kette.lupe = false; } }
    if (kette.lautMessen.load()) { const juce::ScopedTryLock sl (getCallbackLock()); if (sl.isLocked() && kette.lautGesamt.genug()) kette.ausgleich.store ((float) kette.lautGesamt.unterschied (100)); }
    if (isNonRealtime()) { kette.setzeHoeren (Kette::normal, 0); kette.lupe = false; }
    const float gr = kette.grGesamt.load(); regler[anzeigeGr]->setValue (juce::jlimit (0.0f, 1.0f, 1 + gr / 60));
    if (platz >= 0) { auto& p = Verzeichnis::kopf().plaetze[platz]; p.herzschlag.store (juce::Time::getMillisecondCounter()); p.werte[Verzeichnis::dynGr].store (gr); p.werte[Verzeichnis::dynModule].store ((double) reihe().size()); }
}
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Dynamik::Prozessor(); }
