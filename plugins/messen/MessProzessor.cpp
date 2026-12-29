#include <random>
#include "MessProzessor.h"
#include "MessFenster.h"
#include "AacProbe.h"
#include "Sammlung.h"
#define U8(x) juce::String::fromUTF8 (x)
using namespace Mess;

//== one worker for all instances ==============================================
namespace
{
struct Liste
{
    juce::CriticalSection schloss; std::vector<MessProzessor*> l;
    static Liste& hol() { static Liste x; return x; }
};
struct Arbeiter : juce::Thread
{
    Arbeiter() : Thread ("Spatzelino Messen") { startThread (Priority::normal); }
    ~Arbeiter() override { stopThread (2000); }
    void run() override
    {
        while (! threadShouldExit())
        {
            { const juce::ScopedLock sl (schloss); for (auto* p : l) p->holeAb(); }
            wait (8);
        }
    }
    void melde (MessProzessor* p, bool an) { const juce::ScopedLock sl (schloss); if (an) l.push_back (p); else std::erase (l, p); }
    juce::CriticalSection schloss; std::vector<MessProzessor*> l;
};
juce::CriticalSection arbeiterSchloss; std::unique_ptr<Arbeiter> arbeiter; int arbeiterZahl = 0;
void meldeAn (MessProzessor* p) { const juce::ScopedLock sl (arbeiterSchloss); if (arbeiterZahl++ == 0) arbeiter = std::make_unique<Arbeiter>(); arbeiter->melde (p, true); }
void meldeAb (MessProzessor* p) { std::unique_ptr<Arbeiter> weg; { const juce::ScopedLock sl (arbeiterSchloss); arbeiter->melde (p, false); if (--arbeiterZahl == 0) weg = std::move (arbeiter); } }
}

MessProzessor::MessProzessor() : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo()))
{
    ring = std::make_unique<Stueck[]> (ringGroesse);
    for (auto& s : sendung) { s = std::make_unique<std::atomic<float>[]> (sendLaenge); for (int i = 0; i < sendLaenge; ++i) s[(size_t) i].store (0, std::memory_order_relaxed); }
    platz = Verzeichnis::belege (besitzer);
    if (platz >= 0) { auto& p = Verzeichnis::kopf().plaetze[platz]; p.art.store (Verzeichnis::artMessen); p.projektId.schreibe (projektId.toRawUTF8()); p.instanzId.schreibe (instanzId.toRawUTF8()); }
    hostDaten.setzePlatz (platz);
    { auto& l = Liste::hol(); const juce::ScopedLock sl (l.schloss); l.l.push_back (this); }
    meldeAn (this); uebernimm(); startTimer (100);
}
MessProzessor::~MessProzessor()
{
    stopTimer();
    { auto& l = Liste::hol(); const juce::ScopedLock sl (l.schloss); std::erase (l.l, this); for (auto* q : l.l) if (q->vorherQuelle.load() == this) q->loeseVorher(); }
    loeseVorher(); meldeAb (this);
    if (aufgaben != nullptr) aufgaben->removeAllJobs (true, 20000);
    hostDaten.setzePlatz (-1); Verzeichnis::gibFrei (platz, besitzer);
}
juce::ThreadPool& MessProzessor::pool() { if (aufgaben == nullptr) aufgaben = std::make_unique<juce::ThreadPool> (1); return *aufgaben; }
std::vector<MessProzessor*> MessProzessor::alle()
{
    std::vector<MessProzessor*> l; { auto& q = Liste::hol(); const juce::ScopedLock sl (q.schloss); l = q.l; }
    std::stable_sort (l.begin(), l.end(), [] (auto* a, auto* b) { return a->kanalNr() < b->kanalNr(); }); return l;
}
juce::String MessProzessor::spurname() const
{
    if (platz >= 0) if (const auto n = Verzeichnis::kopf().plaetze[platz].kanalName.lies(); n.isNotEmpty()) return n;
    return einst.getProperty ("name", "Ohne Namen").toString();
}
juce::Colour MessProzessor::farbe() const
{
    const auto c = platz >= 0 ? Verzeichnis::kopf().plaetze[platz].farbe.load() : 0u;
    if (c != 0) { auto f = juce::Colour (c).withAlpha (1.0f); if (f.getSaturation() > 0.15f) return f.withBrightness (juce::jmax (0.75f, f.getBrightness())); }
    return Look::groupPalette ((int) (Verzeichnis::hash (instanzId) % 16));
}
juce::int64 MessProzessor::kanalNr() const { return platz >= 0 ? Verzeichnis::kopf().plaetze[platz].kanalIndex.load() : 0; }

bool MessProzessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto a = l.getMainOutputChannelSet(); return a == l.getMainInputChannelSet() && (a == juce::AudioChannelSet::mono() || a == juce::AudioChannelSet::stereo());
}
void MessProzessor::prepareToPlay (double r, int block)
{
    const std::lock_guard sl (leseSchloss); gelesen.store (geschrieben.load()); luecke = true; erwartet = -1;
    if (std::abs (r - rate) > 0.5 || std::abs (kern.rate - r) > 0.5) { rate = r; kern.vorbereiten (r); }
    if (platz >= 0) { auto& p = Verzeichnis::kopf().plaetze[platz]; p.abtastrate.store (juce::roundToInt (r)); p.blockgroesse.store (block); p.bits.store (isUsingDoublePrecision() ? 64 : 32); p.kanaele.store (getMainBusNumInputChannels()); }
}
void MessProzessor::uebernimm()
{
    Vorgabe v; v.stufe = (int) zahl ("aufloesung", 1); v.einzeln = zahl ("einzeln", 0) > 0.5; static const double mi[] = { 0.12, 0.6, 3, 0 }; v.mittelung = mi[juce::jlimit (0, 3, (int) zahl ("mittelung", 1))];
    v.tpGrenze = tpGrenze(); v.beimStartNeu = zahl ("startNeu", 0) > 0.5; v.haelt = zahl ("haelt", 0) > 0.5; v.stimmtonA = kammerton(); kern.setze (v);
}

//== audio =====================================================================
template <typename T> void MessProzessor::verarbeite (juce::AudioBuffer<T>& b, bool umgangen)
{
    const juce::ScopedNoDenormals nd;
    const int n = b.getNumSamples(), k = juce::jmin (2, b.getNumChannels()); if (n == 0 || k == 0) return;
    std::int64_t pos = 0; bool an = false; double bpm = 0, ppq = -1; int takt = 4, nenner = 4;
    if (auto* ph = getPlayHead()) if (const auto i = ph->getPosition())
    {
        an = i->getIsPlaying(); if (const auto s = i->getTimeInSamples()) pos = *s; else an = false;
        if (const auto s = i->getBpm()) bpm = *s;
        if (const auto s = i->getPpqPosition()) ppq = *s;
        if (const auto s = i->getTimeSignature()) { takt = s->numerator; nenner = s->denominator; }
    }
    if (platz >= 0) Verzeichnis::meldeBlock (platz, pos, an);
    if (an != lief) { lief = an; luecke = true; }
    spielt.store (an, std::memory_order_relaxed);
    if (! an) { pos = frei; ppq = -1; } frei += n;                                                     // stopped: go on counting, so that live input is measured too
    const bool offline = isNonRealtime();

    for (int i = 0; i < n; i += Stueck::maxLaenge)
    {
        auto w = geschrieben.load (std::memory_order_relaxed);
        if (w - gelesen.load (std::memory_order_acquire) >= (std::uint32_t) ringGroesse) { if (offline) holeAb(); else { verloren.fetch_add (juce::jmin (Stueck::maxLaenge, n - i)); luecke = true; continue; } }
        auto& s = ring[(size_t) (w & (ringGroesse - 1))]; s.n = juce::jmin (Stueck::maxLaenge, n - i); s.pos = pos + i; s.laeuft = an; s.anfang = luecke; luecke = false;
        s.bpm = bpm; s.ppq = ppq >= 0 && bpm > 0 ? ppq + i / rate * bpm / 60 : -1; s.takt = takt; s.nenner = nenner;
        for (int c = 0; c < 2; ++c) { const T* x = b.getReadPointer (juce::jmin (c, k - 1)) + i; for (int j = 0; j < s.n; ++j) s.x[c][j] = (float) x[j]; }
        geschrieben.store (w + 1, std::memory_order_release);
    }
    if (offline) holeAb();
    if (zuhoerer.load (std::memory_order_relaxed) > 0)
    {
        for (int c = 0; c < 2; ++c) { const T* x = b.getReadPointer (juce::jmin (c, k - 1)); for (int i = 0; i < n; ++i) sendung[c][(size_t) ((pos + i) & (sendLaenge - 1))].store ((float) x[i], std::memory_order_relaxed); }
        gesendetBis.store (pos + n, std::memory_order_release);
    }
    if (! offline && ! umgangen && (hoeren.load (std::memory_order_relaxed) != normal || anteil > 0)) hoerbar (b, pos);
}

template <typename T> void MessProzessor::hoerbar (juce::AudioBuffer<T>& b, std::int64_t pos)
{
    const int n = b.getNumSamples(), k = juce::jmin (2, b.getNumChannels()), soll = hoeren.load(); const double schritt = 1 / (0.008 * rate);
    if (anteil <= 0) { hoertGerade = soll; tonZeit = 0; for (auto& c : bf) for (auto& f : c) f.leer(); fVon = 0; }
    audioDrin.fetch_add (1); auto* ref = refFuerAudio.load(); const auto* ton = ref != nullptr ? ref->ton.get() : nullptr; auto* vq = vorherQuelle.load();
    if (hoertGerade == bereich && (! juce::exactlyEqual (fVon, bereichVon.load()) || ! juce::exactlyEqual (fBis, bereichBis.load())))
    {
        fVon = bereichVon; fBis = bereichBis; for (auto& c : bf) for (int i = 0; i < 4; ++i) { auto q = i < 2 ? hochpass (fVon, rate) : tiefpass (juce::jmin (fBis, rate * 0.45), rate); q.s1 = c[i].s1; q.s2 = c[i].s2; c[i] = q; }
    }
    if (ton != nullptr)
    {
        if (const double z = springeZu.exchange (-1); z >= 0) refPos = z * rate;
        if (refModus.load() == 2 && lief) refPos = (double) pos + ref->marke * rate; else if (refModus.load() == 1 && lief && ! refLief) refPos = ref->marke * rate;
        refLief = lief;
    }
    const double g = hoerGain.load();
    for (int i = 0; i < n; ++i)
    {
        const bool weiter = hoertGerade == soll && soll != normal; anteil = juce::jlimit (0.0, 1.0, anteil + (weiter ? schritt : -schritt));
        if (anteil <= 0) { if (soll == normal) break; hoertGerade = soll; continue; }
        const double l = (double) b.getSample (0, i), r = (double) b.getSample (k - 1, i); double y[2] { l, r }; fG += 0.002 * (g - fG);
        switch (hoertGerade)
        {
            case mono: y[0] = y[1] = 0.5 * (l + r); break;
            case mitte: y[0] = y[1] = 0.5 * (l + r); break;
            case seite: y[0] = y[1] = 0.5 * (l - r); break;
            case links: y[1] = l; break;
            case rechts: y[0] = r; break;
            case bereich: for (int c = 0; c < 2; ++c) { double v = c == 0 ? l : r; for (auto& f : bf[c]) v = f (v); y[c] = v; } break;
            case referenz:
                y[0] = y[1] = 0;
                if (ton != nullptr && (lief || refModus.load (std::memory_order_relaxed) != 2))
                {
                    const auto p = (std::int64_t) refPos; if (p >= 0 && p < ton->getNumSamples()) for (int c = 0; c < 2; ++c) y[c] = fG * (double) ton->getSample (juce::jmin (c, ton->getNumChannels() - 1), (int) p);
                    refPos += 1; const double ende = ref->schleifeBis > ref->marke + 0.05 ? ref->schleifeBis * rate : ton->getNumSamples(); if (refPos >= ende) refPos = ref->marke * rate;
                }
                break;
            case vorher: if (vq != nullptr) { const auto p = pos + i - vorherVersatz.load (std::memory_order_relaxed); const bool da = p < vq->gesendetBis.load (std::memory_order_acquire) && p >= 0; for (int c = 0; c < 2; ++c) y[c] = da ? fG * (double) vq->sendung[c][(size_t) (p & (sendLaenge - 1))].load (std::memory_order_relaxed) : 0; } break;
            case testton:
            {
                const double a = std::pow (10.0, juce::jmin (-6.0, tonDb.load()) / 20); double v = 0;
                switch (tonArt.load (std::memory_order_relaxed))
                {
                    case sinus: tonPhase += tonHz.load (std::memory_order_relaxed) / rate; tonPhase -= std::floor (tonPhase); v = std::sin (2 * pi * tonPhase); y[0] = y[1] = a * v; break;
                    case sweep: { const double t = std::fmod (tonZeit / rate, 11.0), f = t < 10 ? 20 * std::pow (1000.0, t / 10) : 0; tonPhase += f / rate; tonPhase -= std::floor (tonPhase); y[0] = y[1] = f > 0 ? a * std::sin (2 * pi * tonPhase) * juce::jmin (1.0, t / 0.02, (10 - t) / 0.02) : 0; break; }
                    case weiss: for (auto& q : y) q = a * (2 * zufall.nextDouble() - 1); break;
                    case rosa: for (int c = 0; c < 2; ++c) { auto* z = rosa_[c]; const double w = 2 * zufall.nextDouble() - 1; z[0] = 0.99886 * z[0] + w * 0.0555179; z[1] = 0.99332 * z[1] + w * 0.0750759; z[2] = 0.96900 * z[2] + w * 0.1538520; z[3] = 0.86650 * z[3] + w * 0.3104856; z[4] = 0.55000 * z[4] + w * 0.5329522; z[5] = -0.7616 * z[5] - w * 0.0168980; y[c] = a * 0.11 * (z[0] + z[1] + z[2] + z[3] + z[4] + z[5] + z[6] + w * 0.5362); z[6] = w * 0.115926; } break;
                    default: y[0] = y[1] = tonZeit % (std::int64_t) rate == 0 ? a : 0; break;
                }
                ++tonZeit; break;
            }
            default: break;
        }
        for (int c = 0; c < k; ++c) { const double x = (double) b.getSample (c, i); b.setSample (c, i, (T) (x + anteil * (y[c] - x))); }
    }
    audioDrin.fetch_sub (1);
}

void MessProzessor::holeAb()
{
    const std::lock_guard sl (leseSchloss);
    auto r = gelesen.load (std::memory_order_relaxed);
    while (r != geschrieben.load (std::memory_order_acquire)) { kern.verarbeite (ring[(size_t) (r & (ringGroesse - 1))]); gelesen.store (++r, std::memory_order_release); }
    if (const auto v = verloren.exchange (0); v > 0) { const std::lock_guard k (kern.schloss); kern.verloren += v; }
}

void MessProzessor::timerCallback()
{
    if (platz >= 0 && ++uhr % 5 == 0)
    {
        auto& p = Verzeichnis::kopf().plaetze[platz]; p.herzschlag.store ((std::uint32_t) juce::Time::getMillisecondCounter());
        const std::lock_guard sl (kern.schloss); const auto w = werteAus (kern.strom, kern.strom.size() > 600 ? kern.strom.size() - 600 : 0, kern.strom.size());
        p.werte[Verzeichnis::messKurz].store (kern.s); p.werte[Verzeichnis::messGesamt].store (w.i); p.werte[Verzeichnis::messSpitze].store (w.spitze()); p.werte[Verzeichnis::messKorrelation].store (kern.korr);
    }
    if (refStand != zielStand) { zielStand = refStand; if (! referenzen.empty() && fenster.load() > 0) gibZielWeiter(); }
    if (fenster.load() == 0 && hoeren.load() != normal && hoeren.load() != testton) hoeren = normal;  // nobody sees that something is switched on
    if (audioDrin.load() == 0 && gehalten.size() > 1) { auto* j = refFuerAudio.load(); std::erase_if (gehalten, [j] (auto& q) { return q.get() != j; }); }
}

//== before and after ==========================================================
void MessProzessor::loeseVorher() { if (auto* q = vorherQuelle.exchange (nullptr)) { if (hoeren.load() == vorher) hoeren = normal; q->zuhoerer.fetch_sub (1); } }
void MessProzessor::waehleVorher (MessProzessor* q) { loeseVorher(); if (q != nullptr && q != this) { q->zuhoerer.fetch_add (1); vorherQuelle.store (q); } vorherVersatz = 0; }

void MessProzessor::blindStart (int mit) { blind = { true, 1, 0, juce::Random::getSystemRandom().nextInt (2), mit }; hoeren = blind.was == 1 ? mit : normal; }
void MessProzessor::blindAntwort (int was)
{
    if (! blind.laeuft) return;
    if (was < 0) { blind.laeuft = false; hoeren = normal; return; }
    if (was == blind.was) ++blind.richtig;
    if (blind.runde >= 10) { blind.laeuft = false; hoeren = normal; return; }
    ++blind.runde; blind.was = juce::Random::getSystemRandom().nextInt (2); hoeren = blind.was == 1 ? blind.mit : normal;
}

//== files =====================================================================
static juce::AudioFormatManager& formate() { static juce::AudioFormatManager m; static const bool b = [] { m.registerBasicFormats(); return true; }(); juce::ignoreUnused (b); return m; }
void dateiAngaben (const juce::File&, juce::AudioFormatReader&, MessProzessor::Datei&);       // Analyse.cpp
bool MessProzessor::analysiere (const juce::File& f, Datei& d, bool mitOgg, std::shared_ptr<juce::AudioBuffer<float>>* ton, std::vector<Anschlag>* schlaege)
{
    std::unique_ptr<juce::AudioFormatReader> r (formate().createReaderFor (f)); if (r == nullptr || r->sampleRate < 8000 || r->lengthInSamples < 100 || r->lengthInSamples > (juce::int64) (r->sampleRate * 3 * 3600)) return false;
    d.name = f.getFileNameWithoutExtension(); d.rate = r->sampleRate; d.bits = (int) r->bitsPerSample; d.kanaele = (int) r->numChannels; d.sekunden = (double) r->lengthInSamples / r->sampleRate;
    d.format = r->getFormatName().upToFirstOccurrenceOf (" file", false, true) + ", " + juce::String (r->sampleRate / 1000, 1).replaceCharacter ('.', ',') + " kHz, " + juce::String (d.bits) + (r->usesFloatingPointData ? " Bit float" : " Bit") + (d.kanaele == 1 ? ", Mono" : ", Stereo");
    dateiAngaben (f, *r, d); Messwerk m; m.vorbereiten (r->sampleRate); { Vorgabe v; v.mittelung = 0.05; m.setze (v); } for (auto& q : d.fein) q.assign ((size_t) Datei::feinN * spalten, 0); int scheibe = 0; if (ton != nullptr) *ton = std::make_shared<juce::AudioBuffer<float>> (2, (int) r->lengthInSamples);
    juce::AudioBuffer<float> b (2, 65536); std::int64_t still = 0; bool angefangen = false; std::int64_t letzterTon = 0; double su[2] {};
    const auto fuettere = [] (Messwerk& w, const juce::AudioBuffer<float>& q, std::int64_t pos, int n, int ab = 0) { Stueck s; for (int i = ab; i < ab + n; i += Stueck::maxLaenge) { s.n = juce::jmin (Stueck::maxLaenge, ab + n - i); s.pos = pos + i; s.laeuft = true; for (int c = 0; c < 2; ++c) std::copy_n (q.getReadPointer (c, i), s.n, s.x[c]); w.verarbeite (s); } };
    for (juce::int64 p = 0; p < r->lengthInSamples; p += b.getNumSamples())
    {
        const int n = (int) juce::jmin<juce::int64> (b.getNumSamples(), r->lengthInSamples - p); r->read (&b, 0, n, p, true, true); if (r->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, n);
        for (int ab = 0; ab < n;)       // in slices, so that the spectrogram gets one column per slice
        {
            const auto grenze = (juce::int64) ((double) (scheibe + 1) / Datei::feinN * (double) r->lengthInSamples); const int z = (int) juce::jlimit<juce::int64> (1, n - ab, grenze - (p + ab)); fuettere (m, b, p, z, ab); ab += z;
            if (p + ab >= grenze && scheibe < Datei::feinN) { for (size_t q = 0; q < spalten; ++q) { d.fein[0][(size_t) scheibe * spalten + q] = dbBand (dbE (m.live.ll[q])); d.fein[1][(size_t) scheibe * spalten + q] = dbBand (dbE (m.live.rr[q])); } ++scheibe; }
        }
        if (ton != nullptr) for (int c = 0; c < 2; ++c) (*ton)->copyFrom (c, (int) p, b, c, 0, n);
        for (int i = 0; i < n; ++i) { const float a = b.getSample (0, i), e = b.getSample (1, i); su[0] += a; su[1] += e; if (std::abs (a) + std::abs (e) > 0.0002f) { if (! angefangen) { still = p + i; angefangen = true; } letzterTon = p + i; } }
        if (auto* t = juce::Thread::getCurrentThread(); t != nullptr && t->threadShouldExit()) return false;
    }
    d.stillAnfang = still / d.rate; d.stillEnde = (double) (r->lengthInSamples - letzterTon) / d.rate; for (int c = 0; c < 2; ++c) d.gleichK[c] = su[c] / (double) r->lengthInSamples; d.gleich = std::abs (d.gleichK[0]) > std::abs (d.gleichK[1]) ? d.gleichK[0] : d.gleichK[1];
    d.w = werteAus (m.song, 0, m.song.size()); d.bild = klangbild (m.song, 0, m.song.size()); d.chroma = chroma (m.song, 0, m.song.size()); d.tempo = tempo (m.anschlaege, 0, 1e9); if (schlaege != nullptr) *schlaege = m.anschlaege;
    { std::array<double, spalten> l; const double g = juce::jmax (1e-9, m.summenGewicht); for (size_t i = 0; i < spalten; ++i) l[i] = 0.5 * (m.summe.ll[i] + m.summe.rr[i]) / g; d.inhalt = inhalt (m.song, m.wellen, l, d.rate); for (int i = 0; i < 32; ++i) if (m.bitsBenutzt >> i & 1u) { d.bitsBenutzt = 32 - i; break; } if (m.ueberVoll) d.bitsBenutzt = 32; }
    d.song = std::move (m.song); d.wellen = std::move (m.wellen); d.ereignisse = std::move (m.ereignisse); d.da = true;
    if (mitOgg) oggProbe (f, d);
    return true;
}
void MessProzessor::oggProbe (const juce::File& f, Datei& d)
{
    std::unique_ptr<juce::AudioFormatReader> r (formate().createReaderFor (f)); if (r == nullptr) return; juce::AudioBuffer<float> b (2, 65536);
    const auto fuettere = [] (Messwerk& w, const juce::AudioBuffer<float>& q, std::int64_t pos, int n) { Stueck s; for (int i = 0; i < n; i += Stueck::maxLaenge) { s.n = juce::jmin (Stueck::maxLaenge, n - i); s.pos = pos + i; s.laeuft = true; for (int c = 0; c < 2; ++c) std::copy_n (q.getReadPointer (c, i), s.n, s.x[c]); w.verarbeite (s); } };
    if ((std::abs (d.rate - 44100) < 1 || std::abs (d.rate - 48000) < 1))
    {   // encode for real, decode again and measure the peaks: Spotify uses Ogg Vorbis with about these rates
        juce::OggVorbisAudioFormat ogg;
        for (int kb : { 96, 160, 320 })
        {
            auto tmp = juce::File::createTempFile (".ogg"); std::unique_ptr<juce::OutputStream> o (tmp.createOutputStream()); if (o == nullptr) break; const auto q = ogg.getQualityOptions(); int wahl = 0; for (int i = 0; i < q.size(); ++i) if (std::abs (q[i].getIntValue() - kb) < std::abs (q[wahl].getIntValue() - kb)) wahl = i;
            const auto opt = juce::AudioFormatWriterOptions().withSampleRate (d.rate).withNumChannels (2).withBitsPerSample (16).withQualityOptionIndex (wahl);
            if (auto w = ogg.createWriterFor (o, opt)) { w->writeFromAudioReader (*r, 0, -1); w.reset(); }
            Messwerk n; n.vorbereiten (d.rate); n.nurPegel = true; if (std::unique_ptr<juce::AudioFormatReader> l (formate().createReaderFor (tmp)); l != nullptr) { for (juce::int64 p = 0; p < l->lengthInSamples; p += b.getNumSamples()) { const int z = (int) juce::jmin<juce::int64> (b.getNumSamples(), l->lengthInSamples - p); l->read (&b, 0, z, p, true, true); fuettere (n, b, p, z); } const auto w = werteAus (n.song, 0, n.song.size()); d.ogg.push_back ({ kb, w.spitze(), w.i }); }
            tmp.deleteFile();
        }
        // the same with AAC, the way of YouTube and Apple Music; the encoder of Windows goes up to 192 kbit/s
        for (int kb : { 128, 192 })
        {
            const auto tmp = juce::File::createTempFile (".m4a"); juce::int64 p = 0, q = 0; Messwerk n; n.vorbereiten (d.rate); n.nurPegel = true; juce::AudioBuffer<float> x (2, 16384);
            const bool ok = aacProbe (tmp.getFullPathName().toWideCharPointer(), (int) d.rate, kb,
                [&] (float* o, int hoechstens) { const int z = (int) juce::jmin<juce::int64> (hoechstens, x.getNumSamples(), r->lengthInSamples - p); if (z <= 0) return 0; r->read (&x, 0, z, p, true, true); if (r->numChannels == 1) x.copyFrom (1, 0, x, 0, 0, z); for (int i = 0; i < z; ++i) { o[2 * i] = x.getSample (0, i); o[2 * i + 1] = x.getSample (1, i); } p += z; return z; },
                [&] (const float* i, int z) { for (int a = 0; a < z; a += b.getNumSamples()) { const int m = juce::jmin (b.getNumSamples(), z - a); for (int k = 0; k < m; ++k) { b.setSample (0, k, i[2 * (a + k)]); b.setSample (1, k, i[2 * (a + k) + 1]); } fuettere (n, b, q, m); q += m; } return true; });
            tmp.deleteFile(); if (! ok) break;
            const auto w = werteAus (n.song, 0, n.song.size()); d.ogg.push_back ({ kb, w.spitze(), w.i, true });
        }
    }
}
void MessProzessor::pruefeDatei (const juce::File& f)
{
    datei.reset(); ++refStand; ++laedt; juce::WeakReference<MessProzessor> ich (this);
    pool().addJob ([ich, f]
    {
        const auto gib = [ich, f] (std::shared_ptr<Datei> d, bool ok, bool fertig) { juce::MessageManager::callAsync ([ich, d, ok, fertig, f] { auto* p = ich.get(); if (p == nullptr) return; if (fertig) --p->laedt; if (ok) p->datei = d; p->letzteMeldung = ok ? juce::String() : "Datei nicht lesbar: " + f.getFileName(); ++p->refStand; }); };
        auto d = std::make_shared<Datei>(); const bool ok = analysiere (f, *d, false); gib (d, ok, ! ok); if (! ok) return;
        auto e = std::make_shared<Datei> (*d); oggProbe (f, *e); gib (e, true, true);                 // the values are there at once, the Ogg test follows
    });
}
void MessProzessor::ladeReferenz (const juce::File& f)
{
    ++laedt; juce::WeakReference<MessProzessor> ich (this); const double ziel = rate;
    pool().addJob ([ich, f, ziel]
    {
        Datei d; auto r = std::make_shared<Referenz>(); r->pfad = f.getFullPathName(); std::shared_ptr<juce::AudioBuffer<float>> t; const bool ok = analysiere (f, d, false, &t);
        if (ok)
        {
            r->name = d.name; r->bild = d.bild; r->werte = d.w; r->chroma = d.chroma; r->bpm = d.tempo.bpm; const auto s = verlauf (d.song, 0, d.song.size(), 30); for (size_t i = 0; i < s.size(); i += 10) r->verlauf.push_back (s[i]);
            if (std::abs (d.rate - ziel) > 0.5)
            {
                const double q = d.rate / ziel; auto z = std::make_shared<juce::AudioBuffer<float>> (2, juce::jmax (1, (int) (t->getNumSamples() / q) - 4)); z->clear();
                for (int c = 0; c < 2; ++c) { juce::WindowedSincInterpolator w; w.process (q, t->getReadPointer (c), z->getWritePointer (c), z->getNumSamples(), t->getNumSamples(), 0); } t = z;
            }
            r->ton = t; r->tonRate = ziel;
        }
        juce::MessageManager::callAsync ([ich, r, ok, f]
        {
            auto* p = ich.get(); if (p == nullptr) return; --p->laedt; ++p->refStand; p->letzteMeldung = ok ? juce::String() : "Datei nicht lesbar: " + f.getFileName(); if (! ok) return;
            for (auto& q : p->referenzen) if (q->pfad == r->pfad) { r->aktiv = q->aktiv; r->marke = q->marke; r->schleifeBis = q->schleifeBis; const bool hoert = p->refFuerAudio.load() == q.get(); q = r; if (hoert) p->hoereReferenz (true); return; }
            p->referenzen.push_back (r); p->gewaehlteReferenz = (int) p->referenzen.size() - 1;
        });
    });
}
void MessProzessor::entferneReferenz (int i) { if (i < 0 || i >= (int) referenzen.size()) return; if (refFuerAudio.load() == referenzen[(size_t) i].get()) { hoereReferenz (false); refFuerAudio.store (nullptr); } referenzen.erase (referenzen.begin() + i); gewaehlteReferenz = juce::jlimit (0, juce::jmax (0, (int) referenzen.size() - 1), gewaehlteReferenz); ++refStand; }
void MessProzessor::hoereReferenz (bool an)
{
    if (! an) { if (hoeren.load() == referenz) hoeren = normal; return; }
    if (gewaehlteReferenz < 0 || gewaehlteReferenz >= (int) referenzen.size()) return;
    auto r = referenzen[(size_t) gewaehlteReferenz]; if (r->ton == nullptr || std::abs (r->tonRate - rate) > 0.5) { if (r->pfad.isEmpty()) letzteMeldung = U8 ("Das ist ein Schnitt aus vielen Songs, den kann man nicht anhören."); else if (juce::File (r->pfad).existsAsFile()) ladeReferenz (juce::File (r->pfad)); else { r->fehlt = true; letzteMeldung = U8 ("Die Datei der Referenz ist nicht mehr da. Die Messwerte bleiben."); } return; }
    double ich = -200; { const std::lock_guard sl (kern.schloss); ich = werteAus (kern.song, 0, songEnde (kern.song)).i; if (ich <= -70) ich = werteAus (kern.strom, 0, kern.strom.size()).i; }
    double g = ich > -70 && r->werte.i > -70 ? ich - r->werte.i : 0; g = juce::jmin (g, -0.1 - r->werte.spitze()); hoerGain = std::pow (10.0, g / 20); gehalten.push_back (r); refFuerAudio.store (r.get()); hoeren = referenz;
}
void MessProzessor::ladeOrdner (const juce::File& o)
{
    ++laedt; fortschritt = 0; juce::WeakReference<MessProzessor> ich (this);
    pool().addJob ([ich, o, this]
    {
        auto l = o.findChildFiles (juce::File::findFiles, true, "*.wav;*.flac;*.aif;*.aiff;*.mp3;*.ogg;*.m4a"); std::shuffle (l.begin(), l.end(), std::mt19937 (1)); std::vector<Klangbild> k; Werte w; double n = 0, i = 0, tp = -200, plr = 0, lra = 0, br = 0;
        for (auto& f : l) { if (k.size() >= 60 || juce::Thread::getCurrentThread()->threadShouldExit()) break; Datei d; if (! analysiere (f, d, false) || ! d.bild.da) continue; k.push_back (d.bild); ++n; i += d.w.i; plr += d.w.plr; lra += d.w.lra; br += d.w.breite; tp = juce::jmax (tp, d.w.spitze()); fortschritt = (int) k.size(); }
        auto r = std::make_shared<Referenz>(); const bool ok = n > 0; if (ok) { r->name = o.getFileName() + " (" + juce::String ((int) n) + " Songs)"; r->bild = mische (k); w.i = i / n; w.plr = plr / n; w.lra = lra / n; w.breite = br / n; w.tp[0] = w.tp[1] = tp; r->werte = w; }
        juce::MessageManager::callAsync ([ich, r, ok] { auto* p = ich.get(); if (p == nullptr) return; --p->laedt; p->fortschritt = 0; ++p->refStand; p->letzteMeldung = ok ? juce::String() : "Keine Songs in diesem Ordner gefunden"; if (ok) p->referenzen.push_back (r); });
    });
}
void MessProzessor::ladeSammlung()
{
    auto r = std::make_shared<Referenz>(); r->name = "Deine Musiksammlung (" + juce::String (Sammlung::songs) + " Songs)"; for (auto& q : referenzen) if (q->name == r->name) return;
    r->bild.da = true; r->bild.lufs = Sammlung::lufs; r->bild.mittel.fill (-200); r->bild.tief = r->bild.hoch = r->bild.mittel; r->bild.breite.fill (0); for (size_t i = 0; i < juce::jmin<size_t> (baender, std::size (Sammlung::mittel)); ++i) { r->bild.mittel[i] = Sammlung::mittel[i]; r->bild.tief[i] = Sammlung::tief[i]; r->bild.hoch[i] = Sammlung::hoch[i]; r->bild.breite[i] = Sammlung::breite[i]; }
    r->werte.i = Sammlung::lufs; r->werte.lra = Sammlung::lra; r->werte.plr = Sammlung::plr; r->werte.breite = Sammlung::weite; referenzen.push_back (r); ++refStand;
}
void MessProzessor::gibZielWeiter()
{   // for the other Spatzelino plugins (EQ, dynamics, master): the target range as a small file. It informs and never changes sound.
    const auto z = zielbereich(); const auto f = Spurdaten::ordner().getParentDirectory().getChildFile ("Zielbereich.xml"); if (! z.da) return; juce::XmlElement x ("Zielbereich"); x.setAttribute ("fassung", 1); x.setAttribute ("projektId", projektId); x.setAttribute ("lufs", z.lufs);
    for (int i = 0; i < baender; ++i) { const auto k = (size_t) i; if (z.mittel[k] < -100) continue; auto* c = x.createNewChildElement ("Band"); c->setAttribute ("hz", juce::String (bandHz (i), 2)); c->setAttribute ("mittel", juce::String (z.mittel[k], 2)); c->setAttribute ("tief", juce::String (z.tief[k], 2)); c->setAttribute ("hoch", juce::String (z.hoch[k], 2)); c->setAttribute ("breite", juce::String (z.breite[k], 3)); } f.getParentDirectory().createDirectory(); x.writeTo (f);
}
Klangbild MessProzessor::zielbereich() const { if (referenzen.size() > 0) { const Referenz* eine = nullptr; int n = 0; for (auto& r : referenzen) if (r->aktiv) { eine = r.get(); ++n; } if (n == 1 && eine->pfad.isEmpty()) return eine->bild; }       // a range that already covers many songs stays as it is
    std::vector<Klangbild> l; for (auto& r : referenzen) if (r->aktiv) l.push_back (r->bild); return mische (l); }

void MessProzessor::merkeStand (const juce::String& n)
{
    Stand s; s.name = n; s.zeit = juce::Time::currentTimeMillis(); { const std::lock_guard sl (kern.schloss); s.w = werteAus (kern.song, 0, songEnde (kern.song)); s.bild = klangbild (kern.song, 0, kern.song.size()); }
    if (s.w.i > -70) { staende.push_back (s); if (staende.size() > 30) staende.erase (staende.begin()); updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); }
}
std::vector<MessProzessor::Teil> MessProzessor::teile() const
{
    if (! eigeneTeile.empty()) return eigeneTeile;
    static const char* n[] = { "Intro", "Strophe", "Pre-Chorus", "Refrain", "Bridge", "Solo", "Outro" }; static std::vector<Teil> cache; static juce::uint32 wann = 0; const auto jetzt = juce::Time::getMillisecondCounter();
    if (wann == 0 || jetzt - wann > 5000) { wann = jetzt; cache.clear(); for (auto& d : Spurdaten::alle()) if (d.teile.size() > cache.size()) { cache.clear(); for (auto& t : d.teile) cache.push_back ({ t.ab, juce::isPositiveAndBelow (t.art, 7) ? juce::String (n[t.art]) : juce::String ("Teil") }); } }
    return cache;
}

//== state =====================================================================
namespace
{
juce::String b64 (const void* d, size_t n) { return juce::MemoryBlock (d, n).toBase64Encoding(); }
template <class A> bool hol (const juce::String& s, A& z) { juce::MemoryBlock m; if (! m.fromBase64Encoding (s) || m.getSize() != sizeof (A)) return false; std::memcpy (&z, m.getData(), sizeof (A)); return true; }
void schreibeBild (juce::XmlElement& x, const Klangbild& b) { x.setAttribute ("lufs", b.lufs); x.setAttribute ("da", b.da); x.setAttribute ("mittel", b64 (b.mittel.data(), sizeof b.mittel)); x.setAttribute ("tief", b64 (b.tief.data(), sizeof b.tief)); x.setAttribute ("hoch", b64 (b.hoch.data(), sizeof b.hoch)); x.setAttribute ("breite", b64 (b.breite.data(), sizeof b.breite)); }
Klangbild liesBild (const juce::XmlElement& x) { Klangbild b; b.lufs = x.getDoubleAttribute ("lufs"); b.da = x.getBoolAttribute ("da") && hol (x.getStringAttribute ("mittel"), b.mittel) && hol (x.getStringAttribute ("tief"), b.tief) && hol (x.getStringAttribute ("hoch"), b.hoch) && hol (x.getStringAttribute ("breite"), b.breite); for (auto* a : { &b.mittel, &b.tief, &b.hoch, &b.breite }) for (auto& q : *a) if (! std::isfinite (q)) q = -200; return b; }
struct Feld { const char* n; double Werte::*p; };
const Feld felder[] = { { "sek", &Werte::sekunden }, { "aktiv", &Werte::aktiv }, { "i", &Werte::i }, { "lra", &Werte::lra }, { "m", &Werte::mMax }, { "s", &Werte::sMax }, { "plr", &Werte::plr }, { "dr", &Werte::dr }, { "crest", &Werte::crest }, { "psr", &Werte::psrMin }, { "korr", &Werte::korrelation }, { "bal", &Werte::balance }, { "mono", &Werte::monoVerlust }, { "breite", &Werte::breite }, { "rmsLaut", &Werte::rmsLaut } };
void schreibeWerte (juce::XmlElement& x, const Werte& w) { for (auto& f : felder) x.setAttribute (juce::String ("w_") + f.n, w.*f.p); x.setAttribute ("w_tp0", w.tp[0]); x.setAttribute ("w_tp1", w.tp[1]); }
Werte liesWerte (const juce::XmlElement& x) { Werte w; const auto g = [&x] (const char* n, double s) { const double v = x.getDoubleAttribute (juce::String ("w_") + n, s);       // own names: "breite" and "aktiv" also exist outside the values
    return std::isfinite (v) ? juce::jlimit (-1e6, 1e6, v) : s; }; for (auto& f : felder) w.*f.p = g (f.n, w.*f.p); w.tp[0] = g ("tp0", -200); w.tp[1] = g ("tp1", -200); return w; }
}
void MessProzessor::getStateInformation (juce::MemoryBlock& m)
{
    const juce::ScopedLock sl (zustand); juce::XmlElement x ("SpatzelinoMessen"); x.setAttribute ("format", 2); x.setAttribute ("projektId", projektId); x.setAttribute ("instanzId", instanzId); x.setAttribute ("breite", fensterB); x.setAttribute ("hoehe", fensterH);
    if (auto e = einst.createXml()) x.addChildElement (e.release());
    for (auto& r : referenzen) { auto* c = x.createNewChildElement ("Referenz"); c->setAttribute ("name", r->name); c->setAttribute ("pfad", r->pfad); c->setAttribute ("aktiv", r->aktiv); c->setAttribute ("marke", r->marke); c->setAttribute ("schleifeBis", r->schleifeBis); c->setAttribute ("bpm", r->bpm); c->setAttribute ("chroma", b64 (r->chroma.data(), sizeof r->chroma)); schreibeBild (*c, r->bild); schreibeWerte (*c, r->werte); juce::String v; for (float q : r->verlauf) v << juce::roundToInt (juce::jmax (-99.0f, q) * 10) << " "; c->setAttribute ("verlauf", v.trimEnd()); }
    for (auto& s : staende) { auto* c = x.createNewChildElement ("Stand"); c->setAttribute ("name", s.name); c->setAttribute ("zeit", juce::String (s.zeit)); schreibeBild (*c, s.bild); schreibeWerte (*c, s.w); }
    for (auto& s : standbilder) { auto* c = x.createNewChildElement ("Standbild"); c->setAttribute ("name", s.name); c->setAttribute ("sichtbar", s.sichtbar); c->setAttribute ("db", b64 (s.db.data(), sizeof s.db)); }
    for (auto& t : eigeneTeile) { auto* c = x.createNewChildElement ("Teil"); c->setAttribute ("ab", t.ab); c->setAttribute ("name", t.name); }
    {   // the song map, so that the measurement is still there tomorrow
        const std::lock_guard k (kern.schloss); auto n = kern.song.size(); if (n > 36000) n = 36000;
        if (n > 0)
        {
            juce::MemoryOutputStream o; { juce::GZIPCompressorOutputStream z (o, 6); z.writeInt ((int) n);
                const auto sp = [&] (auto f) { for (size_t i = 0; i < n; ++i) f (kern.song[i]); };              // column by column: compresses far better
                sp ([&] (const Zelle& c) { z.writeByte (c.da ? 1 : 0); }); for (int a = 0; a < 2; ++a) { sp ([&, a] (const Zelle& c) { z.writeFloat (c.q[a]); }); sp ([&, a] (const Zelle& c) { z.writeFloat (c.tp[a]); }); sp ([&, a] (const Zelle& c) { z.writeFloat (c.sp[a]); }); }
                sp ([&] (const Zelle& c) { z.writeFloat (c.k); }); sp ([&] (const Zelle& c) { z.writeFloat (c.lr); }); sp ([&] (const Zelle& c) { z.writeShort ((short) c.clips); }); sp ([&] (const Zelle& c) { z.writeFloat (c.hz); }); sp ([&] (const Zelle& c) { z.writeFloat (c.sicher); }); sp ([&] (const Zelle& c) { z.writeFloat (c.bpm); });
                for (int b = 0; b < baender; ++b) { sp ([&, b] (const Zelle& c) { z.writeByte ((char) c.band[b]); }); sp ([&, b] (const Zelle& c) { z.writeByte ((char) c.seite[b]); }); sp ([&, b] (const Zelle& c) { z.writeByte ((char) c.links[b]); }); } for (int b = 0; b < 8; ++b) sp ([&, b] (const Zelle& c) { z.writeByte ((char) c.phase[b]); }); for (int b = 0; b < 12; ++b) sp ([&, b] (const Zelle& c) { z.writeByte ((char) c.chroma[b]); }); }
            { juce::String e; for (size_t i = 0; i < juce::jmin<size_t> (500, kern.ereignisse.size()); ++i) { const auto& q = kern.ereignisse[i]; e << (int) q.art << " " << juce::String (q.t, 4) << " " << juce::String (q.wert, 2) << " "; } x.setAttribute ("ereignisse", e.trimEnd()); }
            {   // the attacks: key, tempo and timing are there again after loading
                juce::MemoryOutputStream o2; { juce::GZIPCompressorOutputStream z (o2, 6); const auto na = juce::jmin<size_t> (20000, kern.anschlaege.size()); z.writeInt ((int) na); for (size_t i = 0; i < na; ++i) z.writeDouble (kern.anschlaege[i].t); for (size_t i = 0; i < na; ++i) { const auto& q = kern.anschlaege[i]; z.writeFloat (q.db); z.writeFloat (q.ppq); z.writeFloat (q.bpm); } } x.setAttribute ("anschlaege", juce::Base64::toBase64 (o2.getData(), o2.getDataSize()));
            }
            auto* c = x.createNewChildElement ("Song"); c->setAttribute ("rate", kern.rate); c->addTextElement (juce::Base64::toBase64 (o.getData(), o.getDataSize()));
        }
    }
    copyXmlToBinary (x, m);
}
void MessProzessor::setStateInformation (const void* d, int n)
{
    const auto x = getXmlFromBinary (d, n); if (x == nullptr || ! x->hasTagName ("SpatzelinoMessen")) return;
    const juce::ScopedLock sl (zustand); projektId = x->getStringAttribute ("projektId", projektId); const auto alt = x->getStringAttribute ("instanzId", instanzId); bool doppelt = false; for (auto* q : alle()) doppelt = doppelt || (q != this && q->instanzId == alt); if (! doppelt) instanzId = alt;
    if (platz >= 0) { auto& p = Verzeichnis::kopf().plaetze[platz]; p.projektId.schreibe (projektId.toRawUTF8()); p.instanzId.schreibe (instanzId.toRawUTF8()); p.ausProjektGeladen.store (1); }
    fensterB = juce::jlimit (700, 6000, x->getIntAttribute ("breite", fensterB)); fensterH = juce::jlimit (440, 4000, x->getIntAttribute ("hoehe", fensterH));
    if (auto* e = x->getChildByName ("Einstellungen")) { const auto v = juce::ValueTree::fromXml (*e); einst.copyPropertiesFrom (v, nullptr); }
    hoeren = normal; referenzen.clear(); staende.clear(); standbilder.clear(); eigeneTeile.clear();
    for (auto* c : x->getChildIterator())
    {
        if (c->hasTagName ("Referenz")) { auto r = std::make_shared<Referenz>(); r->name = c->getStringAttribute ("name"); r->pfad = c->getStringAttribute ("pfad"); r->aktiv = c->getBoolAttribute ("aktiv", true); r->marke = juce::jmax (0.0, c->getDoubleAttribute ("marke")); r->schleifeBis = c->getDoubleAttribute ("schleifeBis"); r->bpm = c->getDoubleAttribute ("bpm"); hol (c->getStringAttribute ("chroma"), r->chroma); r->bild = liesBild (*c); r->werte = liesWerte (*c); for (auto& t : juce::StringArray::fromTokens (c->getStringAttribute ("verlauf"), " ", {})) if (r->verlauf.size() < 12000) r->verlauf.push_back ((float) t.getIntValue() / 10.0f); if (referenzen.size() < 100) referenzen.push_back (r); }
        else if (c->hasTagName ("Stand")) { Stand s; s.name = c->getStringAttribute ("name"); s.zeit = c->getStringAttribute ("zeit").getLargeIntValue(); s.bild = liesBild (*c); s.w = liesWerte (*c); if (staende.size() < 30) staende.push_back (s); }
        else if (c->hasTagName ("Standbild")) { Standbild s; s.name = c->getStringAttribute ("name"); s.sichtbar = c->getBoolAttribute ("sichtbar", true); if (hol (c->getStringAttribute ("db"), s.db)) { for (auto& q : s.db) if (! std::isfinite (q)) q = -200; if (standbilder.size() < 20) standbilder.push_back (s); } }
        else if (c->hasTagName ("Teil")) { if (eigeneTeile.size() < 200) eigeneTeile.push_back ({ juce::jmax (0.0, c->getDoubleAttribute ("ab")), c->getStringAttribute ("name") }); }
        else if (c->hasTagName ("Song") && x->getIntAttribute ("format") == 2)       // the map is only read in its own layout
        {
            juce::MemoryOutputStream o; if (! juce::Base64::convertFromBase64 (o, c->getAllSubText())) continue;
            juce::MemoryInputStream i (o.getData(), o.getDataSize(), false); juce::GZIPDecompressorInputStream z (i); const int l = z.readInt(); if (l <= 0 || l > 36000) continue;
            std::vector<Zelle> s ((size_t) l); const auto sp = [&s] (auto f) { for (auto& q : s) f (q); }; const auto fl = [&z] (float hoch) { const float q = z.readFloat(); return std::isfinite (q) ? juce::jlimit (-hoch, hoch, q) : 0.0f; };
            sp ([&] (Zelle& q) { q.da = z.readByte() == 1; }); for (int a = 0; a < 2; ++a) { sp ([&, a] (Zelle& q) { q.q[a] = std::abs (fl (1e6f)); }); sp ([&, a] (Zelle& q) { q.tp[a] = std::abs (fl (1e4f)); }); sp ([&, a] (Zelle& q) { q.sp[a] = std::abs (fl (1e4f)); }); }
            sp ([&] (Zelle& q) { q.k = std::abs (fl (1e6f)); }); sp ([&] (Zelle& q) { q.lr = fl (1e6f); }); sp ([&] (Zelle& q) { q.clips = (std::uint16_t) z.readShort(); }); sp ([&] (Zelle& q) { q.hz = std::abs (fl (1e5f)); }); sp ([&] (Zelle& q) { q.sicher = std::abs (fl (1)); }); sp ([&] (Zelle& q) { q.bpm = std::abs (fl (1000)); });
            for (int b = 0; b < baender; ++b) { sp ([&, b] (Zelle& q) { q.band[b] = (std::uint8_t) z.readByte(); }); sp ([&, b] (Zelle& q) { q.seite[b] = (std::uint8_t) z.readByte(); }); sp ([&, b] (Zelle& q) { q.links[b] = (std::uint8_t) z.readByte(); }); } for (int b = 0; b < 8; ++b) sp ([&, b] (Zelle& q) { q.phase[b] = (std::int8_t) z.readByte(); }); for (int b = 0; b < 12; ++b) sp ([&, b] (Zelle& q) { q.chroma[b] = (std::uint8_t) z.readByte(); });
            const double r = c->getDoubleAttribute ("rate", 48000); if (r > 7000 && r < 800000 && std::abs (r - kern.rate) > 0.5) kern.vorbereiten (r);
            const std::lock_guard k (kern.schloss); kern.song = std::move (s); ++kern.stand; kern.ereignisse.clear(); const auto e = juce::StringArray::fromTokens (x->getStringAttribute ("ereignisse"), " ", {}); for (int j = 0; j + 2 < e.size() && j < 1500; j += 3) if (const int art = e[j].getIntValue(); art >= 0 && art <= (int) Fehler::spitze) { const double t = e[j + 1].getDoubleValue(); const float w = e[j + 2].getFloatValue(); if (t >= 0 && t < 36000 && std::isfinite (w)) kern.ereignisse.push_back ({ (Fehler) art, t, w }); }
            kern.anschlaege.clear(); if (juce::MemoryOutputStream o2; x->hasAttribute ("anschlaege") && juce::Base64::convertFromBase64 (o2, x->getStringAttribute ("anschlaege")))
            {
                juce::MemoryInputStream i2 (o2.getData(), o2.getDataSize(), false); juce::GZIPDecompressorInputStream z2 (i2); const int na = juce::jlimit (0, 20000, z2.readInt()); std::vector<Anschlag> a ((size_t) na); double vor = -1; bool gut = true;
                for (auto& q : a) { q.t = z2.readDouble(); gut = gut && std::isfinite (q.t) && q.t >= vor && q.t < 36000; vor = q.t; } for (auto& q : a) { q.db = z2.readFloat(); q.ppq = z2.readFloat(); q.bpm = z2.readFloat(); gut = gut && std::isfinite (q.db) && std::isfinite (q.ppq) && std::isfinite (q.bpm); } if (gut) kern.anschlaege = std::move (a);
            }
        }
    }
    uebernimm(); ++refStand;
}
juce::AudioProcessorEditor* MessProzessor::createEditor() { return new MessFenster (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MessProzessor(); }
