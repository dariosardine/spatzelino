#include "DynLernen.h"
#include "fundament/Spurdaten.h"
using namespace Dyn;
namespace Dynamik
{
juce::String abdruck (const Lernwerk::Quelle& q)
{
    std::uint64_t h = 1469598103934665603ull; const auto dazu = [&h] (double v) { std::uint64_t x; std::memcpy (&x, &v, 8); h = (h ^ x) * 1099511628211ull; h ^= h >> 29; };
    for (int m = 0; m < module; ++m) { dazu (q.werte.ordnung[(size_t) m]); if ((int) q.werte.m[(size_t) m].f[rArt] == artLeer) continue; for (double v : q.werte.m[(size_t) m].f) dazu (v); for (double v : q.werte.m[(size_t) m].z) dazu (v); } for (double v : q.werte.g) dazu (v); for (double v : q.werte.weg) dazu (v);
    dazu (q.tempo); dazu (q.umstand.fenster); dazu (q.umstand.gemisch); for (auto& g : q.umstand.gewollt) { dazu (g.von); dazu (g.bis); } return juce::String::toHexString ((juce::int64) h);
}
int klangartFuer (const juce::String& id)
{
    static const std::pair<const char*, const char*> l[] { { "leadvocal", "vocal" }, { "leadintim", "vocal" }, { "rap", "rap" }, { "backing", "backing" }, { "chor", "backing" }, { "doppelung", "backing" }, { "vocalchop", "vocal" }, { "growl", "rap" }, { "gang", "backing" }, { "ebass", "bass" }, { "synthbass", "808" }, { "kontrabass", "bass" }, { "kontrapickup", "bass" }, { "slapbass", "bass" }, { "dibass", "bass" }, { "basszerr", "808" },
        { "akgezupft", "agit" }, { "akgeschlagen", "agit" }, { "egclean", "egit" }, { "egzerr", "zerr" }, { "sologitarre", "zerr" }, { "digitarre", "egit" }, { "wand", "zerr" }, { "skank", "egit" }, { "klavier", "piano" }, { "epiano", "flaeche" }, { "clavinet", "piano" }, { "kirchenorgel", "flaeche" }, { "pad", "flaeche" }, { "synthlead", "synth" }, { "streicher", "streicher" }, { "sologeige", "streicher" }, { "saxophon", "blaeser" }, { "blech", "blaeser" }, { "blaesersatz", "blaeser" }, { "floete", "blaeser" }, { "oboe", "blaeser" }, { "harfe", "piano" },
        { "kick", "kick" }, { "snare", "snare" }, { "toms", "toms" }, { "hihat", "perc" }, { "overhead", "overhead" }, { "raum", "overhead" }, { "clap", "snare" }, { "shaker", "perc" }, { "percussion", "perc" }, { "taiko", "toms" }, { "becken", "overhead" }, { "drumloop", "drumbus" }, { "beat", "bus" }, { "drumbus", "drumbus" }, { "vocalbus", "bus" }, { "instbus", "bus" }, { "fxbus", "bus" }, { "summe", "master" } };
    const auto& k = klangarten(); for (auto& [a, b] : l) if (id == a) for (int i = 0; i < (int) k.size(); ++i) if (juce::String (k[(size_t) i].id) == b) return i; return (int) k.size() - 1;
}

Lernwerk::~Lernwerk() { abbruch = true; if (pool) pool->removeAllJobs (true, 20000); }
void Lernwerk::arbeite (std::function<void()> f)
{
    if (! pool) pool = std::make_unique<juce::ThreadPool> (juce::ThreadPoolOptions().withNumberOfThreads (1).withThreadName ("Dynamik lernt")); abbruch = false; ++laufend; pool->addJob ([this, f] { f(); --laufend; });
}
void Lernwerk::setze (std::shared_ptr<const Ergebnis> e) { { const std::scoped_lock l (schloss); ergebnis = std::move (e); } ++nr; }
void Lernwerk::vergiss()
{
    const std::scoped_lock st (steuerung); if (pool) { abbruch = true; pool->removeAllJobs (true, 20000); laufend = 0; suchtV = false; } { const std::scoped_lock l (schloss); paket.reset(); vor.reset(); } Karte weg; schreiber.uebertrage (weg, nullptr); setze (nullptr); gerechnetFuer = {}; { const std::scoped_lock l (schloss); naechstes = std::make_unique<Gelerntes>(); bereit = true; } }

void Lernwerk::takt (bool laeuft, bool export_, bool gebraucht)
{
    const std::unique_lock st (steuerung, std::try_to_lock); if (! st.owns_lock()) return; if (verworfen.exchange (false)) gerechnetFuer = {};
    ++uhr; if (export_) return; if (laeuft) { stillSeit = 0; } else ++stillSeit;
    if (laufend.load() > 0) return;
    if (stillSeit >= 1 && schreiber.neuesDa()) { const auto q = quelle(); arbeite ([this, q] { uebernimm (q); rechne (q); }); gerechnetFuer = abdruck (q); return; }
    const auto s = stand(); if (! s || ! s->karte || s->karte->ms == 0) return;
    if (uhr % 5 == 0 && stillSeit > 2)                  // has Level changed its gain or its ride? Then the map moves along without playing again
    {
        const auto q = quelle(); if (q.kanalUid.isNotEmpty() && ! s->karte->levelPegel.empty()) { juce::Time neu; for (auto& f : Spurdaten::ordner().findChildFiles (juce::File::findFiles, false, "*.spur")) neu = juce::jmax (neu, f.getLastModificationTime()); if (neu > levelZeit) { levelZeit = neu; arbeite ([this, q] { uebernimm (q); rechne (q); }); return; } }
    }
    if (! gebraucht) return; const auto q = quelle(); const auto a = abdruck (q); if (a != gesehen) { gesehen = a; ruheSeit = 0; return; }        // wait until nobody turns a knob
    if (++ruheSeit >= 1 && a != gerechnetFuer) { gerechnetFuer = a; arbeite ([this, q] { rechne (q); }); }
}
void Lernwerk::rechneSofort()
{
    const std::scoped_lock st (steuerung); const auto q = quelle(); const bool offen = laufend.load() > 0 || verworfen.exchange (false); if (pool) { abbruch = true; pool->removeAllJobs (true, 20000); laufend = 0; suchtV = false; } abbruch = false; const bool neu = schreiber.neuesDa(); if (neu) uebernimm (q); const auto a = abdruck (q); if (a != gerechnetFuer || offen || neu) { gerechnetFuer = a; rechne (q); }
}

void Lernwerk::uebernimm (const Quelle& q)
{
    auto alt = stand(); auto k = std::make_shared<Karte>(); if (alt && alt->karte) *k = *alt->karte; double unterschied = alt ? alt->unterschied : -1; int versatz = 0;
    // what Level knows about this track
    if (q.kanalUid.isNotEmpty())
        for (auto& d : Spurdaten::alle())
        {
            if (d.kanalUid != q.kanalUid) continue; k->ausLevel = true; k->erlaubt = d.erlaubt; k->rauschen = d.rauschen; k->zielPegel = d.ziel; k->pausen.clear(); k->atmer.clear(); k->sLaute.clear(); k->teile.clear();
            for (auto& b : d.pausen) k->pausen.push_back ({ b.von, b.bis }); for (auto& b : d.atmer) k->atmer.push_back ({ b.von, b.bis }); for (auto& b : d.sLaute) k->sLaute.push_back ({ b.von, b.bis }); for (auto& t : d.teile) k->teile.push_back ({ t.ab, t.art });
            if (const auto n = std::min (k->levelPegel.size(), d.pegel.size()); n > 0)
                for (int i = 0; i < k->ms && (size_t) (i / 10) < n; ++i) if (const int u = d.pegel[(size_t) (i / 10)] - k->levelPegel[(size_t) (i / 10)]; std::abs (u) > 4 && k->gehoert (i) && std::abs (u) < 6000)
                { for (int c = 0; c < 2; ++c) for (auto* v : { &k->spitze[c], &k->eff[c] }) (*v)[(size_t) i] = (std::int16_t) juce::jlimit (-20000, 6000, (*v)[(size_t) i] + u); if (i % kSchritt == 0) for (int b = 0; b < kBaender; ++b) { auto& v = k->band[(size_t) (i / kSchritt * kBaender + b)]; if (v != 0) v = (std::uint8_t) juce::jlimit (1, 255, v + juce::roundToInt (u * 0.02)); } }
            k->levelPegel = d.pegel; break;
        }
    if (schreiber.neuesDa())
    {
        Karte frisch; schreiber.uebertrage (frisch, nullptr);
        // does the new run lie at the same place? Compare the attacks
        if (k->ms > 2000)
        {
            const auto an = analysiere (*k); std::vector<int> orte; for (auto& a : an.anschlaege) if (a.ms > 200 && a.ms + 200 < std::min (k->ms, frisch.ms) && frisch.gehoert (a.ms - 100) && frisch.gehoert (a.ms + 100)) { orte.push_back (a.ms); if (orte.size() > 60) break; }
            if (orte.size() >= 5) { double best = 1e18, null_ = 0; int wo = 0; for (int v = -80; v <= 80; ++v) { double s = 0; for (int o : orte) for (int i = -15; i < 25; ++i) if (k->gehoert (o + i)) s += std::abs (std::max (-70.0, frisch.gehoert (o + i + v) ? frisch.hoechste (o + i + v) : -70.0) - std::max (-70.0, k->hoechste (o + i))); if (v == 0) null_ = s; if (s < best) { best = s; wo = v; } } if (wo != 0 && best < null_ * 0.5) versatz = wo; }
            verschiebe (*k, versatz);
        }
        k->laenge (frisch.ms); double u = 0; int z = 0;
        for (int i = 0; i < frisch.ms; ++i)
        {
            // the same as before stays exactly the same, otherwise two exports would differ by the last bits
            if (! frisch.gehoert (i)) continue; const auto o = (size_t) i; if (k->gehoert (i) && k->pegel (i) > -50 && frisch.pegel (i) > -50) { u += std::min (20.0, std::abs (k->pegel (i) - frisch.pegel (i))); ++z; }
            if (versatz == 0 && k->gehoert (i)) { int d = 0; for (int c = 0; c < 2; ++c) { d = std::max (d, std::abs (k->eff[c][o] - frisch.eff[c][o])); if (frisch.spitze[c][o] > -9000 || k->spitze[c][o] > -9000) d = std::max (d, std::abs (k->spitze[c][o] - frisch.spitze[c][o])); } if (d <= 15 || (k->hoechste (i) < -90 && frisch.hoechste (i) < -90)) continue; }
            for (int c = 0; c < 2; ++c) { k->spitze[c][o] = frisch.spitze[c][o]; k->eff[c][o] = frisch.eff[c][o]; k->mittel[c][o] = frisch.mittel[c][o]; }
            if (i % kSchritt == 0) for (int b = 0; b < kBaender; ++b) if (const auto w = frisch.band[(size_t) (i / kSchritt * kBaender + b)]; w != 0) k->band[(size_t) (i / kSchritt * kBaender + b)] = w; if (i % tonSchritt == 0) k->ton[(size_t) (i / tonSchritt)] = frisch.ton[(size_t) (i / tonSchritt)];
        }
        if (z > 1000) unterschied = u / z;
    }
    runde (*k); auto e = std::make_shared<Ergebnis>(); e->karte = k; e->analyse = std::make_shared<Analyse> (analysiere (*k)); e->unterschied = unterschied; e->versatzMs = versatz; setze (e);
    const auto roh = packe (*k); juce::MemoryBlock m; { juce::MemoryOutputStream o (m, false); juce::GZIPCompressorOutputStream g (o, 6); g.write (roh.data(), roh.size()); } const std::scoped_lock l (schloss); paket = std::move (m);
}
void Lernwerk::rechne (const Quelle& q, bool)
{
    const auto s = stand(); if (! s || ! s->karte || s->karte->ms == 0) return; const int betrieb = (int) q.werte.g[gBetrieb]; auto n = std::make_unique<Gelerntes>(); auto v = std::make_shared<Vorschau>(); Auftrag a; a.abbruch = &abbruch;
    if (betrieb != bLive) { a.beste = betrieb == bBeste; for (auto& m : q.werte.m) if ((int) m.f[rArt] == artKompressor && m.f[rRatio] > 0 && m.f[rHoerpunkt] <= 0) a.voraus = std::max (a.voraus, std::min (50.0, m.f[rAttack])); else if ((int) m.f[rArt] == artStimme) a.voraus = std::max (a.voraus, 1.0); }      // sees the attacks coming, without latency
    if (! rechneVoraus (*s->karte, *s->analyse, q.werte, q.tempo, a, *v)) { verworfen = true; return; }
    n->ms = s->karte->ms; n->betrieb = betrieb; n->tempo = q.tempo; n->werte = q.werte; n->ton = s->karte->ton; n->pegel.resize ((size_t) n->ms); for (int i = 0; i < n->ms; ++i) n->pegel[(size_t) i] = s->karte->gehoert (i) ? std::max (s->karte->eff[0][(size_t) i], s->karte->eff[1][(size_t) i]) : ungehoert;
    n->vibrato.assign ((size_t) (n->ms / 100 + 1), 0); for (auto& b : s->analyse->vibrato) for (int i = (int) (b.von * 10); i < (int) (b.bis * 10) && i < (int) n->vibrato.size(); ++i) n->vibrato[(size_t) i] = 1;
    n->laute.assign ((size_t) (n->ms / 10 + 1), 0); n->grundton = s->analyse->tiefsterTon; const auto merke = [&] (const std::vector<Bereich>& l, char w) { for (auto& b : l) for (int i = (int) (b.von * 100); i < (int) (b.bis * 100) && i < (int) n->laute.size(); ++i) n->laute[(size_t) i] = w; }; merke (s->karte->sLaute, 2); merke (s->karte->atmer, 1);
    if (betrieb != bLive) for (int m = 0; m < module; ++m) if ((int) q.werte.m[(size_t) m].f[rArt] == artStimme) { if (q.werte.m[(size_t) m].f[sSilben] > 0) { n->da[m] = true; n->kurve[m] = silbenKurve (*s->karte, q.werte.m[(size_t) m]); } } else if (! v->grM[m].empty() && q.werte.m[(size_t) m].f[rRatio] > 0) { const int quelle_ = (int) q.werte.m[(size_t) m].z[zQuelle]; n->da[m] = quelle_ == qEigen || quelle_ == qRaster || (quelle_ >= qModul && quelle_ < qModul + module); n->kurve[m] = v->grM[m]; }
    auto e = std::make_shared<Ergebnis> (*s); e->urteil = urteile (*s->karte, *s->analyse, *v, q.umstand);
    if (q.kanalUid.isNotEmpty())
    {
        Spurdaten::Regelung r; r.instanzId = q.instanzId; r.kanalUid = q.kanalUid; std::vector<float> l; for (int i = 0; i < v->ms; i += 10) { float g = 0; int z = 0; for (int j = i; j < std::min (v->ms, i + 10); ++j) { g += v->gr[(size_t) j]; ++z; } g /= (float) std::max (1, z); r.gr.push_back ((std::int16_t) juce::roundToInt (g * 100)); if (i / 100 < (int) s->analyse->klingt.size() && s->analyse->klingt[(size_t) (i / 100)]) l.push_back (g); }
        for (auto& m : q.werte.m) r.module += ((int) m.f[rArt] == artKompressor && m.f[rRatio] > 0) || (int) m.f[rArt] == artStimme; if (r.module > 0 && l.size() > 10) { std::sort (l.begin(), l.end()); double su = 0; for (float x : l) su += x; r.schnitt = (float) (su / (double) l.size()); r.von = l[l.size() / 20]; r.bis = l[l.size() * 19 / 20]; Spurdaten::schreibeRegelung (r); } else Spurdaten::loescheRegelung (q.instanzId);
    }
    e->vorschau = std::move (v); setze (e); { const std::scoped_lock l (schloss); naechstes = std::move (n); bereit = true; }
}
void Lernwerk::tausche (bool warte) { if (! bereit.load()) return; std::unique_lock l (schloss, std::defer_lock); if (warte) l.lock(); else (void) l.try_lock(); if (! l.owns_lock()) return; bereit = false; std::swap (aktiv, naechstes); }     // the old one is freed later, not here
void Lernwerk::frageVorschlag (int art)
{
    const std::scoped_lock st (steuerung); const auto s = stand(); if (! s || ! s->karte || suchtV.exchange (true)) return; auto u = quelle().umstand; u.tempo = quelle().tempo; const auto k = klangarten()[(size_t) juce::jlimit (0, (int) klangarten().size() - 1, art)];
    arbeite ([this, s, u, k] { auto v = std::make_shared<Vorschlag> (schlageVor (*s->karte, *s->analyse, k, u, &abbruch)); if (! abbruch) { const std::scoped_lock l (schloss); vor = v; } suchtV = false; ++nr; });
}
void Lernwerk::frageSchwelle (int m, double db)
{
    const std::scoped_lock st (steuerung); const auto s = stand(); if (! s || ! s->karte || suchtV.exchange (true)) return; const auto q = quelle();
    arbeite ([this, s, q, m, db] { const double t = schwelleFuer (*s->karte, *s->analyse, q.werte, m, db, q.tempo, &abbruch); if (! abbruch) { schwelleModul = m; schwelleWert = t; schwelleDa = true; } suchtV = false; });
}
bool Lernwerk::holeSchwelle (int& m, double& t) { if (! schwelleDa.exchange (false)) return false; m = schwelleModul; t = schwelleWert; return true; }
void Lernwerk::lade (const void* d, size_t n)
{
    const std::scoped_lock st (steuerung); vergiss(); if (n == 0) return; juce::MemoryBlock roh; { juce::MemoryInputStream i (d, n, false); juce::GZIPDecompressorInputStream g (i); g.readIntoMemoryBlock (roh, 140 * 1024 * 1024); } auto k = std::make_shared<Karte>(); if (! entpacke (static_cast<const std::uint8_t*> (roh.getData()), roh.getSize(), *k)) return;
    { const std::scoped_lock l (schloss); paket.replaceAll (d, n); } auto e = std::make_shared<Ergebnis>(); e->karte = k; e->analyse = std::make_shared<Analyse> (analysiere (*k)); setze (e); levelZeit = {};
}
}
