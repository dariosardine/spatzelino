#include "Verbund.h"
#include "LevelProzessor.h"
#define U8(x) juce::String::fromUTF8 (x)

namespace Verbund
{
static juce::CriticalSection& schloss() { static juce::CriticalSection s; return s; }
static std::vector<LevelProzessor*>& liste() { static std::vector<LevelProzessor*> l; return l; }
std::atomic<int>& zentral() { static std::atomic<int> z { 0 }; return z; }

void melde (LevelProzessor* p, bool an)
{
    const juce::ScopedLock sl (schloss());
    if (an) liste().push_back (p); else std::erase (liste(), p);
    if (liste().empty()) zentral().store (0);
}
static std::int64_t kanalNr (const LevelProzessor* p) { return p->platzNummer() >= 0 ? Verzeichnis::kopf().plaetze[p->platzNummer()].kanalIndex.load() : 0; }
static int inKette (const LevelProzessor* p) { return p->platzNummer() >= 0 ? Verzeichnis::reihenfolge (Verzeichnis::kopf().plaetze[p->platzNummer()]).nummer : 0; }

std::vector<LevelProzessor*> alle()
{
    std::vector<LevelProzessor*> l;
    { const juce::ScopedLock sl (schloss()); l = liste(); }
    std::stable_sort (l.begin(), l.end(), [] (auto* a, auto* b) { return kanalNr (a) != kanalNr (b) ? kanalNr (a) < kanalNr (b) : inKette (a) < inKette (b); });
    return l;
}
LevelProzessor* vorgaenger (const LevelProzessor& ich)
{
    if (ich.platzNummer() < 0) return nullptr;
    const auto h = Verzeichnis::kopf().plaetze[ich.platzNummer()].kanalHash.load();
    if (h == 0) return nullptr;
    LevelProzessor* erster = nullptr;
    for (auto* p : alle())
        if (p != &ich && p->platzNummer() >= 0 && Verzeichnis::kopf().plaetze[p->platzNummer()].kanalHash.load() == h && p->rolle() == LevelProzessor::normaleRolle)
            if (erster == nullptr || inKette (p) < inKette (erster)) erster = p;
    return erster;
}

bool busWartet (const LevelProzessor& p)
{
    if (! p.istBus()) return false;
    for (auto* q : alle()) if (! q->istBus() && q->neuesNichtAngewendet()) return true;
    return false;
}
void lerneAlle() { for (auto* p : alle()) if (! busWartet (*p)) p->lerneNeu(); }
void beendeAlle() { for (auto* p : alle()) if (p->lernt()) p->beendeLernen(); }

int wendeAlleAn()
{
    int n = 0;
    std::vector<int> fertig;
    for (auto* p : alle())
    {
        if (p->rolle() == LevelProzessor::balanceRolle) continue;        // afterwards, when the first instance has its new gain
        if (p->lernt() || ! p->hatGelernt()) continue;
        if (const int g = p->gruppe(); g > 0)
        {
            if (std::find (fertig.begin(), fertig.end(), g) != fertig.end()) continue;
            fertig.push_back (g);
            if (wendeGruppeAn (g, *p)) n += (int) gruppe (g).size();
        }
        else if (p->wendeAn()) ++n;
    }
    for (auto* p : alle()) if (p->rolle() == LevelProzessor::balanceRolle && p->wendeAn()) ++n;
    return n;
}

std::vector<LevelProzessor*> gruppe (int nr)
{
    std::vector<LevelProzessor*> l;
    if (nr > 0) for (auto* p : alle()) if (p->gruppe() == nr) l.push_back (p);
    return l;
}
int freieGruppe() { for (int i = 1; i <= 32; ++i) if (gruppe (i).empty()) return i; return 0; }
void koppele (const std::vector<LevelProzessor*>& l, int nr) { for (auto* p : l) p->setzeGruppe (nr); }

bool wendeGruppeAn (int nr, LevelProzessor& fuehrt)
{
    const auto l = gruppe (nr);
    // the smallest proposal wins: nobody lands above the own target or above the own peak limit
    double g = 1000; int n = 0;
    for (auto* p : l)
    {
        if (p->gesperrt()) return false;
        if (p->lernt() || ! p->hatGelernt()) continue;
        const auto e = p->ergebnis();
        if (e.genug) { g = juce::jmin (g, e.gain + p->preGain()); ++n; }
    }
    if (n == 0) return false;
    // one common track for the curve: at every moment the loudest member, seen with its own gain removed
    auto gemeinsam = std::make_shared<Pegel::Lerner>();
    Pegel::Aufnahme a; a.kanaele = 1;
    for (auto* p : l) a.kanaele = juce::jmax (a.kanaele, p->lerner.aufnahme().kanaele);
    gemeinsam->setzeAufnahme (a);
    int ende = 0; for (auto* p : l) if (! p->lernt()) ende = juce::jmax (ende, p->lerner.ende());
    for (int i = 0; i < ende; ++i)
    {
        const Pegel::Punkt* bester = nullptr; float hoechster = -1;
        for (auto* p : l)
            if (auto* q = p->lernt() ? nullptr : p->lerner.punkt (i); q != nullptr && q->gueltig.load() != 0)
                if (const float e = juce::jmax (q->quadrat[0].load(), q->quadrat[1].load()); e > hoechster) { hoechster = e; bester = q; }
        if (bester == nullptr) continue;
        auto* z = gemeinsam->erzwinge (i);
        for (int c = 0; c < 2; ++c) { z->quadrat[c].store (bester->quadrat[c].load()); z->betrag[c].store (bester->betrag[c].load()); }
        z->spitze.store (bester->spitze.load()); z->k.store (bester->k.load()); z->hoch.store (bester->hoch.load()); z->tief.store (bester->tief.load());
        z->ton.store (bester->ton.load()); z->hz.store (bester->hz.load()); z->gueltig.store (1);
    }
    gemeinsam->setzeEnde (ende);
    for (auto* p : l) if (! p->lernt() && p->hatGelernt()) p->wendeAnInGruppe (g, *gemeinsam, fuehrt);
    return true;
}

std::vector<Paar> paare()
{
    std::vector<Paar> v; const auto l = alle(); juce::StringArray namen;
    for (auto* p : l) namen.add (p->spurname());
    for (int i = 0; i < (int) l.size(); ++i)
    {
        if (l[(size_t) i]->gruppe() > 0 || namen[i].isEmpty()) continue;
        const auto q = Vorlagen::paarPartner (namen[i], namen);
        if (const int j = namen.indexOf (q); q.isNotEmpty() && j > i && l[(size_t) j]->gruppe() == 0) v.push_back ({ l[(size_t) i], l[(size_t) j] });
    }
    return v;
}

std::vector<Zeile> uebersicht()
{
    std::vector<Zeile> v;
    for (auto* p : alle())
    {
        Zeile z; z.p = p; z.name = p->spurname(); z.instrument = p->vorlagenName(); z.gruppe = p->gruppe(); z.bus = p->istBus();
        if (p->platzNummer() >= 0) z.farbe = Verzeichnis::kopf().plaetze[p->platzNummer()].farbe.load();
        const auto& e = p->letztesErgebnis();
        z.gain = p->wert ("gain") + p->preGain(); z.ziel = p->wert ("ziel");
        if (p->hatGelernt()) { z.gemessen = e.gemessen; z.vorschlag = e.gain; if (e.gemessen > -190) z.danach = e.gemessen + p->wert ("gain"); }
        z.kannAnwenden = e.genug && p->hatGelernt() && ! p->lernt() && ! p->gesperrt() && (std::abs (e.gain - p->wert ("gain")) > gleichGenug || p->neuesNichtAngewendet());
        // in a group the common gain counts, not the own proposal
        if (z.gruppe > 0) z.kannAnwenden = e.genug && p->hatGelernt() && ! p->lernt() && ! p->gesperrt() && (p->neuesNichtAngewendet() || p->angewendet() == nullptr || p->angewendet()->eigene == nullptr);
        z.status = p->lernt() ? (p->lerner.ende() > 0 && p->spielt() ? U8 ("lernt …") : U8 ("wartet auf Start")) : ! p->hatGelernt() ? (busWartet (*p) ? U8 ("Bus: erst Spuren anwenden") : juce::String ("nicht gelernt"))
                 : ! e.genug ? juce::String (e.nurRauschen ? "nur Rauschen" : "zu wenig") : z.kannAnwenden ? "bereit" : p->gesperrt() ? "gesperrt" : "angewendet";
        z.warnung = p->warnung (e);
        v.push_back (z);
    }
    return v;
}

std::vector<TeilVorschlag> songteile (const LevelProzessor& ich)
{
    // one row per track and second: how loud against the own loud level. A border is where the picture changes.
    std::vector<std::vector<float>> spuren; std::vector<double> gewicht; size_t n = 0;
    auto l = alle(); if (l.empty()) l.push_back (const_cast<LevelProzessor*> (&ich));
    for (auto* p : l)
    {
        if (p->lernt() || ! p->hatGelernt()) continue;
        std::vector<float> r; const int e = p->lerner.ende();
        for (int s = 0; s * 100 < e; ++s)
        {
            double q = 0; int c = 0;
            for (int i = s * 100; i < juce::jmin (e, s * 100 + 100); ++i) if (auto* x = p->lerner.punkt (i); x != nullptr && x->gueltig.load() != 0) { q += (double) x->k.load(); ++c; }
            r.push_back (c > 0 ? (float) Pegel::energieDb (q / c) : -200.0f);
        }
        auto t = r; std::sort (t.begin(), t.end()); const float laut = t.empty() ? -200.0f : t[(size_t) (0.95 * (double) (t.size() - 1))];
        if (laut < -70) continue;
        for (auto& x : r) x = juce::jlimit (0.0f, 1.0f, (x - laut + 30) / 30);
        n = juce::jmax (n, r.size()); spuren.push_back (std::move (r));
    }
    std::vector<TeilVorschlag> v;
    if (spuren.empty() || n < 24) return v;
    for (auto& r : spuren) r.resize (n, 0.0f);
    const int W = 8;
    std::vector<double> neu (n, 0);
    for (int s = 3; s < (int) n - 3; ++s)
        for (auto& r : spuren)
        {
            double a = 0, b = 0; int ca = 0, cb = 0;
            for (int i = juce::jmax (0, s - W); i < s; ++i) { a += r[(size_t) i]; ++ca; }
            for (int i = s; i < juce::jmin ((int) n, s + W); ++i) { b += r[(size_t) i]; ++cb; }
            neu[(size_t) s] += std::pow (a / ca - b / cb, 2);
        }
    auto sort = neu; std::sort (sort.begin(), sort.end()); const double schwelle = juce::jmax (0.15 * sort.back(), 0.02 * (double) spuren.size());
    std::vector<int> grenzen { 0 };
    for (;;)
    {
        int b = -1; for (int s = 0; s < (int) n; ++s) if (neu[(size_t) s] > schwelle && (b < 0 || neu[(size_t) s] > neu[(size_t) b]) && std::all_of (grenzen.begin(), grenzen.end(), [&] (int g) { return std::abs (g - s) >= 9; })) b = s;
        if (b < 0 || grenzen.size() > 24) break;
        grenzen.push_back (b);
    }
    std::sort (grenzen.begin(), grenzen.end());
    double max = 0; std::vector<double> pegel;
    for (size_t i = 0; i < grenzen.size(); ++i)
    {
        const int von = grenzen[i], bis = i + 1 < grenzen.size() ? grenzen[i + 1] : (int) n; double s = 0;
        for (auto& r : spuren) for (int j = von; j < bis; ++j) s += r[(size_t) j];
        pegel.push_back (s / (bis - von) / (double) spuren.size()); max = juce::jmax (max, pegel.back());
    }
    for (size_t i = 0; i < grenzen.size(); ++i)
    {
        const double p = pegel[i] / juce::jmax (1.0e-6, max);
        int art = p > 0.82 ? Pegel::teilRefrain : p > 0.62 && i + 1 < grenzen.size() && pegel[i + 1] / max > 0.82 ? Pegel::teilPreChorus : Pegel::teilStrophe;
        if (i == 0 && p < 0.6) art = Pegel::teilIntro; else if (i > 1 && i + 1 == grenzen.size() && p < 0.8) art = Pegel::teilOutro;
        v.push_back ({ (double) grenzen[i], art, pegel[i] });
    }
    return v;
}

juce::String bericht()
{
    auto f = [] (double v) { return v <= -190 ? U8 ("–") : juce::String (v, 1).replaceCharacter ('.', ','); };
    juce::String s; const auto l = uebersicht();
    s << "Spatzelino Level, Bericht vom " << juce::Time::getCurrentTime().formatted ("%d.%m.%Y %H:%M") << "\n" << (int) l.size() << " Spuren\n\n";
    auto sp = [] (const juce::String& t, int b) { return t.substring (0, b - 1).paddedRight (' ', b); };
    s << sp ("Spur", 30) << sp ("Instrument", 32) << sp ("vorher", 9) << sp ("Gain", 9) << sp ("nachher", 9) << sp ("Ziel", 9) << sp ("Status", 20) << "Hinweis\n" << juce::String::repeatedString ("-", 140) << "\n";
    for (auto& z : l) s << sp (z.name.isEmpty() ? "?" : z.name, 30) << sp (z.instrument, 32) << sp (f (z.gemessen), 9) << sp (f (z.gain), 9) << sp (f (z.danach), 9) << sp (f (z.ziel), 9) << sp (z.status, 20) << z.warnung << "\n";
    return s;
}
juce::File schreibeBericht()
{
    const auto d = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Spatzelino/Level/Berichte");
    if (! d.createDirectory()) return {};
    const auto f = d.getChildFile ("Level Bericht " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".txt");
    return f.replaceWithText (bericht().replace ("\n", "\r\n")) ? f : juce::File();
}
}
