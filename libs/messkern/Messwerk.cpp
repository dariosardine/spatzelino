#include "Messwerk.h"
#include <limits>
namespace Mess
{
//== Spectrum ==================================================================
void Spektrum::vorbereiten (double r, int st, bool ein)
{
    rate = r; stufe = st; einzeln = ein; teile.clear();
    int gross = 8192 << std::clamp (st, 0, 3); while (r > 60000 * (gross / (8192 << st))) gross *= 2;
    const auto baue = [&] (int n, double vonHz, double bisHz)
    {
        Teil t; t.fft = std::make_unique<Fft> (n); t.fenster.resize ((size_t) n); double s = 0, q = 0;
        for (int i = 0; i < n; ++i)                    // Blackman-Harris: side lobes at -92 dB
        {
            const double a = 2 * pi * i / n, w = 0.35875 - 0.48829 * std::cos (a) + 0.14128 * std::cos (2 * a) - 0.01168 * std::cos (3 * a);
            t.fenster[(size_t) i] = w; s += w; q += w * w;
        }
        t.skala = 4 / (s * s); t.dichte = 2 / (q * n);                                               // tone: |X|^2 * 4/s^2 = amplitude^2. Energy: sum |X|^2 * 2/(q n) = mean square
        t.re.resize ((size_t) n); t.im = t.re; t.ringL.assign ((size_t) n, 0); t.ringR = t.ringL; t.schritt = n / 4;
        t.pl.assign ((size_t) (n / 2 + 1), 0); t.pr = t.pl; t.px = t.pl;
        t.von = std::clamp ((int) std::ceil (hzSpalte (vonHz)), 0, spalten); t.bisSp = std::clamp ((int) std::ceil (hzSpalte (std::min (bisHz, r / 2))), 0, spalten);
        teile.push_back (std::move (t));
    };
    if (ein) baue (gross, 1, 1e6);
    else { baue (gross, 1, 200); baue (gross / 4, 200, 1800); baue (gross / 16, 1800, 1e6); }
    // where two lengths meet they are mixed over one and a half octaves, so that noise shows no step
    for (size_t i = 0; i < teile.size(); ++i) { auto& t = teile[i]; t.ab = t.von; t.ende = i + 1 < teile.size() ? std::min (spalten, t.bisSp + 72) : t.bisSp; }
}
void Spektrum::leer() { for (auto& t : teile) { std::fill (t.ringL.begin(), t.ringL.end(), 0.0f); std::fill (t.ringR.begin(), t.ringR.end(), 0.0f); t.bis = 0; } }
void Spektrum::transformiere (Teil& t)
{
    const int n = t.fft->groesse();
    for (int i = 0; i < n; ++i) { const int k = (t.pos + i) & (n - 1); t.re[(size_t) i] = (double) t.ringL[(size_t) k] * t.fenster[(size_t) i]; t.im[(size_t) i] = (double) t.ringR[(size_t) k] * t.fenster[(size_t) i]; }
    t.fft->rechne (t.re.data(), t.im.data());
    for (int k = 0; k <= n / 2; ++k)
    {
        const size_t a = (size_t) k, b = (size_t) ((n - k) & (n - 1));
        const double lr = 0.5 * (t.re[a] + t.re[b]), li = 0.5 * (t.im[a] - t.im[b]), rr = 0.5 * (t.im[a] + t.im[b]), ri = -0.5 * (t.re[a] - t.re[b]);
        t.pl[a] = lr * lr + li * li; t.pr[a] = rr * rr + ri * ri; t.px[a] = lr * rr + li * ri;
    }
}
template <typename F> void Spektrum::rechne (const float* l, const float* r, int n, F&& fertig)
{
    for (auto& t : teile)
    {
        const int g = t.fft->groesse(); int i = 0;
        while (i < n)
        {
            const int m = std::min ({ n - i, t.schritt - t.bis, g - t.pos });
            std::copy (l + i, l + i + m, t.ringL.begin() + t.pos); std::copy (r + i, r + i + m, t.ringR.begin() + t.pos);
            t.pos = (t.pos + m) & (g - 1); t.bis += m; i += m;
            if (t.bis == t.schritt) { t.bis = 0; transformiere (t); fertig (t); }
        }
    }
}
double Spektrum::energie (const Teil& t, const std::vector<double>& p, double von, double bis) const
{
    const double proHz = t.fft->groesse() / rate, a = std::max (0.0, von * proHz + 0.5), b = std::min ((double) p.size() - 1e-9, bis * proHz + 0.5);      // bin k covers k-0.5 .. k+0.5
    if (b <= a) return 0;
    const int ia = (int) a, ib = (int) b;
    if (ia == ib) return p[(size_t) ia] * (b - a) * t.dichte;
    double s = p[(size_t) ia] * (ia + 1 - a) + p[(size_t) ib] * (b - ib);
    for (int k = ia + 1; k < ib; ++k) s += p[(size_t) k];
    return s * t.dichte;
}
void Spektrum::holeSpalten (Teil& t, Bild& z) const
{
    const Teil* davor = &t != &teile.front() ? &t - 1 : nullptr;
    const double proHz = t.fft->groesse() / rate; const int letzter = t.fft->groesse() / 2;
    for (int c = t.von; c < t.ende; ++c)
    {
        const double a = spalteHz (c - 0.5) * proHz, b = spalteHz (c + 0.5) * proHz; const int ka = (int) std::ceil (a), kb = std::min (letzter, (int) std::floor (b));
        // the main lobe is a parabola in dB: this reads the true height of a tone, also between two bins
        const auto hoehe = [&t, letzter] (int k, double u) { const auto y = [&t] (int j) { return std::log (t.pl[(size_t) j] + t.pr[(size_t) j] + 1e-30); }; if (k < 1 || k >= letzter) return 1.0; const double y0 = y (k - 1), y1 = y (k), y2 = y (k + 1); return std::exp (0.5 * u * (y2 - y0) + 0.5 * u * u * (y0 - 2 * y1 + y2)); };
        int k; double f;
        if (kb > ka) { k = ka; for (int j = ka; j <= kb; ++j) if (t.pl[(size_t) j] + t.pr[(size_t) j] > t.pl[(size_t) k] + t.pr[(size_t) k]) k = j; f = 1;
            if (k > 0 && k < letzter) { const double y0 = t.pl[(size_t) k - 1] + t.pr[(size_t) k - 1], y1 = t.pl[(size_t) k] + t.pr[(size_t) k], y2 = t.pl[(size_t) k + 1] + t.pr[(size_t) k + 1]; if (y1 > y0 && y1 > y2 && y1 * t.skala > 1e-14) { const double a0 = std::log (y0 + 1e-30), a1 = std::log (y1), a2 = std::log (y2 + 1e-30), u = 0.5 * (a0 - a2) / (a0 - 2 * a1 + a2); f = hoehe (k, u); } } }
        else { const double q = spalteHz (c) * proHz; k = std::clamp ((int) std::lround (q), 0, letzter); f = hoehe (k, q - k); }
        const double l = t.pl[(size_t) k] * f, r = t.pr[(size_t) k] * f, x = t.px[(size_t) k] * f;
        const auto C = (size_t) c; t.cl[C] = l * t.skala; t.cr[C] = r * t.skala; t.cx[C] = x * t.skala; if (c >= t.bisSp) continue;
        z.ll[C] = t.cl[C]; z.rr[C] = t.cr[C]; z.lr[C] = t.cx[C];
        if (davor != nullptr && c < davor->ende)
        {
            const double u = (double) (c - t.von + 1) / (davor->ende - t.von + 1), w = u * u * (3 - 2 * u); const auto log = [w] (double p, double q) { return std::exp (std::log (p + 1e-30) * (1 - w) + std::log (q + 1e-30) * w); };
            z.ll[C] = log (davor->cl[C], t.cl[C]); z.rr[C] = log (davor->cr[C], t.cr[C]); const auto ko = [] (double p, double q, double y) { const double n = std::sqrt (p * q); return n > 1e-30 ? y / n : 1.0; };
            z.lr[C] = std::sqrt (z.ll[C] * z.rr[C]) * std::clamp ((1 - w) * ko (davor->cl[C], davor->cr[C], davor->cx[C]) + w * ko (t.cl[C], t.cr[C], t.cx[C]), -1.0, 1.0);
        }
    }
}

//== The core ==================================================================
void Messwerk::vorbereiten (double r)
{
    const std::lock_guard sl (schloss);
    if (std::abs (r - rate) > 0.5) { strom.clear(); song.clear(); wellen.clear(); anschlaege.clear(); ereignisse.clear(); }
    rate = r;
    for (int c = 0; c < 2; ++c) { k1[c] = kStufe1 (r); k2[c] = kStufe2 (r); wt[c] = tiefpass (200, r); wh[c] = hochpass (3000, r); tpr[c].vorbereiten (r); }
    fuerKarte.vorbereiten (r, 1, false); fuerBild.vorbereiten (r, v.stufe, v.einzeln); gleicheAufloesung = v.stufe == 1 && ! v.einzeln;
    rohL.assign (rohLaenge, 0); rohR = rohL; rohPos = 0; flussAlt.clear(); erwartet = -1; neuerOrt();
    live = {}; halt = {}; summe = {}; summenGewicht = 0; terz = {}; terzMax = {}; ruhe.fill (200);
    for (int c = 0; c < 2; ++c) mitte300[c] = rms600[c] = vu[c] = ppm1[c] = ppm2[c] = spitzeJetzt[c] = tpJetzt[c] = dc[c] = gleich[c] = 0;
    m = s = nichts; korr = 1; stimmung = {};
}
void Messwerk::setze (const Vorgabe& n)
{
    const std::lock_guard sl (schloss);
    const bool neu = n.stufe != v.stufe || n.einzeln != v.einzeln; v = n;
    if (neu) { fuerBild.vorbereiten (rate, v.stufe, v.einzeln); gleicheAufloesung = v.stufe == 1 && ! v.einzeln; live = {}; halt = {}; summe = {}; summenGewicht = 0; }
}
void Messwerk::ruecksetzen()
{
    const std::lock_guard sl (schloss);
    strom.clear(); ereignisse.clear(); halt = {}; summe = {}; summenGewicht = 0; terzMax = {}; ruhe.fill (200); stimmung = {}; m = s = nichts; bitsBenutzt = 0; verloren = 0; ++stand;
    ueberVoll = false; lautestes = nichts;
}
void Messwerk::vergissSong() { const std::lock_guard sl (schloss); song.clear(); wellen.clear(); anschlaege.clear(); ++stand; }
void Messwerk::neuerOrt()
{
    for (int c = 0; c < 2; ++c) { k1[c].leer(); k2[c].leer(); wt[c].leer(); wh[c].leer(); tpr[c].leer(); clipLauf[c] = 0; sq[c] = 0; for (auto& a : alt[c]) a = 0; }
    fuerKarte.leer(); fuerBild.leer(); akt = {}; sk = slr = 0; gezaehlt = 0; zelleNr = -1; wNr = -1; wGez = 0; nullLauf = 0; zeitSamples = 0; for (auto& q : knack) q = {};
    std::fill (std::begin (kGew), std::end (kGew), 0.0); std::fill (std::begin (kb), std::end (kb), 0.0); std::fill (std::begin (ks), std::end (ks), 0.0);
    for (auto& p : kp) p[0] = p[1] = p[2] = 0;
    std::fill (std::begin (chromaSumme), std::end (chromaSumme), 0.0); flussReihe.fill (0);
}
void Messwerk::melde (Fehler f, double t, float w) { if (ereignisse.size() < 5000) ereignisse.push_back ({ f, t, w }); }
void Messwerk::hoere (float* l, float* r, int n) const
{
    for (int i = 0; i < n; ++i) { const auto k = (size_t) ((rohPos - n + i) & (rohLaenge - 1)); l[i] = rohL[k]; r[i] = rohR[k]; }
}

void Messwerk::verarbeite (const Stueck& st)
{
    const std::lock_guard sl (schloss);
    if (st.anfang || st.pos != erwartet) { neuerOrt(); if (v.beimStartNeu && st.laeuft && ! liefVorher) { strom.clear(); ereignisse.clear(); halt = {}; summe = {}; summenGewicht = 0; terzMax = {}; ruhe.fill (200); stimmung = {}; ueberVoll = false; lautestes = nichts; ++stand; } }
    liefVorher = st.laeuft; erwartet = st.pos + st.n; laeuft = st.laeuft; bpm = st.bpm; ppq = st.ppq; takt = st.takt; nenner = st.nenner;
    stueckPos = st.pos;
    if (v.haelt) { if (st.laeuft) position = erwartet; return; }
    float x[2][Stueck::maxLaenge]; const int n = st.n;
    for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i)
    {
        x[c][i] = st.x[c][i];
        if (! std::isfinite (x[c][i])) { x[c][i] = 0; if (ereignisse.empty() || ereignisse.back().art != Fehler::ungueltig || (double) (st.pos + i) / rate - ereignisse.back().t > 0.1) melde (Fehler::ungueltig, (double) (st.pos + i) / rate, 0); }
        if (x[c][i] != 0 && std::abs (x[c][i]) < 1) { const double z = std::abs ((double) x[c][i]) * 2147483648.0; bitsBenutzt |= (std::uint32_t) z; if (z != std::floor (z)) ueberVoll = true; }
    }
    for (int i = 0; i < n; ++i) { const auto k = (size_t) ((rohPos + i) & (rohLaenge - 1)); rohL[k] = x[0][i]; rohR[k] = x[1][i]; }

    // ballistics
    {
        const double a3 = 1 - std::exp (-1 / (0.3 * rate)), a6 = 1 - std::exp (-1 / (0.3 * rate)), avu = 1 - std::exp (-1 / (0.065 * rate)), av = 1 - std::exp (-1 / (0.4 * rate));
        const double an1 = 1 - std::exp (-1 / (0.0021 * rate)), ab1 = std::pow (10.0, -20.0 / 1.7 / 20 / rate), an2 = 1 - std::exp (-1 / (0.0043 * rate)), ab2 = std::pow (10.0, -24.0 / 2.8 / 20 / rate);
        double sll = 0, srr = 0, slr2 = 0;
        for (int c = 0; c < 2; ++c)
        {
            double q3 = mitte300[c], q6 = rms600[c], w = vu[c], p1 = ppm1[c], p2 = ppm2[c], d = dc[c];
            for (int i = 0; i < n; ++i)
            {
                const double y = x[c][i], b = std::abs (y);
                q3 += a3 * (y * y - q3); q6 += a6 * (q3 - q6); w += avu * (b - w); d += a3 * 0.3 * (y - d);
                if (b > p1) p1 += an1 * (b - p1); else p1 *= ab1;
                if (b > p2) p2 += an2 * (b - p2); else p2 *= ab2;
            }
            const auto null = [] (double z) { return std::abs (z) < 1e-15 ? 0.0 : z; };
            mitte300[c] = null (q3); rms600[c] = null (q6); vu[c] = null (w); ppm1[c] = null (p1); ppm2[c] = null (p2); dc[c] = null (d); gleich[c] = dc[c];
        }
        for (int i = 0; i < n; ++i) { sll += (double) x[0][i] * x[0][i]; srr += (double) x[1][i] * x[1][i]; slr2 += (double) x[0][i] * x[1][i]; }
        const double f = 1 - std::pow (1 - av, n); korrS[0] += f * (sll / n - korrS[0]); korrS[1] += f * (srr / n - korrS[1]); korrS[2] += f * (slr2 / n - korrS[2]);
        const double nn = std::sqrt (korrS[0] * korrS[1]); korr = nn > 1e-12 ? std::clamp (korrS[2] / nn, -1.0, 1.0) : 1;
    }

    // clips, clicks, drop-outs
    for (int i = 0; i < n; ++i)
    {
        const double t = (double) (st.pos + i) / rate; bool still = true;
        for (int c = 0; c < 2; ++c)
        {
            const float y = x[c][i]; still = still && y == 0;
            if (std::abs (y) >= 0.99997f) { if (++clipLauf[c] == 3) { ++akt.clips; if (ereignisse.empty() || ereignisse.back().art != Fehler::clip || t - ereignisse.back().t > 0.05) melde (Fehler::clip, t, 3); else ++ereignisse.back().wert; } }
            else clipLauf[c] = 0;
            // a click: for a moment the curvature is 30 times higher than just before and just after. Attacks go on, a click is over at once.
            // Checked with 40 songs: hardly any false alarm in finished music, and hard cuts in single tracks are found.
            const double kr = std::abs ((double) y - 3.0 * alt[c][0] + 3.0 * alt[c][1] - alt[c][2]); auto& q = knack[c]; const auto hier = st.pos + i; const int ab = std::max (8, (int) (0.00018 * rate)), n1 = (int) (0.0009 * rate), n2 = (int) (0.002 * rate);
            if (q.bei >= 0)
            {
                const auto d = hier - q.bei; if (d < 0 || d > n2 + ab + 2) q.bei = -1; else if (d < ab) q.wert = std::max (q.wert, kr);
                else { q.summe += kr; if (d == ab + n1) q.nah = q.summe / n1; if (d == ab + n2) { if (hier > knackSperre && q.wert > 30 * std::max (q.nah, q.summe / n2)) { melde (Fehler::knackser, (double) q.bei / rate, (float) dbA (q.wert)); knackSperre = hier + (std::int64_t) (0.02 * rate); } q.bei = -1; } }
            }
            else if (kr > 0.02 && kr > 30 * std::max (q.lang, q.kurz) && hier > knackSperre && zeitSamples + i > (std::int64_t) (0.05 * rate)) { q.bei = hier; q.wert = kr; q.summe = q.nah = 0; }
            if (q.bei < 0 || hier - q.bei >= ab) { q.lang += (kr - q.lang) / (0.004 * rate); q.kurz += (kr - q.kurz) / (0.0006 * rate); }       // the click itself does not count
            alt[c][2] = alt[c][1]; alt[c][1] = alt[c][0]; alt[c][0] = y;
        }
        if (still) { if (nullLauf == 0) vorNull = std::max (mitte300[0], mitte300[1]); ++nullLauf; ++digitalStill; }
        else
        {
            if (nullLauf > (int) (0.0015 * rate) && nullLauf < (int) (0.3 * rate) && vorNull > 1e-5 && zeitSamples + i > nullLauf + (std::int64_t) (0.1 * rate) && std::abs (x[0][i]) + std::abs (x[1][i]) > 0.003f) melde (Fehler::aussetzer, t - nullLauf / rate, (float) (nullLauf * 1000 / rate));
            nullLauf = 0; digitalStill = 0;
        }
    }

    // waveform, 100 per second on the grid of the song
    for (int i = 0; i < n; ++i)
    {
        const auto w = (std::int64_t) ((double) (st.pos + i) * 100 / rate + 1e-9);
        if (w != wNr) { if (wNr >= 0) welleFertig(); wNr = w; wGez = 0; wMin = wMax = 0; wE[0] = wE[1] = wE[2] = 0; }
        const double y = 0.5 * ((double) x[0][i] + x[1][i]), lo = wt[0] (y), hi = wh[0] (y), mi = y - lo - hi;
        wMin = std::min ({ wMin, x[0][i], x[1][i] }); wMax = std::max ({ wMax, x[0][i], x[1][i] }); wE[0] += lo * lo; wE[1] += mi * mi; wE[2] += hi * hi; ++wGez;
    }
    wt[0].ruhe(); wh[0].ruhe();

    // spectra
    const auto fuerBildFertig = [&] (Spektrum& sp, Spektrum::Teil& t)
    {
        if (! wirdGezeigt && (++bildZaehler & 3) != 0) return;                                        // window closed: a quarter is enough for the average
        Spektrum::Bild& b = zwischen; sp.holeSpalten (t, b);
        const double dt = t.schritt / rate * (wirdGezeigt ? 1 : 4), f = v.mittelung > 0 ? 1 - std::exp (-dt / v.mittelung) : 0; const bool laut = m > -70, pause = zeitSamples > (std::int64_t) (2 * rate) && lautestes > -60 && m < lautestes - 25;
        const bool letzter = &t == &sp.teile.front();
        if (laut && letzter) summenGewicht += dt;
        for (int c = t.von; c < t.bisSp; ++c)
        {
            const auto z = (size_t) c; const double l = b.ll[z], r = b.rr[z], y = b.lr[z];
            live.ll[z] += f * (l - live.ll[z]); live.rr[z] += f * (r - live.rr[z]); live.lr[z] += f * (y - live.lr[z]);
            if (laut) { summe.ll[z] += dt * l; summe.rr[z] += dt * r; summe.lr[z] += dt * y; }
            halt.ll[z] = std::max (halt.ll[z], l); halt.rr[z] = std::max (halt.rr[z], r); halt.lr[z] = std::max (halt.lr[z], 0.25 * (l + r + 2 * y));
            if (zeitSamples > t.fft->groesse()) { const float q = (float) dbE (0.5 * (l + r)); auto& u = ruheLauf[z]; u += (float) (1 - std::exp (-dt / 0.5)) * (q - u); if (pause && u > -140) ruhe[z] = std::min (ruhe[z], u); }
        }
        for (int q = 0; q < terzen; ++q)
        {
            const double mi = terzHz (q), a = mi * std::pow (10.0, -0.05), e = mi * std::pow (10.0, 0.05); const double sp0 = hzSpalte (mi);
            if (sp0 < t.von || sp0 >= t.bisSp || a > rate / 2) continue;
            const double en = 0.5 * (sp.energie (t, t.pl, a, e) + sp.energie (t, t.pr, a, e)); auto& z = terz[(size_t) q]; z += (v.mittelung > 0 ? f : 0.05) * (en - z); terzMax[(size_t) q] = std::max (terzMax[(size_t) q], z);
        }
        ++bildNr;
    };
    const auto fuerKarteFertig = [&] (Spektrum::Teil& t)
    {
        if (gleicheAufloesung) fuerBildFertig (fuerKarte, t);
        if (&t == &fuerKarte.teile.front()) noten (t);
        for (int b = 0; b < baender; ++b)
        {
            const int mitte = b * proBand + proBand / 2; if (mitte < t.von || mitte >= t.bisSp) continue;
            const double a = spalteHz (b * proBand - 0.5), e = spalteHz ((b + 1) * proBand - 0.5);
            const double l = fuerKarte.energie (t, t.pl, a, e), r = fuerKarte.energie (t, t.pr, a, e), xx = fuerKarte.energie (t, t.px, a, e);
            kb[b] += l + r; kl[b] += l; ks[b] += 0.5 * (l + r) - xx; kGew[b] += 1;                              // side = (L-R)/2, both channels: energy (l+r-2x)/2
            const int p = std::clamp ((b - 12) / 9, 0, 7); kp[p][0] += l; kp[p][1] += r; kp[p][2] += xx;
        }
        if (&t == &fuerKarte.teile.back())             // attacks: how much louder did the columns get?
        {
            const size_t g = t.pl.size() / 2; double fl = 0; if (flussAlt.size() != g) flussAlt.assign (g, 0);
            for (size_t k = 1; k < g; ++k) { const double a = std::log1p (3000 * std::sqrt ((t.pl[k] + t.pr[k]) * t.skala)); fl += std::max (0.0, a - flussAlt[k]); flussAlt[k] = a; }
            sucheAnschlag (fl / (double) g);
        }
    };
    // the attack search needs the exact place, so go in steps of the shortest hop
    if (! nurPegel)
    {
        int i = 0; const int schritt = 64;
        while (i < n)
        {
            const int k = std::min (schritt, n - i); rohPosJetzt = rohPos + i + k; posJetzt = st.pos + i + k;
            fuerKarte.rechne (x[0] + i, x[1] + i, k, fuerKarteFertig);
            i += k;
        }
    }

    if (! gleicheAufloesung && ! nurPegel) fuerBild.rechne (x[0], x[1], n, [&] (Spektrum::Teil& t) { fuerBildFertig (fuerBild, t); });

    // levels on the grid of 100 ms
    int i = 0;
    while (i < n)
    {
        const double laenge = zellenLaenge(); const auto z = (std::int64_t) std::floor ((double) (st.pos + i) / laenge + 1e-9);
        const auto naechste = (std::int64_t) std::ceil ((double) (z + 1) * laenge - 1e-6);
        if (z != zelleNr) { zelleNr = z; zelleVoll = (double) (st.pos + i) - (double) z * laenge < 1; akt = {}; sk = sq[0] = sq[1] = slr = 0; gezaehlt = 0; }
        const int bis = (int) std::min<std::int64_t> (n, naechste - st.pos), g = bis - i;
        for (int c = 0; c < 2; ++c)
        {
            double qs = 0, ks2 = 0; float sp = akt.sp[c];
            for (int j = i; j < bis; ++j) { const double y = x[c][j]; qs += y * y; const double kk = k2[c] (k1[c] (y)); ks2 += kk * kk; sp = std::max (sp, std::abs (x[c][j])); }
            sq[c] += qs; sk += ks2; akt.sp[c] = sp; akt.tp[c] = tpr[c].block (x[c] + i, g, akt.tp[c]); k1[c].ruhe(); k2[c].ruhe();
        }
        for (int j = i; j < bis; ++j) slr += (double) x[0][j] * x[1][j];
        gezaehlt += g; i = bis;
        if (st.pos + bis == naechste) { rohPosJetzt = rohPos + bis; zelleFertig(); }
    }
    zeitSamples += n; rohPos += n; if (st.laeuft) position = erwartet;
    for (int c = 0; c < 2; ++c) { spitzeJetzt[c] = std::max (spitzeJetzt[c], (double) akt.sp[c]); tpJetzt[c] = std::max (tpJetzt[c], (double) akt.tp[c]); }
}

void Messwerk::welleFertig()
{
    if (! laeuft || wNr > 100 * 7200 || wGez < (int) (rate / 100) - 1) return;
    if ((std::int64_t) wellen.size() <= wNr) wellen.resize ((size_t) wNr + 1);
    auto& w = wellen[(size_t) wNr]; w.da = true;
    w.tief = (std::int16_t) std::lround (std::clamp (wMin, -1.0f, 0.0f) * 32767); w.hoch = (std::int16_t) std::lround (std::clamp (wMax, 0.0f, 1.0f) * 32767);
    for (int k = 0; k < 3; ++k) w.farbe[k] = dbBand (dbE (wE[k] / std::max (1, wGez)));
}

void Messwerk::zelleFertig()
{
    if (zelleVoll && gezaehlt > 0)
    {
        akt.da = true; akt.k = (float) (sk / gezaehlt); akt.lr = (float) (slr / gezaehlt); for (int c = 0; c < 2; ++c) akt.q[c] = (float) (sq[c] / gezaehlt);
        if (strom.size() < 10 * 3600 * 10 && (laeuft || akt.sp[0] + akt.sp[1] > 0)) strom.push_back (akt);       // a stopped transport with silence is no measuring time
        const auto laut = [this] (size_t k) { if (strom.size() < k) return nichts; double q = 0; for (size_t j = strom.size() - k; j < strom.size(); ++j) { if (! strom[j].da) return nichts; q += strom[j].k; } return -0.691 + dbE (q / (double) k); };
        m = laut (4); s = laut (30); lautestes = std::max (lautestes, m);
        if (! nurPegel) tonhoehe();
        double tp3 = 0; if (strom.size() >= 30) for (size_t j = strom.size() - 30; j < strom.size(); ++j) tp3 = std::max ({ tp3, (double) strom[j].tp[0], (double) strom[j].tp[1] });
        psr = tp3 > 0 && s > -70 ? dbA (tp3) - s : 0;
        for (int c = 0; c < 2; ++c) if (dbA (akt.tp[c]) > v.tpGrenze) { const double t = (double) zelleNr / 10; if (ereignisse.empty() || ereignisse.back().art != Fehler::spitze || t - ereignisse.back().t > 0.15) melde (Fehler::spitze, t, (float) dbA (akt.tp[c])); else ereignisse.back().wert = std::max (ereignisse.back().wert, (float) dbA (akt.tp[c])); }
        if (laeuft && zelleNr >= 0 && zelleNr < 72000)
        {
            if ((std::int64_t) song.size() <= zelleNr) song.resize ((size_t) zelleNr + 1);
            auto& z = song[(size_t) zelleNr]; const Zelle davor = zelleNr > 0 ? song[(size_t) zelleNr - 1] : Zelle();
            static_cast<Kurz&> (z) = akt; z.hz = (float) ton.hz; z.sicher = (float) ton.sicher; z.bpm = (float) bpm;
            for (int b = 0; b < baender; ++b) { if (kGew[b] > 0) { z.band[b] = dbBand (dbE (kb[b] / kGew[b])); z.seite[b] = dbBand (dbE (ks[b] / kGew[b])); z.links[b] = dbBand (dbE (kl[b] / kGew[b])); } else { z.band[b] = davor.band[b]; z.seite[b] = davor.seite[b]; z.links[b] = davor.links[b]; } }
            for (int p = 0; p < 8; ++p) { const double q = std::sqrt (kp[p][0] * kp[p][1]); z.phase[p] = (std::int8_t) (q > 1e-12 ? std::lround (100 * std::clamp (kp[p][2] / q, -1.0, 1.0)) : 100); }
            double gr = 1e-9; for (double q : chromaSumme) gr = std::max (gr, q);
            for (int k = 0; k < 12; ++k) z.chroma[k] = (std::uint8_t) std::lround (255 * chromaSumme[k] / gr);
        }
    }
    for (int b = 0; b < baender; ++b) kb[b] = ks[b] = kl[b] = kGew[b] = 0;
    for (auto& p : kp) p[0] = p[1] = p[2] = 0;
    for (auto& q : chromaSumme) q = 0;
    akt = {}; sk = sq[0] = sq[1] = slr = 0; gezaehlt = 0;
}

void Messwerk::tonhoehe()
{
    // pitch: first roughly at about 5.5 kHz, then exactly at about 24 kHz around the found place
    ton = {};
    const int f1 = std::max (1, (int) std::lround (rate / 5500)), n1 = 420; const std::int64_t ende = rohPosJetzt;
    puffer.resize ((size_t) n1); double e = 0;
    if (zeitSamples < n1 * f1) return;
    for (int i = 0; i < n1; ++i)
    {
        double q = 0; const std::int64_t a = ende - (std::int64_t) (n1 - i) * f1;
        for (int k = 0; k < f1; ++k) { const auto j = (size_t) ((a + k) & (rohLaenge - 1)); q += (double) rohL[j] + rohR[j]; }
        puffer[(size_t) i] = (float) (q / f1); e += q / f1 * q / f1;
    }
    if (e / n1 < 1e-7) return;
    auto g = yin (puffer.data(), n1, rate / f1, 28, 1100); if (g.sicher < 0.6 || g.hz <= 0) return;
    const double grob = g.hz;
    for (int teil : { 3, 2, 1 })
    {
    g.hz = grob * teil; if (g.hz > 1300) continue;
    const int f2 = std::max (1, (int) (rate / 24000)); const double r2 = rate / f2; const int mitte = (int) std::lround (r2 / g.hz), breit = std::max (2, (int) std::ceil (mitte * 0.03) + 1), fenster = std::clamp (mitte * 2, 600, 1800), n2 = fenster + mitte + breit + 1;
    if (zeitSamples >= (std::int64_t) n2 * f2)
    {
        puffer.resize ((size_t) n2);
        for (int i = 0; i < n2; ++i) { double q = 0; const std::int64_t a = ende - (std::int64_t) (n2 - i) * f2; for (int k = 0; k < f2; ++k) { const auto j = (size_t) ((a + k) & (rohLaenge - 1)); q += (double) rohL[j] + rohR[j]; } puffer[(size_t) i] = (float) (q / f2); }
        double best = 1e99, energie = 1e-20; int bei = mitte; std::array<double, 256> d; if (2 * breit + 1 > (int) d.size()) return;
        for (int i = 0; i < fenster; ++i) energie += (double) puffer[(size_t) i] * puffer[(size_t) i];
        for (int t = -breit; t <= breit; ++t) { double q = 0; const int lag = mitte + t; if (lag < 1) { d[(size_t) (t + breit)] = 1e99; continue; } for (int i = 0; i < fenster; ++i) { const double u = (double) puffer[(size_t) i] - puffer[(size_t) (i + lag)]; q += u * u; } d[(size_t) (t + breit)] = q; if (q < best) { best = q; bei = t; } }
        if (teil > 1 && best / energie > 0.06) continue;      // the rough step may have found two or three periods
        if (bei > -breit && bei < breit) { const double a = d[(size_t) (bei + breit - 1)], b = best, c = d[(size_t) (bei + breit + 1)], q = a - 2 * b + c; g.hz = r2 / (mitte + bei + (q > 0 && a < 1e98 ? std::clamp (0.5 * (a - c) / q, -0.5, 0.5) : 0.0)); }
    }
    else if (teil > 1) continue;
    break;
    }
    ton = g;
}

void Messwerk::sucheAnschlag (double fluss)
{
    const std::int64_t hier = rohPosJetzt;
    flussReihe[(size_t) flussPos] = fluss; flussPos = (flussPos + 1) & 63;
    const auto bei = [this] (int k) { return flussReihe[(size_t) ((flussPos - 1 - k) & 63)]; };
    // three hops back: is this a peak well above its surroundings?
    const double w = bei (3); double mittel = 0; for (int k = 0; k < 40; ++k) mittel += bei (k); mittel /= 40;
    bool gipfel = w > 0.02 && w > 1.6 * mittel + 0.015; for (int k = 0; k < 7; ++k) gipfel = gipfel && w >= bei (k);
    const int hop = fuerKarte.teile.back().schritt, lang = fuerKarte.teile.back().fft->groesse();
    if (gipfel && zeitSamples > lang * 2 && posJetzt - letzterAnschlag > (std::int64_t) (0.05 * rate))
    {
        // the exact moment: the envelope crosses a quarter of the peak that follows
        const std::int64_t mitte = hier - 3 * hop - lang / 2; const int vor = (int) (0.02 * rate), nach = (int) std::min<std::int64_t> ((std::int64_t) (0.03 * rate), hier - mitte), n = vor + nach; float hoch = 0; int hochBei = 0;
        const auto y = [this] (std::int64_t k) { const auto j = (size_t) (k & (rohLaenge - 1)); return std::max (std::abs (rohL[j]), std::abs (rohR[j])); };
        for (int i = 0; i < n; ++i) if (const float q = y (mitte - vor + i); q > hoch) { hoch = q; hochBei = i; }
        int start = hochBei; float ruhig = 0; for (int i = 0; i < vor / 4; ++i) ruhig = std::max (ruhig, y (mitte - vor + i));
        const float schwelle = std::max (hoch * 0.25f, std::min (ruhig * 1.5f, hoch * 0.9f));
        for (int i = 0; i <= hochBei; ++i) if (y (mitte - vor + i) >= schwelle) { start = i; break; }
        const double sample = (double) posJetzt - (double) (hier - (mitte - vor + start));
        if (sample >= 0 && hoch > 0.001f)
        {
            Anschlag a; a.t = sample / rate; a.db = (float) dbA (hoch); a.bpm = (float) bpm; a.hz = 0;
            if (ppq >= 0 && bpm > 0) a.ppq = (float) (ppq + (sample - (double) stueckPos) / rate * bpm / 60);
            letzterAnschlag = (std::int64_t) sample;
            if (laeuft)
            {   // the same place again: replace
                auto it = std::lower_bound (anschlaege.begin(), anschlaege.end(), a.t - 0.03, [] (const Anschlag& q, double t) { return q.t < t; });
                while (it != anschlaege.end() && it->t < a.t + 0.03) it = anschlaege.erase (it);
                if (anschlaege.size() < 50000) anschlaege.insert (it, a);
            }
        }
    }
}
}

namespace Mess
{
// notes and tuning: the peaks of the long transform between 60 Hz and 2 kHz
void Messwerk::noten (const Spektrum::Teil& t)
{
    const double proHz = t.fft->groesse() / rate; const int a = std::max (2, (int) (60 * proHz)), b = std::min ((int) t.pl.size() - 2, (int) (2000 * proHz));
    const auto p = [&t] (int k) { return t.pl[(size_t) k] + t.pr[(size_t) k]; };
    double gross = 0; for (int k = a; k < b; ++k) gross = std::max (gross, p (k));
    if (gross * t.skala < 1e-7) return;
    for (int k = a; k < b; ++k)
    {
        const double y = p (k); if (y < gross * 1e-4 || y <= p (k - 1) || y < p (k + 1)) continue;
        const double l = std::log (p (k - 1) + 1e-30), m0 = std::log (y), r = std::log (p (k + 1) + 1e-30), u = std::clamp (0.5 * (l - r) / (l - 2 * m0 + r), -0.5, 0.5);
        const double ton12 = 12 * std::log2 ((k + u) / proHz / 440.0) + 69, rund = std::round (ton12);
        // Only real tones count: twice as high as their surroundings. Notes around 200 Hz (bass and chords) weigh most, amplitude instead of level.
        // Checked with 61 well-known songs: 75 % exactly right, before that 51 %.
        const int br = std::max (4, (int) (0.12 * k)); double um = 0; int n = 0; for (int q = std::max (1, k - br); q <= k + br && q < (int) t.pl.size(); ++q) { um += std::sqrt (p (q)); ++n; }
        if (std::sqrt (y) * n < 2 * um) continue;
        const double okt = std::log2 ((k + u) / proHz / 200.0) / 1.1, g = std::sqrt (y * t.skala) * std::exp (-0.5 * okt * okt);
        chromaSumme[((int) rund % 12 + 12) % 12] += g; stimmung[0] += g * std::cos (2 * pi * (ton12 - rund)); stimmung[1] += g * std::sin (2 * pi * (ton12 - rund));
    }
}
}
