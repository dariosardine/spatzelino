#include "Karte.h"
#include <cstring>

namespace Dyn
{
namespace
{
constexpr double ganzStill = -200;
std::int16_t cdb (double db) { return (std::int16_t) std::lround (std::clamp (db, ganzStill, 60.0) * 100); }
double energie (double db) { return db <= -199 ? 0 : std::exp (2 * db * nep); }
double ausEnergie (double e) { return e < 1e-20 ? ganzStill : std::log (e) / (2 * nep); }
double bandKante (int b) { return 30 * std::pow (600.0, b / (double) kBaender); }
double bandDb (std::uint8_t v) { return v == 0 ? ganzStill : v * 0.5 - 128; }
double anteilig (std::vector<double> v, double p) { if (v.empty()) return 0; const auto k = (size_t) std::clamp (p * (double) (v.size() - 1), 0.0, (double) v.size() - 1); std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) k, v.end()); return v[k]; }
bool drin (const std::vector<Bereich>& l, double s) { for (auto& b : l) if (s >= b.von && s < b.bis) return true; return false; }
}
double bandMitte (int b) { return std::sqrt (bandKante (b) * bandKante (b + 1)); }
double kGewicht (double hz) { static const auto f = [] { auto x = std::make_unique<SteuerFilter>(); x->lautheit (48000); return x; }(); return f->betragDb (48000, std::min (hz, 23000.0)); }

double Karte::anteil() const { int z = 0; for (auto v : eff[0]) z += v != ungehoert; return ms > 0 ? (double) z / ms : 0; }
void Karte::laenge (int n)
{
    if (n <= ms) return; ms = n; for (int c = 0; c < 2; ++c) { spitze[c].resize ((size_t) n, ungehoert); eff[c].resize ((size_t) n, ungehoert); mittel[c].resize ((size_t) n, 0); }
    band.resize ((size_t) (n / kSchritt + 1) * kBaender, 0); ton.resize ((size_t) (n / tonSchritt + 1), 0);
}

// ---------------------------------------------------------------- recorder
Schreiber::Block::Block() { for (int c = 0; c < 2; ++c) for (int i = 0; i < blockMs; ++i) { p[c][i].store (ungehoert, std::memory_order_relaxed); e[c][i].store (ungehoert, std::memory_order_relaxed); m[c][i].store (0, std::memory_order_relaxed); } for (auto& x : b) x.store (0, std::memory_order_relaxed); for (auto& x : t) x.store (0, std::memory_order_relaxed); }
Schreiber::~Schreiber() { for (auto& b : block) delete b.load(); }
void Schreiber::bereite (double r)
{
    fs = r; naechste = -1; msJetzt = -1; fftN = 1024; while (fftN < 8192 && r > fftN * 60) fftN *= 2; fft = std::make_unique<Mess::Fft> (fftN); ring.assign ((size_t) fftN * 2, 0.0); re.assign ((size_t) fftN, 0.0); im.assign ((size_t) fftN, 0.0); fenster.resize ((size_t) fftN); double w = 0; for (int i = 0; i < fftN; ++i) { fenster[(size_t) i] = 0.5 - 0.5 * std::cos (2 * std::numbers::pi * i / fftN); w += fenster[(size_t) i] * fenster[(size_t) i]; } eich = 0.5 / (fftN * w);
    teiler = std::max (1, (int) std::lround (r / 5500)); for (int i = 0; i < 2; ++i) { tief[i] = Biquad::baue (Biquad::tiefpass, r, 1100, i == 0 ? 0.54 : 1.31); tz[i] = {}; } tonRing.assign (tonN * 2, 0.0f); yinD.assign (tonN, 0.0); rp = tp = tn = 0;
}
void Schreiber::sorge (int von)
{
    for (int k = von / blockMs; k <= (von + 15000) / blockMs; ++k)
        if (k >= 0 && k < bloecke && block[k].load() == nullptr) { auto* b = new Block(); Block* leer = nullptr; if (! block[k].compare_exchange_strong (leer, b)) delete b; }      // timer and export may both come here
}
void Schreiber::rechne (const double* l, const double* r, int n, std::int64_t pos) noexcept
{
    if (pos < 0) return; if (pos != naechste) { msJetzt = -1; rp = tp = tn = 0; gezaehlt = 0; } naechste = pos + n;
    for (int i = 0; i < n; ++i)
    {
        const int m = (int) std::min<std::int64_t> ((std::int64_t) ((double) (pos + i) * 1000 / fs + 1e-6), (std::int64_t) bloecke * blockMs - 1);
        if (m != msJetzt) { if (msJetzt >= 0) fertig(); const bool erstes = msJetzt < 0 && pos + i > 0; msJetzt = m; soll = erstes ? -1 : 0; sp[0] = sp[1] = en[0] = en[1] = ab[0] = ab[1] = 0; gezaehlt = 0; }
        const double a = l[i], b = r[i]; sp[0] = std::max (sp[0], std::abs (a)); sp[1] = std::max (sp[1], std::abs (b)); en[0] += a * a; en[1] += b * b; ab[0] += std::abs (a); ab[1] += std::abs (b); ++gezaehlt;
        ring[(size_t) (rp % fftN) * 2] = a; ring[(size_t) (rp % fftN) * 2 + 1] = b; if (++rp >= 2 * fftN) rp = fftN;
        const double t = tief[1] (tief[0] ((a + b) * 0.5, tz[0]), tz[1]); if (++tn >= teiler) { tn = 0; tonRing[(size_t) (tp % tonN)] = tonRing[(size_t) (tp % tonN + tonN)] = (float) t; if (++tp >= 2 * tonN) tp = tonN; }
    }
}
void Schreiber::fertig() noexcept
{
    const double e0 = en[0] / gezaehlt, e1 = en[1] / gezaehlt; pegelJetzt = ausEnergie (std::max (e0, e1));
    auto* b = block[msJetzt / blockMs].load (std::memory_order_acquire); if (b == nullptr || soll < 0) return;
    const int i = msJetzt % blockMs; for (int c = 0; c < 2; ++c) { b->p[c][i].store (cdb (inDb (sp[c])), std::memory_order_relaxed); const double L = ausEnergie (c == 0 ? e0 : e1); b->e[c][i].store (cdb (L), std::memory_order_relaxed); b->m[c][i].store ((std::uint8_t) std::clamp ((int) std::lround ((L - inDb (ab[c] / gezaehlt)) * 20), 0, 255), std::memory_order_relaxed); }
    if (msJetzt % (2 * kSchritt) == 0 && rp >= fftN) spektrum (msJetzt - (int) (fftN * 500 / fs));
    if (msJetzt % tonSchritt == 0 && tp >= tonN) tonhoehe (msJetzt - (int) (tonN * teiler * 500 / fs));
    zuletzt.store (msJetzt, std::memory_order_relaxed); neu.store (true, std::memory_order_relaxed);
}
void Schreiber::spektrum (int ms) noexcept
{
    if (ms < 0) return; auto* b = block[ms / blockMs].load (std::memory_order_acquire); if (b == nullptr) return;
    const int ab = rp % fftN; double alles = 0; for (int i = 0; i < fftN; ++i) { const auto q = (size_t) ((ab + i) % fftN) * 2; re[(size_t) i] = ring[q] * fenster[(size_t) i]; im[(size_t) i] = ring[q + 1] * fenster[(size_t) i]; alles += re[(size_t) i] * re[(size_t) i] + im[(size_t) i] * im[(size_t) i]; }
    ms = ms / (2 * kSchritt) * 2 * kSchritt; auto* ziel = b->b + (ms % blockMs) / kSchritt * kBaender; if (alles < 1e-12) { for (int k = 0; k < kBaender; ++k) ziel[k].store (0, std::memory_order_relaxed); return; }      // every 10 ms, written into both places
    fft->rechne (re.data(), im.data()); const double bin = fs / fftN;
    const auto p = [&] (int k) { const auto a = (size_t) k, z = (size_t) (fftN - k); return re[a] * re[a] + im[a] * im[a] + re[z] * re[z] + im[z] * im[z]; };
    for (int k = 0; k < kBaender; ++k)
    {
        const double lo = bandKante (k) / bin, hi = std::min (bandKante (k + 1) / bin, fftN * 0.5 - 1); double s = 0;
        for (int j = std::max (1, (int) std::lround (lo)); j <= (int) std::lround (hi); ++j) s += p (j) * std::max (0.0, std::min (hi, j + 0.5) - std::max (lo, j - 0.5));
        const auto w8 = (std::uint8_t) std::clamp ((int) std::lround ((ausEnergie (s * eich) + 128) * 2), 1, 255); ziel[k].store (w8, std::memory_order_relaxed); ziel[k + kBaender].store (w8, std::memory_order_relaxed);
    }
}
void Schreiber::tonhoehe (int ms) noexcept      // YIN without memory of its own
{
    if (ms < 0) return; auto* b = block[ms / blockMs].load (std::memory_order_acquire); if (b == nullptr) return;
    const float* x = tonRing.data() + tp % tonN; const double rate = fs / teiler; const int gross = std::min ((int) (rate / 34), tonN / 2), klein = std::max (3, (int) (rate / 1000)), w = tonN - gross; double e = 0, summe = 0; int t0 = -1; for (int i = 0; i < tonN; ++i) e += (double) x[i] * x[i];
    double hz = 0;
    if (e / tonN > 1e-8)
    {
        for (int t = 1; t < gross; ++t)
        {
            float s = 0; for (int i = 0; i < w; ++i) { const float u = x[i] - x[i + t]; s += u * u; } summe += s; yinD[(size_t) t] = summe > 0 ? s * t / summe : 1;
            if (t0 >= 0) { if (yinD[(size_t) t] < yinD[(size_t) t0]) t0 = t; else break; } else if (t >= klein && yinD[(size_t) t] < 0.15) t0 = t;
        }
        if (t0 > 1 && t0 + 1 < gross) { const double a = yinD[(size_t) t0 - 1], m = yinD[(size_t) t0], c = yinD[(size_t) t0 + 1], q = a - 2 * m + c; hz = rate / (t0 + (q > 1e-12 ? std::clamp (0.5 * (a - c) / q, -0.5, 0.5) : 0.0)); }
    }
    b->t[(ms % blockMs) / tonSchritt].store ((std::uint16_t) std::lround (hz * 10), std::memory_order_relaxed);
}
bool Schreiber::uebertrage (Karte& k, double* unterschied)
{
    if (! neu.exchange (false)) return false; double u = 0; int z = 0, ende = 0;
    for (int q = bloecke - 1; q >= 0 && ende == 0; --q) if (auto* b = block[q].load()) for (int i = blockMs - 1; i >= 0; --i) if (b->e[0][i].load (std::memory_order_relaxed) != ungehoert) { ende = q * blockMs + i + 1; break; }
    k.laenge (ende);
    for (int q = 0; q < bloecke; ++q)
        if (auto* b = block[q].load())
        {
            for (int i = 0; i < blockMs; ++i)
            {
                if (b->e[0][i].load (std::memory_order_relaxed) == ungehoert) continue; const auto o = (size_t) (q * blockMs + i); if (o >= (size_t) ende) break; const bool war = k.eff[0][o] != ungehoert; const double alt = war ? k.pegel ((int) o) : 0;
                for (int c = 0; c < 2; ++c) { k.spitze[c][o] = b->p[c][i].exchange (ungehoert, std::memory_order_relaxed); k.eff[c][o] = b->e[c][i].exchange (ungehoert, std::memory_order_relaxed); k.mittel[c][o] = b->m[c][i].load (std::memory_order_relaxed); }
                if (war && alt > -50) { u += std::min (30.0, std::abs (k.pegel ((int) o) - alt)); ++z; }
                if (i % kSchritt == 0) for (int f = 0; f < kBaender; ++f) if (const auto v = b->b[i / kSchritt * kBaender + f].exchange (0, std::memory_order_relaxed); v != 0) k.band[o / kSchritt * kBaender + (size_t) f] = v;
                if (i % tonSchritt == 0) k.ton[o / tonSchritt] = b->t[i / tonSchritt].load (std::memory_order_relaxed);
            }
        }
    if (unterschied) *unterschied = z > 500 ? u / z : -1; return true;
}

void runde (Karte& k)
{
    for (int c = 0; c < 2; ++c) { for (auto* v : { &k.eff[c], &k.spitze[c] }) for (auto& x : *v) if (x != ungehoert) x = (std::int16_t) (std::lround (x * 0.1) * 10); for (auto& x : k.mittel[c]) x = (std::uint8_t) (x & ~3); } for (auto& x : k.band) x = (std::uint8_t) (x & ~1);
}
void verschiebe (Karte& k, int um)
{
    if (um == 0 || std::abs (um) >= k.ms) return; const auto schieb = [] (auto& v, std::ptrdiff_t n, auto leer) { const auto g = (std::ptrdiff_t) v.size(); if (std::abs (n) >= g) return; if (n > 0) { std::move_backward (v.begin(), v.end() - n, v.end()); std::fill (v.begin(), v.begin() + n, leer); } else if (n < 0) { std::move (v.begin() - n, v.end(), v.begin()); std::fill (v.end() + n, v.end(), leer); } };
    for (int c = 0; c < 2; ++c) { schieb (k.eff[c], um, ungehoert); schieb (k.spitze[c], um, ungehoert); schieb (k.mittel[c], um, (std::uint8_t) 0); }
    schieb (k.band, (std::ptrdiff_t) std::lround (um / (2.0 * kSchritt)) * 2 * kBaender, (std::uint8_t) 0); schieb (k.ton, (std::ptrdiff_t) std::lround (um / (double) tonSchritt), (std::uint16_t) 0);
}

// ---------------------------------------------------------------- reading the map
Analyse analysiere (const Karte& k)
{
    Analyse a; const int n = k.ms / 100; if (n < 5) return a; std::vector<double> e ((size_t) n, 0.0); std::vector<double> da;
    for (int i = 0; i < n; ++i) { double s = 0; int z = 0; for (int j = i * 100; j < i * 100 + 100; ++j) if (k.gehoert (j)) { s += energie (k.pegel (j)); ++z; } e[(size_t) i] = z > 50 ? s / z : 0; if (e[(size_t) i] > 1e-9) da.push_back (ausEnergie (e[(size_t) i])); }
    a.klingt.assign ((size_t) n, 0); if (da.size() < 5) return a; const double oben = anteilig (da, 0.95), tor = std::max ({ oben - 30, k.rauschen + 6, -80.0 });
    std::vector<double> kurz, lang; double ganz = 0; int gz = 0;
    for (int i = 0; i < n; ++i) { const double L = ausEnergie (e[(size_t) i]); if (L > tor && ! drin (k.pausen, i * 0.1 + 0.05)) { a.klingt[(size_t) i] = 1; ganz += e[(size_t) i]; ++gz; } }
    for (int i = 0; i + 1 < n; ++i) if (a.klingt[(size_t) i] && a.klingt[(size_t) i + 1]) kurz.push_back (ausEnergie ((e[(size_t) i] + e[(size_t) i + 1]) / 2));
    for (int i = 0; i + 10 <= n; i += 2) { double s = 0; int z = 0; for (int j = i; j < i + 10; ++j) if (a.klingt[(size_t) j]) { s += e[(size_t) j]; ++z; } if (z >= 5) lang.push_back (ausEnergie (s / z)); }
    if (kurz.size() < 5) { a.laut = a.leise = oben; return a; } a.laut = anteilig (kurz, 0.9); a.leise = anteilig (kurz, 0.1); a.schwankung = a.laut - a.leise; a.langsam = lang.size() > 5 ? std::min (a.schwankung, anteilig (lang, 0.9) - anteilig (lang, 0.1)) : 0;

    // attacks: a peak that stands out from the time before it
    double vor = ganzStill; int sperre = -1; std::vector<double> folge; folge.reserve (1024);
    for (int i = 0; i < k.ms; ++i)
    {
        if (! k.gehoert (i)) { vor = ganzStill; continue; } const double h = k.hoechste (i);
        if (i > sperre && h > vor + 9 && h > oben - 18)
        {
            Anschlag s; s.ms = i; s.spitze = h; int bei = i; for (int j = i; j < std::min (k.ms, i + 40); ++j) if (k.gehoert (j) && k.hoechste (j) > s.spitze + 0.2) { s.spitze = k.hoechste (j); bei = j; }
            int ab = bei; while (ab > 0 && ab > bei - 60 && k.gehoert (ab - 1) && k.hoechste (ab - 1) > s.spitze - 20) --ab; int auf = bei; while (auf > ab && k.hoechste (auf - 1) > s.spitze - 1) --auf; s.anstieg = std::max (0.5, (double) (auf - ab)); s.ms = ab;
            double d = 0; int z = 0; for (int j = bei + 50; j < std::min (k.ms, bei + 150); ++j) if (k.gehoert (j)) { d += energie (k.pegel (j)); ++z; } s.danach = z > 0 ? ausEnergie (d / z) : ganzStill; a.anschlaege.push_back (s); sperre = bei + 60; vor = h;
        }
        vor = std::max (h, vor + 0.03 * (std::max (h, -100.0) - std::max (vor, -100.0)));          // falls slowly, so that one note counts once
    }
    for (size_t i = 1; i < a.anschlaege.size(); ++i) folge.push_back ((a.anschlaege[i].ms - a.anschlaege[i - 1].ms) * 0.001);
    if (folge.size() > 3) { a.abstand = anteilig (folge, 0.5); a.abstandKurz = anteilig (folge, 0.1); std::vector<double> r, au; for (size_t i = 0; i < a.anschlaege.size(); ++i) { auto& s = a.anschlaege[i]; r.push_back (s.anstieg); const int bis = i + 1 < a.anschlaege.size() ? a.anschlaege[i + 1].ms : k.ms; int j = s.ms + (int) s.anstieg + 10; while (j < bis && k.gehoert (j) && k.pegel (j) > s.spitze - 26) ++j; au.push_back (j - s.ms); } a.anstieg = anteilig (r, 0.5); a.ausklang = anteilig (au, 0.5); }

    if (a.anschlaege.size() > 5) { std::vector<double> h; for (auto& s : a.anschlaege) h.push_back (s.spitze); const double m = anteilig (h, 0.7); h.erase (std::remove_if (h.begin(), h.end(), [m] (double x) { return x < m - 12; }), h.end()); a.schlagLaut = anteilig (h, 0.9); a.schlagLeise = anteilig (h, 0.1); }
    // lowest note, bass, density, vibrato
    std::vector<double> toene; for (size_t i = 2; i < k.ton.size(); ++i) { const double x = k.ton[i], y = k.ton[i - 1], z = k.ton[i - 2]; if (x > 0 && std::abs (x - y) < 0.03 * x && std::abs (x - z) < 0.04 * x) toene.push_back (x * 0.1); } if (toene.size() > 10) a.tiefsterTon = anteilig (toene, 0.03);
    double bass = 0, summe = 0; for (size_t i = 0; i + kBaender <= k.band.size(); i += kBaender * 4) for (int b = 0; b < kBaender; ++b) { const double q = energie (bandDb (k.band[i + (size_t) b])); summe += q; if (bandMitte (b) < 130) bass += q; } a.bassAnteil = summe > 0 ? bass / summe : 0;
    std::vector<double> hoch; for (int i = 0; i < k.ms; i += 100) { double h = ganzStill; for (int j = i; j < std::min (k.ms, i + 100); ++j) if (k.gehoert (j)) h = std::max (h, k.hoechste (j)); if (i / 100 < n && a.klingt[(size_t) (i / 100)]) hoch.push_back (h); } a.dichte = std::clamp ((11 - (anteilig (hoch, 0.98) - ausEnergie (ganz / std::max (1, gz)))) / 6, 0.0, 1.0);
    for (size_t i = 0; i < k.ton.size();)
    {
        if (k.ton[i] == 0) { ++i; continue; } size_t j = i + 1; while (j < k.ton.size() && k.ton[j] > 0 && std::abs (1200 * std::log2 ((double) k.ton[j] / k.ton[j - 1])) < 90) ++j;
        constexpr size_t breit = 20;             // 400 ms
        for (size_t s = i; s + breit <= j; s += 5)
        {
            double m = 0, st = 0; std::array<double, breit> c {}; for (size_t q = 0; q < breit; ++q) { c[q] = 1200 * std::log2 (k.ton[s + q] / 1000.0); m += c[q] / breit; } double sx = 0; for (size_t q = 0; q < breit; ++q) { const double x = (double) q - (breit - 1) / 2.0; st += x * (c[q] - m); sx += x * x; } st /= sx;
            double q2 = 0; int wechsel = 0; double alt = 0; for (size_t q = 0; q < breit; ++q) { const double d = c[q] - m - st * ((double) q - (breit - 1) / 2.0); q2 += d * d; if (std::abs (d) > 5) { if (alt != 0 && (d > 0) != (alt > 0)) ++wechsel; alt = d; } }
            const double hz = wechsel / 0.8, tiefe = std::sqrt (q2 / breit); if (hz >= 3.5 && hz <= 9 && tiefe > 11 && tiefe < 90) { const double von = (double) s * tonSchritt * 0.001, bis = von + breit * tonSchritt * 0.001; if (! a.vibrato.empty() && von <= a.vibrato.back().bis) a.vibrato.back().bis = bis; else a.vibrato.push_back ({ von, bis }); }
        }
        i = j;
    }
    return a;
}

// ---------------------------------------------------------------- calculating ahead
bool hoertGefiltert (const ModulWerte& m)
{
    const auto& z = m.z; bool an = m.f[rLow] > 0 || m.f[rHigh] < 21900 || z[zGlockeDb] != 0 || z[zNeigung] != 0 || z[zKurve] != 0; if (z[zEqAn] > 0.5) for (int b = 0; b < eqBaender; ++b) an |= z[(size_t) (zEq + b * 6 + eTyp)] > 0; return an;
}
bool kannBesteKurve (const ModulWerte& m) { const int v = (int) m.f[rVerhalten]; return v != vPumpen && v != vBus && v != vOpto && v != vRoehre && v != vRoehrenOpto && m.z[zQuelle] == (double) qEigen && m.f[rRatio] > 0; }
std::vector<float> silbenKurve (const Karte& k, const ModulWerte& w)
{
    std::vector<float> r ((size_t) k.ms, 0.0f); const double anteil = w.f[sSilben] * 0.01, ausdruck = w.f[sBewegung] * 0.01; if (anteil == 0 || k.ms < 200) return r; std::vector<double> e ((size_t) k.ms + 1, 0.0), L ((size_t) k.ms), s ((size_t) k.ms + 1, 0.0); std::vector<int> z ((size_t) k.ms + 1, 0);
    for (int i = 0; i < k.ms; ++i) e[(size_t) i + 1] = e[(size_t) i] + (k.gehoert (i) ? energie (k.pegel (i)) : 0); double oben = ganzStill; for (int i = 0; i < k.ms; ++i) { const int a = std::max (0, i - 60), b = std::min (k.ms, i + 61); L[(size_t) i] = ausEnergie ((e[(size_t) b] - e[(size_t) a]) / (b - a)); oben = std::max (oben, L[(size_t) i]); }
    for (int i = 0; i < k.ms; ++i) { const bool da = L[(size_t) i] > oben - 35 && ! drin (k.atmer, i * 0.001) && ! drin (k.pausen, i * 0.001); s[(size_t) i + 1] = s[(size_t) i] + (da ? L[(size_t) i] : 0); z[(size_t) i + 1] = z[(size_t) i] + da; }
    std::vector<double> g ((size_t) k.ms + 1, 0.0); double halt = 0; for (int i = 0; i < k.ms; ++i) { const int a = std::max (0, i - 700), b = std::min (k.ms, i + 701), n = z[(size_t) b] - z[(size_t) a]; const bool da = z[(size_t) i + 1] > z[(size_t) i]; if (da && n > 100) halt = silbenZiel (L[(size_t) i], (s[(size_t) b] - s[(size_t) a]) / n, anteil, ausdruck); else if (n == 0) halt = 0; g[(size_t) i + 1] = g[(size_t) i] + halt; }
    for (int i = 0; i < k.ms; ++i) { const int a = std::max (0, i - 40), b = std::min (k.ms, i + 41); r[(size_t) i] = (float) ((g[(size_t) b] - g[(size_t) a]) / (b - a)); } return r;
}
double Vorschau::schnitt (int m, const Karte& k, const Analyse& a) const
{
    const auto& g = m < 0 ? gr : grM[m]; double s = 0; int z = 0; for (int i = 0; i < (int) g.size(); ++i) if (i / 100 < (int) a.klingt.size() && a.klingt[(size_t) (i / 100)] && k.gehoert (i)) { s -= g[(size_t) i]; ++z; } return z > 0 ? s / z : 0;
}
bool rechneVoraus (const Karte& k, const Analyse& a, const KettenWerte& werte, double tempo, const Auftrag& auf, Vorschau& v)
{
    constexpr int mal = 8; constexpr double fs = mal * 1000;               // eight samples stand for one millisecond
    v = {}; v.werte = werte; v.tempo = tempo; v.ms = k.ms; if (k.ms == 0) return true; auto w = werte; w.g[gBypass] = 0; w.g[gVorausschau] = 0;
    const int von = std::clamp (auf.von, 0, k.ms), bis = std::clamp (auf.bis, von, k.ms), voraus = std::clamp ((int) std::lround (auf.voraus), 0, 200); bool beste[module] {};
    auto filter = std::make_unique<SteuerFilter>(); std::vector<double> kurve[module]; bool fremd[module] {}, aktiv[module] {}, stimmt[module] {}; std::vector<float> silben[module]; size_t nA = 0, nS = 0; int detektor[module] {}; double kq[kBaender]; for (int b = 0; b < kBaender; ++b) kq[b] = energie (kGewicht (bandMitte (b)));
    for (int m = 0; m < module; ++m)
    {
        auto& q = w.m[(size_t) m]; if ((int) q.f[rArt] == artStimme && q.f[rAn] > 0.5) { v.grM[m].assign ((size_t) k.ms, 0.0f); stimmt[m] = true; if (auf.voraus > 0) silben[m] = silbenKurve (k, q); continue; } if ((int) q.f[rArt] != artKompressor) continue; aktiv[m] = q.f[rAn] > 0.5; if (! aktiv[m]) continue; v.grM[m].assign ((size_t) k.ms, 0.0f);
        beste[m] = auf.beste && kannBesteKurve (q);
        if (beste[m]) { verhaltenEinsetzen ((int) q.f[rVerhalten], q); q.f[rVerhalten] = vEigen; q.f[rErkennung] = 2; q.f[rHoerpunkt] = 0; q.z[zFenster] = std::max (12.0, q.z[zFenster]); q.f[rAttack] = 1; q.f[rRelease] = 4; q.f[rHold] = 0; q.z[zGedaechtnis] = q.z[zMaterial] = q.z[zGlaettung] = q.z[zZweiWege] = q.z[zTempoGr] = 0; q.z[zReleaseNote] = 0; }
        auto voll = q; verhaltenEinsetzen ((int) voll.f[rVerhalten], voll); detektor[m] = (int) voll.f[rErkennung];
        if (detektor[m] == 5) { q.f[rErkennung] = 1; }
        const int quelle = (int) q.z[zQuelle]; fremd[m] = quelle == qSidechain1 || quelle == qSidechain2 || quelle == qMidi; if (fremd[m]) v.ungefaehr = true;
        if (const bool gefiltert = hoertGefiltert (q); gefiltert || detektor[m] == 4)
        {
            v.ungefaehr = true; auto ohne = q; filter->leere(); Kompressor::baueFilter (ohne, 48000, *filter); kurve[m].resize (kBaender); for (int b = 0; b < kBaender; ++b) kurve[m][(size_t) b] = energie (filter->betragDb (48000, std::min (bandMitte (b), 23000.0))) * (detektor[m] == 4 ? kq[b] : 1.0);
        }
        if (q.f[rWirk] > 0 && q.f[rWirk] != 3 && q.f[rWirk] != 4) v.ungefaehr = true;
        if (q.z[zTrockenLow] > 0 || q.z[zTrockenHigh] < 21900) { q.z[zTrockenLow] = 0; q.z[zTrockenHigh] = 22000; v.ungefaehr = true; }
    }
    auto kette = std::make_unique<Kette>(); kette->bereite (fs, { voraus * mal, 0, voraus * mal }); for (auto& q : kette->modulKern) q.vorschau = true; for (auto& q : kette->stimmKern) q.vorschau = true; for (auto& q : kette->farbKern) q.vorschau = true;
    v.gr.assign ((size_t) k.ms, 0.0f); v.aus.assign ((size_t) k.ms, -200.0f); v.ausSp.assign ((size_t) k.ms, -200.0f); const double st = std::max (1e-6, werte.g[gStaerke] * 0.01); size_t vib = 0; Takt takt; takt.laeuft = true; takt.tempo = tempo; takt.ppqJeSample = tempo / 60 / fs;
    for (int i = std::max (0, von - 1500); i < bis + voraus; ++i)
    {
        if (auf.abbruch != nullptr && (i & 1023) == 0 && auf.abbruch->load()) return false;
        double x[2][mal]; const bool da = i < k.ms && k.gehoert (i); double fake = 1, echt = 1;
        for (int c = 0; c < 2; ++c)
        {
            double P = da ? faktor (0.01 * k.spitze[c][(size_t) i]) : 0; const double R = da ? faktor (0.01 * k.eff[c][(size_t) i]) : 0; if (P <= 1.1e-10) P = 0;
            P = std::max (P, R); if (P == 0) { for (double& q : x[c]) q = 0; }
            else
            {
                // eight values like those of a wave, bent until peak and RMS are right
                static constexpr double welle[mal] { 0.471, 0.773, 0.957, 1, 0.882, 0.634, 0.290, 0.098 }; static const auto tafel = [] { std::array<double, 256> t {}; for (int q = 0; q < 256; ++q) { const double soll = q / 255.0; double lo = 0, hi = 60; for (int l = 0; l < 40; ++l) { const double y = (lo + hi) / 2; double z = 0; for (double g : welle) z += std::pow (g, 2 * y) / mal; (z > soll ? lo : hi) = y; } t[(size_t) q] = lo; } return t; }();
                const double y = tafel[(size_t) std::clamp ((int) std::lround (R * R / (P * P) * 255), 0, 255)]; double z = 0; for (int j = 0; j < mal; ++j) { x[c][j] = P * std::pow (welle[j], y); z += x[c][j] * x[c][j] / mal; } const double g = R / std::sqrt (z); for (double& q : x[c]) q *= g;
            }
            if (c == 0 || R > echt) { echt = da ? R * faktor (-0.05 * k.mittel[c][(size_t) i]) : R; fake = 0; for (double q : x[c]) fake += q / mal; }
        }
        const auto* e = i < k.ms && (size_t) (i / kSchritt + 1) * kBaender <= k.band.size() ? &k.band[(size_t) (i / kSchritt) * kBaender] : nullptr; double ganz = 0; double en[kBaender]; if (e != nullptr) for (int b = 0; b < kBaender; ++b) { en[b] = energie (bandDb (e[b])); ganz += en[b]; }
        while (vib < a.vibrato.size() && a.vibrato[vib].bis * 1000 <= i) ++vib; const bool vb = vib < a.vibrato.size() && i >= a.vibrato[vib].von * 1000; const double hz = (size_t) (i / tonSchritt) < k.ton.size() ? k.ton[(size_t) (i / tonSchritt)] * 0.1 : 0;
        for (int m = 0; m < module; ++m)
        {
            if (! aktiv[m]) continue; auto& q = kette->modulKern[m]; double f = 1; if (fremd[m]) f = 0; else if (! kurve[m].empty() && ganz > 0) { double s = 0; for (int b = 0; b < kBaender; ++b) s += en[b] * kurve[m][(size_t) b]; f = std::sqrt (s / ganz); }
            if (detektor[m] == 3 && fake > 0) f *= echt / fake;
            q.vorschauF[0] = q.vorschauF[1] = f; q.fuehrung.vibrato = vb; q.fuehrung.halbeSchwingung = hz > 0 ? 500 / hz : 0;
        }
        const auto ist = [i] (const std::vector<Bereich>& l, size_t& n) { while (n < l.size() && l[n].bis * 1000 <= i) ++n; return n < l.size() && i >= l[n].von * 1000; }; kette->atmerJetzt = ist (k.atmer, nA); kette->sJetzt = ist (k.sLaute, nS);
        for (int m = 0; m < module; ++m) if (! silben[m].empty()) { auto& q = kette->stimmKern[m].fuehrung; q.kurve = silben[m].data(); q.kurveN = (int) silben[m].size(); q.pos = std::max (0, i - voraus); q.jeSample = 1.0 / mal; q.gilt = true; }
        takt.ppq = i * mal * takt.ppqJeSample; kette->rechne (x[0], x[1], mal, w, nullptr, takt);
        const int o = i - voraus; if (o < von || o >= bis || ! k.gehoert (o)) continue;
        double summe = 0; for (int m = 0; m < module; ++m) if (aktiv[m]) { const auto& q = kette->modulKern[m]; double g = 0, l = 0, r = 0; const double s = q.werte().f[rStaerke] * 0.01 * st; if (q.werte().f[rRatio] > 0 || q.aktiv()) for (int j = 0; j < mal; ++j) { l += q.regelung[0][j] / mal; r += q.regelung[1][j] / mal; } g = std::min (l, r); v.grM[m][(size_t) o] = (float) (s > 1e-3 ? g / s : 0); summe += (int) w.m[(size_t) m].z[zWeg] == 0 ? g : 0; }
        for (int m = 0; m < module; ++m) if (stimmt[m]) { double g = 0; for (int j = 0; j < mal; ++j) g += kette->stimmKern[m].regelung[(size_t) j] / mal; const double q = w.m[(size_t) m].f[rStaerke] * 0.01 * st; v.grM[m][(size_t) o] = (float) (q > 1e-3 ? g / q : 0); if ((int) w.m[(size_t) m].z[zWeg] == 0) summe += g; }
        double en2[2] {}, h = 0; for (int c = 0; c < 2; ++c) for (double q : x[c]) { en2[c] += q * q / mal; h = std::max (h, std::abs (q)); } v.gr[(size_t) o] = (float) summe; v.aus[(size_t) o] = (float) ausEnergie (std::max (en2[0], en2[1])); v.ausSp[(size_t) o] = (float) inDb (h);
    }
    // the calmest curve that still takes away everything: lowest value of the neighbourhood, then an even mean over the same width
    if (auf.beste)
    {
        std::vector<float> alt = v.gr; bool eine = false;
        for (int m = 0; m < module; ++m)
        {
            if (! aktiv[m] || ! beste[m]) continue; eine = true; const auto& roh = werte.m[(size_t) m]; const int halb = std::max (2, (int) std::lround (std::max (5 * std::exp2 (werte.g[gWeichheit] * 0.055), std::min (150.0, roh.f[rAttack] * 0.5)))); auto& g = v.grM[m]; const int n = (int) g.size(); std::vector<float> t ((size_t) n), alt2 = g; std::vector<int> f; f.resize ((size_t) n); int kopf = 0, ende = 0, rein = 0;
            for (int i = 0; i < n; ++i) { for (; rein < n && rein <= i + halb; ++rein) { while (ende > kopf && g[(size_t) f[(size_t) (ende - 1)]] >= g[(size_t) rein]) --ende; f[(size_t) ende++] = rein; } while (f[(size_t) kopf] < i - halb) ++kopf; t[(size_t) i] = g[(size_t) f[(size_t) kopf]]; }
            // two means in a row make a round shape; together as wide as the search
            for (int lauf = 0; lauf < 2; ++lauf) { const int h = std::max (1, halb / 2); double s = 0; const auto q = [&] (int i) { return (double) t[(size_t) std::clamp (i, 0, n - 1)]; }; for (int i = -h; i <= h; ++i) s += q (i); std::vector<float> u ((size_t) n); for (int i = 0; i < n; ++i) { u[(size_t) i] = (float) (s / (2 * h + 1)); s += q (i + h + 1) - q (i - h); } t.swap (u); }
            const double s = roh.f[rStaerke] * 0.01 * st; for (int i = 0; i < n; ++i) if ((int) roh.z[zWeg] == 0) v.gr[(size_t) i] += (float) (s * (t[(size_t) i] - alt2[(size_t) i])); g.swap (t);
        }
        if (eine) for (int i = von; i < bis; ++i) { const float d = v.gr[(size_t) i] - alt[(size_t) i]; if (v.aus[(size_t) i] > -199) { v.aus[(size_t) i] += d; v.ausSp[(size_t) i] += d; } }
    }
    return true;
}

bool gleicheRegelung (const KettenWerte& a, const KettenWerte& b)
{
    if (a.ordnung != b.ordnung || a.g[gEin] != b.g[gEin] || a.g[gStaerke] != b.g[gStaerke] || a.g[gWeichheit] != b.g[gWeichheit]) return false; bool letztes = true;
    for (int i = module - 1; i >= 0; --i)
    {
        const auto m = (size_t) a.ordnung[(size_t) i]; const auto &x = a.m[m], &y = b.m[m]; if (x == y) { if ((int) x.f[rArt] != artLeer) letztes = false; continue; } if ((int) x.f[rArt] == artLeer && (int) y.f[rArt] == artLeer) continue;
        if (! letztes) return false; letztes = false; auto q = x; for (int f : { (int) rStaerke, (int) rMakeup, (int) rMix }) q.f[(size_t) f] = y.f[(size_t) f]; if (! (q == y)) return false;
    }
    return true;
}
void Kette::fuehre (const Gelerntes* l, double ms, double je, bool gilt, double versatz) noexcept
{
    const double hinten = ms - (bau.voraus + (double) os[0].hochLatenz() / fein) * je; const int o = (int) ms;
    for (int m = 0; m < module; ++m)
    {
        auto& f = modulKern[m].fuehrung; if (l == nullptr) { const bool a = f.halten, b = f.kannHalten; f = {}; f.halten = a; f.kannHalten = b; stimmKern[m].fuehrung = {}; continue; }
        const size_t t = (size_t) std::max (0, o / tonSchritt), v = (size_t) std::max (0, o / 100); f.halbeSchwingung = gilt && t < l->ton.size() && l->ton[t] > 0 ? 5000.0 / l->ton[t] : 0; f.vibrato = gilt && v < l->vibrato.size() && l->vibrato[v];
        f.kurve = l->kurve[m].data(); f.kurveN = (int) l->kurve[m].size(); f.pos = hinten; f.jeSample = je / fein; f.versatzDb = versatz; f.gilt = gilt && l->betrieb != bLive && l->da[m] && l->passt && o < l->ms;
        auto& q = stimmKern[m].fuehrung; q.kurve = f.kurve; q.kurveN = f.kurveN; q.pos = f.pos; q.jeSample = f.jeSample; q.gilt = f.gilt; q.grundton = l->grundton;
    }
    const size_t t10 = (size_t) std::max (0, o / 10); const char laut_ = l != nullptr && gilt && t10 < l->laute.size() ? l->laute[t10] : 0; atmerJetzt = laut_ == 1; sJetzt = laut_ == 2;
}

// ---------------------------------------------------------------- judging
Messwerte messe (const Karte& k, const Analyse& a, const std::vector<float>* rms, const std::vector<float>* sp)
{
    Messwerte m; const int n = k.ms / 100; if (n < 5) return m; double h = ganzStill, akt = 0; int az = 0; std::vector<double> e ((size_t) n, 0.0); double kq[kBaender]; for (int b = 0; b < kBaender; ++b) kq[b] = energie (kGewicht (bandMitte (b)));
    for (int i = 0; i < n; ++i)
        for (int j = i * 100; j < i * 100 + 100; ++j)
        {
            if (! k.gehoert (j)) continue; const double q = energie (rms ? (double) (*rms)[(size_t) j] : k.pegel (j)), s = sp ? (double) (*sp)[(size_t) j] : k.hoechste (j); h = std::max (h, s); if (a.klingt.size() > (size_t) i && a.klingt[(size_t) i]) { akt += q; ++az; }
            double gw = 1; const size_t o = (size_t) (j / kSchritt) * kBaender; if (o + kBaender <= k.band.size()) { double x = 0, y = 0; for (int b = 0; b < kBaender; ++b) { const double w = energie (bandDb (k.band[o + (size_t) b])); x += w * kq[b]; y += w; } if (y > 0) gw = x / y; } e[(size_t) i] += q * gw * 2 / 100;
        }
    m.crest = az > 0 ? h - ausEnergie (akt / az) : 0;
    const auto mittel = [&] (int breit, double tor, double rel, std::vector<double>* aus) { double s = 0; int z = 0; for (int i = 0; i + breit <= n; ++i) { double q = 0; for (int j = i; j < i + breit; ++j) q += e[(size_t) j] / breit; const double L = ausEnergie (q) - 0.691; if (L > tor) { s += q; ++z; if (aus) aus->push_back (L); } } (void) rel; return z > 0 ? ausEnergie (s / z) - 0.691 : ganzStill; };
    const double l1 = mittel (4, -70, 0, nullptr); m.laut = mittel (4, l1 - 10, 0, nullptr); std::vector<double> kurz; const double k1 = mittel (30, -70, 0, nullptr); mittel (30, k1 - 20, 0, &kurz); if (kurz.size() > 10) { m.lra = anteilig (kurz, 0.95) - anteilig (kurz, 0.1); m.psr = h - *std::max_element (kurz.begin(), kurz.end()); }
    std::vector<double> p; for (auto& s : a.anschlaege) { double hs = ganzStill, d = 0; int z = 0; for (int j = s.ms; j < std::min (k.ms, s.ms + 40); ++j) if (k.gehoert (j)) hs = std::max (hs, sp ? (double) (*sp)[(size_t) j] : k.hoechste (j)); const int bei = s.ms + (int) s.anstieg; for (int j = bei + 50; j < std::min (k.ms, bei + 150); ++j) if (k.gehoert (j)) { d += energie (rms ? (double) (*rms)[(size_t) j] : k.pegel (j)); ++z; } if (z > 50 && s.danach > -90) p.push_back (hs - ausEnergie (d / z)); } m.punch = p.size() > 3 ? anteilig (p, 0.5) : 0;
    return m;
}
namespace
{
std::string z1 (double v, int st = 1) { char t[40]; std::snprintf (t, sizeof t, "%.*f", st, std::abs (v)); std::string s (t); for (auto& c : s) if (c == '.') c = ','; return (v < -0.049 ? "−" : "") + s; }
std::string zeit (double s) { char t[20]; std::snprintf (t, sizeof t, "%d:%02d", (int) s / 60, (int) s % 60); return t; }
}
Urteil urteile (const Karte& k, const Analyse& a, const Vorschau& v, const Umstand& u)
{
    Urteil r; if (k.ms < 1000 || v.ms != k.ms || v.gr.empty()) return r; r.vor = messe (k, a, nullptr, nullptr); r.nach = messe (k, a, &v.aus, &v.ausSp); const int n = k.ms / 100;
    const auto gewollt = [&] (double s) { return drin (u.gewollt, s); };
    // what is left of the movement
    { std::vector<double> x; for (int i = 0; i + 1 < n; ++i) if (a.klingt[(size_t) i] && a.klingt[(size_t) i + 1]) { double s = 0; for (int j = i * 100; j < i * 100 + 200; ++j) if (k.gehoert (j)) s += energie (v.aus[(size_t) j]); x.push_back (ausEnergie (s / 200)); } r.schwankungNach = anteilig (x, 0.9) - anteilig (x, 0.1); }
    r.summe = v.schnitt (-1, k, a); double jeModul[module] {}; int staerkster = -1; for (int m = 0; m < module; ++m) if (! v.grM[m].empty()) { jeModul[m] = v.schnitt (m, k, a) * v.werte.m[(size_t) m].f[rStaerke] * 0.01; if (jeModul[m] > 0.05 && (int) v.werte.m[(size_t) m].f[rArt] == artKompressor && (staerkster < 0 || jeModul[m] > jeModul[staerkster])) staerkster = m; }
    { std::vector<Eingriff> l; for (int i = 0; i < n; ++i) { double g = 0; int o = 0; for (int j = i * 100; j < i * 100 + 100; ++j) if (v.gr[(size_t) j] < g) { g = v.gr[(size_t) j]; o = j; } if (g < -0.5) l.push_back ({ o * 0.001, g }); } std::sort (l.begin(), l.end(), [] (auto& x, auto& y) { return x.db < y.db; }); for (auto& e : l) { bool nah = false; for (auto& g : r.staerkste) nah |= std::abs (g.sek - e.sek) < 2; if (! nah) r.staerkste.push_back (e); if (r.staerkste.size() == 10) break; } }

    const auto warne = [&] (Warnung w) { if (w.sek >= 0 && gewollt (w.sek)) return; r.warnungen.push_back (std::move (w)); }; const auto name = [] (int m) { return "M" + std::to_string (m + 1); };
    const double dauer = k.ms * 0.001; const bool schlaege = a.anschlaege.size() > 6 && a.abstand > 0 && a.abstand < 1.6 && (double) a.anschlaege.size() / dauer > 0.4; bool zurueck[module]; std::fill (std::begin (zurueck), std::end (zurueck), true); std::vector<float> tmp;
    const auto lautAenderung = [&] (auto&& nehmen) { double x = 0, y = 0; for (int i = 0; i < k.ms; ++i) if (k.gehoert (i) && nehmen (i)) { x += energie (k.pegel (i)); y += energie (v.aus[(size_t) i]); } return x > 0 && y > 0 ? ausEnergie (y) - ausEnergie (x) : 0.0; }; const double normal = lautAenderung ([&] (int i) { return i / 100 < n && a.klingt[(size_t) (i / 100)] != 0; });
    if (r.summe > 0.1)
        for (int m = 0; m < module; ++m)
        {
            if (jeModul[m] < 0.1 || (int) v.werte.m[(size_t) m].f[rArt] != artKompressor) continue; const auto& q = v.werte.m[(size_t) m]; const auto& g = v.grM[m]; const double s = q.f[rStaerke] * 0.01; const bool pumpt = (int) q.f[rVerhalten] == vPumpen;
            if (schlaege && ! pumpt) { int spaet = 0, zz = 0; for (size_t i = 1; i < a.anschlaege.size(); ++i) { const int o = a.anschlaege[i].ms - 3; if (o <= 0 || a.anschlaege[i].ms - a.anschlaege[i - 1].ms > 1600) continue; ++zz; spaet += g[(size_t) o] * s < -1; } zurueck[m] = zz == 0 || spaet * 2 < zz; const double soll = std::round (a.abstand * 800); if (! zurueck[m] && q.z[zReleaseNote] == 0 && q.f[rRelease] > soll * 1.15 && q.f[rAttack] < 60 && u.gemisch == false) warne ({ 1, name (m) + ": Das Release ist zu lang. Beim nächsten Schlag ist die Regelung noch nicht zurück.", -1, m, rRelease, soll, "Release " + z1 (soll, 0) + " ms" }); }
            { double bewegt = 0; int zz = 0, wechsel = 0; float letzt = 0, umkehr = 0; int ri = 0; for (int i = 10; i < k.ms; i += 2) if (i / 100 < n && a.klingt[(size_t) (i / 100)]) { ++zz; const float d = g[(size_t) i] - letzt; letzt = g[(size_t) i]; if (std::abs (d) < 0.02f) continue; const int neu = d > 0 ? 1 : -1; if (neu != ri) { if (std::abs (g[(size_t) i] - umkehr) * s > 0.6) ++wechsel; umkehr = g[(size_t) i]; ri = neu; } bewegt += std::abs (d); } const double proS = zz > 0 ? wechsel / (zz * 0.002) : 0; if (proS > 28 && ! pumpt) { const double soll = std::min (400.0, std::round (std::max (40.0, q.f[rRelease] * 2))); if (soll > q.f[rRelease] * 1.2) warne ({ 2, name (m) + ": Das Release ist zu kurz. Die Regelung zittert innerhalb der Töne.", -1, m, rRelease, soll, "Release " + z1 (soll, 0) + " ms" }); } }
            if (a.tiefsterTon > 0 && a.tiefsterTon < 220) { const auto p = probiere (q, a.tiefsterTon, std::clamp (jeModul[m] * 2, 4.0, 12.0), u.tempo); const double hs = std::ceil (5000 / a.tiefsterTon) / 10; if (p.klirr > 1 && q.f[rHold] < hs) warne ({ 5, name (m) + ": Tiefe Töne verzerren, " + z1 (p.klirr) + " % beim tiefsten Ton (" + z1 (a.tiefsterTon, 0) + " Hz).", -1, m, rHold, hs, "Hold " + z1 (hs) + " ms" }); }
            if (u.gemisch && a.bassAnteil > 0.6 && q.f[rLow] < 60 && q.z[zQuelle] == (double) qEigen && jeModul[m] > 0.5) warne ({ 6, name (m) + ": Der Bass löst fast alles aus (" + z1 (a.bassAnteil * 100, 0) + " %).", -1, m, rLow, 100, "Low-Cut 100 Hz" });
            if (q.f[rKopplung] < 60 && jeModul[m] > 2 && (int) q.f[rWirk] == 0) { double d = 0; int zz = 0; for (int i = 0; i < k.ms; i += 10) if (k.gehoert (i) && k.pegel (i) > a.leise) { d += std::abs (k.eff[0][(size_t) i] - k.eff[1][(size_t) i]) * 0.01; ++zz; } if (zz > 0 && d / zz * (1 - q.f[rKopplung] * 0.01) * std::min (1.0, q.f[rRatio]) > 2) warne ({ 13, name (m) + ": Links und rechts werden verschieden geregelt, das Bild wandert.", -1, m, rKopplung, 100, "Kopplung 100 %" }); }
        }
    if (r.summe > 0.3)
    {
        if (schlaege && r.vor.punch - r.nach.punch > 3 && staerkster >= 0) { const double soll = std::round (std::clamp (std::max (v.werte.m[(size_t) staerkster].f[rAttack] * 2, a.anstieg + 10), 5.0, 80.0)); warne ({ 3, "Der Anschlag geht verloren: Punch " + z1 (r.vor.punch) + " → " + z1 (r.nach.punch) + " dB.", -1, staerkster, rAttack, soll, "Attack " + z1 (soll, 0) + " ms" }); }
        const auto bereich = [&] (const std::vector<Bereich>& l) { return lautAenderung ([&] (int i) { return drin (l, i * 0.001) && k.pegel (i) > -95; }); };
        if (! k.atmer.empty()) if (const double d = bereich (k.atmer) - normal; d > 3) warne ({ 7, "Atmer kommen " + z1 (d) + " dB hoch.", k.atmer.front().von, -1, 0, 0, "Atmer halten" });
        if (! k.pausen.empty()) if (const double d = bereich (k.pausen) - normal; d > 3) { const double soll = std::round (std::clamp (k.rauschen + 8, -100.0, -25.0)); warne ({ 8, "Rauschen in Pausen kommt " + z1 (d) + " dB hoch.", k.pausen.front().von, staerkster, k.rauschen > -100 && staerkster >= 0 ? 1000 + zPause : -1, soll, "In Pausen halten" }); }
        if (u.levelFahrt > 4 && r.summe > 5) warne ({ 10, "Level fährt schon bis " + z1 (u.levelFahrt) + " dB, dazu nimmt Dynamik im Schnitt " + z1 (r.summe) + " dB. Eins von beiden darf weniger tun.", -1, -1, -1, 0, "" });
        const double budget = u.budget > 0 ? u.budget : 10; if (r.summe > budget + 0.05 && staerkster >= 0) { const double soll = std::floor (v.werte.m[(size_t) staerkster].f[rStaerke] * std::max (0.2, 1 - (r.summe - budget) / jeModul[staerkster])); warne ({ 11, "Zusammen sind es " + z1 (r.summe) + " dB, das Budget ist " + z1 (budget) + " dB.", -1, staerkster, rStaerke, soll, name (staerkster) + " Stärke " + z1 (soll, 0) + " %" }); }
        if (! u.gemisch && a.schwankung > 0 && a.schwankung < u.fenster && r.summe > 1) warne ({ 12, "Hier ist nichts zu tun: Die Spur schwankt nur " + z1 (a.schwankung) + " dB, erlaubt sind " + z1 (u.fenster) + " dB.", -1, staerkster, rAn, 0, name (std::max (0, staerkster)) + " ausschalten" });
        else if (a.dichte > 0.8 && r.summe > 2) warne ({ 12, "Die Spur ist schon stark komprimiert. Mehr bringt hier wenig.", -1, -1, -1, 0, "" });
        if (const double d = r.nach.laut - r.vor.laut; d > 0.5 && staerkster >= 0) { const double soll = std::round ((v.werte.m[(size_t) staerkster].f[rMakeup] - d) * 10) / 10; warne ({ 14, "Das Ergebnis ist " + z1 (d) + " LU lauter als das Original. Lauter klingt schnell besser, auch wenn es das nicht ist.", -1, staerkster, rMakeup, soll, "Makeup " + z1 (soll) + " dB" }); }
        if (k.teile.size() > 1) { double lx = 1e9, hx = -1e9, ly = 0, hy = 0, wo = 0; for (size_t i = 0; i < k.teile.size(); ++i) { const double vonS = k.teile[i].first, bisS = i + 1 < k.teile.size() ? k.teile[i + 1].first : dauer; double x = 0, y = 0; int zz = 0; for (int j = (int) (vonS * 1000); j < std::min (k.ms, (int) (bisS * 1000)); ++j) if (k.gehoert (j) && j / 100 < n && a.klingt[(size_t) (j / 100)]) { x += energie (k.pegel (j)); y += energie (v.aus[(size_t) j]); ++zz; } if (zz < 2000) continue; const double p = ausEnergie (x / zz), q = ausEnergie (y / zz); if (p < lx) { lx = p; ly = q; } if (p > hx) { hx = p; hy = q; wo = vonS; } } if (hx > lx && (hx - lx) - (hy - ly) > 1) warne ({ 15, "Der lauteste Songteil hebt sich weniger ab: " + z1 (hx - lx) + " → " + z1 (hy - ly) + " dB.", wo, staerkster, staerkster >= 0 ? 1000 + zGleich : -1, 100, "Gleich viel Kompression" }); }
        // pumping: the gain moves with the beat although everything above the bass stands still
        if (u.tempo > 30) { const double schlag = 60000 / u.tempo; std::vector<double> hub; for (double t = 0; t + schlag < k.ms; t += schlag) { float lo = 0, hi = -200; double eo = -300, eu = 300; int zz = 0; for (int j = (int) t; j < (int) (t + schlag); j += kSchritt) { const float g = v.gr[(size_t) j]; lo = std::min (lo, g); hi = std::max (hi, g); double q = 0; const size_t o = (size_t) (j / kSchritt) * kBaender; for (int b = 0; b < kBaender; ++b) if (bandMitte (b) > 200) q += energie (bandDb (k.band[o + (size_t) b])); const double L = ausEnergie (q); eo = std::max (eo, L); eu = std::min (eu, L); ++zz; } if (zz > 0 && eo > -60 && eo - eu < 5) hub.push_back (hi - lo); } bool gewolltP = false; for (int m = 0; m < module; ++m) gewolltP |= jeModul[m] > 0.1 && ((int) v.werte.m[(size_t) m].f[rVerhalten] == vPumpen || v.werte.m[(size_t) m].z[zQuelle] != (double) qEigen); if (! gewolltP && hub.size() > 8 && anteilig (hub, 0.5) > 2 && staerkster >= 0) warne ({ 16, "Es pumpt im Takt um " + z1 (anteilig (hub, 0.5)) + " dB, während der Klang steht.", -1, staerkster, rLow, 120, "Low-Cut 120 Hz" }); }
    }
    for (int m = 0; m < module; ++m)
    {
        if (v.grM[m].empty()) continue; auto& s = r.satz[m]; if ((int) v.werte.m[(size_t) m].f[rArt] == artStimme) { double auf_ = 0, ab_ = 0; for (float x : v.grM[m]) { auf_ = std::max (auf_, (double) x); ab_ = std::min (ab_, (double) x); } const double q = v.werte.m[(size_t) m].f[rStaerke] * 0.01; s = auf_ < 0.05 && ab_ > -0.05 ? "Gleicht keine Silben an." : "Hebt Silben um höchstens " + z1 (auf_ * q) + " dB an und senkt um höchstens " + z1 (-ab_ * q) + " dB."; continue; } if (v.werte.m[(size_t) m].f[rRatio] <= 0) { s = "Ratio 1:1, lässt alles durch."; continue; } if (jeModul[m] < 0.05) { s = "Greift im ganzen Song nicht ein."; continue; }
        const auto& g = v.grM[m]; const double st = v.werte.m[(size_t) m].f[rStaerke] * 0.01; float t = 0; int bei = 0; for (int i = 0; i < k.ms; ++i) if (g[(size_t) i] < t) { t = g[(size_t) i]; bei = i; } s = "Senkt im Schnitt " + z1 (jeModul[m]) + " dB, höchstens " + z1 (-t * st) + " dB bei " + zeit (bei * 0.001) + "."; if (schlaege) s += zurueck[m] ? " Ist vor dem nächsten Schlag zurück." : " Kommt vor dem nächsten Schlag nicht zurück.";
    }
    return r;
}

// ---------------------------------------------------------------- suggesting. All start values are estimates from common practice.
const std::vector<Klangart>& klangarten()
{
    static const std::vector<Klangart> l {
        { "vocal", "Lead Vocal", vStimme, vOpto, 5, 1, 20, 60, 250, false, 0 }, { "rap", "Rap", vStimme, vVielseitig, 4, 0.5, 10, 40, 150, false, 0 }, { "backing", "Backing Vocals", vStimme, vGeschmeidig, 3.5, 2, 20, 80, 250, false, 0 },
        { "kick", "Kick", vSauber, vDruckvoll, 3, 5, 30, 40, 250, false, 0, true }, { "snare", "Snare", vSauber, vDruckvoll, 4, 3, 20, 40, 300, false, 0, true }, { "toms", "Toms", vSauber, vDruckvoll, 4, 5, 25, 60, 350, false, 0, true }, { "overhead", "Overheads, Becken", vSauber, vGeschmeidig, 6, 10, 40, 80, 400, true, 1.5 }, { "perc", "Percussion", vSauber, vVielseitig, 5, 3, 20, 40, 250, false, 0, true }, { "drumbus", "Drum-Bus", vBus, vBus, 6, 10, 30, 80, 300, true, 2 },
        { "bass", "Bass", vSauber, vRoehrenOpto, 3, 5, 40, 60, 400, false, 0 }, { "808", "808, Synth-Bass", vSauber, vSauber, 3, 10, 40, 80, 400, false, 0 },
        { "agit", "Akustikgitarre", vVielseitig, vVielseitig, 5, 5, 30, 60, 300, false, 0 }, { "egit", "E-Gitarre, clean", vVielseitig, vOpto, 5, 5, 30, 60, 300, false, 0 }, { "zerr", "E-Gitarre, verzerrt", vSauber, vGeschmeidig, 6, 10, 40, 80, 300, false, 0 },
        { "piano", "Klavier", vSauber, vGeschmeidig, 7, 8, 40, 100, 400, false, 0 }, { "flaeche", "Fläche, Orgel", vSauber, vGeschmeidig, 6, 10, 60, 100, 500, false, 0 }, { "synth", "Synth", vSauber, vVielseitig, 5, 5, 30, 60, 300, false, 0 }, { "streicher", "Streicher", vSauber, vGeschmeidig, 8, 15, 60, 150, 500, false, 0 }, { "blaeser", "Bläser, Saxophon", vStimme, vOpto, 5, 3, 25, 60, 300, false, 0 },
        { "bus", "Bus", vBus, vBus, 6, 10, 40, 100, 400, true, 1.5 }, { "master", "Summe", vMastering, vMastering, 8, 20, 50, 120, 500, true, 1 }, { "andere", "Etwas anderes", vSauber, vVielseitig, 6, 5, 30, 60, 300, false, 0 } };
    return l;
}
double schwelleFuer (const Karte& k, const Analyse& a, KettenWerte w, int m, double ziel, double tempo, const std::atomic<bool>* ab)
{
    // the part of the song with the most to do is enough for the search, a pass over everything at the end corrects the rest
    w.m[(size_t) m].f[rAn] = 1; double lo = -80, hi = 0; Vorschau v; const int teil = std::min (k.ms, 60000); int von = 0; if (k.ms > teil) { double best = -1; for (int s = 0; s + teil <= k.ms; s += 10000) { double q = 0; for (int i = s / 100; i < (s + teil) / 100 && i < (int) a.klingt.size(); ++i) q += a.klingt[(size_t) i]; if (q > best) { best = q; von = s; } } }
    const auto miss = [&] (double t, int vonMs, int bisMs) { w.m[(size_t) m].f[rThreshold] = t; Auftrag q; q.abbruch = ab; q.von = vonMs; q.bis = bisMs; if (! rechneVoraus (k, a, w, tempo, q, v)) return -1.0; double s = 0; int z = 0; for (int i = vonMs; i < bisMs; ++i) if (i / 100 < (int) a.klingt.size() && a.klingt[(size_t) (i / 100)] && k.gehoert (i)) { s -= v.grM[m][(size_t) i]; ++z; } return z > 0 ? s / z * w.m[(size_t) m].f[rStaerke] * 0.01 : 0.0; };
    for (int i = 0; i < 9; ++i) { const double t = (lo + hi) / 2, g = miss (t, von, von + teil); if (g < 0) return 0; if (g < ziel) hi = t; else lo = t; }
    double t = (lo + hi) / 2; if (k.ms > teil) for (int i = 0; i < 3; ++i) { const double g = miss (t, 0, k.ms); if (g < 0) return 0; const double ratio = std::max (0.2, std::min (1.0, w.m[(size_t) m].f[rRatio])); t = std::clamp (t + (g - ziel) / ratio, -80.0, 0.0); } return std::round (t * 10) / 10;
}
Vorschlag schlageVor (const Karte& k, const Analyse& a, const Klangart& art, Umstand u, const std::atomic<bool>* ab)
{
    Vorschlag v; u.gemisch = art.gemisch; const auto baue = [&] { KettenWerte w; for (size_t i = 0; i < v.zeilen.size(); ++i) { w.m[i] = v.zeilen[i].werte; } return w; };
    if (k.ms < 3000 || a.klingt.empty() || a.schwankung <= 0) { v.kopf = "Dafür habe ich noch zu wenig gehört. Spiele den Song einmal ab."; v.nichts = true; return v; }
    const bool schlag = art.schlag && a.schlagLaut > -100; const double schwankt = schlag ? a.schlagLaut - a.schlagLeise : a.schwankung, laut = schlag ? a.schlagLaut - 6 : a.laut, leise = schlag ? a.schlagLeise - 9 : a.leise; double noetig = schwankt - u.fenster; double fuerRatio = 0; const auto z = [] (double x, int st = 1) { return z1 (x, st); };
    const double relAusAbstand = a.abstand > 0 ? a.abstand * 800 : 200, rel = std::round (std::clamp (std::min (relAusAbstand, a.ausklang > 30 ? a.ausklang * 1.2 : 1e9), art.relMin, art.relMax)), att = std::round (std::clamp (a.anstieg + 10, art.attackMin, art.attackMax));
    const auto neu = [&] (int verhalten, double thr, double ratio, double knee, double attack, double release) { ModulWerte m (artKompressor); m.f[rVerhalten] = verhalten; m.f[rThreshold] = std::round (std::clamp (thr, -80.0, 0.0) * 2) / 2; m.f[rRatio] = 1 - 1 / ratio; m.f[rKnee] = knee; m.f[rAttack] = attack; m.f[rRelease] = release; return m; };
    if (art.kleber > 0)
    {
        auto m = neu (art.dicht, a.leise, 2, 6, std::round (std::clamp (a.anstieg + 20, art.attackMin, art.attackMax)), rel); if (a.bassAnteil > 0.6) m.f[rLow] = 100;
        v.zeilen.push_back ({ "Verbinden", "Hier geht es nicht ums Glätten, sondern um eine gemeinsame Bewegung: 2:1, im Schnitt etwa " + z (art.kleber) + " dB.", m }); auto w = baue(); v.zeilen[0].werte.f[rThreshold] = schwelleFuer (k, a, w, 0, art.kleber, u.tempo, ab); v.kopf = "Eine sanfte Stufe genügt.";
    }
    else if (noetig <= 0.5) { v.nichts = true; v.kopf = std::string ("Hier ist nichts zu tun. ") + (schlag ? "Die Schläge schwanken " : "Die Spur schwankt ") + z (schwankt) + " dB, erlaubt sind " + z (u.fenster) + " dB."; return v; }
    else
    {
        v.kopf = std::string (schlag ? "Die Schläge schwanken " : "Die Spur schwankt ") + z (schwankt) + " dB, erlaubt sind " + z (u.fenster) + " dB. Es fehlen " + z (noetig) + " dB."; if (noetig > 10 || (! schlag && a.langsam > 0.6 * a.schwankung && noetig > 3)) v.kopf += " Vieles davon ist langsam: Lass Level mehr fahren, dann muss hier weniger passieren."; noetig = std::min (noetig, 10.0);
        const bool zwei = noetig > 4; const double schnell = zwei ? std::min (5.0, noetig * 0.4) : 0;
        if (zwei) v.zeilen.push_back ({ "Spitzen zuerst", "Eine schnelle Stufe nimmt nur die lautesten Stellen, etwa " + z (schnell) + " dB.", neu (art.schnell, laut - 1, 5, 4, std::clamp (a.anstieg * 0.5, 0.5, 5.0), std::round (std::clamp (rel * 0.5, 40.0, 120.0))) });
        const double ratio = std::clamp ((schwankt - schnell) / u.fenster, 1.3, 6.0); fuerRatio = schwankt - schnell; v.zeilen.push_back ({ zwei ? "Dann gleichmäßig" : "Gleichmäßig machen", "", neu (art.dicht, leise, std::round (ratio * 10) / 10, 10, att, rel) });
    }
    // it checks itself: every warning may change exactly the value that causes it
    std::string bleibt; int angepasst = 0;
    for (int lauf = 0; lauf < 6; ++lauf)
    {
        if (ab != nullptr && ab->load()) return v; auto w = baue(); Vorschau s; Auftrag q; q.abbruch = ab; if (! rechneVoraus (k, a, w, u.tempo, q, s)) return v; bool anders = false;
        for (size_t i = 0; i < v.zeilen.size(); ++i) if (const double g = s.schnitt ((int) i, k, a); g > 6.2) { v.zeilen[i].werte.f[rThreshold] = schwelleFuer (k, a, w, (int) i, 5.8, u.tempo, ab); w = baue(); anders = true; } if (anders) { ++angepasst; continue; }
        const auto r = urteile (k, a, s, u); bleibt.clear();
        for (auto& x : r.warnungen) { if (x.nr == 14 || x.nr == 12 || x.nr == 10) continue; if (x.modul >= 0 && x.modul < (int) v.zeilen.size() && x.wert >= 0) { auto& m = v.zeilen[(size_t) x.modul].werte; auto& ziel = x.wert >= 1000 ? m.z[(size_t) (x.wert - 1000)] : m.f[(size_t) x.wert]; if (std::abs (ziel - x.vorschlag) > 1e-6) { ziel = x.vorschlag; anders = true; } } if (bleibt.empty()) bleibt = x.text; }
        if (! anders) { if (! bleibt.empty() && lauf < 5) { for (auto& x : v.zeilen) x.werte.f[rStaerke] = std::round (x.werte.f[rStaerke] * 0.5); anders = true; if (v.zeilen[0].werte.f[rStaerke] < 30) { v.kopf += " Eine Warnung bleibt: " + bleibt; break; } } else break; } if (anders) ++angepasst;
    }
    // loudness: the last stage gives back what all of them take. Earlier makeup would drive the next stage harder than checked.
    { const auto w = baue(); Vorschau q; Auftrag au; au.abbruch = ab; if (! rechneVoraus (k, a, w, u.tempo, au, q)) return v; v.zeilen.back().werte.f[rMakeup] = std::round ((messe (k, a, nullptr, nullptr).laut - messe (k, a, &q.aus, &q.ausSp).laut) * 10) / 10; }
    if (fuerRatio > 0) { auto& m = v.zeilen.back(); m.grund = "Aus " + z (fuerRatio) + " dB Unterschied sollen " + z (u.fenster) + " dB werden. " + (a.anstieg >= 1 && m.werte.f[rAttack] > a.anstieg ? "Das Attack lässt den Anschlag durch (er dauert " + z (a.anstieg, 0) + " ms)." : "Das Attack ist kurz genug für diese Spur."); if (a.abstand > 0) m.grund += " Der nächste Ton kommt meist nach " + z (a.abstand * 1000, 0) + " ms."; }
    if (angepasst > 0) v.kopf += " Beim Nachrechnen " + std::to_string (angepasst) + "-mal nachgebessert."; return v;
}

// ---------------------------------------------------------------- project
namespace
{
template <typename T> void dazu (std::vector<std::uint8_t>& b, T v) { const auto o = b.size(); b.resize (o + sizeof (T)); std::memcpy (b.data() + o, &v, sizeof (T)); }
struct Leser { const std::uint8_t* p; size_t n, o = 0; bool gut = true; template <typename T> T lies() { T v {}; if (o + sizeof (T) > n) { gut = false; return v; } std::memcpy (&v, p + o, sizeof (T)); o += sizeof (T); return v; } };
}
std::vector<std::uint8_t> packe (const Karte& k)
{
    std::vector<std::uint8_t> b; b.reserve ((size_t) k.ms * 8 + 1000); dazu<std::uint32_t> (b, 0x4e594444); dazu<std::uint32_t> (b, 1); dazu<std::int32_t> (b, k.ms);
    // steps of 0.1 dB, only the change from one ms to the next; the peak as distance to the RMS
    for (int c = 0; c < 2; ++c) { std::vector<std::uint8_t> tief, hoch; for (int art = 0; art < 2; ++art) { int alt = 0; for (int i = 0; i < k.ms; ++i) { const auto e = k.eff[c][(size_t) i]; const int q = e == ungehoert ? -3000 : (int) std::lround (e * 0.1), v = art == 0 ? q : e == ungehoert ? 0 : (int) std::lround (k.spitze[c][(size_t) i] * 0.1) - q, d = art == 0 ? v - alt : v; alt = v; const auto u = (std::uint16_t) (d >= 0 ? d * 2 : -d * 2 - 1); tief.push_back ((std::uint8_t) (u & 255)); hoch.push_back ((std::uint8_t) (u >> 8)); } } b.insert (b.end(), tief.begin(), tief.end()); b.insert (b.end(), hoch.begin(), hoch.end()); }
    for (int c = 0; c < 2; ++c) for (int i = 0; i < k.ms; ++i) b.push_back (k.mittel[c][(size_t) i] / 4);
    const int zeilen = k.ms / kSchritt + 1; for (int f = 0; f < kBaender; ++f) { int alt = 0; for (int i = 0; i < zeilen; i += 2) { const int v = k.band[(size_t) i * kBaender + (size_t) f] & ~1; b.push_back ((std::uint8_t) (v - alt)); alt = v; } }
    for (auto t : k.ton) dazu (b, t);
    for (double d : { k.erlaubt, k.rauschen, k.zielPegel, k.ausLevel ? 1.0 : 0.0 }) dazu (b, d); for (auto* l : { &k.pausen, &k.atmer, &k.sLaute }) { dazu ((b), (std::int32_t) l->size()); for (auto& x : *l) { dazu (b, (float) x.von); dazu (b, (float) x.bis); } } dazu (b, (std::int32_t) k.teile.size()); for (auto& t : k.teile) { dazu (b, (float) t.first); dazu (b, (std::int32_t) t.second); }
    dazu (b, (std::int32_t) k.levelPegel.size()); for (auto p : k.levelPegel) dazu (b, p); return b;
}
bool entpacke (const std::uint8_t* p, size_t n, Karte& k)
{
    Leser l { p, n }; if (l.lies<std::uint32_t>() != 0x4e594444 || l.lies<std::uint32_t>() != 1) return false; const int ms = l.lies<std::int32_t>(); if (ms < 0 || ms > Schreiber::bloecke * Schreiber::blockMs || (size_t) ms * 8 > n) return false; k = {}; k.laenge (ms);
    for (int c = 0; c < 2; ++c) { const auto* t = p + l.o; const auto* h = t + 2 * (size_t) ms; l.o += 4 * (size_t) ms; if (l.o > n) return false; int alt = 0; for (int i = 0; i < ms; ++i) { const auto wert = [&] (size_t o) { const int u = t[o] | (h[o] << 8); return (u & 1) ? -(u + 1) / 2 : u / 2; }; alt += wert ((size_t) i); const bool nichts = alt <= -2900; k.eff[c][(size_t) i] = nichts ? ungehoert : (std::int16_t) std::clamp (alt * 10, -20000, 6000); k.spitze[c][(size_t) i] = nichts ? ungehoert : (std::int16_t) std::clamp ((alt + wert ((size_t) (ms + i))) * 10, -20000, 6000); } }
    for (int i = 0; i < ms; ++i) if (k.eff[0][(size_t) i] == ungehoert || k.eff[1][(size_t) i] == ungehoert) for (int c = 0; c < 2; ++c) k.eff[c][(size_t) i] = k.spitze[c][(size_t) i] = ungehoert;
    for (int c = 0; c < 2; ++c) for (int i = 0; i < ms; ++i) k.mittel[c][(size_t) i] = (std::uint8_t) (std::min (63, (int) l.lies<std::uint8_t>()) * 4);
    const int zeilen = ms / kSchritt + 1; for (int f = 0; f < kBaender; ++f) { std::uint8_t alt = 0; for (int i = 0; i < zeilen; i += 2) { alt = (std::uint8_t) (alt + l.lies<std::uint8_t>()); for (int j = i; j < std::min (zeilen, i + 2); ++j) k.band[(size_t) j * kBaender + (size_t) f] = alt; } }
    for (auto& t : k.ton) t = l.lies<std::uint16_t>(); k.erlaubt = l.lies<double>(); k.rauschen = l.lies<double>(); k.zielPegel = l.lies<double>(); k.ausLevel = l.lies<double>() > 0.5; for (double* d : { &k.erlaubt, &k.rauschen, &k.zielPegel }) if (! std::isfinite (*d)) return false;
    const auto zahl = [&] (size_t gross) { const int z = l.lies<std::int32_t>(); return l.gut && z >= 0 && (size_t) z * gross <= n - l.o ? z : -1; };
    for (auto* x : { &k.pausen, &k.atmer, &k.sLaute }) { const int z = zahl (8); if (z < 0) return false; for (int i = 0; i < z; ++i) { const double a = l.lies<float>(), b = l.lies<float>(); x->push_back ({ a, b }); } } int z = zahl (8); if (z < 0) return false; for (int i = 0; i < z; ++i) { const double a = l.lies<float>(); const int b = l.lies<std::int32_t>(); k.teile.push_back ({ a, b }); } z = zahl (2); if (z < 0) return false; for (int i = 0; i < z; ++i) k.levelPegel.push_back (l.lies<std::int16_t>()); return l.gut;
}
}
