#include "Fahrt.h"
#include <algorithm>
#include <numeric>

namespace Pegel
{
namespace
{
    float perz (std::vector<float> v, double p)
    {
        if (v.empty()) return -200.0f;
        const auto k = (size_t) std::clamp ((double) (v.size() - 1) * p, 0.0, (double) (v.size() - 1));
        std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) k, v.end());
        return v[k];
    }
    double en (double db) { return std::pow (10.0, db / 10); }
    std::vector<Bereich> laeufe (const std::vector<char>& m)
    {
        std::vector<Bereich> r;
        for (int i = 0, n = (int) m.size(); i < n; ++i)
            if (m[(size_t) i] != 0) { const int a = i; while (i < n && m[(size_t) i] != 0) ++i; r.push_back ({ a, i }); }
        return r;
    }
    void fuelle (std::vector<char>& m, int hoechstens)           // closes short holes
    {
        for (int i = 0, n = (int) m.size(); i < n; ++i)
            if (m[(size_t) i] == 0) { const int a = i; while (i < n && m[(size_t) i] == 0) ++i; if (a > 0 && i < n && i - a <= hoechstens) std::fill (m.begin() + a, m.begin() + i, (char) 1); }
    }
}

Analyse analysiere (const Lerner& l, bool lauterer, double empf)
{
    Analyse a;
    const int n = l.ende();
    if (n < 10) return a;
    const auto N = (size_t) n;
    a.pegel.assign (N, -200); a.oben.assign (N, -200); a.spitze.assign (N, -200); a.hz.assign (N, 0); a.ton.assign (N, 0); a.tiefAnteil.assign (N, 0); a.art.assign (N, artUngelernt);
    std::vector<float> hoch (N, -200), tief (N, -200);
    double s0 = 0, s1 = 0;
    for (int i = 0; i < n; ++i) if (auto* p = l.punkt (i); p != nullptr && p->gueltig.load() != 0) { s0 += p->quadrat[0].load(); s1 += p->quadrat[1].load(); }
    const bool stereo = l.aufnahme().kanaele > 1;
    const int kanal = s1 > s0 ? 1 : 0;
    for (int i = 0; i < n; ++i)
        if (auto* p = l.punkt (i); p != nullptr && p->gueltig.load() != 0)
        {
            const auto j = (size_t) i;
            const double q = ! stereo ? p->quadrat[0].load() : lauterer ? p->quadrat[kanal].load() : 0.5 * ((double) p->quadrat[0].load() + p->quadrat[1].load());
            const double mitte = stereo ? 0.5 * ((double) p->quadrat[0].load() + p->quadrat[1].load()) : q;
            a.pegel[j] = (float) energieDb (q); a.spitze[j] = (float) inDb (p->spitze.load());
            hoch[j] = (float) energieDb (p->hoch.load()); tief[j] = (float) energieDb (p->tief.load());
            a.oben[j] = (float) energieDb (std::max (mitte - (double) p->tief.load(), mitte * 0.001));
            a.tiefAnteil[j] = mitte > 0 ? (float) energieDb (std::min (1.0, (double) p->tief.load() / mitte)) : 0.0f;
            a.art[j] = artPause;
            // the pitch looks 30 ms back
            if (auto* t = l.punkt (i + 3); t != nullptr && t->gueltig.load() != 0) { a.ton[j] = t->ton.load(); a.hz[j] = t->hz.load(); }
        }

    // is it an instrument that lives below 200 Hz? then the low range counts
    std::vector<float> ob, pe;
    for (size_t i = 0; i < N; ++i) if (a.art[i] == artPause && a.pegel[i] > -120) { ob.push_back (a.oben[i]); pe.push_back (a.pegel[i]); }
    if (ob.size() < 20) return a;
    std::vector<float> anteil; { const float o = perz (pe, 0.95); for (size_t i = 0; i < pe.size(); ++i) if (pe[i] > o - 20) anteil.push_back (pe[i] - ob[i]); }
    if (perz (anteil, 0.5) > 5) { a.bassartig = true; a.oben = a.pegel; ob = pe; }

    // reference: the level that is reached for a second in total
    { auto v = ob; const auto k = std::min<size_t> (100, v.size() / 2); std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) k, v.end(), std::greater<>()); a.laut = v[k]; }
    // noise: the quietest moments that last 0.2 s. A share of all points would call every soft note noise.
    {
        std::vector<float> fenster;
        double sum = 0; int lauf = 0;
        for (size_t i = 0; i < N; ++i)
        {
            if (a.art[i] == artUngelernt || a.oben[i] < -115) { lauf = 0; sum = 0; continue; }
            sum += en (a.oben[i]);
            if (++lauf > 20) { sum -= en (a.oben[i - 20]); --lauf; }
            if (lauf == 20) fenster.push_back ((float) energieDb (std::max (1e-15, sum) / 20));
        }
        a.rauschen = fenster.empty() ? a.laut - 60 : perz (fenster, 0.002);
    }
    if (a.laut - a.rauschen < 25) a.rauschen = a.laut - 60;       // never quiet: there is no pause to learn the noise from
    a.schwelle = std::clamp (a.rauschen + 9, a.laut - 48, a.laut - 22);
    a.gueltig = a.laut > -75;

    // sound = clearly above the noise
    std::vector<char> an (N, 0);
    for (size_t i = 0; i < N; ++i) an[i] = a.oben[i] > a.schwelle;
    fuelle (an, 4);
    for (auto& r : laeufe (an)) if (r.bis - r.von < 3) std::fill (an.begin() + r.von, an.begin() + r.bis, (char) 0);
    // handling noise and rumble: nearly everything below 200 Hz and far away from the playing
    if (! a.bassartig)
        for (auto& r : laeufe (an))
        {
            double alles = 0, ob2 = 0;
            for (int i = r.von; i < r.bis; ++i) { alles += en (a.pegel[(size_t) i]); ob2 += en (a.oben[(size_t) i]); }
            const double o2 = energieDb (ob2 / (r.bis - r.von));
            if (alles > 10 * ob2 && o2 < a.laut - 25) std::fill (an.begin() + r.von, an.begin() + r.bis, (char) 0);
        }
    for (size_t i = 0; i < N; ++i) if (an[i] != 0 && a.art[i] != artUngelernt) a.art[i] = artTon;

    if (! a.bassartig)
    {
        // S sounds: nearly everything is above 5 kHz
        std::vector<char> s (N, 0);
        for (size_t i = 0; i < N; ++i) s[i] = a.art[i] == artTon && hoch[i] > a.oben[i] - 3 && a.ton[i] < 0.8f;
        fuelle (s, 2);
        for (auto& r : laeufe (s)) if (r.bis - r.von >= 4) { a.slaute.push_back (r); for (int i = r.von; i < r.bis; ++i) a.art[(size_t) i] = artSLaut; }

        // Breath: no pitch, broad band, clearly softer than the voice, lasts longer than a consonant
        // and has a voiced sound after it. A higher sensitivity allows louder and shorter ones.
        std::vector<char> b (N, 0);
        const double hoechstens = a.laut - 26 + 16 * empf, mindestens = std::max (a.rauschen + 5, a.laut - 62);
        for (size_t i = 0; i < N; ++i)
            b[i] = a.art[i] != artUngelernt && a.ton[i] < 0.62f + 0.2f * (float) empf && a.oben[i] > mindestens && a.oben[i] < hoechstens && hoch[i] < a.oben[i] - 1.2f;
        fuelle (b, 4);
        const int kurz = (int) std::lround (25 - 15 * empf);
        if (empf >= 0) for (auto& r : laeufe (b))
        {
            if (r.bis - r.von < kurz || r.bis - r.von > 180) continue;
            // voiced sound within 0.7 s behind it?
            int stimme = 0;
            for (int i = r.bis; i < std::min (n, r.bis + 70); ++i) stimme += a.ton[(size_t) i] > 0.85f && a.oben[(size_t) i] > a.laut - 30;
            // directly behind a voiced sound it is the end of a word
            int davor = 0;
            for (int i = std::max (0, r.von - 6); i < r.von; ++i) davor += a.ton[(size_t) i] > 0.85f && a.oben[(size_t) i] > a.laut - 22;
            if (stimme < 8 || davor > 3) continue;
            a.atmer.push_back (r);
            for (int i = r.von; i < r.bis; ++i) a.art[(size_t) i] = artAtmer;
        }
    }
    std::vector<char> t (N, 0), p (N, 0);
    for (size_t i = 0; i < N; ++i) { t[i] = a.art[i] == artTon || a.art[i] == artSLaut; p[i] = a.art[i] == artPause; }
    a.klaenge = laeufe (t);
    a.luecken = laeufe (p);

    // onsets: 6 dB up within 50 ms
    for (int i = 5; i < n; ++i)
    {
        const auto j = (size_t) i;
        if (t[j] == 0) continue;
        const float vor = *std::min_element (a.pegel.begin() + i - 5, a.pegel.begin() + i);
        if (a.pegel[j] > vor + 6 && a.pegel[j] > a.laut - 35) { a.einsaetze.push_back (i); i += 7; }
    }
    std::vector<float> f;
    for (size_t i = 0; i < N; ++i) if (a.hz[i] > 0 && a.ton[i] > 0.9f && t[i] != 0) f.push_back (a.hz[i]);
    if (f.size() > 30) a.tiefsterTon = perz (f, 0.02);
    return a;
}

//==============================================================================
namespace
{
    struct E { int von, bis; double pegel = -200, ride = 0, hand = 0, musik = 0, bass = 0; bool gewollt = false, gebunden = false; };

    double lauterTeil (const std::vector<float>& db, int von, int bis)     // energy of the louder half
    {
        std::vector<float> v (db.begin() + von, db.begin() + bis);
        const auto k = std::max<size_t> (1, (v.size() + 1) / 2);
        std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) (k - 1), v.end(), std::greater<>());
        double s = 0; for (size_t i = 0; i < k; ++i) s += en (v[i]);
        return energieDb (s / (double) k);
    }

    std::vector<E> teileEin (const Analyse& a, const FahrtVorgaben& v)
    {
        const double z = std::clamp (v.zeitebene, 0.3, 10.0) * proSekunde;
        std::vector<float> glatt (a.pegel.size());
        for (int i = 0, n = (int) glatt.size(); i < n; ++i) { double s = 0; int c = 0; for (int j = std::max (0, i - 4); j <= std::min (n - 1, i + 4); ++j) { s += en (a.pegel[(size_t) j]); ++c; } glatt[(size_t) i] = (float) energieDb (s / c); }

        std::vector<E> e;
        std::vector<std::pair<Bereich, bool>> stapel;
        for (auto it = a.klaenge.rbegin(); it != a.klaenge.rend(); ++it) stapel.push_back ({ *it, false });
        while (! stapel.empty())                    // long sounds are divided where they are softest
        {
            const auto [r, geb] = stapel.back(); stapel.pop_back();
            const int rand = (int) (0.4 * z);
            if (r.bis - r.von > 1.6 * z && r.bis - r.von > 2 * rand + 2)
            {
                int m = r.von + rand;
                for (int i = r.von + rand; i < r.bis - rand; ++i) if (glatt[(size_t) i] < glatt[(size_t) m]) m = i;
                auto oben = [&] (int x, int y) { return *std::max_element (glatt.begin() + std::max (r.von, x), glatt.begin() + std::min (r.bis, y)); };
                const double senke = std::min (oben (m - 60, m), oben (m + 1, m + 60)) - glatt[(size_t) m];
                // a dip, or a new tone: here the gain may change. A held tone stays in one piece.
                bool neuerTon = false;
                for (int o : a.einsaetze) neuerTon = neuerTon || (o >= m - 3 && o <= m + 12);
                if (senke >= 4 && (neuerTon || ! v.toene || senke >= 9)) { stapel.push_back ({ { m, r.bis }, senke < 9 }); stapel.push_back ({ { r.von, m }, geb }); continue; }
                if (! v.toene && r.bis - r.von > 3 * z) { stapel.push_back ({ { m, r.bis }, true }); stapel.push_back ({ { r.von, m }, geb }); continue; }
            }
            E x; x.von = r.von; x.bis = r.bis; x.gebunden = geb; e.push_back (x);
        }
        // short ones join the nearer neighbour
        for (bool weiter = true; weiter && e.size() > 1;)
        {
            weiter = false; double beste = 1e9; size_t wo = 0;
            for (size_t i = 0; i + 1 < e.size(); ++i)
            {
                const double luecke = e[i + 1].von - e[i].bis, kurz = std::min (e[i].bis - e[i].von, e[i + 1].bis - e[i + 1].von), zusammen = e[i + 1].bis - e[i].von;
                if (luecke < 0.4 * z && kurz < 0.6 * z && zusammen < 1.8 * z && luecke + 0.2 * kurz < beste) { beste = luecke + 0.2 * kurz; wo = i; }
            }
            if (beste < 1e8) { e[wo].bis = e[wo + 1].bis; e.erase (e.begin() + (std::ptrdiff_t) wo + 1); weiter = true; }
        }
        return e;
    }

    double weich (double ueber, double knie)           // how much of the deviation lies outside, with a soft start
    {
        if (knie > 0 && ueber > -knie / 2 && ueber < knie / 2) { const double x = ueber + knie / 2; return x * x / (2 * knie); }
        return std::max (0.0, ueber);
    }
    void setze (std::vector<Knoten>& k, double t, double w)
    {
        if (! k.empty() && t <= k.back().t) t = k.back().t + 1e-4;
        k.push_back ({ t, w });
    }
}

namespace
{
    // The changes happen in the gaps. Between two sounds without a gap they lie around the softest point.
    // Pauses and breaths are never lifted: there the curve goes back to 0 dB or below.
    template <typename Wert> std::vector<Knoten> linie (const std::vector<E>& e, const FahrtVorgaben& v, double kleinste, Wert&& wert)
    {
        std::vector<Knoten> k;
        if (std::all_of (e.begin(), e.end(), [&] (auto& x) { return std::abs (wert (x)) < 0.005; })) return k;
        auto sek = [] (int i) { return (double) i / proSekunde; };
        double stand = 0;
        for (size_t i = 0; i < e.size(); ++i)
        {
            const double ziel = wert (e[i]), von = sek (e[i].von), davor = i > 0 ? sek (e[i - 1].bis) : 0.0, luecke = von - davor;
            const double hoch = std::max (kleinste, v.hochZeit), runter = std::max (kleinste, v.runterZeit);
            const auto wechsel = [&] (double bisZeit, double abHier, double w)
            {
                if (std::abs (w - stand) < 0.005) return;
                const double start = std::max (abHier, bisZeit - (w > stand ? hoch : runter));
                setze (k, start, stand); setze (k, std::max (bisZeit, start + kleinste), w);
                stand = w;
            };
            const double bereit = std::max (davor, von - 0.015);          // finished shortly before the first sound
            if (i == 0) { stand = std::min (0.0, ziel); setze (k, 0, stand); wechsel (bereit, 0, ziel); continue; }
            const double pause = std::min ({ stand, ziel, 0.0 });
            if (luecke > 0.3 + hoch + runter)
            {
                if (std::abs (pause - stand) > 0.005) { setze (k, davor + 0.05, stand); setze (k, davor + 0.05 + runter, pause); stand = pause; }
                wechsel (bereit, davor + 0.05 + runter, ziel);
                continue;
            }
            const double dauer = ziel > stand ? hoch : runter;
            if (luecke >= dauer) wechsel (bereit, davor, ziel);
            else wechsel (von + 0.5 * (dauer - luecke), std::max (davor - 0.5 * (dauer - luecke), sek (e[i - 1].von)), ziel);
        }
        if (stand > 0) { const double t = sek (e.back().bis) + 0.05; setze (k, t, stand); setze (k, t + std::max (kleinste, v.runterZeit), 0); }
        return k;
    }
    struct Senke { double von, bis, w, zu, auf; };                       // never overlap
    std::vector<Knoten> alsKnoten (std::vector<Senke> s)
    {
        std::vector<Knoten> k;
        std::sort (s.begin(), s.end(), [] (auto& x, auto& y) { return x.von < y.von; });
        for (auto& x : s)
        {
            if (k.empty()) k.push_back ({ 0, x.von < 0 ? x.w : 1.0 });
            if (x.von >= 0) { setze (k, x.von, 1); setze (k, x.von + x.zu, x.w); }
            setze (k, x.bis - x.auf, x.w); setze (k, x.bis, 1);
        }
        return k;
    }
}

template <typename Da> static void vergleich (Fahrt& f, const std::vector<float>& spitze, Da&& da)
{
    constexpr int proBlock = proSekunde / Vergleich::proSek;
    const int n = (int) spitze.size();
    f.soll.clear();
    std::vector<float> w;
    for (int i = 0; i < n; i += proBlock)
    {
        float m = -200;
        for (int j = i; j < std::min (n, i + proBlock); ++j) m = m > 100 || ! da (j) ? 999.0f : std::max (m, spitze[(size_t) j]);
        f.soll.push_back (m > 100 ? 999.0f : std::round (m));
        if (m < 100 && m > -100) w.push_back (m);
    }
    f.laut = -200;
    if (! w.empty()) { const auto k = std::min<size_t> (20, w.size() / 2); std::nth_element (w.begin(), w.begin() + (std::ptrdiff_t) k, w.end(), std::greater<>()); f.laut = w[k]; }
}
void setzeVergleich (Fahrt& f, const Lerner& l)
{
    std::vector<float> s ((size_t) l.ende(), -200.0f); std::vector<char> da (s.size(), 0);
    for (int i = 0; i < l.ende(); ++i) if (auto* p = l.punkt (i); p != nullptr && p->gueltig.load() != 0) { s[(size_t) i] = (float) inDb (p->spitze.load()); da[(size_t) i] = 1; }
    vergleich (f, s, [&] (int i) { return da[(size_t) i] != 0; });
}

Fahrt berechne (const Analyse& a, const FahrtVorgaben& v)
{
    Fahrt f;
    if (! a.gueltig) return f;
    const int n = (int) a.pegel.size();
    const double ende = (double) n / proSekunde;
    auto sek = [] (int i) { return (double) i / proSekunde; };
    auto handBei = [&] (double t) -> const Korrektur* { for (auto it = v.hand.rbegin(); it != v.hand.rend(); ++it) if (t >= it->von && t < it->bis) return &*it; return nullptr; };
    auto teilBei = [&] (double t) { int r = -1; for (size_t i = 0; i < v.teile.size(); ++i) if (v.teile[i].ab <= t + 1e-6) r = (int) i; return r; };

    vergleich (f, a.spitze, [&] (int i) { return a.art[(size_t) i] != artUngelernt; });

    auto e = teileEin (a, v);
    std::vector<double> musik;                                           // level without the rumble: is this really playing?
    double g = 0, gw = 0;
    for (auto& x : e)
    {
        x.pegel = lauterTeil (a.pegel, x.von, x.bis); musik.push_back (lauterTeil (a.oben, x.von, x.bis));
        if (musik.back() > v.schutz) { const double w = x.bis - x.von; g += w * x.pegel; gw += w; }
        const double m = 0.5 * sek (x.von + x.bis);
        if (auto* h = handBei (m)) { x.hand = h->db; x.gewollt = h->gewollt; }
        if (const int t = teilBei (m); t >= 0) x.hand += v.teile[(size_t) t].db;
    }
    g = gw > 0 ? g / gw : 0;
    for (size_t i = 0; i < e.size(); ++i)
    {
        auto& x = e[i];
        if (x.gewollt) continue;
        const double mitte = 0.5 * sek (x.von + x.bis);
        const int teil = teilBei (mitte);
        double s = 0, w = 0;                                              // surroundings, about +-10 s, never across a song part
        for (size_t j = 0; j < e.size(); ++j)
        {
            const auto& y = e[j];
            const double m = 0.5 * sek (y.von + y.bis), d = (m - mitte) / 7.0;
            if (musik[j] <= v.schutz || std::abs (d) > 3 || teilBei (m) != teil) continue;
            const double k = std::exp (-0.5 * d * d) * (y.bis - y.von); s += k * y.pegel; w += k;
        }
        const double umfeld = w > 0 ? s / w : g, d = x.pegel - (g + v.dynamik * (umfeld - g));
        double r = std::clamp ((d > 0 ? -1 : 1) * weich (std::abs (d) - v.spanne / 2, v.weich) * v.staerke, -v.runter, v.hoch);
        if (musik[i] < v.schutz) r = std::min (r, 0.0);                   // too soft to be music: never lifted
        // a sound that only rings on keeps the gain it has: tails are never pulled up
        if (v.toene && i > 0 && x.pegel < e[i - 1].pegel && r > e[i - 1].ride && ! e[i - 1].gewollt && x.von - e[i - 1].bis < 30
            && std::none_of (a.einsaetze.begin(), a.einsaetze.end(), [&] (int o) { return o >= x.von - 4 && o <= std::min (x.bis, x.von + 25); }))
            r = e[i - 1].ride;
        x.ride = r;
    }
    // The ride makes loud parts softer, so the track would end up below its target. A constant brings the
    // loudest share of the time back to where it was: ride on and off are equally loud, the target stays right.
    {
        const auto lautMit = [&] (double c, bool mit)
        {
            std::vector<float> s;
            for (size_t j = 0; j < e.size(); ++j)
            {
                const auto& x = e[j]; const double r = ! mit || x.gewollt ? 0.0 : musik[j] < v.schutz ? x.ride : x.ride + c;
                double q = 0;                                             // mean power over 300 ms
                for (int i = x.von; i < x.bis; ++i) { q += en (a.pegel[(size_t) i]); if (i - x.von >= 30) q -= en (a.pegel[(size_t) i - 30]); s.push_back ((float) (energieDb (std::max (1e-20, q) / std::min (30, i - x.von + 1)) + r)); }
            }
            if (s.empty()) return -200.0;
            const auto k = std::max<size_t> (1, (size_t) (v.anteil * (double) s.size()));
            std::nth_element (s.begin(), s.begin() + (std::ptrdiff_t) (k - 1), s.end(), std::greater<>());
            double q = 0; for (size_t i = 0; i < k; ++i) q += en (s[i]);
            return energieDb (q / (double) k);
        };
        double c = 0;
        if (! v.ohneAusgleich && std::any_of (e.begin(), e.end(), [] (auto& x) { return std::abs (x.ride) > 0.01; }))
        {
            const double vorher = lautMit (0, false);
            for (int lauf = 0; lauf < 6; ++lauf) c = std::clamp (c + vorher - lautMit (c, true), -12.0, 12.0);
            // the highest peak must not grow, the protection of the peaks counts on that
            double pv = -200, pn = -200;
            for (size_t j = 0; j < e.size(); ++j)
            {
                double s = -200; for (int i = std::max (0, e[j].von - 2); i < std::min (n, e[j].bis + 2); ++i) s = std::max (s, (double) a.spitze[(size_t) i]);
                pv = std::max (pv, s); pn = std::max (pn, s + (e[j].gewollt || musik[j] < v.schutz ? 0.0 : e[j].ride));
            }
            c = std::min (c, std::max (0.0, pv - pn));
            for (size_t j = 0; j < e.size(); ++j) if (! e[j].gewollt && musik[j] >= v.schutz) e[j].ride += c;
        }
        f.ausgleich = c;
    }
    // the track follows the loudness of the others, one value per unit so that pauses are never lifted
    if (v.musikStaerke > 0 && ! v.musik.empty())
    {
        double m = 0, w = 0;
        const auto bei = [&] (double t) { double q = 0, k = 0; for (int i = (int) t - 2; i <= (int) t + 2; ++i) if (i >= 0 && i < (int) v.musik.size() && v.musik[(size_t) i] > -80) { q += v.musik[(size_t) i]; ++k; } return k > 0 ? q / k : -200.0; };
        for (auto& x : e) { x.musik = bei (0.5 * sek (x.von + x.bis)); if (x.musik > -80) { m += x.musik * (x.bis - x.von); w += x.bis - x.von; } }
        for (auto& x : e) x.musik = w > 0 && x.musik > -80 && ! x.gewollt ? std::clamp ((x.musik - m / w) * v.musikStaerke, -v.musikGrenze, v.musikGrenze) : 0.0;
        // here too: louder, but never above the highest peak the track had before
        const auto spitze = [&] (const E& x) { double q = -200; for (int i = std::max (0, x.von - 2); i < std::min (n, x.bis + 2); ++i) q = std::max (q, (double) a.spitze[(size_t) i]); return q; };
        double hoechste = -200; for (auto& x : e) hoechste = std::max (hoechste, spitze (x));
        for (auto& x : e) if (x.musik > 0) x.musik = std::min (x.musik, std::max (0.0, hoechste - spitze (x) - x.ride));
    }
    else for (auto& x : e) x.musik = 0;
    // closeness: range below 200 Hz against everything above. A low note has more of it by nature, so the pitch is taken out first.
    if (v.bass > 0 && ! a.bassartig && a.tiefAnteil.size() == a.pegel.size())
    {
        struct P { double x, y; bool da; }; std::vector<P> q;
        for (auto& x : e)
        {
            double t = 0, g2 = 0, h = 0; int k = 0;
            for (int i = x.von; i < x.bis; ++i) if (a.ton[(size_t) i] > 0.85f && a.hz[(size_t) i] > 60 && a.pegel[(size_t) i] > x.pegel - 15) { const double l = en (a.pegel[(size_t) i]); g2 += l; t += l * en (a.tiefAnteil[(size_t) i]); h += std::log2 (a.hz[(size_t) i]); ++k; }
            q.push_back ({ k > 0 ? h / k : 0, k > 0 ? energieDb (t / std::max (g2 - t, g2 * 0.001)) : 0, k > 15 });
        }
        double sx = 0, sy = 0, sxx = 0, sxy = 0, z = 0; for (auto& r : q) if (r.da) { sx += r.x; sy += r.y; sxx += r.x * r.x; sxy += r.x * r.y; ++z; }
        if (z >= 4)
        {
            const double nenner = z * sxx - sx * sx, steig = nenner > 0.02 * z * z ? std::min (0.0, (z * sxy - sx * sy) / nenner) : 0.0;
            std::vector<float> rest; for (auto& r : q) if (r.da) rest.push_back ((float) (r.y - steig * r.x));
            const double normal = perz (rest, 0.5);
            for (size_t i = 0; i < e.size(); ++i)
            {
                if (! q[i].da || e[i].gewollt) continue;
                const double zuViel = std::min (9.0, std::max (0.0, q[i].y - steig * q[i].x - normal - 1.0) * v.bass);
                if (zuViel < 0.1) continue;
                // the shelf is gentle: how deep must it be so that exactly this much is missing at the fundamental?
                const double r = std::pow (2.0, q[i].x) / v.bassHz, anteil = 1 / (1 + r * r), k = -1 + std::sqrt (std::max (0.0, 1 - (1 - en (-zuViel)) / anteil));
                e[i].bass = inDb (std::max (0.03, 1 + k));
            }
        }
    }
    const double kleinste = std::max (0.004, a.tiefsterTon > 0 ? 1.0 / a.tiefsterTon : 0.01);
    f.instantMs = kleinste * 1000;
    f.ride = linie (e, v, kleinste, [] (const E& x) { return x.ride; });
    f.hand = linie (e, v, kleinste, [] (const E& x) { return x.hand + x.musik; });
    f.bass = linie (e, v, std::max (kleinste, 0.02), [] (const E& x) { return x.bass; });
    for (auto& x : e) f.einheiten.push_back ({ sek (x.von), sek (x.bis), (float) x.pegel, (float) x.ride, (float) x.hand, (float) x.musik, x.gewollt, x.gebunden });

    std::vector<Senke> pausen, atmer;
    {
        const double faktor = v.stilleDb <= -79.9 ? 0.0 : inFaktor (v.stilleDb);
        const bool gelernt = v.stilleSchwelle >= 0;
        // a pause begins where the sound has vanished in the noise, not where it becomes soft
        const double auf = gelernt ? std::max (a.rauschen + 6, a.laut - 62) : v.stilleSchwelle, zu = auf - v.abstand * (gelernt ? 0.5 : 1.0);
        std::vector<float> glatt (a.oben.size());
        for (int i = 0; i < n; ++i) { double s = 0; int c = 0; for (int j = std::max (0, i - 2); j <= std::min (n - 1, i + 2); ++j) { s += en (a.oben[(size_t) j]); ++c; } glatt[(size_t) i] = (float) energieDb (s / c); }
        std::vector<char> hoer (a.oben.size(), 0);
        bool offen = false;
        for (size_t i = 0; i < hoer.size(); ++i)
        {
            offen = glatt[i] > auf || (offen && glatt[i] > zu);
            // a clear pitch that still rings on is music, even if it is very soft
            const bool klingt = a.ton[i] > 0.92f && (a.bassartig || a.hz[i] > 100) && glatt[i] > auf - 10;
            hoer[i] = offen || (gelernt && (klingt || a.art[i] == artTon || a.art[i] == artSLaut));
        }
        for (auto& r : laeufe (hoer))                                    // single clicks and rumble do not open: something real has to follow
        {
            bool echt = ! gelernt;
            for (int i = r.von; i < r.bis; ++i) echt = echt || a.art[(size_t) i] == artTon || a.art[(size_t) i] == artSLaut;
            if (! echt) std::fill (hoer.begin() + r.von, hoer.begin() + r.bis, (char) 0);
        }
        for (auto& r : a.atmer)                                          // a breath directly before an entry belongs to the singing
        {
            int k = r.bis; while (k < n && k < r.bis + 35 && hoer[(size_t) k] == 0) ++k;
            if (k < n && k < r.bis + 35) std::fill (hoer.begin() + std::max (0, r.von - 3), hoer.begin() + k, (char) 1);
        }
        for (size_t i = 0; i < hoer.size(); ++i) hoer[i] = ! hoer[i] && a.art[i] != artUngelernt;     // never heard = never muted
        for (auto& r : laeufe (hoer))
        {
            const bool anfang = r.von == 0, schluss = r.bis >= n;
            const double von = anfang ? -1.0 : sek (r.von) + v.nachlauf, bis = schluss ? ende : sek (r.bis) - v.vorlauf;
            if (! anfang && ! schluss && r.sek() < v.kuerzeste) continue;
            const double auf2 = std::max (0.001, v.oeffnen), platz = bis - std::max (0.0, von) - auf2 - 0.01;
            if (platz < 0.02) continue;
            if (std::any_of (v.offenLassen.begin(), v.offenLassen.end(), [&] (double t) { return t >= sek (r.von) && t < sek (r.bis); })) continue;
            pausen.push_back ({ von, bis, faktor, std::min (std::max (0.01, v.schliessen), platz), auf2 });
            f.stumm.push_back (r);
        }
    }
    if (v.atmerDb < -0.01)
        for (auto& r : a.atmer)
        {
            const double von = std::max (0.001, sek (r.von) - 0.01), bis = sek (r.bis) - 0.005;
            if (auto* h = handBei (0.5 * (von + bis)); h != nullptr && h->gewollt) continue;
            atmer.push_back ({ von, bis, v.atmerDb <= -59.9 ? 0.0 : inFaktor (v.atmerDb), std::min (0.03, 0.4 * (bis - von)), std::min (0.025, 0.4 * (bis - von)) });
        }
    f.pausen = alsKnoten (std::move (pausen));
    f.atmer = alsKnoten (std::move (atmer));
    return f;
}

double reduktion (const Kompressor& k, double x)
{
    const double u = x - k.schwelle, s = 1 - 1 / std::max (1.0, k.ratio);
    if (k.knie > 0 && std::abs (u) < k.knie / 2) { const double y = u + k.knie / 2; return s * y * y / (2 * k.knie); }
    return u > 0 ? s * u : 0.0;
}
Schwankung schwankung (const Fahrt& f, const Kompressor& k, double gain, bool mitRide)
{
    Schwankung s; std::vector<float> a, b;
    double m = 0, w = 0;
    for (auto& e : f.einheiten) { a.push_back ((float) reduktion (k, e.pegel + gain)); b.push_back ((float) reduktion (k, e.pegel + gain + e.hand + e.musik + (mitRide ? e.ride : 0.0f))); m += b.back() * (e.bis - e.von); w += e.bis - e.von; }
    if (a.empty()) return s;
    s.vorher = perz (a, 0.95) - perz (a, 0.05); s.nachher = perz (b, 0.95) - perz (b, 0.05); s.mittel = w > 0 ? m / w : 0;
    return s;
}
}
