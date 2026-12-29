#include "MessProzessor.h"
#include "Anzeigen.h"
using namespace Mess;

// All tracks of the project together: roles, their way into the mix, and the song card.
bool MessProzessor::istSumme (const juce::String& n) { const auto s = n.toLowerCase(); return s.contains ("out") || s.contains ("master") || s.contains ("summe") || s.contains ("bus") || s.contains ("group"); }
int MessProzessor::rolle() const { const int r = (int) zahl ("rolle", -1); return r >= 0 && r < rollenZahl ? r : rolleAus (spurname().toLowerCase().toStdString()); }

std::shared_ptr<const MessProzessor::Mischung> MessProzessor::mischung (bool frisch)
{
    static std::shared_ptr<const Mischung> alt; static juce::uint32 wann = 0, pause = 4000; static int zahlAlt = -1; const auto jetzt = juce::Time::getMillisecondCounter(); const auto l = alle(); int summe_ = (int) l.size(); for (auto* q : l) summe_ += 7 * (q->rolle() + 1);
    if (! frisch && alt != nullptr && zahlAlt == summe_ && jetzt - wann < pause) return alt;
    auto m = std::make_shared<Mischung>(); MessProzessor* sum = nullptr; int beste = 0; std::vector<MessProzessor*> spur;
    const auto platzVon = [] (MessProzessor* q) -> Verzeichnis::Platz* { return q->platz >= 0 ? &Verzeichnis::kopf().plaetze[q->platz] : nullptr; };
    for (auto* q : l)
    {
        const auto n = q->spurname(); if (istSumme (n)) { const auto s = n.toLowerCase(); const int g = s.contains ("bus") || s.contains ("group") ? 1 : 2; if (g > beste) { beste = g; sum = q; } continue; }
        // two on the same track: the later one in the chain counts
        bool neu = true; for (auto*& o : spur) { auto *a = platzVon (o), *c = platzVon (q); const bool gleich = a != nullptr && c != nullptr && a->kanalHash.load() != 0 ? a->kanalHash.load() == c->kanalHash.load() : o->spurname() == n && o->farbe() == q->farbe(); if (! gleich) continue; neu = false; if (a != nullptr && c != nullptr && c->folge.load() > a->folge.load()) o = q; break; }
        if (neu) spur.push_back (q);
    }
    for (auto* q : spur)
    {
        Mischung::Spur s; s.name = q->spurname(); s.id = q->instanzId; s.farbe = q->farbe(); s.rolle = q->rolle(); auto z = std::make_shared<std::vector<Zelle>>(); { const std::lock_guard k (q->kern.schloss); *z = q->kern.song; } s.w = werteAus (*z, 0, songEnde (*z)); if (s.w.i <= -70) continue; s.song = z; m->l.push_back (std::move (s));
    }
    if (sum != nullptr && ! m->l.empty())
    {
        std::vector<Zelle> z; { const std::lock_guard k (sum->kern.schloss); z = sum->kern.song; } std::vector<const std::vector<Zelle>*> x; for (auto& s : m->l) x.push_back (s.song.get()); const auto f = schaetzeFader (z, x); m->guete = f.guete; m->hatSumme = songEnde (z) > 50;
        for (size_t i = 0; i < m->l.size(); ++i) { m->l[i].sicher = f.sicher[i]; if (f.sicher[i]) m->l[i].db = f.db[i]; }
    }
    alt = m; wann = juce::Time::getMillisecondCounter(); pause = juce::jlimit (4000u, 20000u, 40 * (wann - jetzt));      // big projects are looked at less often
     zahlAlt = summe_; return m;
}
std::vector<Mixspur> MessProzessor::Mischung::spuren() const { std::vector<Mixspur> r; for (auto& s : l) r.push_back ({ s.song.get(), s.rolle, s.db }); return r; }
double MessProzessor::vorschlag (const Rollenwert& w) { if (! w.da || ! w.mitZiel || std::abs (w.ziel) < 1.5) return 0; return juce::jlimit (-4.0, 4.0, std::round (-w.ziel * 2) / 2); }

void MessProzessor::gibBalanceWeiter (const Mischung& m, const std::array<Rollenwert, rollenZahl>& r) const
{   // for Spatzelino Stage: only a suggestion in a small file, nobody's fader is moved
    juce::XmlElement x ("Balance"); x.setAttribute ("fassung", 1); x.setAttribute ("projektId", projektId);
    for (auto& s : m.l) { auto* c = x.createNewChildElement ("Spur"); c->setAttribute ("name", s.name); c->setAttribute ("rolle", rollenName (s.rolle)); c->setAttribute ("lufs", juce::String (s.w.i, 2)); if (s.sicher) c->setAttribute ("wegInDenMix", juce::String (s.db, 2)); c->setAttribute ("vorschlag", juce::String (vorschlag (r[(size_t) s.rolle]), 1)); }
    const auto f = Spurdaten::ordner().getParentDirectory().getChildFile ("Balance.xml"); f.getParentDirectory().createDirectory(); x.writeTo (f);
}

const Tempoverlauf& MessProzessor::tempoverlauf (const std::vector<Anschlag>& a)
{
    const auto jetzt = juce::Time::getMillisecondCounter(); const double stand = a.empty() ? 0 : (double) a.size() + a.back().t * 1000 + a.front().t; if (stand == tempoStand || (tempoStand >= 0 && jetzt - tempoWann < tempoPause)) return tempoV;
    tempoV = tempoVerlauf (a); tempoStand = stand; tempoWann = juce::Time::getMillisecondCounter(); tempoPause = juce::jlimit (3000u, 15000u, 40 * (tempoWann - jetzt)); return tempoV;
}

//== song card =================================================================
MessProzessor::Songkarte MessProzessor::songkarte()
{
    Songkarte k; for (auto* q : alle()) { if (k.ton < 0) if (const int t = (int) q->zahl ("karteTon", -1); t >= 0 && t < 24) k.ton = t; if (k.bpm <= 0) if (const double b = q->zahl ("karteBpm", 0); b > 20 && b < 400) k.bpm = b; } return k;
}
void MessProzessor::setzeSongkarte (Songkarte k)
{
    for (auto* q : alle()) { q->einst.setProperty ("karteTon", k.ton, nullptr); q->einst.setProperty ("karteBpm", k.bpm, nullptr); ++q->refStand; } updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    const auto f = Spurdaten::ordner().getParentDirectory().getChildFile ("Songkarte.xml"); f.getParentDirectory().createDirectory(); juce::XmlElement x ("Songkarte"); x.setAttribute ("fassung", 1); x.setAttribute ("projektId", projektId);
    if (k.ton >= 0) { const Tonart t { k.ton % 12, k.ton >= 12, 1 }; x.setAttribute ("grundton", t.grundton); x.setAttribute ("moll", t.moll); x.setAttribute ("tonart", U8 (tonartName (t).c_str())); x.setAttribute ("camelot", juce::String (camelot (t))); } if (k.bpm > 0) x.setAttribute ("bpm", juce::String (k.bpm, 3)); x.writeTo (f);
}
