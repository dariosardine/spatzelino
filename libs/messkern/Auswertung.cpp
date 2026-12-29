#include "Auswertung.h"
#include <cstdio>
namespace Mess
{
//== Numbers ===================================================================
template <class Z> std::vector<float> verlauf (const std::vector<Z>& z, size_t von, size_t bis, int zellen)
{
    bis = std::min (bis, z.size()); std::vector<float> r; if (von >= bis) return r; r.reserve (bis - von);
    double q = 0; int da = 0;                          // running sum, started anew from time to time against rounding
    for (size_t i = von; i < bis; ++i)
    {
        if (z[i].da) { q += z[i].k; ++da; } else { q = 0; da = 0; }
        if (da > zellen) { if ((i & 255) == 0) { q = 0; for (int j = 0; j < zellen; ++j) q += z[i - (size_t) j].k; } else q -= z[i - (size_t) zellen].k; da = zellen; }
        r.push_back (da >= zellen ? (float) (-0.691 + dbE (std::max (0.0, q) / zellen)) : (float) nichts);
    }
    return r;
}
template std::vector<float> verlauf (const std::vector<Kurz>&, size_t, size_t, int);
template std::vector<float> verlauf (const std::vector<Zelle>&, size_t, size_t, int);

template <class Z> static Werte werte (const std::vector<Z>& z, size_t von, size_t bis)
{
    Werte w; bis = std::min (bis, z.size()); if (von >= bis) return w;
    const auto m = verlauf (z, von, bis, 4), s = verlauf (z, von, bis, 30);
    double q = 0; int n = 0;
    for (float x : m) if (x > -70) { q += enDb (x); ++n; }
    if (n > 0) { const double g = dbE (q / n) - 10; q = 0; n = 0; for (float x : m) if (x > -70 && x > g) { q += enDb (x); ++n; } if (n > 0) w.i = dbE (q / n); }
    q = 0; n = 0; for (float x : s) if (x > -70) { q += enDb (x); ++n; }
    if (n > 0)
    {
        const double g = dbE (q / n) - 20; std::vector<float> l; for (float x : s) if (x > -70 && x > g) l.push_back (x);
        std::sort (l.begin(), l.end()); const auto bei = [&l] (double p) { return (double) l[(size_t) std::lround (p * (double) (l.size() - 1))]; };
        w.lraTief = bei (0.10); w.lraHoch = bei (0.95); w.lra = w.lraHoch - w.lraTief;
    }
    double e[2] {}, lr = 0, tp[2] {}, sp[2] {}; int da = 0; double psr = 1e9;
    for (size_t i = von; i < bis; ++i)
    {
        const auto& c = z[i]; const size_t k = i - von; const double t = (double) i / 10;
        if (m[k] > w.mMax) { w.mMax = m[k]; w.mMaxBei = t; }
        if (s[k] > w.sMax) { w.sMax = s[k]; w.sMaxBei = t; }
        if (! c.da) continue;
        ++da; w.clips += c.clips; lr += c.lr; if (c.q[0] + c.q[1] > 2e-6) w.aktiv += 0.1;
        for (int a = 0; a < 2; ++a) { e[a] += c.q[a]; if (c.tp[a] > tp[a]) { tp[a] = c.tp[a]; if (c.tp[a] >= std::max (tp[0], tp[1])) w.tpBei = t; } if (c.sp[a] > std::max (sp[0], sp[1])) w.spBei = t; sp[a] = std::max (sp[a], (double) c.sp[a]); }
        if (s[k] > -70 && s[k] > w.sMax - 20) { double p = 0; for (size_t j = i - 29; j <= i; ++j) p = std::max ({ p, (double) z[j].tp[0], (double) z[j].tp[1] }); psr = std::min (psr, dbA (p) - s[k]); }
    }
    if (da == 0) return w;
    w.sekunden = da / 10.0; w.psrMin = psr < 1e8 ? psr : 0;
    for (int a = 0; a < 2; ++a) { w.tp[a] = dbA (tp[a]); w.sp[a] = dbA (sp[a]); w.rms[a] = dbE (e[a] / da); }
    w.rmsBeide = dbE ((e[0] + e[1]) / 2 / da); if (w.i > -70) w.plr = w.spitze() - w.i;
    const double nn = std::sqrt (e[0] * e[1]); w.korrelation = nn > 1e-12 ? std::clamp (lr / nn, -1.0, 1.0) : 1;
    w.balance = e[0] > 1e-12 && e[1] > 1e-12 ? dbE (e[1]) - dbE (e[0]) : 0;
    const double summe = e[0] + e[1]; if (summe > 1e-12) { w.monoVerlust = dbE ((summe + 2 * lr) / 4) - dbE (summe / 2); w.breite = std::clamp ((summe - 2 * lr) / (2 * summe), 0.0, 1.0); }
    w.rmsLaut = std::max (w.rms[0], w.rms[1]); w.crest = std::max (w.sp[0], w.sp[1]) - w.rmsLaut;
    // DR after the published TT method: blocks of 3 s, the loudest 20 %, second highest peak
    double dr = 0; int kanaele = 0;
    for (int a = 0; a < 2; ++a)
    {
        std::vector<double> r, p;
        for (size_t i = von; i + 30 <= bis; i += 30) { double x = 0, y = 0; for (size_t j = i; j < i + 30; ++j) { x += z[j].q[a]; y = std::max (y, (double) z[j].sp[a]); } r.push_back (2 * x / 30); p.push_back (y); }
        if (r.size() < 2) break;
        std::sort (r.rbegin(), r.rend()); std::sort (p.rbegin(), p.rend()); const size_t k = std::max<size_t> (1, (size_t) std::floor (0.2 * (double) r.size() + 0.5)); double x = 0; for (size_t j = 0; j < k; ++j) x += r[j];
        if (x > 1e-12) { w.drK[a] = dbA (p[1]) - dbE (x / (double) k); dr += w.drK[a]; ++kanaele; }
    }
    if (kanaele > 0) w.dr = dr / kanaele;
    return w;
}
Werte werteAus (const std::vector<Kurz>& z, size_t a, size_t b) { return werte (z, a, b); }
Werte werteAus (const std::vector<Zelle>& z, size_t a, size_t b) { return werte (z, a, b); }

//== what is in the file =======================================================
Grenze grenzfrequenz (const std::array<double, spalten>& leistung, double rate)
{
    Grenze g; const int ende = std::min (spalten, (int) std::floor (hzSpalte (rate / 2))), an = (int) hzSpalte (7000); g.hz = rate / 2; if (ende - an < 24) return g;
    std::vector<double> l ((size_t) ende); double hoch = -200; for (int c = 0; c < ende; ++c) { l[(size_t) c] = std::max (-190.0, dbE (leistung[(size_t) c])); hoch = std::max (hoch, l[(size_t) c]); } if (hoch < -100) return g;
    const auto mittel = [&l, ende] (int a, int b) { a = std::max (a, 0); b = std::min (b, ende); double s = 0; for (int c = a; c < b; ++c) s += l[(size_t) c]; return b > a ? s / (b - a) : -200.0; };
    // a cliff: at least 18 dB lower within an eighth of an octave, and nothing comes back above it
    int bei = -1; double tief = 0; for (int c = an; c < ende - 2; ++c) { const double vor = mittel (c - 9, c - 3), nach = mittel (c + 2, c + 9), d = vor - nach; if (d < 18 || d < tief) continue; double danach = -200; for (int q = c + 3; q < ende; ++q) danach = std::max (danach, l[(size_t) q]); if (danach > vor - 10) continue; tief = d; bei = c; }
    if (bei >= 0) { const double vor = mittel (bei - 9, bei - 3), halb = vor - 6; int c = bei - 5; while (c + 1 < ende && mittel (c, c + 2) > halb) ++c; g.hz = std::min (rate / 2, spalteHz (c)); g.steil = true; for (int q = std::max (0, bei - 10); q < std::min (ende - 4, bei + 8); ++q) g.hart = g.hart || (l[(size_t) q] > vor - 10 && l[(size_t) q] - l[(size_t) q + 4] >= 45); return g; }
    int c = ende - 1; while (c > 0 && l[(size_t) c] < hoch - 95) --c; g.hz = c >= ende - 2 ? rate / 2 : spalteHz (c); return g;       // no cliff: the highest frequency less than 95 dB below the loudest
}
Inhalt inhalt (const std::vector<Zelle>& z, const std::vector<Welle>& w, const std::array<double, spalten>& leistung, double rate)
{
    Inhalt i; double e[5] {}, su = 0; std::array<double, 256> en; en[0] = 0; for (int v = 1; v < 256; ++v) en[(size_t) v] = enDb (bandDb ((std::uint8_t) v));
    std::array<double, spalten> l = leistung; double da = 0; for (double x : l) da += x; const bool ausKarte = da < 1e-12; if (ausKarte) l.fill (0);
    for (auto& c : z) if (c.da) for (int b = 0; b < baender; ++b) { const double x = en[c.band[b]], hz = bandHz (b); e[hz < 20 ? 3 : hz < 250 ? 0 : hz < 4000 ? 1 : hz < 20000 ? 2 : 4] += x; su += x; if (ausKarte) for (int q = 0; q < proBand; ++q) l[(size_t) (b * proBand + q)] += x; }
    if (ausKarte && ! z.empty()) for (auto& x : l) x /= (double) z.size();
    for (int k = 0; k < 5; ++k) i.anteil[k] = su > 0 && e[k] > 0 ? dbE (e[k] / su) : nichts;
    i.grenze = grenzfrequenz (l, rate);
    if (i.grenze.steil && rate > 50000) { static const double alt[] = { 44100, 48000, 88200, 96000, 176400, 192000 }; for (double a : alt) if (a < rate * 0.8 && i.grenze.hz <= a / 2 * 1.025 && i.grenze.hz > a / 2 * 0.86) { i.hochgerechnetVon = a; break; } }
    // Checked with 25 songs as MP3 (192 to 320 kbit/s), AAC (128) and lossless: a normal filter in mastering falls at most 42 dB within a twelfth of an octave, MP3 falls 50 to 75.
    if (i.grenze.hart && ! ausKarte && i.hochgerechnetVon == 0 && i.grenze.hz < 20700 && i.grenze.hz > 9000) i.kbit = i.grenze.hz < 17000 ? 128 : i.grenze.hz < 19000 ? 192 : i.grenze.hz < 19700 ? 256 : 320;
    // silence: below -60 dBFS at the start, at the end and for at least one second in between
    size_t a = 0; while (a < w.size() && ! w[a].da) ++a; const size_t ab = a; const auto still = [&w] (size_t k) { return std::max ((int) w[k].hoch, -(int) w[k].tief) <= 33; }; while (a < w.size() && w[a].da && still (a)) ++a;
    size_t b = w.size(); while (b > a && ! w[b - 1].da) --b; const size_t bis = b; while (b > a && w[b - 1].da && still (b - 1)) --b;
    i.stillAnfang = (double) (a - ab) / 100; i.stillEnde = (double) (bis - b) / 100;
    for (size_t k = a; k < b;) { if (! w[k].da || ! still (k)) { ++k; continue; } const size_t v = k; while (k < b && w[k].da && still (k)) ++k; if (k - v >= 100) i.pausen.push_back ({ (double) v / 100, (double) (k - v) / 100 }); }
    return i;
}

Klangbild klangbild (const std::vector<Zelle>& z, size_t von, size_t bis)
{
    Klangbild k; k.mittel.fill ((float) nichts); k.tief = k.hoch = k.mittel; k.breite.fill (0); bis = std::min (bis, z.size()); if (von >= bis) return k;
    const auto w = werte (z, von, bis); if (w.i <= -70) return k;
    const auto m = verlauf (z, von, bis, 4); std::vector<size_t> laut; for (size_t i = von; i < bis; ++i) if (z[i].da && m[i - von] > w.i - 12) laut.push_back (i);
    if (laut.size() < 10) return k;
    k.da = true; k.lufs = w.i; std::array<int, 256> zahl;
    std::array<double, 256> en; en[0] = 0; for (int v = 1; v < 256; ++v) en[(size_t) v] = enDb (bandDb ((std::uint8_t) v));
    for (int b = 0; b < baender; ++b)
    {
        zahl.fill (0); double e = 0, s = 0; for (size_t i : laut) { const auto v = z[i].band[b]; ++zahl[v]; e += en[v]; s += en[z[i].seite[b]]; }
        const auto bei = [&] (double p) { int n = (int) (p * (double) laut.size()); for (int v = 0; v < 256; ++v) if ((n -= zahl[(size_t) v]) < 0) return bandDb ((std::uint8_t) v); return bandDb (255); };
        const auto B = (size_t) b; k.mittel[B] = (float) std::max (nichts, dbE (e / (double) laut.size()) - w.i); k.tief[B] = std::max (-200.0f, bei (0.1) - (float) w.i); k.hoch[B] = std::max (-200.0f, bei (0.9) - (float) w.i); k.breite[B] = e > 0 ? (float) std::clamp (s / e, 0.0, 1.0) : 0.0f;
    }
    return k;
}

//== Key and tempo =============================================================
std::array<double, 12> chroma (const std::vector<Zelle>& z, size_t von, size_t bis)
{
    std::array<double, 12> c {}; bis = std::min (bis, z.size());
    for (size_t i = von; i < bis; ++i) if (z[i].da && z[i].q[0] + z[i].q[1] > 2e-6) { double s = 0; for (auto q : z[i].chroma) s += q; if (s > 0) for (int k = 0; k < 12; ++k) c[(size_t) k] += z[i].chroma[k] / s; }      // every moment counts the same
    return c;
}
std::vector<Tonart> tonarten (const std::array<double, 12>& c)
{
    // profiles of Albrecht and Shanahan (2013), measured from nearly 1000 pieces; they were the best of four published sets on real songs
    static const double p[2][12] = { { .238, .006, .111, .006, .137, .094, .016, .214, .009, .080, .008, .081 }, { .220, .006, .104, .123, .019, .103, .012, .214, .062, .022, .061, .052 } };
    double mc = 0; for (double x : c) mc += x / 12; double vc = 0; for (double x : c) vc += (x - mc) * (x - mc);
    std::vector<Tonart> r; if (vc < 1e-12) return r;
    double summe = 0;
    for (int g = 0; g < 24; ++g)
    {
        double s = 0;
        { const auto* q = p[g / 12]; double mq = 0, vq = 0, x = 0; for (int k = 0; k < 12; ++k) mq += q[k] / 12; for (int k = 0; k < 12; ++k) { const double d = q[k] - mq; vq += d * d; x += d * (c[(size_t) ((k + g) % 12)] - mc); } s = x / std::sqrt (vq * vc); }
        const double a = std::exp (12 * s); summe += a; r.push_back ({ g % 12, g >= 12, a });
    }
    for (auto& t : r) t.anteil /= summe;
    std::sort (r.begin(), r.end(), [] (auto& a, auto& b) { return a.anteil > b.anteil; }); return r;
}
static const char* const dur[] = { "C", "Des", "D", "Es", "E", "F", "Ges", "G", "As", "A", "B", "H" };
static const char* const mol[] = { "c", "cis", "d", "es", "e", "f", "fis", "g", "gis", "a", "b", "h" };
std::string tonartName (const Tonart& t) { return t.moll ? std::string (mol[t.grundton]) + "-Moll" : std::string (dur[t.grundton]) + "-Dur"; }
std::string camelot (const Tonart& t) { const int q = ((t.moll ? t.grundton + 3 : t.grundton) * 7 % 12 + 7) % 12 + 1; return std::to_string (q) + (t.moll ? "A" : "B"); }
std::string notenName (double hz, double a, double* cent)
{
    static const char* const n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "H" };
    const double m = 12 * std::log2 (hz / a) + 69; const int r = (int) std::lround (m); if (cent != nullptr) *cent = (m - r) * 100;
    return std::string (n[(r % 12 + 12) % 12]) + std::to_string (r / 12 - 1);
}
// How well the attacks lie on the grid of sixteenths of a tempo: 1 = perfectly, 0 = like chance. In windows of 8 s, so small drifts do no harm.
static double rasterTreue (const std::vector<const Anschlag*>& l, double bpm)
{
    const double s = 15 / bpm, breit = 0.012, zufall = breit * std::sqrt (2 * pi) / s; double summe = 0, n = 0;
    for (size_t a = 0; a < l.size();)
    {
        size_t e = a; double w = 0; const auto gew = [] (const Anschlag* x) { const double q = std::clamp ((x->db + 50) / 40.0, 0.05, 1.2); return q * q; };
        while (e < l.size() && l[e]->t < l[a]->t + 8) w += gew (l[e++]);
        if (e - a >= 4)
        {
            double best = 0; for (double ph = 0; ph < s; ph += 0.006) { double x = 0; for (size_t i = a; i < e; ++i) { const double r = std::remainder (l[i]->t - ph, s) / breit; if (std::abs (r) < 4) x += gew (l[i]) * std::exp (-0.5 * r * r); } best = std::max (best, x / w); }
            summe += (best - zufall) / (1 - zufall) * w; n += w;
        }
        a = e;
    }
    return n > 0 ? summe / n : 0;
}
Tempo tempo (const std::vector<Anschlag>& a, double von, double bis)
{
    std::vector<const Anschlag*> l; for (auto& x : a) if (x.t >= von && x.t < bis) l.push_back (&x);
    if (l.size() < 8) return {};
    // every pair of attacks up to 4 s apart votes for the tempos that fit
    std::vector<double> p (1401, 0); double gesamt = 0;
    const auto gew = [] (const Anschlag* x) { return std::clamp ((x->db + 50) / 40.0, 0.05, 1.2); };
    for (size_t i = 0; i < l.size(); ++i) for (size_t j = i + 1; j < l.size() && l[j]->t - l[i]->t < 4; ++j)
    {
        const double d = l[j]->t - l[i]->t, g = gew (l[i]) * gew (l[j]); if (d < 0.2) continue; gesamt += g;
        for (int k = 1; k <= 8; ++k) { const double b = 60.0 * k / d; if (b < 60 || b >= 200) continue; const double br = b * 0.004 / d; const int m = (int) ((b - 60) * 10); for (int q = std::max (0, m - 12); q <= std::min (1400, m + 13); ++q) { const double u = (q / 10.0 + 60 - b) / std::max (0.12, br * 1.5); p[(size_t) q] += g / std::sqrt ((double) k) * std::exp (-0.5 * u * u); } }
    }
    if (gesamt <= 0) return {};
    for (int q = 0; q <= 1400; ++q) { const double u = std::log2 ((q / 10.0 + 60) / 115); p[(size_t) q] *= std::exp (-0.5 * u * u / 0.6); }
    int m = (int) (std::max_element (p.begin(), p.end()) - p.begin());
    {   // 116 or 174? Dotted rhythms make both plausible, the grid of sixteenths decides. Checked with 82 well-known songs: 80 right (half and double allowed), without it 76.
        const int m0 = m; const double gross = p[(size_t) m0]; double best = -1;
        for (double f : { 1.0, 1.5, 2.0 / 3, 4.0 / 3, 0.75 })
        {
            const double c = (m0 / 10.0 + 60) * f; if (c < 60 || c >= 200) continue; const int i = (int) std::lround ((c - 60) * 10), lo = std::max (0, i - 15), hi = std::min (1401, i + 16);
            const int j = (int) (std::max_element (p.begin() + lo, p.begin() + hi) - p.begin()); const double g = p[(size_t) j] / gross * std::sqrt (std::max (0.01, rasterTreue (l, j / 10.0 + 60))); if (g > best) { best = g; m = j; }
        }
    }
    double b = m / 10.0 + 60;
    if (m > 0 && m < 1400) { const double x = p[(size_t) m - 1], y = p[(size_t) m], z = p[(size_t) m + 1], q = x - 2 * y + z; if (q < 0) b += 0.05 * (x - z) / q; }
    // finer: a straight line through the beats
    for (int lauf = 0; lauf < 3; ++lauf)
    {
        const double pe = 60 / b; double sc = 0, ss = 0; for (auto* x : l) { const double f = 2 * pi * x->t / pe; sc += gew (x) * std::cos (f); ss += gew (x) * std::sin (f); }
        const double ph = std::atan2 (ss, sc) / (2 * pi) * pe; double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
        for (auto* x : l) { const double k = std::round ((x->t - ph) / pe), r = x->t - ph - k * pe; if (std::abs (r) > pe * 0.12) continue; const double g = gew (x); n += g; sx += g * k; sy += g * x->t; sxx += g * k * k; sxy += g * k * x->t; }
        const double nn = n * sxx - sx * sx; if (nn < 1e-6) break; const double neu = 60 / ((n * sxy - sx * sy) / nn); if (std::abs (neu / b - 1) > 0.02) break; b = neu;
    }
    double zweit = 0; int zb = 0; for (int q = 0; q <= 1400; ++q) if (std::abs (q - m) > 40 && p[(size_t) q] > zweit) { zweit = p[(size_t) q]; zb = q; }
    return { b, std::clamp (1 - zweit / std::max (zweit, p[(size_t) m]) , 0.0, 1.0), zb / 10.0 + 60 };
}

//== Streaming =================================================================
const std::vector<Dienst>& dienste()
{
    static const std::vector<Dienst> d { { "Spotify", -14, -1, true, "offiziell" }, { "Spotify, laut", -11, -1, true, "offiziell" }, { "Apple Music", -16, -1, true, "gemessen" }, { "YouTube", -14, -1, false, "gemessen" }, { "Amazon Music", -14, -2, false, "gemessen" },
        { "Tidal", -14, -1, false, "gemessen" }, { "Deezer", -15, -1, false, "gemessen" }, { "Rundfunk (EBU R128)", -23, -1, true, "Norm" } };
    return d;
}
Wiedergabe beimDienst (const Dienst& d, double lufs, double spitze)
{
    double g = d.ziel - lufs; bool b = false;
    if (g > 0) { if (! d.lauter) g = 0; else if (spitze + g > d.spitze) { g = std::max (0.0, d.spitze - spitze); b = true; } }
    return { g, lufs + g, spitze + g, b };
}

//== Comparison ================================================================
Vergleich vergleiche (const Klangbild& a, const Klangbild& b)
{
    Vergleich v; v.unterschied.fill (0); if (! a.da || ! b.da) return v; double s = 0, n = 0;
    const int von = (int) (hzSpalte (30) / proBand), bis = (int) (hzSpalte (16000) / proBand);
    for (int k = 0; k < baender; ++k)
    {
        const auto K = (size_t) k; if (a.mittel[K] < -100 || b.mittel[K] < -100) continue;
        const float d = a.mittel[K] - b.mittel[K]; v.unterschied[K] = d; if (k < von || k > bis) continue;
        const double u = std::max (0.0, std::abs ((double) d) - 1) / 4; s += std::exp (-0.5 * u * u); ++n;
    }
    v.prozent = n > 0 ? 100 * s / n : 0; return v;
}
Klangbild mische (const std::vector<Klangbild>& l)
{
    Klangbild r; r.mittel.fill (0); r.tief = r.hoch = r.breite = r.mittel; int n = 0; for (auto& k : l) if (k.da) ++n;
    if (n == 0) return r;
    r.da = true; r.lufs = 0;
    for (auto& k : l) if (k.da) { r.lufs += k.lufs / n; for (size_t b = 0; b < (size_t) baender; ++b) { r.mittel[b] += k.mittel[b] / (float) n; r.breite[b] += k.breite[b] / (float) n; } }
    for (size_t b = 0; b < (size_t) baender; ++b)
    {   // the range covers the songs, never narrower than 3 dB
        float t = 1e9f, h = -1e9f; for (auto& k : l) if (k.da) { t = std::min (t, k.mittel[b]); h = std::max (h, k.mittel[b]); }
        if (n >= 8) { std::vector<float> v; for (auto& k : l) if (k.da) v.push_back (k.mittel[b]); std::sort (v.begin(), v.end()); t = v[v.size() / 10]; h = v[v.size() * 9 / 10]; }       // many songs: the middle 80 %
        if (n == 1) { t = r.mittel[b] - 3; h = r.mittel[b] + 3; } r.tief[b] = std::min (t, r.mittel[b] - 1.5f); r.hoch[b] = std::max (h, r.mittel[b] + 1.5f);
    }
    return r;
}

//== Tracks against each other =================================================
Verdeckung verdeckung (const std::vector<Zelle>& a, const std::vector<Zelle>& b, size_t von, size_t bis)
{
    Verdeckung v; bis = std::min ({ bis, a.size(), b.size() }); if (von >= bis) return v; std::array<double, baender> g {}, h {}; double alles = 0, zu = 0;
    for (size_t i = von; i < bis; ++i)
    {
        const auto& x = a[i]; const auto& y = b[i]; if (! x.da || ! y.da) continue;
        int mx = 0, my = 0; for (int k = 0; k < baender; ++k) { mx = std::max (mx, (int) x.band[k]); my = std::max (my, (int) y.band[k]); }
        if (mx < 100 || my < 100) continue;                                                           // one of them rests
        for (int k = 0; k < baender; ++k)
        {   // both are important here (within 18 dB of their own strongest band) and about equally loud
            const int p = x.band[k], q = y.band[k]; if (p < mx - 36 && q < my - 36) continue;
            const double w = std::max (p - (mx - 36), q - (my - 36)) / 36.0; h[(size_t) k] += w; alles += w;
            if (p >= mx - 36 && q >= my - 36) { const double n = w * std::clamp (1 - (std::abs (p - q) - 6) / 18.0, 0.0, 1.0); g[(size_t) k] += n; zu += n; }
        }
    }
    double gr = 0; for (double q : h) gr = std::max (gr, q);
    for (size_t k = 0; k < (size_t) baender; ++k) v.band[k] = h[k] > 0.1 * gr ? (float) (g[k] / h[k]) : 0.0f;
    v.anteil = alles > 0 ? zu / alles : 0; return v;
}
std::vector<Zeile> verstaendlich (const std::vector<Zelle>& s, const std::vector<std::vector<Zelle>>& andere)
{
    // the idea of the speech intelligibility index: in every range, how far does the voice stand out of the rest?
    static const double hz[] = { 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000 };
    static const double gew[] = { .0095, .0150, .0289, .0440, .0578, .0653, .0711, .0818, .0844, .0882, .0898, .0868, .0844, .0771, .0527, .0364, .0185 };
    std::vector<Zeile> r; std::vector<bool> singt (s.size()); double laut = -200; const auto pegel = [&s] (size_t i) { return s[i].da ? dbE (0.5 * (s[i].q[0] + s[i].q[1])) : nichts; };
    std::vector<double> p; for (size_t i = 0; i < s.size(); ++i) if (pegel (i) > -70) p.push_back (pegel (i));
    if (p.size() < 10) return r;
    std::nth_element (p.begin(), p.begin() + (std::ptrdiff_t) (p.size() * 9 / 10), p.end()); laut = p[p.size() * 9 / 10];
    for (size_t i = 0; i < s.size(); ++i) singt[i] = pegel (i) > laut - 25;
    size_t i = 0;
    while (i < s.size())
    {
        if (! singt[i]) { ++i; continue; }
        size_t e = i, still = 0; for (size_t j = i; j < s.size() && still < 5; ++j) { if (singt[j]) { e = j + 1; still = 0; } else ++still; }      // a gap of half a second ends the line
        double summe = 0; int n = 0;
        for (size_t j = i; j < e; ++j) if (singt[j])
        {
            double q = 0; for (int k = 0; k < 17; ++k)
            {
                double st = 0, re = 1e-9; const int m = (int) (hzSpalte (hz[k]) / proBand);
                for (int b = m - 1; b <= m + 1; ++b) { st += enDb (bandDb (s[j].band[b])); for (auto& a : andere) if (j < a.size() && a[j].da) re += enDb (bandDb (a[j].band[b])); }
                q += gew[k] / 0.9917 * std::clamp ((dbE (st) - dbE (re) + 15) / 30, 0.0, 1.0);
            }
            summe += q; ++n;
        }
        if (n >= 5) r.push_back ({ (double) i / 10, (double) e / 10, summe / n });
        i = e;
    }
    return r;
}
Versatz versatz (const std::vector<float>& a, const std::vector<float>& b, int h)
{
    // cross correlation through the spectrum. b later than a = positive
    const size_t n = std::min (a.size(), b.size()); int g = 1; while (g < (int) n * 2) g *= 2; if (n < 1000) return {};
    std::vector<double> re ((size_t) g, 0), im ((size_t) g, 0); double ea = 0, eb = 0; for (size_t i = 0; i < n; ++i) { re[i] = a[i]; im[i] = b[i]; ea += (double) a[i] * a[i]; eb += (double) b[i] * b[i]; }
    if (ea < 1e-6 || eb < 1e-6) return {};
    Fft f (g); f.rechne (re.data(), im.data()); std::vector<double> cr ((size_t) g), ci ((size_t) g);
    for (int k = 0; k < g; ++k) { const auto x = (size_t) k, y = (size_t) ((g - k) & (g - 1)); const double ar = 0.5 * (re[x] + re[y]), ai = 0.5 * (im[x] - im[y]), br = 0.5 * (im[x] + im[y]), bi = -0.5 * (re[x] - re[y]); cr[x] = ar * br + ai * bi; ci[x] = -(ar * bi - ai * br); }      // conj (A) * B, then conjugated: forward transform = inverse
    f.rechne (cr.data(), ci.data()); int best = 0; double gr = 0; const auto bei = [&] (int d) { return cr[(size_t) (d < 0 ? d + g : d)]; };
    for (int d = -h; d <= h; ++d) if (std::abs (bei (d)) > gr) { gr = std::abs (bei (d)); best = d; }
    double u = 0; if (std::abs (best) < h) { const double x = std::abs (bei (best - 1)), y = gr, z = std::abs (bei (best + 1)), q = x - 2 * y + z; if (q < 0) u = 0.5 * (x - z) / q; }
    return { best + u, gr / g / std::sqrt (ea * eb), bei (best) < 0 };
}

Schlagvergleich vergleicheSchlaege (const std::vector<Anschlag>& a, const std::vector<Anschlag>& b, double fenster)
{
    Schlagvergleich r; size_t j = 0; std::vector<double> ms; double db = 0, ce = 0; int nc = 0; std::vector<bool> weg (b.size());
    for (auto& x : a)
    {
        while (j < b.size() && b[j].t < x.t - fenster) ++j;
        size_t best = b.size(); for (size_t k = j; k < b.size() && b[k].t <= x.t + fenster; ++k) if (! weg[k] && (best == b.size() || std::abs (b[k].t - x.t) < std::abs (b[best].t - x.t))) best = k;
        if (best == b.size()) { ++r.nurA; continue; }
        weg[best] = true; const double d = (b[best].t - x.t) * 1000; ms.push_back (d); r.einzeln.push_back ({ x.t, d }); db += b[best].db - x.db; if (x.hz > 0 && b[best].hz > 0) { const double c = 1200 * std::log2 (b[best].hz / x.hz); if (std::abs (c) < 100) { ce += c; ++nc; } }
    }
    r.gemeinsam = (int) ms.size(); r.nurB = (int) (b.size() - ms.size()); if (ms.empty()) return r;
    r.db = db / (double) ms.size(); r.cent = nc > 0 ? ce / nc : 0; auto m = ms; std::sort (m.begin(), m.end()); r.ms = m[m.size() / 2]; double q = 0; for (double d : ms) q += (d - r.ms) * (d - r.ms); r.streuung = std::sqrt (q / (double) ms.size()); return r;
}
Raster gegenRaster (const std::vector<Anschlag>& a, int proViertel)
{
    Raster r; std::vector<double> ms;
    for (auto& x : a) if (x.ppq >= 0 && x.bpm > 0) { const double p = (double) x.ppq * proViertel, d = (p - std::round (p)) / proViertel * 60000 / x.bpm; ms.push_back (d); r.einzeln.push_back ({ x.t, d }); }
    if (ms.empty()) return r;
    auto m = ms; std::sort (m.begin(), m.end()); r.ms = m[m.size() / 2]; double q = 0; for (double d : ms) q += (d - r.ms) * (d - r.ms); r.streuung = std::sqrt (q / (double) ms.size()); r.anzahl = (int) ms.size(); return r;
}
std::vector<Naht> naehte (const std::vector<Zelle>& z)
{
    // Level or colour change within a moment and stay changed for three seconds. The place comes from one second on both sides.
    // Compared with the usual changes of the same track, because a singing voice changes all the time.
    const auto vergleich = [&z] (size_t i, size_t w, size_t mindestens, Naht& n)
    {
        double e[2] {}, b[2][8] {}, h[2] {}; int nh[2] {}; size_t k[2] {};
        for (size_t j = 0; j < w; ++j) for (int s = 0; s < 2; ++s) { if (s == 0 ? i < j + 1 : i + j >= z.size()) continue; const auto& c = z[s == 0 ? i - 1 - j : i + j]; if (! c.da) continue; const double q = c.q[0] + c.q[1]; if (q < 2e-6) continue; ++k[s]; e[s] += q; for (int g = 0; g < 8; ++g) for (int x = 0; x < 9; ++x) b[s][g] += enDb (bandDb (c.band[12 + g * 9 + x])); if (c.sicher > 0.85) { h[s] += 12 * std::log2 (c.hz / 440); ++nh[s]; } }
        if (k[0] < mindestens || k[1] < mindestens) return -1.0;
        const double dp = dbE (e[1] / (double) k[1]) - dbE (e[0] / (double) k[0]); double df = 0; for (int g = 1; g < 7; ++g) df += std::abs (dbE (b[1][g] / e[1] + 1e-5) - dbE (b[0][g] / e[0] + 1e-5)) / 6;
        n = { (double) i / 10, (float) dp, (float) df, nh[0] > 4 && nh[1] > 4 ? 100 * (h[1] / nh[1] - h[0] / nh[0]) : 0 }; return std::abs (dp) / 6 + df / 4;
    };
    std::vector<Naht> r; if (z.size() < 50) return r; std::vector<double> kurz (z.size(), -1), lang = kurz; std::vector<Naht> nk (z.size()), nl = nk;
    for (size_t i = 10; i + 10 < z.size(); ++i) { kurz[i] = vergleich (i, 10, 8, nk[i]); if (kurz[i] >= 0) lang[i] = vergleich (i, 30, 15, nl[i]); }
    std::vector<double> gipfel; std::vector<size_t> bei; for (size_t i = 10; i + 10 < z.size(); ++i) { if (kurz[i] < 0) continue; bool g = true; for (size_t j = i - 8; j <= i + 8 && j < z.size(); ++j) g = g && kurz[j] <= kurz[i]; if (g) { bei.push_back (i); gipfel.push_back (kurz[i]); } }
    if (bei.empty()) return r;
    std::nth_element (gipfel.begin(), gipfel.begin() + (std::ptrdiff_t) gipfel.size() / 2, gipfel.end()); const double ueblich = gipfel[gipfel.size() / 2], grenze = std::max (1.6, gipfel.size() >= 8 ? 1.8 * ueblich : 0.0);
    for (size_t i : bei) if (kurz[i] >= grenze && lang[i] >= 1.1 && lang[i] >= 0.45 * kurz[i] && (r.empty() || (double) i / 10 - r.back().t > 0.8)) { auto n = nl[i]; if (nk[i].cent != 0) n.cent = nk[i].cent; r.push_back (n); }
    return r;
}
Ausklang ausklang (const std::vector<Welle>& w)
{
    // where the level falls evenly by at least 20 dB, a line through it gives the time for 60 dB
    std::vector<double> l, zeiten; for (auto& x : w) l.push_back (x.da ? dbE (enDb (bandDb (x.farbe[0])) + enDb (bandDb (x.farbe[1])) + enDb (bandDb (x.farbe[2]))) : nichts);
    for (size_t i = 5; i + 30 < l.size(); ++i)
    {
        if (l[i] < -45 || l[i] < l[i - 1] || l[i] < l[i + 1]) continue;
        size_t e = i; double tief = l[i]; while (e + 1 < l.size() && l[e + 1] > -90 && l[e + 1] < tief + 1.5 && e - i < 600) { ++e; tief = std::min (tief, l[e]); }
        const size_t a = i + 5; if (e < a + 12 || l[a] - l[e] < 20) continue;
        double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0; for (size_t j = a; j <= e; ++j) { const double x = (double) (j - a) / 100; ++n; sx += x; sy += l[j]; sxx += x * x; sxy += x * l[j]; syy += l[j] * l[j]; }
        const double st = (n * sxy - sx * sy) / (n * sxx - sx * sx), r2 = std::pow (n * sxy - sx * sy, 2) / ((n * sxx - sx * sx) * (n * syy - sy * sy)); if (st < -5 && r2 > 0.93) zeiten.push_back (-60 / st);
        i = e;
    }
    if (zeiten.size() < 3) return {};
    std::sort (zeiten.begin(), zeiten.end()); return { zeiten[zeiten.size() * 3 / 4], (int) zeiten.size() };
}
Klirr klirr (const float* x, int n, double rate)
{
    Klirr r; Fft f (n); std::vector<double> re ((size_t) n), im ((size_t) n, 0); double s = 0;
    for (int i = 0; i < n; ++i) { const double a = 2 * pi * i / n, w = 0.21557895 - 0.41663158 * std::cos (a) + 0.277263158 * std::cos (2 * a) - 0.083578947 * std::cos (3 * a) + 0.006947368 * std::cos (4 * a); re[(size_t) i] = w * x[i]; s += w; }     // flat top: reads heights exactly
    f.rechne (re.data(), im.data()); std::vector<double> p ((size_t) n / 2); for (size_t k = 0; k < p.size(); ++k) p[k] = (re[k] * re[k] + im[k] * im[k]) * 4 / (s * s);
    const int start = std::max (6, (int) (18.0 * n / rate)); int m = start; for (int k = start; k < n / 2 - 6; ++k) if (p[(size_t) k] > p[(size_t) m]) m = k; if (p[(size_t) m] < 1e-9) return r;
    double z = 0, g = 0; for (int k = m - 5; k <= m + 5; ++k) { z += k * p[(size_t) k]; g += p[(size_t) k]; } const double grund = z / g; r.hz = grund * rate / n; r.db = dbE (p[(size_t) m]);
    std::vector<bool> weg (p.size(), false); for (int k = 0; k < start; ++k) weg[(size_t) k] = true; double ober = 0;
    for (int h = 1; h <= 10; ++h) { const int c = (int) std::lround (grund * h); if (c + 6 >= n / 2) { r.stufe[(size_t) h - 1] = nichts; continue; } double q = 0; for (int k = c - 6; k <= c + 6; ++k) { q = std::max (q, p[(size_t) k]); weg[(size_t) k] = true; } r.stufe[(size_t) h - 1] = dbE (q) - r.db; if (h > 1) ober += q; }
    double rest = 0; int fr = 0; for (size_t k = 0; k < p.size(); ++k) if (! weg[k]) { rest += p[k]; if (fr == 0 || p[k] > p[(size_t) fr]) fr = (int) k; }
    r.thd = 100 * std::sqrt (ober / p[(size_t) m]); r.thdn = 100 * std::sqrt ((ober + rest / 3.77) / p[(size_t) m]); if (fr > 0) { r.fremd = dbE (p[(size_t) fr]) - r.db; r.fremdHz = fr * rate / n; }
    return r;
}

//== The check =================================================================
void sucheBrummen (const std::array<float, spalten>& ruhe, double laut, double& hz, double& ueber)
{
    // only a real pause tells: the quietest moments have to be far below the music, else a bass note looks like hum
    hz = ueber = 0; double q0 = 0; int n0 = 0; for (int c = (int) hzSpalte (300); c < (int) hzSpalte (8000); ++c) if (ruhe[(size_t) c] < 100) { q0 += enDb (ruhe[(size_t) c]); ++n0; }
    std::vector<float> tief (ruhe.begin() + (int) hzSpalte (30), ruhe.begin() + (int) hzSpalte (300)); std::nth_element (tief.begin(), tief.begin() + (std::ptrdiff_t) tief.size() / 2, tief.end());
    if (n0 < 100 || dbE (q0 / n0) > laut - 45 || tief[tief.size() / 2] > laut - 45) return;
    for (double netz : { 50.0, 60.0 })
    {
        double s = 0; int n = 0;
        for (int h : { 1, 2, 3, 5 }) { const int c = (int) std::lround (hzSpalte (netz * h)); float q = -200; for (int k = c - 1; k <= c + 1; ++k) q = std::max (q, ruhe[(size_t) k]); std::vector<float> u; for (int k = -22; k <= 22; ++k) if (std::abs (k) > 7) u.push_back (ruhe[(size_t) (c + k)]); std::nth_element (u.begin(), u.begin() + (std::ptrdiff_t) u.size() / 2, u.end()); const double d = q - u[u.size() / 2]; if (q > -90 && q < laut - 20 && d > 10) { s = std::max (s, d); ++n; } }
        if (n >= 2 && s > ueber) { ueber = s; hz = netz; }
    }
}
static std::string z (double v, int st = 1) { char b[64]; std::snprintf (b, sizeof b, "%.*f", st, v); std::string s (b); for (auto& c : s) if (c == '.') c = ','; if (! s.empty() && s[0] == '-') s = "\xe2\x88\x92" + s.substr (1); return s; }
static double dbA_ (double db) { return std::pow (10.0, db / 20); }
std::string verursacher (const Hinweis& h, const std::vector<Spurdatei>& spuren)
{
    std::vector<std::pair<double, const Spurdatei*>> l; double summe = 0; static std::array<double, 256> en = [] { std::array<double, 256> e; e[0] = 0; for (int v = 1; v < 256; ++v) e[(size_t) v] = enDb (bandDb ((std::uint8_t) v)); return e; }();
    for (auto& s : spuren)
    {
        double x = 0; const auto& z = *s.song;
        switch (h.art)
        {
            case 1: for (auto& c : z) if (c.da) for (int b = std::max (0, (int) (hzSpalte (h.von) / proBand)); b <= std::min (baender - 1, (int) (hzSpalte (h.bis) / proBand)); ++b) x += en[c.band[b]]; break;
            case 2: { const auto m = (size_t) std::max (0.0, h.t * 10); for (size_t i = m > 0 ? m - 1 : 0; i <= m + 1 && i < z.size(); ++i) x = std::max ({ x, (double) z[i].tp[0], (double) z[i].tp[1] }); break; }
            case 3: case 4: case 5: { const auto f = h.art == 3 ? Fehler::clip : h.art == 4 ? Fehler::knackser : Fehler::aussetzer; for (auto& e : *s.ereignisse) x += e.art == f; break; }
            case 6: for (auto& c : z) if (c.da) x += std::max (0.0, (double) c.q[0] + c.q[1] - 2 * c.lr); break;
            case 7: for (auto& c : z) if (c.da) for (int b = 0; b <= (int) (hzSpalte (120) / proBand); ++b) x += en[c.seite[b]]; break;
            case 8: for (auto& c : z) if (c.da) x += h.von * ((double) c.q[1] - c.q[0]); break;
            case 9: x = std::abs (s.gleich) > 0.0005 ? std::abs (s.gleich) : 0; break;
            default: return {};
        }
        if (s.db != 0 && (h.art < 3 || h.art > 5)) x *= h.art == 2 || h.art == 9 ? dbA_ (s.db) : enDb (s.db);
        if (x > 1e-9) { l.push_back ({ x, &s }); summe += x; }
    }
    if (l.empty()) return {}; std::sort (l.begin(), l.end(), [] (auto& a, auto& b) { return a.first > b.first; }); const auto& e = l[0]; const auto pro = [summe] (double x) { return " (" + z (100 * x / summe, 0) + " %)"; };
    if (h.art == 2) return "Lauteste Spur an dieser Stelle: " + e.second->name + " (" + z (dbA (e.first)) + " dBTP).";
    if (h.art >= 3 && h.art <= 5) { std::string t = "Zu finden auf: "; for (size_t i = 0; i < std::min<size_t> (3, l.size()); ++i) t += (i > 0 ? ", " : "") + l[i].second->name; return t + "."; }
    if (h.art == 9) return "Zu finden auf: " + e.second->name + ".";
    std::string t = (h.art == 1 ? "Dort spielt vor allem: " : h.art == 8 ? "Am stärksten schiebt: " : "Am meisten Seite bringt: ") + e.second->name + pro (e.first); if (l.size() > 1 && l[1].first > 0.25 * summe) t += ", " + l[1].second->name + pro (l[1].first); return t + ".";
}
std::vector<Hinweis> pruefe (const PruefDaten& d)
{
    std::vector<Hinweis> h; const auto neu = [&h] (int g, std::string t, std::string x, std::string r = {}, double wann = -1, int art = 0, double von = 0) { h.push_back ({ g, std::move (t), std::move (x), std::move (r), wann, art, von, 0 }); };
    const auto& w = d.w; if (w.sekunden < 3 || w.i <= -70) { neu (1, "Noch zu wenig gehört", "Bitte mindestens einige Sekunden abspielen.", ""); return h; }
    int clip = 0, knack = 0, aus = 0, un = 0; double tClip = -1, tKnack = -1, tAus = -1;
    for (auto& e : d.ereignisse) switch (e.art) { case Fehler::clip: if (clip++ == 0) tClip = e.t; break; case Fehler::knackser: if (knack++ == 0) tKnack = e.t; break; case Fehler::aussetzer: if (aus++ == 0) tAus = e.t; break; case Fehler::spitze: break; case Fehler::ungueltig: ++un; break; case Fehler::gleichspannung: break; }
    if (un > 0) neu (3, "Ungültige Werte im Signal", "Ein Plugin davor liefert keine gültigen Zahlen.", "Plugins davor einzeln ausschalten, bis die Meldung verschwindet.");
    if (clip > 0) neu (3, "Übersteuert", std::to_string (clip) + (clip == 1 ? " Stelle" : " Stellen") + " mit abgeschnittenen Spitzen.", "Pegel vor dieser Stelle senken. Schon übersteuerte Aufnahmen reparieren oder neu aufnehmen.", tClip, 3);
    const bool zuHoch = w.spitze() > d.tpGrenze + 0.005;
    if (zuHoch && d.summe) neu (w.spitze() > 0 ? 3 : 2, "True Peak zu hoch", "Höchste Spitze " + z (w.spitze()) + " dBTP, Grenze " + z (d.tpGrenze) + ".", (d.fertig ? "Ausgang des Limiters um " : "Summe um ") + z (w.spitze() - d.tpGrenze + 0.05) + " dB senken.", w.tpBei, 2);
    if (aus > 0) neu (3, "Aussetzer", std::to_string (aus) + (aus == 1 ? " kurze Lücke" : " kurze Lücken") + " mitten im Ton.", "Stelle ansehen. Oft ein harter Schnitt oder ein überlasteter Computer.", tAus, 5);
    if (knack > 0) neu (2, "Knackser", std::to_string (knack) + (knack == 1 ? " Verdacht." : " Verdachtsfälle."), "Hör die Stellen in der Fehlerliste kurz an. Ist es ein Schnitt, hilft ein kurzer Crossfade.", tKnack, 4);
    if (std::abs (d.gleichspannung) > 0.001) neu (2, "Gleichspannung", "Die Mitte liegt bei " + z (dbA (std::abs (d.gleichspannung))) + " dBFS statt bei null.", "Einen Low-Cut bei 20 Hz auf die Spur setzen.", -1, 9);
    if (d.brummen > 0) neu (2, "Netzbrummen", "Töne bei " + z (d.brummen, 0) + " Hz und Vielfachen, " + z (d.brummDb, 0) + " dB über der Umgebung.", "Kabel und Netzteile prüfen, sonst mit RX De-hum reparieren.");
    if (d.summe)
    {
        if (d.phase[0] < 0.3 && d.phase[0] > -2) neu (d.phase[0] < 0 ? 3 : 2, "Bass nicht mittig", "Unter 60 Hz ist die Korrelation nur " + z (d.phase[0], 2) + ".", "Bass und Kick unter 120 Hz auf Mono stellen.", -1, 7);
        if (w.monoVerlust < -4.5) neu (3, "Verlust in Mono", "In Mono wird der Mix " + z (-w.monoVerlust) + " dB leiser.", "Breite Spuren einzeln auf Mono prüfen. Oft hilft es, die Polung oder einen Verbreiterer zu ändern.", -1, 6);
        else if (w.korrelation < 0.1) neu (2, "Sehr breit", "Korrelation im Schnitt nur " + z (w.korrelation, 2) + ".", "Mix in Mono anhören. Verschwindet etwas Wichtiges, dort die Breite verringern.", -1, 6);
        else if (w.korrelation > 0.985) neu (1, "Fast Mono", "Links und rechts sind nahezu gleich.", "Wenn das nicht gewollt ist: einige Spuren zur Seite legen.");
        if (std::abs (w.balance) > 1.5) neu (2, "Schieflage", std::string (w.balance > 0 ? "Rechts" : "Links") + " ist " + z (std::abs (w.balance)) + " dB lauter.", "Panorama der lautesten Spuren prüfen.", -1, 8, w.balance > 0 ? 1 : -1);
        if (w.psrMin > 0 && w.psrMin < 6 && w.i > -16) neu (2, "Stark zusammengedrückt", "An der dichtesten Stelle liegen Spitze und Lautheit nur " + z (w.psrMin) + " dB auseinander.", "Weniger Limiter oder Summenkompression probieren und gleich laut vergleichen.");
        if (d.lufsZiel < 0 && std::abs (w.i - d.lufsZiel) > 1) neu (1, w.i > d.lufsZiel ? "Lauter als dein Ziel" : "Leiser als dein Ziel", z (w.i) + " LUFS statt " + z (d.lufsZiel) + ".", "");
        if (! d.fertig && w.spitze() > -3 && ! zuHoch) neu (1, "Wenig Luft für das Mastering", "Höchste Spitze " + z (w.spitze()) + " dBTP.", "Für das Mastering reichen −6 bis −3 dBTP.");
        if (d.fertig && w.lra > 0 && w.lra < 2.5 && w.sekunden > 60) neu (1, "Kaum Unterschied zwischen den Teilen", "Lautheitsumfang nur " + z (w.lra) + " LU.", "Prüfen, ob der Refrain wirklich größer wirkt als die Strophe.");
    }
    if (d.ziel != nullptr && d.ziel->da && d.bild.da)
    {
        const auto v = vergleiche (d.bild, *d.ziel); struct B { const char* n; double a, b; }; static const B b[] = { { "Tiefbass (30 bis 60 Hz)", 30, 60 }, { "Bass (60 bis 150 Hz)", 60, 150 }, { "Tiefe Mitten (150 bis 400 Hz)", 150, 400 }, { "Mitten (400 Hz bis 2 kHz)", 400, 2000 }, { "Präsenz (2 bis 6 kHz)", 2000, 6000 }, { "Höhen (6 bis 16 kHz)", 6000, 16000 } };
        std::vector<Hinweis> t; for (auto& q : b) { double s = 0, dr = 0; int n = 0; for (int k = (int) (hzSpalte (q.a) / proBand); k <= (int) (hzSpalte (q.b) / proBand); ++k) { const auto K = (size_t) k; s += v.unterschied[K]; dr += std::max ({ 0.0f, d.bild.mittel[K] - d.ziel->hoch[K], d.ziel->tief[K] - d.bild.mittel[K] }); ++n; } s /= n; dr /= n; if (std::abs (s) > 2.5 && dr > 0.7) t.push_back ({ std::abs (s) > 5 ? 3 : 2, s > 0 ? std::string ("Mehr als die Referenz: ") + q.n : std::string ("Weniger als die Referenz: ") + q.n, "Im Schnitt " + z (std::abs (s)) + " dB " + (s > 0 ? "mehr" : "weniger") + ".", s > 0 ? "Mit dem EQ breit absenken oder die lauteste Spur in diesem Bereich leiser machen." : "Prüfen, welche Spur diesen Bereich füllen soll, und sie dort anheben.", -1, 1, q.a, q.b }); }
        std::sort (t.begin(), t.end(), [] (auto& x, auto& y) { return x.gewicht > y.gewicht; }); for (size_t i = 0; i < std::min<size_t> (2, t.size()); ++i) h.push_back (t[i]);
    }
    std::stable_sort (h.begin(), h.end(), [] (auto& a, auto& b) { return a.gewicht > b.gewicht; });
    if (h.empty() || h.front().gewicht < 2) neu (0, h.empty() ? "Keine Probleme gefunden" : "Sonst keine Probleme gefunden", "Alles andere ist bestanden. Ob es gut klingt, entscheidet dein Ohr.");
    return h;
}
}
