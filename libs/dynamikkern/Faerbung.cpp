#include "Faerbung.h"
namespace Dyn
{
namespace { constexpr double nullVu = 0.12589254117941673;               // -18 dBFS peak
struct Wert { double o, g; };                                               // odd part without the straight line, even part
constexpr double gRad[6] { 0.1, 0.035, 0.02, 0.02, 0.01, 0.5 }, gEnde[6] { 0.3, 0.3, 0.3, 0.3, 0.3, 1 };
Wert kurve (int a, double u) noexcept
{
    const double uu = u * u, g = gRad[a] * uu / (1 + gEnde[a] * uu);
    switch (a)
    {
        case 0: return { u / std::sqrt (1 + 0.5 * uu) - u, g };             // tube: soft, even first
        case 2: return { std::asinh (1.8 * u) / 1.8 - u, g };               // diode: early and rough
        case 3: return { u / std::sqrt (1 + 0.25 * uu) - u, g };            // transformer: little here, the iron works below
        case 5: { const double t = std::tanh (u); return { 0.5 * t * t * t, g }; }      // shine: only new highs
        default: return { std::tanh (u) - u, g };                           // FET and tape: mostly third
    }
}
Wert stamm (int a, double u) noexcept                                       // antiderivative of the same
{
    const double uu = u * u, c = gEnde[a], w = std::sqrt (c), g = gRad[a] / c * (u - std::atan (w * u) / w); const auto lc = [] (double v) { v = std::abs (v); return v + std::log1p (std::exp (-2 * v)) - std::numbers::ln2; };
    switch (a)
    {
        case 0: return { 2 * (std::sqrt (1 + 0.5 * uu) - 1) - 0.5 * uu, g };
        case 2: { const double b = 1.8 * u; return { (b * std::asinh (b) - std::sqrt (1 + b * b) + 1) / 3.24 - 0.5 * uu, g }; }
        case 3: return { 4 * (std::sqrt (1 + 0.25 * uu) - 1) - 0.5 * uu, g };
        case 5: { const double t = std::tanh (u); return { 0.5 * (lc (u) - 0.5 * t * t), g }; }
        default: return { lc (u) - 0.5 * uu, g };
    }
}
}
void Faerbung::bereite (double r)
{
    fs = r; const auto c = [r] (double hz) { return 1 - std::exp (-2 * std::numbers::pi * hz / r); }; cDc = c (4); cFluss = c (12); gFluss = 1 / (2 * std::numbers::pi * 40 / r); cBand = c (4500); cFall = c (12000); glanz = Biquad::baue (Biquad::hochpass, r, 3500, 0.707);
    for (int s = 0; s < 2; ++s) for (auto* g : { &drive[s], &gerade[s], &ungerade[s], &eisen[s], &mk[s], &mix[s], &fall[s], &bassG[s], &tiefC[s], &wechsel[s] }) g->bereite (r); cBass = c (70); neu = true; still();
}
void Faerbung::still() { for (auto& a : ka) for (auto& k : a) k = {}; for (int s = 0; s < 2; ++s) for (auto* g : { &drive[s], &gerade[s], &ungerade[s], &eisen[s], &mk[s], &mix[s], &fall[s], &bassG[s], &tiefC[s], &wechsel[s] }) g->frisch = true; artIst[0] = artIst[1] = -1; neu = true; gr = 0; }
void Faerbung::setze (const ModulWerte& m)
{
    if (! neu && m == w) return; w = m; neu = false; art = (int) m.z[zFarbe]; const double d = m.f[fDrive], blende = std::clamp (d / 3, 0.0, 1.0);       // fades in over the first 3 dB
    const double ct = m.f[fSauber] > 0 ? 1 - std::exp (-2 * std::numbers::pi * std::min (m.f[fSauber], fs * 0.4) / fs) : 1;
    rausch = m.f[fRauschen] > -120.5 ? faktor (m.f[fRauschen]) * std::sqrt (3.0) : 0;
    for (int s = 0; s < 2; ++s) { drive[s].setze (0.1 * faktor (d + m.f[fPunkt]) / nullVu); gerade[s].setze (blende * m.f[fGerade] * 0.01); ungerade[s].setze (blende * m.f[fUngerade] * 0.01); eisen[s].setze (m.f[fEisen] * 0.01); mk[s].setze (faktor (m.f[rMakeup])); mix[s].setze (m.f[rMix] * 0.01); fall[s].setze (1 - faktor (-m.f[fHoehen])); bassG[s].setze (faktor (m.f[fBass]) - 1); tiefC[s].setze (ct); }
    ruht = d <= 0 && m.f[fEisen] <= 0 && m.f[fBass] == 0 && m.f[fHoehen] <= 0 && rausch == 0 && m.f[rMakeup] == 0;
}
void Faerbung::rechne (double* const* X, int n, const double* grDb, int s, const double* anteil) noexcept
{
    const double folgt = w.f[fRegelung] * 0.01; const int wo = (int) w.f[rWirk]; const bool ms = wo == 1 || wo == 2 || wo == 5, eins = wo == 0 || wo == 5; double vor = 0, nach = 0; if (artIst[s] < 0) artIst[s] = art;
    for (int i = 0; i < n; ++i)
    {
        // another colour: the old one goes, then the new one comes, otherwise the memory of the bend would not fit
        wechsel[s].setze (artIst[s] == art ? 1 : 0); double we = wechsel[s].schritt(); if (artIst[s] != art && we < 1e-3) { artIst[s] = art; wechsel[s].ist = we = 0; for (auto& q : ka[s]) { q.uAlt = 0; q.oAlt = stamm (art, 0).o; q.gAlt = stamm (art, 0).g; q.dc = q.vor = q.nach = 0; q.glanz = {}; } }
        const int jetzt = artIst[s]; const double k0 = drive[s].schritt(), gg = gerade[s].schritt() * we, gu = ungerade[s].schritt() * we, bg = bassG[s].schritt(), tc = tiefC[s].schritt(), ge = eisen[s].schritt(), m = mk[s].schritt(), mi = mix[s].schritt() * anteil[i], fl = fall[s].schritt(); const double k = folgt > 0 && grDb[i] < 0 ? k0 * faktor (std::min (24.0, -grDb[i] * folgt)) : k0;
        double p[2] { X[0][i], X[1][i] }; if (ms) { const double t = p[0]; p[0] = (t + p[1]) * 0.5; p[1] = (t - p[1]) * 0.5; }
        double d[2] {}; if (s == 0) vor = std::max ({ vor, std::abs (p[0]), std::abs (p[1]) });
        for (int c = 0; c < 2; ++c)
        {
            if (! eins && c != ((wo - 1) & 1)) continue;                    // middle or left is 0, side or right is 1
            auto& q = ka[s][c]; const double x = p[c]; double e = x;
            if (vorschau) { const double u = k * x, o = jetzt == 5 ? 0 : u / std::sqrt (1 + 0.5 * u * u) - u; d[c] = gu * o / k; if (m != 1) d[c] += (m - 1) * (x + d[c]); d[c] *= mi; continue; }
            q.tief += tc * (x - q.tief); e = q.tief;     // highs above go around the bend
            double a = 0;
            if (gg != 0 || gu != 0)
            {
                double u = e * k;
                if (jetzt == 4) { q.vor += cBand * (u - q.vor); u += 1.5 * (u - q.vor); }               // tape: highs reach the limit first
                if (jetzt == 5) u = glanz (u, q.glanz) * 2;
                // The mean of the bend between two samples instead of its value: hard drive then folds back far less.
                const double du = u - q.uAlt; const Wert neuW = stamm (jetzt, u); double o, g; if (std::abs (du) > 1e-5 * (1 + std::abs (u))) { o = (neuW.o - q.oAlt) / du; g = (neuW.g - q.gAlt) / du; } else { const Wert v = kurve (jetzt, (u + q.uAlt) * 0.5); o = v.o; g = v.g; } q.uAlt = u; q.oAlt = neuW.o; q.gAlt = neuW.g;
                q.dc += cDc * (g - q.dc); double y = gu * o + gg * (g - q.dc);
                if (jetzt == 4) { const double b = 1.5 * (1 - cBand); y = (y + b * q.nach) / (1 + b); q.nach += cBand * (y - q.nach); }      // exactly the opposite of the way in
                a += y * (jetzt == 5 ? 0.5 * nullVu : 1 / k);
            }
            if (ge > 0 || q.sAlt != 0)
            {   // iron: the flux is the sum of the signal, so only lows reach the limit
                const double alt = q.fluss; q.fluss += e / gFluss - cFluss * alt; const double z = q.fluss * k, zz = z * z, sat = q.fluss * (1 / std::sqrt (1 + 0.5 * zz) - 1); a += ge * gFluss * (sat - (1 - cFluss) * q.sAlt); q.sAlt = sat;
            }
            if (bg != 0) { q.bass += cBass * (x - q.bass); a += bg * q.bass; } else q.bass = 0;
            if (fl > 0) { q.fall += cFall * (x + a - q.fall); a -= fl * (x + a - q.fall); }
            if (rausch > 0) { zufall ^= zufall << 13; zufall ^= zufall >> 17; zufall ^= zufall << 5; a += rausch * ((double) zufall / 2147483648.0 - 1); }
            if (m != 1) a += (m - 1) * (x + a);
            d[c] = mi * a;
        }
        if (s == 0) nach = std::max ({ nach, std::abs (p[0] + d[0]), std::abs (p[1] + d[1]) });
        if (ms) { if (d[0] != 0 || d[1] != 0) { X[0][i] += d[0] + d[1]; X[1][i] += d[0] - d[1]; } } else { if (d[0] != 0) X[0][i] += d[0]; if (d[1] != 0) X[1][i] += d[1]; }
    }
    if (s == 0) gr.store ((float) (vor > 1e-6 ? inDb (nach / vor) : 0), std::memory_order_relaxed);
}
Klirr klirrBei (const ModulWerte& w0, double hz, double db)
{
    const double r = 192000; const int per = std::max (1, (int) std::lround (r / hz)), n = per * std::max (4, 9600 / per); hz = r / per; auto w = w0; w.f[rWirk] = 0; w.f[fRauschen] = -121; Faerbung f; f.bereite (r); f.setze (w); std::vector<double> a (64), b (64), nichts (64, 0.0), ganz (64, 1.0); double re[12] {}, im[12] {}; const int vorlauf = (int) (r * 0.5) / n * n;
    for (int i = 0; i < vorlauf + n; i += 64)
    {
        const int m = std::min (64, vorlauf + n - i); for (int j = 0; j < m; ++j) a[(size_t) j] = b[(size_t) j] = nullVu * faktor (db) * std::sin (2 * std::numbers::pi * ((i + j) % per) / per); double* x[2] { a.data(), b.data() }; if (! f.neutral()) f.rechne (x, m, nichts.data(), 0, ganz.data());
        for (int j = 0; j < m; ++j) if (i + j >= vorlauf) for (int h = 1; h < 12; ++h) { const double t = 2 * std::numbers::pi * ((long long) h * (i + j) % per) / per; re[h] += a[(size_t) j] * std::cos (t); im[h] += a[(size_t) j] * std::sin (t); }
    }
    const auto g = [&] (int h) { return std::hypot (re[h], im[h]); }; double s = 0; for (int h = 2; h < 12; ++h) s += g (h) * g (h); const double e = std::max (g (1), 1e-12); Klirr k; k.gesamt = 100 * std::sqrt (s) / e; for (int h = 2; h < 12; ++h) k.h[h] = 100 * g (h) / e; return k;
}
}
