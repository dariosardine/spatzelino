#include "Kette.h"
#include <chrono>
#include <cstring>

namespace Dyn
{
// ---------------------------------------------------------------- oversampling
namespace
{
double bessel (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= x * x / (4.0 * k * k); s += t; } return s; }
std::vector<double> halbband (int m)             // the taps beside the centre: h[+-1], h[+-3] ... ; delay 2m-1
{
    std::vector<double> h ((size_t) m); const double beta = 11.0; double s = 0; const int c = 2 * m - 1;
    for (int k = 0; k < m; ++k) { const double d = 2 * k + 1, q = d / (c + 1); h[(size_t) k] = std::sin (std::numbers::pi * d / 2) / (std::numbers::pi * d) * bessel (beta * std::sqrt (1 - q * q)) / bessel (beta); s += 2 * h[(size_t) k]; }
    for (auto& v : h) v *= 0.5 / s;
    return h;
}
constexpr int laengen[5] = { 44, 8, 6, 5, 5 };   // the first step has the steep edge
int restFuer (int stufen, int& ganz)
{
    int fein = 0; for (int i = 0; i < stufen; ++i) fein += (2 * laengen[i] - 1) << (stufen - i);     // up and down, in finest samples
    const int M = 1 << stufen, r = (M - fein % M) % M; ganz = (fein + r) / M; return r;
}
}
void Ueberabtastung::bereite (int n)
{
    stufen = n; s.clear(); gesamt = 0; restN = 0; nurHoch = 0; if (n == 0) return;
    for (int i = 0; i < n; ++i) { Stufe t; t.m = laengen[i]; t.h = halbband (t.m); t.hoch.assign ((size_t) (4 * t.m), 0.0); t.ungeradeR.assign ((size_t) (4 * t.m), 0.0); t.geradeR.assign ((size_t) (2 * t.m), 0.0); s.push_back (std::move (t)); nurHoch += (2 * laengen[i] - 1) << (n - i - 1); }
    restN = restFuer (n, gesamt); rest.bereite (1 << n); puffer.assign ((size_t) (stueck * maxFein), 0.0);
}
void Ueberabtastung::still() { for (auto& t : s) { std::fill (t.hoch.begin(), t.hoch.end(), 0.0); std::fill (t.geradeR.begin(), t.geradeR.end(), 0.0); std::fill (t.ungeradeR.begin(), t.ungeradeR.end(), 0.0); } rest.still(); }
void Ueberabtastung::hoch (const double* x, double* f, int n) noexcept
{
    if (stufen == 0) { std::copy (x, x + n, f); return; }
    std::copy (x, x + n, puffer.data()); double* a = puffer.data(); double* b = f;
    if ((stufen & 1) == 0) { std::copy (x, x + n, f); a = f; b = puffer.data(); }                      // so that the last step ends in f
    for (auto& t : s)
    {
        const int m2 = 2 * t.m;
        for (int i = 0; i < n; ++i)
        {
            t.hoch[(size_t) t.ph] = t.hoch[(size_t) (t.ph + m2)] = a[i]; t.ph = t.ph + 1 == m2 ? 0 : t.ph + 1;
            const double* v = t.hoch.data() + t.ph; double q = 0;                                          // v[0] oldest .. v[2m-1] newest
            for (int k = 0; k < t.m; ++k) q += t.h[(size_t) k] * (v[t.m - 1 - k] + v[t.m + k]);
            b[2 * i] = 2 * q; b[2 * i + 1] = v[t.m];
        }
        n *= 2; std::swap (a, b);
    }
}
void Ueberabtastung::runter (double* f, double* y, int n) noexcept
{
    if (stufen == 0) { std::copy (f, f + n, y); return; }
    int nf = n << stufen; if (restN > 0) for (int i = 0; i < nf; ++i) f[i] = rest.schritt (f[i], restN);
    for (int j = stufen - 1; j >= 0; --j)
    {
        auto& t = s[(size_t) j]; const int m2 = 2 * t.m; nf /= 2;
        for (int i = 0; i < nf; ++i)
        {
            const double g = f[2 * i], u = f[2 * i + 1];
            t.ungeradeR[(size_t) t.pu] = t.ungeradeR[(size_t) (t.pu + m2)] = g; t.pu = t.pu + 1 == m2 ? 0 : t.pu + 1;
            const double* v = t.ungeradeR.data() + t.pu; double q = 0;
            for (int k = 0; k < t.m; ++k) q += t.h[(size_t) k] * (v[t.m - 1 - k] + v[t.m + k]);
            // centre tap: the odd sample that lies in the middle
            t.geradeR[(size_t) t.pg] = u; const double mitte = t.geradeR[(size_t) ((t.pg + m2 - t.m) % m2)]; t.pg = t.pg + 1 == m2 ? 0 : t.pg + 1;
            f[i] = q + 0.5 * mitte;
        }
    }
    std::copy (f, f + n, y);
}

// ---------------------------------------------------------------- chain
KettenWerte::KettenWerte()
{
    for (int i = 0; i < module; ++i) { m[(size_t) i] = ModulWerte (i == 0 ? artKompressor : artLeer); ordnung[(size_t) i] = i; }
    for (int i = 0; i < globale; ++i) g[(size_t) i] = globalSkala (i).start;
    weg.fill (-6);
}
int Kette::feinLatenz (int stufen) { int g = 0; if (stufen > 0) restFuer (stufen, g); return g; }

void Kette::bereite (double r, Bau b)
{
    fs = r; bau = b; fein = 1 << b.stufen; const double f = r * fein; const int n = stueck * fein;
    for (auto& o : os) o.bereite (b.stufen);
    for (auto& o : osSc) o.bereite (b.stufen);
    for (auto& v : roh) v.bereite (b.latenz);
    for (auto& v : voraus) v.bereite (b.voraus * fein);
    for (auto& v : warte) v.bereite (b.latenz);
    for (auto* p : { &fEin, &fSc[0], &fSc[1], &haupt, &ahead, &wHaupt, &wAhead, &summe, &hoerer, &gemischt }) p->bereite (n);
    for (auto& p : modulAus) p.bereite (n);
    for (auto& k : modulKern) k.bereite (f, b.voraus * fein, n); for (auto& k : stimmKern) k.bereite (f, n); for (auto& k : farbKern) k.bereite (f);
    for (auto* g : { &ein[0], &ein[1], &aus[0], &aus[1], &mix }) g->bereite (r); for (auto& g : wegPegel) g.bereite (f);
    for (auto& g : anteil) g.bereite (f);
    lautModul.bereite (f); lautGesamt.bereite (r); cBlende = 1 / (0.005 * r); still();
}
void Kette::still()
{
    for (auto& o : os) o.still();
    for (auto& o : osSc) o.still();
    for (auto& v : roh) v.still();
    for (auto& v : voraus) v.still();
    for (auto& v : warte) v.still();
    for (auto& k : stimmKern) k.still(); for (auto& k : farbKern) k.still(); for (auto& k : modulKern) k.still(); lautGesamt.neu(); blende = strukturBlende = 1; erstes = true; vergleich = 1;
    for (auto* g : { &ein[0], &ein[1], &aus[0], &aus[1], &mix }) g->frisch = true; for (auto& g : wegPegel) g.frisch = true;
    for (auto& g : anteil) g.frisch = true;
}

void Kette::weg (const KettenWerte& w, int nr, double* const* A, double* const* H, int n, const double* const* sc, const Takt& takt, bool getrennt)
{
    const int hm = istModul;
    for (int platz : ordnung)
    {
        const auto& m = w.m[(size_t) platz]; if (wegVon[(size_t) platz] != nr) continue;
        if ((int) m.f[rArt] == artStimme)
        {
            auto& s = stimmKern[platz]; auto& an1 = anteil[platz]; an1.setze (m.f[rAn] > 0.5 ? 1 : 0); s.fuehrung.laut = atmerJetzt || sJetzt; double vorher[2][stueck * maxFein]; const bool lauscht = istHoeren >= modulDifferenz && platz == hm; if (lauscht) for (int c = 0; c < 2; ++c) std::copy (H[c], H[c] + n, vorher[c]);
            double teil[stueck * maxFein], q = an1.ist; for (int i = 0; i < n; ++i) { teil[i] = an1.schritt(); q = std::max (q, teil[i]); } s.setze (m); if (q > 0) { s.rechne (A, H, n, getrennt, staerke, teil, bau.voraus * fein); for (int i = 0; i < n; ++i) grSumme[i] += s.regelung[(size_t) i]; } else { s.gr = 0; s.plosiv = 0; }
            if (lauscht) for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) hoerer.p[c][i] = istHoeren == modulDifferenz || istHoeren == ausloeser ? H[c][i] - vorher[c][i] : istHoeren == steuersignal ? vorher[c][i] : 0;
            if (brauchtAus[platz]) { std::copy (A[0], A[0] + n, modulAus[platz].p[0]); std::copy (A[1], A[1] + n, modulAus[platz].p[1]); ausDa[platz] = true; } continue;
        }
        if ((int) m.f[rArt] == artFaerbung)
        {
            auto& s = farbKern[platz]; auto& an1 = anteil[platz]; an1.setze (m.f[rAn] > 0.5 ? 1 : 0); double vorher[2][stueck * maxFein], extra[2][stueck * maxFein]; const bool stumm = m.z[zHoerbar] > 0.5, lauscht = istHoeren >= modulDifferenz && platz == hm;
            if (lauscht) for (int c = 0; c < 2; ++c) std::copy (H[c], H[c] + n, vorher[c]);
            double teil[stueck * maxFein], q = an1.ist; for (int i = 0; i < n; ++i) { teil[i] = an1.schritt(); q = std::max (q, teil[i]); } s.setze (m); double* ex[2] { extra[0], extra[1] }; if (stumm) for (int c = 0; c < 2; ++c) std::copy (A[c], A[c] + n, extra[c]);
            if (q > 0 && ! s.neutral()) { if (stumm) s.rechne (ex, n, grSumme, 0, teil); else { if (getrennt) s.rechne (A, n, grSumme, 1, teil); s.rechne (H, n, grSumme, 0, teil); } } else { s.gr = 0; }
            if (lauscht) for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) hoerer.p[c][i] = istHoeren == modulDifferenz || istHoeren == ausloeser ? H[c][i] - vorher[c][i] : istHoeren == steuersignal ? vorher[c][i] : 0;
            if (brauchtAus[platz]) { for (int c = 0; c < 2; ++c) std::copy (stumm ? extra[c] : A[c], (stumm ? extra[c] : A[c]) + n, modulAus[platz].p[c]); ausDa[platz] = true; } continue;
        }
        if ((int) m.f[rArt] != artKompressor) continue;
        auto& k = modulKern[platz]; auto& an = anteil[platz]; an.setze (m.f[rAn] > 0.5 ? 1 : 0);
        const auto uhr = std::chrono::steady_clock::now();
        const bool schlaeft = an.steht() && an.ist == 0;
        k.setze (m, takt.tempo, bau.voraus * fein);
        const bool gemessen = misst.load (std::memory_order_relaxed) == platz;
        if (! schlaeft)
        {
            const double* hoert[2] { A[0], A[1] }; const int q = (int) m.z[zQuelle];
            const double* fremd[2] { nullptr, nullptr };
            if (q >= qModul && q < qModul + module && ausDa[q - qModul] && q - qModul != platz) { fremd[0] = modulAus[q - qModul].p[0]; fremd[1] = modulAus[q - qModul].p[1]; }
            else if (q == qSidechain1 || q == qSidechain2) { static const double nichts[stueck * maxFein] {}; for (int c = 0; c < 2; ++c) fremd[c] = sc ? fSc[q - qSidechain1].p[c] : nichts; }
            if (fremd[0])
            {
                const double t = m.z[zQuelleMix] * 0.01;
                if (t >= 1) { hoert[0] = fremd[0]; hoert[1] = fremd[1]; }
                else for (int c = 0; c < 2; ++c) { for (int i = 0; i < n; ++i) gemischt.p[c][i] = A[c][i] * (1 - t) + fremd[c][i] * t; hoert[c] = gemischt.p[c]; }
            }
            k.immerRechnen = istHoeren >= modulDifferenz && platz == hm; k.rechne (hoert, n, takt, staerke);
        }
        if (istHoeren >= modulDifferenz && platz == hm)
            for (int i = 0; i < n; ++i)
            {
                double a = H[0][i], b = H[1][i];
                if (schlaeft) a = b = 0;
                else if (istHoeren == steuersignal || istHoeren == ausserhalb)
                {
                    double x = k.steuer[0][i], y = k.steuer[1][i]; if (k.ms()) { const double t = x; x = t + y; y = t - y; }
                    if (istHoeren == steuersignal) { a = x; b = y; } else { a = A[0][i] - x; b = A[1][i] - y; }
                }
                else
                {
                    double g0 = k.regelung[0][i], g1 = k.regelung[1][i], x = a, y = b; if (k.ms()) { x = (a + b) * 0.5; y = (a - b) * 0.5; }
                    if (istHoeren == ausloeser) { x *= std::min (1.0, std::abs (g0) / 2); y *= std::min (1.0, std::abs (g1) / 2); }
                    else { x *= faktor (g0) - 1; y *= faktor (g1) - 1; }
                    if (k.ms()) { a = x + y; b = x - y; } else { a = x; b = y; }
                }
                hoerer.p[0][i] = a; hoerer.p[1][i] = b;
            }
        if (! schlaeft && (k.aktiv() || k.trockenGefiltert() || gemessen || ! an.steht()))
        {
            const bool ms = k.ms(), filtert = k.trockenGefiltert();
            for (int weg2 = getrennt ? 1 : 0; weg2 >= 0; --weg2)                     // first the stream ahead, then the one that is heard
            {
                double* a = weg2 == 1 ? A[0] : H[0]; double* b = weg2 == 1 ? A[1] : H[1];
                for (int i = 0; i < n; ++i)
                {
                    const double q = weg2 == 0 ? an.schritt() : an.ist; double x = a[i], y = b[i], dx = x, dy = y;
                    if (filtert && weg2 == 0) k.filtereTrocken (dx, dy);
                    if (ms) { double t = x; x = (t + y) * 0.5; y = (t - y) * 0.5; t = dx; dx = (t + dy) * 0.5; dy = (t - dy) * 0.5; }
                    double u = x * k.nass[0][i], v = y * k.nass[1][i];
                    if (k.trocken[0][i] != 0) u += dx * k.trocken[0][i]; if (k.trocken[1][i] != 0) v += dy * k.trocken[1][i];
                    if (ms) { if (k.nass[0][i] == 1 && k.nass[1][i] == 1 && k.trocken[0][i] == 0 && k.trocken[1][i] == 0) { u = a[i]; v = b[i]; } else { const double t = u; u = t + v; v = t - v; } }
                    if (q != 1) { u = a[i] + q * (u - a[i]); v = b[i] + q * (v - b[i]); }
                    if (gemessen && weg2 == 0) { double g0 = faktor (k.regelung[0][i]), g1 = faktor (k.regelung[1][i]); lautModul.rechne (a[i], b[i], ms ? x * g0 + y * g1 : a[i] * g0, ms ? x * g0 - y * g1 : b[i] * g1); }
                    a[i] = u; b[i] = v;
                }
            }
            for (int i = 0; i < n; ++i) grSumme[i] += std::min (k.regelung[0][i], k.regelung[1][i]);
        }
        if (brauchtAus[platz]) { std::copy (A[0], A[0] + n, modulAus[platz].p[0]); std::copy (A[1], A[1] + n, modulAus[platz].p[1]); ausDa[platz] = true; }
        const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - uhr).count() * 100 * fs * fein / n;
        kosten[platz].store (kosten[platz].load (std::memory_order_relaxed) * 0.99f + (float) s * 0.01f, std::memory_order_relaxed);
    }
}

void Kette::rechne (double* l, double* r, int n, const KettenWerte& w, const double* const* sc, const Takt& takt0)
{
    // ---- structure: order and ways change behind a short fade to the untouched signal
    bool anders = false; for (int i = 0; i < module; ++i) anders |= ordnung[(size_t) i] != w.ordnung[(size_t) i] || wegVon[(size_t) i] != (int) w.m[(size_t) i].z[zWeg];
    if (anders && (erstes || strukturBlende <= 0)) { ordnung = w.ordnung; for (int i = 0; i < module; ++i) wegVon[(size_t) i] = (int) w.m[(size_t) i].z[zWeg]; anders = false; }
    const double strukturZiel = anders ? 0 : 1;
    if (const int soll = sollHoeren.load (std::memory_order_relaxed), sm = hoerModul.load (std::memory_order_relaxed); (soll != istHoeren || sm != istModul) && (blende <= 0 || erstes)) { istHoeren = soll; istModul = sm; }
    const bool hoerWechsel = sollHoeren.load (std::memory_order_relaxed) != istHoeren || hoerModul.load (std::memory_order_relaxed) != istModul;
    erstes = false;

    // ---- input
    const bool bypass = w.g[gBypass] > 0.5; const double bal = w.g[gBalance] * 0.01, e = faktor (w.g[gEin]);
    ein[0].setze (bypass ? 1 : w.polaritaet[0] ? -e : e); ein[1].setze (bypass ? 1 : w.polaritaet[1] ? -e : e);
    aus[0].setze (bypass ? 1 : faktor (w.g[gAus]) * (bal > 0 ? 1 - bal : 1)); aus[1].setze (bypass ? 1 : faktor (w.g[gAus]) * (bal < 0 ? 1 + bal : 1));
    double x[2][stueck], original[2][stueck]; double* io[2] { l, r };
    for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const double g = ein[c].schritt(); x[c][i] = g == 1 ? io[c][i] : io[c][i] * g; }
    staerke = w.g[gStaerke] * 0.01 * (lupe.load (std::memory_order_relaxed) ? 2 : 1); mix.setze (w.g[gMix] * 0.01);

    // ---- which modules listen to others
    std::fill (std::begin (brauchtAus), std::end (brauchtAus), false); std::fill (std::begin (ausDa), std::end (ausDa), false); bool scNoetig = false; bool arbeitet = false, kann = false, halt = false; bool wegBenutzt[wege] {};
    for (int i = 0; i < module; ++i)
    {
        const auto& m = w.m[(size_t) i]; if ((int) m.f[rArt] == artLeer) continue; arbeitet = true; if ((int) m.f[rArt] == artStimme && m.f[rAn] > 0.5) { kann = kann || m.f[sAtmer] > 0.5; halt = halt || (m.f[sAtmer] > 0.5 && atmerJetzt) || (m.f[sAtmer] > 1.5 && sJetzt); }
        const int q = (int) m.z[zQuelle]; if (q >= qModul && q < qModul + module) brauchtAus[q - qModul] = true; scNoetig |= q == qSidechain1 || q == qSidechain2;
        if (wegVon[(size_t) i] > 0 && m.f[rAn] > 0.5) wegBenutzt[wegVon[(size_t) i] - 1] = true;
    }
    for (auto& k : modulKern) { k.fuehrung.halten = halt; k.fuehrung.kannHalten = kann; }
    const int nf = n * fein; const bool getrennt = bau.voraus > 0; Takt takt = takt0;
    takt.ppqJeSample = takt0.ppqJeSample / fein; takt.ppq -= takt.ppqJeSample * os[0].hochLatenz();
    if (scNoetig && sc) for (int q = 0; q < 2; ++q) for (int c = 0; c < 2; ++c) osSc[q * 2 + c].hoch (sc[q * 2 + c], fSc[q].p[c], n);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) original[c][i] = roh[c].schritt (x[c][i], bau.latenz);

    double aussen[2][stueck];                    // what is added to the untouched signal
    std::fill (grSumme, grSumme + nf, 0.0);
    if (istHoeren >= modulDifferenz) for (int c = 0; c < 2; ++c) std::fill (hoerer.p[c], hoerer.p[c] + nf, 0.0);
    if (arbeitet)
    {
        for (int c = 0; c < 2; ++c)
        {
            os[c].hoch (x[c], fEin.p[c], n);
            for (int i = 0; i < nf; ++i) { ahead.p[c][i] = fEin.p[c][i]; haupt.p[c][i] = fEin.p[c][i] = getrennt ? voraus[c].schritt (fEin.p[c][i], bau.voraus * fein) : fEin.p[c][i]; }
        }
        // the way into the parallel ones is the input of the chain
        for (int j = 0; j < wege; ++j) { wegPegel[j].setze (wegBenutzt[j] && w.weg[(size_t) j] > -60 ? faktor (w.weg[(size_t) j]) : 0); }
        bool parallel = false; for (int j = 0; j < wege; ++j) parallel |= wegBenutzt[j] || ! wegPegel[j].steht();
        if (parallel) for (int c = 0; c < 2; ++c) std::fill (summe.p[c], summe.p[c] + nf, 0.0);
        double* H[2] { haupt.p[0], haupt.p[1] }; double* A[2] { getrennt ? ahead.p[0] : haupt.p[0], getrennt ? ahead.p[1] : haupt.p[1] };
        for (int j = 0; j < wege && parallel; ++j)
        {
            if (! wegBenutzt[j] && wegPegel[j].steht()) continue;
            for (int c = 0; c < 2; ++c) { std::copy (fEin.p[c], fEin.p[c] + nf, wHaupt.p[c]); std::copy (ahead.p[c], ahead.p[c] + nf, wAhead.p[c]); }
            double* wh[2] { wHaupt.p[0], wHaupt.p[1] }; double* wa[2] { getrennt ? wAhead.p[0] : wHaupt.p[0], getrennt ? wAhead.p[1] : wHaupt.p[1] };
            weg (w, j + 1, wa, wh, nf, sc, takt, getrennt);
            for (int i = 0; i < nf; ++i) { const double g = wegPegel[j].schritt(); summe.p[0][i] += g * wHaupt.p[0][i]; summe.p[1][i] += g * wHaupt.p[1][i]; }
        }
        if (parallel) std::fill (grSumme, grSumme + nf, 0.0);          // the display shows the main way, if there is one
        weg (w, 0, A, H, nf, sc, takt, getrennt);
        for (int c = 0; c < 2; ++c)
        {
            if (parallel) for (int i = 0; i < nf; ++i) haupt.p[c][i] += summe.p[c][i];
            for (int i = 0; i < nf; ++i) haupt.p[c][i] -= fEin.p[c][i];
            os[c].runter (haupt.p[c], aussen[c], n);
            // the shorter of the two ways (playing, export) waits
            const int rest = bau.latenz - bau.voraus - os[c].latenz(); for (int i = 0; i < n; ++i) aussen[c][i] = warte[c].schritt (aussen[c][i], rest);
        }
    }
    else for (int c = 0; c < 2; ++c) std::fill (aussen[c], aussen[c] + n, 0.0);

    double tiefste = 0; for (int i = 0; i < nf; ++i) tiefste = std::min (tiefste, grSumme[i]);
    grGesamt.store ((float) tiefste, std::memory_order_relaxed);

    // ---- output
    double gehoert[2][stueck]; const bool modulHoeren = istHoeren >= modulDifferenz;
    if (modulHoeren) for (int c = 0; c < 2; ++c) { if (arbeitet) { std::copy (hoerer.p[c], hoerer.p[c] + nf, gemischt.p[c]); for (int i = 0; i < n; ++i) gehoert[c][i] = gemischt.p[c][i * fein]; } else std::fill (gehoert[c], gehoert[c] + n, 0.0); }
    const double vergleichZiel = faktor (ausgleich.load (std::memory_order_relaxed));
    if (istHoeren != Hoeren::original) vergleich = vergleichZiel;                  // stands still while comparing
    for (int i = 0; i < n; ++i)
    {
        strukturBlende = std::clamp (strukturBlende + (strukturZiel > 0 && ! bypass ? cBlende : -cBlende), 0.0, 1.0);
        blende = std::clamp (blende + (hoerWechsel ? -cBlende : cBlende), 0.0, 1.0);
        const double m = mix.schritt() * strukturBlende, g0 = aus[0].schritt(), g1 = aus[1].schritt();
        const double d[2] { aussen[0][i], aussen[1][i] }, gg[2] { g0, g1 }; double fertig[2];
        for (int c = 0; c < 2; ++c) { double y = original[c][i]; if (d[c] != 0 && m != 0) y += m == 1 ? d[c] : m * d[c]; fertig[c] = gg[c] == 1 ? y : y * gg[c]; }
        if (lautMessen.load (std::memory_order_relaxed)) lautGesamt.rechne (original[0][i], original[1][i], fertig[0], fertig[1]);
        for (int c = 0; c < 2; ++c)
        {
            double y = fertig[c];
            if (istHoeren == Hoeren::original) y = original[c][i] * vergleich;
            else if (istHoeren == differenz) y = m * d[c];
            else if (modulHoeren) y = gehoert[c][i];
            io[c][i] = blende == 1 ? y : y * blende;
        }
    }
}
}
