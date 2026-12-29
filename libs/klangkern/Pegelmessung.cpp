#include "Pegelmessung.h"
#include <algorithm>

namespace Pegel
{
static constexpr double pi = 3.14159265358979323846;

static Biquad hochpass (double f, double rate)
{
    const double k = std::tan (pi * std::min (f, rate * 0.45) / rate), n = 1 / (1 + std::sqrt (2.0) * k + k * k);
    Biquad q; q.b0 = n; q.b1 = -2 * n; q.b2 = n; q.a1 = 2 * (k * k - 1) * n; q.a2 = (1 - std::sqrt (2.0) * k + k * k) * n;
    return q;
}
static Biquad tiefpass (double f, double rate)
{
    const double k = std::tan (pi * std::min (f, rate * 0.45) / rate), n = 1 / (1 + std::sqrt (2.0) * k + k * k);
    Biquad q; q.b0 = k * k * n; q.b1 = 2 * q.b0; q.b2 = q.b0; q.a1 = 2 * (k * k - 1) * n; q.a2 = (1 - std::sqrt (2.0) * k + k * k) * n;
    return q;
}
// ITU-R BS.1770 pre-filter, computed for any sample rate
static Biquad kStufe1 (double rate)
{
    const double f = 1681.974450955533, g = 3.999843853973347, Q = 0.7071752369554196;
    const double k = std::tan (pi * f / rate), vh = std::pow (10.0, g / 20), vb = std::pow (vh, 0.4996667741545416), a0 = 1 + k / Q + k * k;
    Biquad q; q.b0 = (vh + vb * k / Q + k * k) / a0; q.b1 = 2 * (k * k - vh) / a0; q.b2 = (vh - vb * k / Q + k * k) / a0;
    q.a1 = 2 * (k * k - 1) / a0; q.a2 = (1 - k / Q + k * k) / a0;
    return q;
}
static Biquad kStufe2 (double rate)
{
    const double f = 38.13547087602444, Q = 0.5003270373238773, k = std::tan (pi * f / rate), a0 = 1 + k / Q + k * k;
    Biquad q; q.b0 = 1; q.b1 = -2; q.b2 = 1; q.a1 = 2 * (k * k - 1) / a0; q.a2 = (1 - k / Q + k * k) / a0;
    return q;
}

Lerner::~Lerner() { for (auto& s : stuecke) delete[] s.load(); }

void Lerner::vorbereiten (double r)
{
    rate = r;
    ++epoche;
}

void Lerner::leere()
{
    for (auto& s : stuecke)
        if (auto* p = s.load())
            for (int i = 0; i < proStueck; ++i) p[i].gueltig.store (0);
    letzter.store (0); uebersteuert.store (0); anzahl.store (0);
    summe[0].store (0); summe[1].store (0);
}

void Lerner::skaliere (double g)
{
    const float a = (float) g, q = (float) (g * g);
    for (int i = 0, n = ende(); i < n; ++i)
        if (auto* p = const_cast<Punkt*> (punkt (i)); p != nullptr && p->gueltig.load() != 0)
        {
            for (auto* x : { &p->quadrat[0], &p->quadrat[1], &p->k, &p->hoch, &p->tief }) x->store (x->load() * q);
            for (auto* x : { &p->betrag[0], &p->betrag[1], &p->spitze }) x->store (x->load() * a);
        }
}
Punkt* Lerner::erzwinge (int i)
{
    if (i < 0 || i >= proStueck * maxStuecke) return nullptr;
    auto& s = stuecke[(size_t) (i / proStueck)];
    if (s.load() == nullptr) s.store (new Punkt[(size_t) proStueck]{}, std::memory_order_release);
    return s.load() + i % proStueck;
}

void Lerner::starte (const Filter& f, int kanaele, double abPosition, bool behalten)
{
    lernt.store (false);
    if (! behalten) leere();
    filter = f;
    kanalzahl.store (kanaele);
    const int i = (int) std::clamp (abPosition / rate * proSekunde, 0.0, (double) (proStueck * maxStuecke - 1));
    wunsch.store (i);
    pflegeSpeicher();
    ++epoche;
    lernt.store (true);
}

void Lerner::pflegeSpeicher()
{
    const int i = wunsch.load();
    erzwinge (i);
    erzwinge (i + proStueck / 2);     // the next minute is ready long before it is needed
}

Aufnahme Lerner::aufnahme() const noexcept
{
    Aufnahme a;
    a.uebersteuert = uebersteuert.load();
    a.kanaele = kanalzahl.load();
    if (const auto n = anzahl.load(); n > 0)
        a.gleichspannung = std::max (std::abs (summe[0].load()), std::abs (summe[1].load())) / (double) n;
    return a;
}
void Lerner::setzeAufnahme (const Aufnahme& a) noexcept
{
    uebersteuert.store (a.uebersteuert); kanalzahl.store (a.kanaele);
    summe[0].store (a.gleichspannung); summe[1].store (0); anzahl.store (1);
}

void Lerner::setzeFilterZurueck() noexcept
{
    for (int c = 0; c < 2; ++c) { tief[c].leer(); scharf[c].leer(); k1[c].leer(); k2[c].leer(); hp[c].leer(); lp[c].leer(); vorher[c] = 0; gleich[c] = 0; }
    dezi1.leer(); dezi2.leer(); ring.fill (0); hq = tq = 0; teilZaehler = 0;
}

// Normalised autocorrelation of the last 85 ms at about 4 kHz: how periodic is the sound, and how low?
void Lerner::tonhoehe (float& staerke, float& hz) const noexcept
{
    constexpr int fenster = 208, kMin = 8, kMax = 134;
    float x[fenster + kMax];
    for (int i = 0; i < fenster + kMax; ++i) x[i] = ring[(size_t) ((ringPos - (fenster + kMax) + i) & 511)];
    const float* a = x + kMax;
    float ea = 0; for (int i = 0; i < fenster; ++i) ea += a[i] * a[i];
    staerke = hz = 0;
    if (ea < fenster * 1e-9f) return;                    // below -90 dBFS
    float eb = 0; for (int i = 0; i < fenster; ++i) eb += a[i - kMin + 1] * a[i - kMin + 1];
    float r[kMax + 1] {};
    float beste = 0;
    for (int k = kMin; k < kMax; ++k)
    {
        eb += a[-k] * a[-k] - a[fenster - k] * a[fenster - k];
        const float* v = a - k; float s = 0;
        for (int i = 0; i < fenster; ++i) s += a[i] * v[i];
        r[k] = s / std::sqrt (ea * std::max (eb, 1e-12f));
        beste = std::max (beste, r[k]);
    }
    staerke = std::min (1.0f, beste);
    if (beste < 0.5f) return;
    for (int k = kMin + 1; k < kMax - 1; ++k)              // the first strong peak, not a multiple of it
        if (r[k] > 0.9f * beste && r[k] >= r[k - 1] && r[k] >= r[k + 1])
        {
            const float n = r[k - 1] - 2 * r[k] + r[k + 1], d = n < 0 ? 0.5f * (r[k - 1] - r[k + 1]) / n : 0;
            hz = (float) (rate / teiler) / ((float) k + d);
            return;
        }
}

void Lerner::neuerPunkt() noexcept
{
    if (index >= 0 && gezaehlt == sollLaenge && gezaehlt > 0)
    {
        if (auto* p = punkt ((int) std::min<std::int64_t> (index, proStueck * maxStuecke)))
        {
            const double n = 1.0 / gezaehlt;
            for (int c = 0; c < 2; ++c) { p->quadrat[c].store ((float) (q[c] * n), std::memory_order_relaxed); p->betrag[c].store ((float) (b[c] * n), std::memory_order_relaxed); }
            p->spitze.store ((float) sp, std::memory_order_relaxed);
            p->k.store ((float) (kq * n), std::memory_order_relaxed);
            p->hoch.store ((float) (hq * n), std::memory_order_relaxed);
            p->tief.store ((float) (tq * n), std::memory_order_relaxed);
            float st, hz; tonhoehe (st, hz);
            p->ton.store (st, std::memory_order_relaxed); p->hz.store (hz, std::memory_order_relaxed);
            p->gueltig.store (1, std::memory_order_release);
            if ((int) index + 1 > letzter.load (std::memory_order_relaxed)) letzter.store ((int) index + 1);
        }
        for (int c = 0; c < 2; ++c) summe[c].store (summe[c].load (std::memory_order_relaxed) + dc[c], std::memory_order_relaxed);
        anzahl.fetch_add (gezaehlt, std::memory_order_relaxed);
        for (int c = 0; c < 2; ++c) { tief[c].entrauschen(); scharf[c].entrauschen(); k1[c].entrauschen(); k2[c].entrauschen(); hp[c].entrauschen(); lp[c].entrauschen(); }
        dezi1.entrauschen(); dezi2.entrauschen();
    }
    q[0] = q[1] = b[0] = b[1] = kq = sp = hq = tq = dc[0] = dc[1] = 0;
    gezaehlt = 0;
}

template <typename T> void Lerner::verarbeite (const T* const* ein, int kanaele, int samples, std::int64_t position) noexcept
{
    if (! lernt.load (std::memory_order_acquire) || kanaele < 1) return;
    kanaele = std::min (kanaele, 2);

    if (const int e = epoche.load(); e != meineEpoche)
    {
        meineEpoche = e;
        erwartet = -1;
        lowAn = filter.lowCut; sAnteil = filter.sLaute;
        for (int c = 0; c < 2; ++c) { tief[c] = hochpass (filter.lowCutHz, rate); scharf[c] = tiefpass (5000, rate); k1[c] = kStufe1 (rate); k2[c] = kStufe2 (rate); hp[c] = hochpass (5000, rate); lp[c] = tiefpass (200, rate); }
        teiler = std::max (1, (int) std::lround (rate / 4000)); dezi1 = dezi2 = tiefpass (1000, rate);
    }
    if (position != erwartet) { setzeFilterZurueck(); index = -1; q[0] = q[1] = b[0] = b[1] = kq = sp = dc[0] = dc[1] = 0; gezaehlt = 0; }
    erwartet = position + samples;

    // borders of a point in samples: exact for every sample rate, also 44100 / 100 = 441
    const auto beginn = [this] (std::int64_t i) { return (std::int64_t) std::ceil ((double) i * rate / proSekunde - 1e-6); };

    int n = 0;
    if (position < 0) n = (int) std::min<std::int64_t> (samples, -position);   // pre-roll before the song
    while (n < samples)
    {
        const auto pos = position + n;
        if (index < 0 || pos >= grenze)
        {
            if (index >= 0) neuerPunkt();
            index = (std::int64_t) std::floor ((double) pos * proSekunde / rate);
            while (beginn (index + 1) <= pos) ++index;
            while (beginn (index) > pos) --index;
            grenze = beginn (index + 1);
            sollLaenge = (int) (grenze - beginn (index));
            wunsch.store ((int) std::min<std::int64_t> (index, proStueck * maxStuecke - 1), std::memory_order_relaxed);
        }
        const int bis = (int) std::min<std::int64_t> (samples, grenze - position);
        for (int c = 0; c < kanaele; ++c)
        {
            const T* x = ein[c];
            double qs = 0, bs = 0, ks = 0, ds = 0, s = sp, alt = vorher[c];
            int lauf = gleich[c];
            for (int i = n; i < bis; ++i)
            {
                const double roh = (double) x[i], a = std::abs (roh);
                s = std::max (s, a);
                ds += roh;
                // a clipped wave stays on exactly the same high value
                if (a > 0.5 && ! (a < alt) && ! (a > alt)) { if (++lauf == 3) uebersteuert.fetch_add (1, std::memory_order_relaxed); }
                else lauf = 0;
                alt = a;
                double y = roh;
                if (lowAn) y = tief[c] (y);
                if (sAnteil > 0) y += sAnteil * (scharf[c] (y) - y);
                qs += y * y;
                bs += std::abs (y);
                const double kk = k2[c] (k1[c] (y));
                ks += kk * kk;
            }
            for (int i = n; i < bis; ++i) { const double h = hp[c] ((double) x[i]), t = lp[c] ((double) x[i]); hq += h * h / kanaele; tq += t * t / kanaele; }
            q[c] += qs; b[c] += bs; kq += ks; dc[c] += ds; sp = s; vorher[c] = alt; gleich[c] = lauf;
        }
        for (int i = n; i < bis; ++i)
        {
            const double m = kanaele > 1 ? 0.5 * ((double) ein[0][i] + (double) ein[1][i]) : (double) ein[0][i];
            const double d = dezi2 (dezi1 (m));
            if (++teilZaehler >= teiler) { teilZaehler = 0; ring[(size_t) ringPos] = (float) d; ringPos = (ringPos + 1) & 511; }
        }
        gezaehlt += bis - n;
        n = bis;
    }
    if (index >= 0 && erwartet >= grenze) { neuerPunkt(); index = -1; }
}
template void Lerner::verarbeite<float>  (const float* const*, int, int, std::int64_t) noexcept;
template void Lerner::verarbeite<double> (const double* const*, int, int, std::int64_t) noexcept;

//==============================================================================
namespace
{
    double perzentil (std::vector<double> v, double p)
    {
        if (v.empty()) return stille;
        const auto k = (size_t) std::clamp ((double) (v.size() - 1) * p, 0.0, (double) (v.size() - 1));
        std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) k, v.end());
        return v[k];
    }
    // energy mean of the loudest part
    double oberster (std::vector<double> db, double anteil)
    {
        if (db.empty()) return stille;
        const auto n = std::clamp ((size_t) std::llround ((double) db.size() * anteil), std::min<size_t> (10, db.size()), db.size());
        std::nth_element (db.begin(), db.begin() + (std::ptrdiff_t) (n - 1), db.end(), std::greater<>());
        double s = 0;
        for (size_t i = 0; i < n; ++i) s += std::pow (10.0, db[i] / 10);
        return energieDb (s / (double) n);
    }

    struct Reihe                                // a plain copy of the learned points
    {
        struct P { double q[2], b[2], s, k; bool g; };
        std::vector<P> p;
        explicit Reihe (const Lerner& l, double von = 0, double bis = 0)
        {
            const int n = bis > von ? std::min (l.ende(), (int) std::lround (bis * proSekunde)) : l.ende();
            p.resize ((size_t) std::max (0, n), P { { 0, 0 }, { 0, 0 }, 0, 0, false });
            for (int i = bis > von ? std::max (0, (int) std::lround (von * proSekunde)) : 0; i < n; ++i)
                if (auto* x = l.punkt (i); x != nullptr && x->gueltig.load (std::memory_order_acquire) != 0)
                    p[(size_t) i] = { { x->quadrat[0].load(), x->quadrat[1].load() }, { x->betrag[0].load(), x->betrag[1].load() }, x->spitze.load(), x->k.load(), true };
        }
        // moving mean over `breite` points without gaps, every `schritt` points
        template <typename Wert> std::vector<double> gleitend (int breite, int schritt, Wert&& w) const
        {
            std::vector<double> v;
            int lauf = 0;
            double s = 0;
            for (int i = 0; i < (int) p.size(); ++i)
            {
                if (! p[(size_t) i].g) { lauf = 0; continue; }
                if (++lauf >= breite && (lauf - breite) % schritt == 0)
                {
                    s = 0;
                    for (int j = i - breite + 1; j <= i; ++j) s += w (p[(size_t) j]);
                    v.push_back (s / breite);
                }
            }
            return v;
        }
    };

    // Reference for "active": the level that is reached for at least a second. A share of the whole
    // song would fail for an instrument that only plays in the outro, the maximum for a single click.
    double bezug (std::vector<double> db, size_t mindestens)
    {
        if (db.empty()) return stille;
        const auto k = std::min (mindestens, db.size() / 2);
        std::nth_element (db.begin(), db.begin() + (std::ptrdiff_t) k, db.end(), std::greater<>());
        return db[k];
    }
    std::vector<double> nurAktive (const std::vector<double>& db, size_t mindestens)
    {
        const double schwelle = std::max (-90.0, bezug (db, mindestens) - 30.0);
        std::vector<double> v;
        for (double x : db) if (x >= schwelle) v.push_back (x);
        return v;
    }
    std::vector<double> alsDb (std::vector<double> energie, double versatz = 0)
    {
        for (auto& e : energie) e = energieDb (e) + versatz;
        return energie;
    }

    double lufsVon (const Reihe& r, Messwert m, double anteil)
    {
        const auto k = [] (const Reihe::P& x) { return x.k; };
        if (m == Messwert::lufsGesamt)
        {
            const auto b = r.gleitend (40, 10, k);      // 400 ms, 75 % overlap
            auto mittel = [&b] (double schwelle) { double s = 0; size_t n = 0; for (double e : b) if (energieDb (e) - 0.691 > schwelle) { s += e; ++n; } return n > 0 ? energieDb (s / (double) n) - 0.691 : stille; };
            const double erst = mittel (-70);
            return erst <= stille ? stille : mittel (std::max (-70.0, erst - 10));
        }
        return oberster (nurAktive (alsDb (r.gleitend (m == Messwert::lufsMomentan ? 40 : 300, 10, k), -0.691), 10), anteil);
    }

    // needle of a VU meter: 99 % after 300 ms, about 1 % overshoot; result as dBFS of a sine
    std::vector<double> vuNadel (const Reihe& r, bool lauterer, bool stereo)
    {
        const double w = 2 * pi * 2.1, z = 0.81, h = 0.01 / 8;
        std::vector<double> v;
        double x = 0, dx = 0; int lauf = 0;
        for (auto& p : r.p)
        {
            if (! p.g) { x = dx = 0; lauf = 0; continue; }
            const double e = ! stereo ? p.b[0] : lauterer ? std::max (p.b[0], p.b[1]) : 0.5 * (p.b[0] + p.b[1]);
            for (int i = 0; i < 8; ++i) { dx += h * (w * w * (e - x) - 2 * z * w * dx); x += h * dx; }
            if (++lauf >= 30) v.push_back (inDb (std::max (0.0, x) * pi / 2));
        }
        return v;
    }

    // peaks of the single hits
    std::vector<double> schlaege (const Reihe& r)
    {
        std::vector<double> alle;
        for (auto& p : r.p) if (p.g && p.s > 0) alle.push_back (inDb (p.s));
        const double schwelle = std::max (-80.0, bezug (alle, 4) - 30);
        std::vector<double> v;
        const int n = (int) r.p.size();
        for (int i = 0; i < n; ++i)
        {
            const auto& p = r.p[(size_t) i];
            const double s = inDb (p.s);
            if (! p.g || s < schwelle) continue;
            double tief = 0; bool davor = false;
            for (int j = std::max (0, i - 5); j < i; ++j) if (r.p[(size_t) j].g) { tief = davor ? std::min (tief, inDb (r.p[(size_t) j].s)) : inDb (r.p[(size_t) j].s); davor = true; }
            if (davor && s - tief < 6) continue;
            double h = s;
            for (int j = i; j < std::min (n, i + 5); ++j) if (r.p[(size_t) j].g) h = std::max (h, inDb (r.p[(size_t) j].s));
            v.push_back (h);
            i += 7;                                     // at most one hit per 80 ms
        }
        return v;
    }
}

double lufs (const Lerner& l, Messwert m, double anteil) { return lufsVon (Reihe (l), m, anteil); }

Ergebnis werteAus (const Lerner& l, const Vorgaben& v)
{
    Ergebnis e;
    const Reihe r (l, v.von, v.bis);
    const auto auf = l.aufnahme();
    const bool stereo = auf.kanaele > 1;
    const auto quadrat = [&] (const Reihe::P& p) { return ! stereo ? p.q[0] : v.lautererKanal ? 0.0 : 0.5 * (p.q[0] + p.q[1]); };

    // which channel is louder? decided once for the whole song, not per moment
    int kanal = 0;
    if (stereo && v.lautererKanal)
    {
        const auto l0 = oberster (alsDb (r.gleitend (30, 5, [] (const Reihe::P& p) { return p.q[0]; })), 0.1);
        const auto l1 = oberster (alsDb (r.gleitend (30, 5, [] (const Reihe::P& p) { return p.q[1]; })), 0.1);
        kanal = l1 > l0 ? 1 : 0;
    }
    const auto rms = alsDb (r.gleitend (30, 1, [&] (const Reihe::P& p) { return stereo && v.lautererKanal ? p.q[kanal] : quadrat (p); }));
    const auto aktiv = nurAktive (rms, 100);

    double spitze = 0; size_t gehoert = 0;
    for (size_t i = 0; i < r.p.size(); ++i) if (auto& p = r.p[i]; p.g) { if (p.s > spitze) { spitze = p.s; e.spitzeBei = (double) i / proSekunde; } ++gehoert; }
    e.gehoertSekunden = (double) gehoert / proSekunde;
    e.aktivSekunden = bezug (rms, 100) > -90 ? (double) aktiv.size() / proSekunde : 0.0;
    e.hoechsteSpitze = inDb (spitze) + v.preGain;
    e.leise = perzentil (aktiv, 0.10) + v.preGain;
    e.laut  = perzentil (aktiv, 0.95) + v.preGain;

    const auto hiebe = schlaege (r);
    e.schlaege = (int) hiebe.size();
    if (v.messart == Messart::anschlag)
    {
        std::vector<double> kraeftig;                   // no ghost notes, no bleed
        const double oben = perzentil (hiebe, 0.95);
        for (double h : hiebe) if (h >= oben - 10) kraeftig.push_back (h);
        e.gemessen = perzentil (kraeftig, 0.5);
        if (kraeftig.size() >= 8) e.schlagStreuung = perzentil (kraeftig, 0.9) - perzentil (kraeftig, 0.1);
        e.genug = kraeftig.size() >= 3;
    }
    else
    {
        switch (v.messwert)
        {
            case Messwert::rms:    e.gemessen = oberster (aktiv, v.anteil); break;
            case Messwert::vu:     e.gemessen = oberster (nurAktive (vuNadel (r, v.lautererKanal, stereo), 100), v.anteil); break;
            case Messwert::spitze:
            {
                std::vector<double> s;
                for (size_t i = 0; i + 30 <= r.p.size(); i += 30) { double m = 0; for (size_t j = i; j < i + 30; ++j) m = std::max (m, r.p[j].s); if (m > 0) s.push_back (inDb (m)); }
                e.gemessen = oberster (nurAktive (s, 3), v.anteil);
                break;
            }
            case Messwert::lufsMomentan: case Messwert::lufsKurz: case Messwert::lufsGesamt:
                                   e.gemessen = lufsVon (r, v.messwert, v.anteil);
        }
        e.genug = e.aktivSekunden >= 1.0 && e.gemessen > -100;
    }
    if (e.gemessen > stille) e.gemessen += v.preGain;

    // recording check: only reports, never changes anything
    e.uebersteuertStellen = auf.uebersteuert;
    e.uebersteuert = auf.uebersteuert >= 3;
    e.gleichspannungDb = inDb (auf.gleichspannung);
    e.gleichspannung = e.gleichspannungDb > -50 && e.aktivSekunden > 0;
    e.zuLeise = e.aktivSekunden > 0 && e.hoechsteSpitze < -30;
    if (e.aktivSekunden > 0)
    {
        std::vector<double> pause;
        const double grenze = bezug (rms, 100) - 30;
        // digital silence is no noise; the first 0.3 s after a tone still ring
        for (double x : rms) if (x < grenze && x > -120) pause.push_back (x);
        if (pause.size() >= 100)
        {
            e.grundrauschen = perzentil (pause, 0.25) + v.preGain;
            e.rauscht = e.laut - e.grundrauschen < 35;
        }
    }

    // nobody sings or plays at -60 dBFS: an empty channel would get its noise lifted by 48 dB
    if (e.aktivSekunden > 0 && e.laut < -60 && e.hoechsteSpitze < -45) { e.nurRauschen = true; e.genug = false; }
    if (! e.genug) return e;
    double g = v.ziel - e.gemessen;
    if (std::abs (g - v.jetzigerGain) <= v.toleranz + 1e-9 && v.toleranz > 0) { g = v.jetzigerGain; e.inToleranz = true; }
    g = v.raster ? std::round (g / rasterDb) * rasterDb : std::round (g * 100) / 100;

    const bool schutz = v.spitzenSchutz || v.messart == Messart::gemischt;
    const double grenze = v.spitzenSchutz ? v.spitzenGrenze : -6.0;
    if (schutz && e.hoechsteSpitze + g > grenze + 1e-9)
    {
        const double vorher = g;
        const auto bremse = [&] (double s) { const double x = grenze - s; return v.raster ? std::floor (x / rasterDb + 1e-9) * rasterDb : std::floor (x * 100 + 1e-7) / 100; };
        g = bremse (e.hoechsteSpitze);
        // is it one single moment that stops everything? then the second highest place tells what would be possible
        const auto bei = (std::ptrdiff_t) std::lround (e.spitzeBei * proSekunde);
        double zweite = 0;
        for (std::ptrdiff_t i = 0; i < (std::ptrdiff_t) r.p.size(); ++i) if (r.p[(size_t) i].g && std::abs (i - bei) > 25) zweite = std::max (zweite, r.p[(size_t) i].s);
        e.ohneSpitze = std::min (vorher, bremse (inDb (zweite) + v.preGain));
        e.einzelneSpitze = e.ohneSpitze - g >= 2.0;
        e.spitzeBremst = true; e.inToleranz = false;
        e.fehltZumZiel = vorher - g;
    }
    if (g > 48 || g < -48) { g = std::clamp (g, -48.0, 48.0); if (v.raster) g = std::trunc (g / rasterDb) * rasterDb; e.amAnschlag = true; }
    e.gain = g;
    return e;
}

//==============================================================================
static std::int16_t db16 (double db) { return (std::int16_t) std::lround (std::clamp (db, -300.0, 300.0) * 100); }

int spalten (const Lerner& l, bool alt) { return (l.aufnahme().kanaele > 1 ? 6 : 4) + (alt ? 0 : 4); }

std::vector<std::int16_t> packe (const Lerner& l)
{
    // columns one after the other: they compress far better than mixed values
    const int n = l.ende(), sp = spalten (l), haupt = sp - 4;
    std::vector<std::int16_t> v ((size_t) (n * sp), 0);
    std::fill (v.begin(), v.begin() + (std::ptrdiff_t) n * haupt, db16 (-300));
    for (int i = 0; i < n; ++i)
        if (auto* p = l.punkt (i); p != nullptr && p->gueltig.load() != 0)
        {
            const double w[6] = { energieDb (p->quadrat[0].load()), inDb (p->betrag[0].load()), inDb (p->spitze.load()), energieDb (p->k.load()), energieDb (p->quadrat[1].load()), inDb (p->betrag[1].load()) };
            for (int s = 0; s < haupt; ++s) v[(size_t) (s * n + i)] = db16 (w[s]);
            // the helpers are coarser: half a dB, 2 % and a quarter tone are enough and save space
            const auto halb = [] (float w2) { return (std::int16_t) std::lround (std::max (-150.0, energieDb (w2)) * 2); };
            const float hz = p->hz.load();
            const std::int16_t h[4] = { halb (p->hoch.load()), halb (p->tief.load()), (std::int16_t) std::lround (p->ton.load() * 50), (std::int16_t) (hz > 1 ? std::lround (24 * std::log2 (hz)) : 0) };
            for (int s = 0; s < 4; ++s) v[(size_t) ((haupt + s) * n + i)] = h[s];
        }
    // difference to the previous value
    for (int s = 0; s < sp; ++s)
        for (int i = n - 1; i > 0; --i) v[(size_t) (s * n + i)] = (std::int16_t) ((std::uint16_t) v[(size_t) (s * n + i)] - (std::uint16_t) v[(size_t) (s * n + i - 1)]);
    return v;
}

bool entpacke (Lerner& l, const std::int16_t* d, size_t laenge, bool alt)
{
    const int sp = spalten (l, alt), haupt = alt ? sp : sp - 4;
    if (laenge % (size_t) sp != 0 || laenge / (size_t) sp > (size_t) (proStueck * maxStuecke)) return false;
    const int n = (int) (laenge / (size_t) sp);
    std::uint16_t w[10] {};
    for (int i = 0; i < n; ++i)
    {
        for (int s = 0; s < sp; ++s) w[s] = (std::uint16_t) (w[s] + (std::uint16_t) d[s * n + i]);
        auto db = [&w] (int s) { return (std::int16_t) w[s] / 100.0; };
        if (db (0) <= -299) continue;
        auto* p = l.erzwinge (i);
        auto e = [&] (int s) { return db (s) <= stille ? 0.0f : (float) std::pow (10.0, db (s) / 10); };
        auto a = [&] (int s) { return db (s) <= stille ? 0.0f : (float) std::pow (10.0, db (s) / 20); };
        p->quadrat[0].store (e (0)); p->betrag[0].store (a (1)); p->spitze.store (a (2)); p->k.store (e (3));
        p->quadrat[1].store (haupt > 4 ? e (4) : 0.0f); p->betrag[1].store (haupt > 4 ? a (5) : 0.0f);
        if (! alt)
        {
            const auto h = [&] (int s) { return (double) (std::int16_t) w[haupt + s]; };
            const auto halb = [&] (int s) { return h (s) <= -299 ? 0.0f : (float) std::pow (10.0, h (s) / 20); };
            p->hoch.store (halb (0)); p->tief.store (halb (1)); p->ton.store ((float) (h (2) / 50)); p->hz.store (h (3) > 0 ? (float) std::pow (2.0, h (3) / 24) : 0.0f);
        }
        p->gueltig.store (1);
    }
    l.setzeEnde (n);
    return true;
}
}
