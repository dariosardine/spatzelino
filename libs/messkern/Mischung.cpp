#include "Mischung.h"
#include <algorithm>
#include <cmath>

namespace Mess
{
static const std::array<double, 256>& energien() { static const std::array<double, 256> e = [] { std::array<double, 256> q; q[0] = 0; for (int v = 1; v < 256; ++v) q[(size_t) v] = enDb (bandDb ((std::uint8_t) v)); return q; }(); return e; }

//== roles =====================================================================
const char* rollenName (int r) { static const char* n[] = { "Schlagzeug", "Bass", "Instrumente", "Gesang", "Effekte" }; return r >= 0 && r < rollenZahl ? n[r] : "?"; }
int rolleAus (std::string s)
{
    const auto hat = [&s] (std::initializer_list<const char*> l) { for (auto* w : l) if (s.find (w) != std::string::npos) return true; return false; };
    const auto wort = [&s] (std::initializer_list<const char*> l) { for (std::string w : l) for (size_t p = s.find (w); p != std::string::npos; p = s.find (w, p + 1)) { const auto b = [&s] (size_t i) { return i >= s.size() || ! std::isalpha ((unsigned char) s[i]); }; if ((p == 0 || b (p - 1)) && b (p + w.size())) return true; } return false; };
    if (hat ({ "bassdrum", "bass drum", "kick", "snare", "drum", "schlagzeug", "hihat", "hi-hat", "hi hat", "overhead", "cymbal", "becken", "clap", "perc", "shaker", "beat", "rimshot", "crash" }) || wort ({ "hh", "hat", "hats", "tom", "toms", "bd", "sd", "oh", "ride", "rim", "room", "bongo", "conga" })) return schlagzeug;
    if (hat ({ "gesang", "vocal", "vox", "stimme", "adlib", "ad-lib", "ad lib", "chor", "voice", "rap" }) || wort ({ "voc", "vocs", "lead v", "lv", "bv", "bgv", "sing", "double", "doubles" })) return gesang;
    if (hat ({ "bass", "808" }) || wort ({ "sub" })) return bass;
    if (hat ({ "riser", "reverb", "delay", "effekt", "atmo", "noise", "sweep", "impact", "downlifter", "uplifter", "ambience" }) || wort ({ "fx", "hall", "echo", "sfx", "transition" })) return effekte;
    return instrumente;
}

//== faders ====================================================================
// share of track s that no mixture of the others (also with negative parts) can imitate
static double eigenanteil (const std::vector<double>& A, size_t n, size_t s)
{
    std::vector<size_t> i; for (size_t t = 0; t < n; ++t) if (t != s && A[t * n + t] > 1e-12) i.push_back (t);
    const size_t m = i.size(); std::vector<double> M (m * m), x (m); for (size_t a = 0; a < m; ++a) { x[a] = A[i[a] * n + s]; for (size_t b = 0; b < m; ++b) M[a * m + b] = A[i[a] * n + i[b]] * (a == b ? 1.0001 : 1); }
    double weg = 0; for (size_t a = 0; a < m; ++a) for (size_t b = 0; b <= a; ++b) { double q = M[a * m + b]; for (size_t k = 0; k < b; ++k) q -= M[a * m + k] * M[b * m + k]; M[a * m + b] = a == b ? std::sqrt (std::max (q, 1e-14)) : q / M[b * m + b]; }       // Cholesky
    for (size_t a = 0; a < m; ++a) { for (size_t k = 0; k < a; ++k) x[a] -= M[a * m + k] * x[k]; x[a] /= M[a * m + a]; weg += x[a] * x[a]; }
    return std::max (0.0, 1 - weg / A[s * n + s]);
}
Faderschaetzung schaetzeFader (const std::vector<Zelle>& summe, const std::vector<const std::vector<Zelle>*>& spuren)
{
    Faderschaetzung r; const size_t n = spuren.size(); r.db.assign (n, 0); r.sicher.assign (n, false); if (n == 0 || n > 64) return r;
    constexpr int breit = 4, gr = baender / breit; constexpr size_t lang = 5; const auto& en = energien();
    std::vector<double> A (n * n, 0), B (n, 0); double yy = 0; size_t zeilen = 0; std::vector<std::vector<double>> X; std::vector<double> Y; std::vector<bool> nahe; std::vector<int> ort;                // nahe = within 30 dB of the loudest range of its moment
    size_t ende = songEnde (summe); const size_t schritt = std::max<size_t> (lang, ende / 500 + 1);          // at most 500 moments
    for (size_t i = 0; i + lang <= ende; i += schritt)
    {
        std::vector<double> y (gr, 0); std::vector<std::vector<double>> x (n, std::vector<double> (gr, 0)); bool voll = true;
        for (size_t j = i; j < i + lang && voll; ++j) { voll = summe[j].da; if (voll) for (int b = 0; b < gr * breit; ++b) y[(size_t) (b / breit)] += en[summe[j].band[b]]; }
        if (! voll) continue;
        for (size_t s = 0; s < n && voll; ++s) for (size_t j = i; j < i + lang; ++j) { if (j >= spuren[s]->size()) continue; const auto& z = (*spuren[s])[j]; if (z.da) for (int b = 0; b < gr * breit; ++b) x[s][(size_t) (b / breit)] += en[z.band[b]]; }
        double laut = 0; for (double q : y) laut = std::max (laut, q); if (laut < 1e-7) continue;
        for (int b = 0; b < gr; ++b)
        {   // every range counts by its relative error, ranges 50 dB below the loudest not at all
            const double q = y[(size_t) b]; if (q < laut * 1e-5) continue; const double g = 1 / (q + laut * 1e-3); std::vector<double> z (n); for (size_t s = 0; s < n; ++s) z[s] = x[s][(size_t) b] * g; const double v = q * g;
            for (size_t s = 0; s < n; ++s) { B[s] += z[s] * v; for (size_t t = 0; t <= s; ++t) A[s * n + t] += z[s] * z[t]; } yy += v * v; ++zeilen; X.push_back (std::move (z)); Y.push_back (v); nahe.push_back (q > laut * 1e-3); ort.push_back (b);
        }
    }
    if (zeilen < 200 || yy <= 0) return r;
    for (size_t s = 0; s < n; ++s) for (size_t t = s + 1; t < n; ++t) A[s * n + t] = A[t * n + s];
    // least squares without negative energies, one track after the other
    const auto loese = [&A, n] (const std::vector<double>& b, size_t ohne) { std::vector<double> g (n, 0); for (int lauf = 0; lauf < 600; ++lauf) { double weg = 0; for (size_t s = 0; s < n; ++s) { if (s == ohne || A[s * n + s] < 1e-12) continue; double q = b[s]; for (size_t t = 0; t < n; ++t) if (t != s) q -= A[s * n + t] * g[t]; const double neu = std::max (0.0, q / A[s * n + s]); weg = std::max (weg, std::abs (neu - g[s]) / (neu + 1e-9)); g[s] = neu; } if (weg < 1e-5) break; } return g; };
    // energies of tracks that play the same note do not simply add. A second and third round lets those places count less.
    auto g = loese (B, n);
    for (int runde = 0; runde < 4; ++runde)
    {
        std::fill (A.begin(), A.end(), 0.0); std::fill (B.begin(), B.end(), 0.0); yy = 0;
        for (size_t i = 0; i < X.size(); ++i) { double v = 0; for (size_t s = 0; s < n; ++s) v += g[s] * X[i][s]; const double f = (Y[i] - v) / std::max (0.1, std::max (Y[i], v)), w = 1 / (1 + 16 * f * f); for (size_t s = 0; s < n; ++s) { B[s] += w * X[i][s] * Y[i]; for (size_t t = 0; t < n; ++t) A[s * n + t] += w * X[i][s] * X[i][t]; } yy += w * Y[i] * Y[i]; }
        g = loese (B, n);
    }
    double fe = 0; for (size_t i = 0; i < X.size(); ++i) { double v = 0; for (size_t s = 0; s < n; ++s) v += g[s] * X[i][s]; fe += std::min (1.0, std::abs (Y[i] - v) / std::max (1e-9, std::max (Y[i], v))); } r.guete = 1 - fe / (double) X.size();
    for (size_t s = 0; s < n; ++s)
    {
        if (A[s * n + s] < 1e-12 || g[s] < 1e-8) { r.db[s] = nichts; continue; }
        r.db[s] = dbE (g[s]);
        const double eigen = eigenanteil (A, n, s);          // how much of this track cannot be built from the others?
        // It is certain where this track leads: there the same gain has to come out in every range and moment. Several microphones
        // on one drum fail here, because their waves add up and do not only add their energies.
        std::vector<std::pair<double, int>> f; for (size_t i = 0; i < X.size(); ++i) { double v = 0; for (size_t t = 0; t < n; ++t) v += g[t] * X[i][t]; const double x = g[s] * X[i][s]; if (nahe[i] && x > 0.5 * v) f.push_back ({ dbE (std::max (1e-3, (Y[i] - v + x) / x)), ort[i] }); }
        if (f.size() < 15 || eigen < 0.2) continue;
        const auto quantil = [] (std::vector<double> q, double p) { const auto k = (size_t) (p * (double) (q.size() - 1)); std::nth_element (q.begin(), q.begin() + (std::ptrdiff_t) k, q.end()); return q[k]; };
        std::vector<double> alle; std::array<std::vector<double>, gr> je; for (auto& [d, b] : f) { alle.push_back (d); je[(size_t) b].push_back (d); }
        double lo = 1e9, hi = -1e9; int n2 = 0; for (auto& q : je) if (q.size() * 12 >= f.size() && q.size() >= 5) { const double m = quantil (q, 0.5); lo = std::min (lo, m); hi = std::max (hi, m); ++n2; }
        const double breite = quantil (alle, 0.75) - quantil (alle, 0.25); r.sicher[s] = std::abs (quantil (alle, 0.5)) < 1 && breite < 2.5 && n2 >= 3 && hi - lo < 2.5; if (r.sicher[s]) r.db[s] += quantil (alle, 0.5);
    }
    return r;
}

//== balance ===================================================================
std::array<Rollenwert, rollenZahl> rollenBalance (const std::vector<Mixspur>& l, size_t von, size_t bis, const Klangbild* ziel)
{
    std::array<Rollenwert, rollenZahl> r; size_t ende = 0; for (auto& s : l) ende = std::max (ende, s.song->size()); bis = std::min (bis, ende); if (von >= bis) return r;
    const auto& en = energien(); std::vector<Zelle> alles (bis - von); std::array<std::vector<Zelle>, rollenZahl> je; std::array<std::array<double, baender>, rollenZahl> e {}; std::array<double, baender> su {}; std::vector<std::array<double, baender>> zeile (bis - von); for (auto& q : zeile) q.fill (0); std::vector<std::array<double, baender>> sz = zeile;
    for (auto& s : l)
    {
        const double g = enDb (s.db); if (s.db <= -100) continue; auto& z = je[(size_t) s.rolle]; if (z.empty()) z.resize (bis - von);
        for (size_t i = von; i < std::min (bis, s.song->size()); ++i) { const auto& c = (*s.song)[i]; if (! c.da) continue; auto& a = alles[i - von]; auto& q = z[i - von]; a.da = q.da = true; a.k += (float) (g * c.k); q.k += (float) (g * c.k); for (int b = 0; b < baender; ++b) { const double x = g * en[c.band[b]]; e[(size_t) s.rolle][(size_t) b] += x; su[(size_t) b] += x; zeile[i - von][(size_t) b] += x; sz[i - von][(size_t) b] += g * en[c.seite[b]]; } }
    }
    for (size_t i = 0; i < alles.size(); ++i) if (alles[i].da) for (int b = 0; b < baender; ++b) { alles[i].band[b] = dbBand (dbE (zeile[i][(size_t) b])); alles[i].seite[b] = dbBand (dbE (sz[i][(size_t) b])); }
    const double ges = werteAus (alles, 0, alles.size()).i; if (ges <= -70) return r;
    Vergleich v; bool hatZiel = false; if (ziel != nullptr && ziel->da) if (const auto k = klangbild (alles, 0, alles.size()); k.da) { v = vergleiche (k, *ziel); hatZiel = true; }
    for (int o = 0; o < rollenZahl; ++o)
    {
        const auto O = (size_t) o; if (je[O].empty()) continue; auto& w = r[O]; w.lufs = werteAus (je[O], 0, je[O].size()).i; if (w.lufs <= -70) continue; w.da = true; w.anteil = w.lufs - ges;
        if (! hatZiel) continue; double s = 0, g = 0, mx = 0; for (int b = 0; b < baender; ++b) if (bandHz (b) > 30 && bandHz (b) < 16000) mx = std::max (mx, e[O][(size_t) b]);
        for (int b = 0; b < baender; ++b) { const auto B = (size_t) b; if (bandHz (b) <= 30 || bandHz (b) >= 16000 || su[B] <= 0 || e[O][B] < mx * 1e-3) continue; const double t = e[O][B] / su[B]; if (t < 0.25) continue; s += t * t * v.unterschied[B]; g += t * t; }
        if (g > 1.0) { w.mitZiel = true; w.ziel = s / g; }                      // it has to shape at least a few ranges
    }
    return r;
}

//== tempo over time ===========================================================
static double schlagGewicht (const Anschlag& x) { const double q = std::clamp ((x.db + 50) / 40.0, 0.05, 1.2); return q * q; }
// how clearly do the attacks between a and b repeat in sixteenths and eighths of this tempo? phase = place of the grid in sixteenths
static double puls (const std::vector<Anschlag>& l, size_t a, size_t b, double bpm, double mitte, double* phase = nullptr)
{
    const double f = bpm / 15; double c = 0, s = 0, c2 = 0, s2 = 0, w = 0; for (size_t i = a; i < b; ++i) { const double g = schlagGewicht (l[i]), p = 2 * pi * f * (l[i].t - mitte); c += g * std::cos (p); s += g * std::sin (p); c2 += g * std::cos (p / 2); s2 += g * std::sin (p / 2); w += g; }
    if (phase != nullptr) *phase = std::atan2 (s, c) / (2 * pi); return w > 0 ? (std::hypot (c, s) + 0.7 * std::hypot (c2, s2)) / (1.7 * w) : 0;
}
Tempoverlauf tempoVerlauf (const std::vector<Anschlag>& alle)
{
    Tempoverlauf r; std::vector<Anschlag> l = alle; std::sort (l.begin(), l.end(), [] (auto& a, auto& b) { return a.t < b.t; }); const auto t0 = tempo (l, 0, 1e9); if (t0.bpm <= 0 || l.size() < 24) return r;
    const double anfang = l.front().t, ende = l.back().t, breit = std::clamp (12 * (ende - anfang) / (double) l.size(), 6.0, 12.0);       // about twelve attacks per window
     if (ende - anfang < 12) return r;
    const double hop = std::max (1.0, (ende - anfang) / 400);
    constexpr int n = 161; const auto bpm = [&t0] (int k) { return t0.bpm * std::pow (1.0025, k - 80); };                      // +- 22 %
    std::vector<double> zeit; std::vector<std::vector<float>> wert; std::vector<int> zahl;
    for (double t = anfang + breit / 2; t <= ende - breit / 2 + 0.01; t += hop)
    {
        const auto a = (size_t) (std::lower_bound (l.begin(), l.end(), t - breit / 2, [] (auto& x, double y) { return x.t < y; }) - l.begin()), b = (size_t) (std::lower_bound (l.begin(), l.end(), t + breit / 2, [] (auto& x, double y) { return x.t < y; }) - l.begin());
        std::vector<float> v (n, 0); if (b - a >= 6) for (int k = 0; k < n; ++k) v[(size_t) k] = (float) puls (l, a, b, bpm (k), t); zeit.push_back (t); wert.push_back (std::move (v)); zahl.push_back ((int) (b - a));
    }
    if (zeit.size() < 4) return r;
    // the most plausible way through all moments: clear pulse, no needless jumps
    std::vector<std::vector<std::uint8_t>> her (zeit.size(), std::vector<std::uint8_t> (n)); std::vector<double> s (n), q (n); for (int k = 0; k < n; ++k) s[(size_t) k] = wert[0][(size_t) k];
    for (size_t i = 1; i < zeit.size(); ++i) { for (int k = 0; k < n; ++k) { double best = -1e9; int w = k; for (int j = 0; j < n; ++j) { const int d = std::abs (j - k); const double x = s[(size_t) j] - std::min (0.03 * d, 0.9); if (x > best) { best = x; w = j; } } q[(size_t) k] = best + wert[i][(size_t) k]; her[i][(size_t) k] = (std::uint8_t) w; } s.swap (q); }
    std::vector<int> weg (zeit.size()); weg.back() = (int) (std::max_element (s.begin(), s.end()) - s.begin()); for (size_t i = zeit.size() - 1; i > 0; --i) weg[i - 1] = her[i][(size_t) weg[i]];
    for (size_t i = 0; i < zeit.size(); ++i)
    {
        const int k = weg[i]; const auto& v = wert[i]; if (zahl[i] < 6 || v[(size_t) k] < 0.35 || v[(size_t) k] < 2.4 / std::sqrt ((double) zahl[i])) continue;
        double u = 0; if (k > 0 && k < n - 1) { const double x = v[(size_t) k - 1], y = v[(size_t) k], z = v[(size_t) k + 1], d = x - 2 * y + z; if (d < 0) u = std::clamp (0.5 * (x - z) / d, -1.0, 1.0); }
        r.punkte.push_back ({ zeit[i], t0.bpm * std::pow (1.0025, k + u - 80) });
    }
    if (r.punkte.size() < 4 || r.punkte.size() * 2 < (size_t) std::count_if (zahl.begin(), zahl.end(), [] (int q) { return q >= 6; })) { r.punkte.clear(); return r; }       // no steady beat, so no claim
    std::vector<double> m; for (auto& p : r.punkte) m.push_back (p.second); std::sort (m.begin(), m.end()); r.mitte = m[m.size() / 2]; double c = 0, sx = 0, sy = 0, sxx = 0, sxy = 0; for (auto& p : r.punkte) { c += (p.second - r.mitte) * (p.second - r.mitte); sx += p.first; sy += p.second; sxx += p.first * p.first; sxy += p.first * p.second; }
    const double z = (double) r.punkte.size(); r.streuung = std::sqrt (c / z); if (const double d = z * sxx - sx * sx; d > 1e-9) r.drift = 60 * (z * sxy - sx * sy) / d;
    // a jump: before and after steady, in between more than 1.5 percent
    const auto mittel = [&r] (double a, double b, double& sp) { double x = 0, lo = 1e9, hi = 0; int k = 0; for (auto& p : r.punkte) if (p.first >= a && p.first < b) { x += p.second; lo = std::min (lo, p.second); hi = std::max (hi, p.second); ++k; } sp = hi - lo; return k >= 2 ? x / k : 0.0; };
    std::vector<std::pair<double, double>> k; for (double t = anfang + 6; t < ende - 6; t += 0.5) { double s1, s2; const double a = mittel (t - 7, t - breit / 2 + 0.01, s1), b = mittel (t + breit / 2 - 0.01, t + 7, s2); if (a > 0 && b > 0 && std::abs (b / a - 1) > 0.015 && s1 < 0.008 * a && s2 < 0.008 * b) k.push_back ({ t, b - a }); }
    for (size_t i = 0; i < k.size();) { size_t j = i; while (j + 1 < k.size() && k[j + 1].first - k[j].first < 1.1) ++j; r.spruenge.push_back (k[(i + j) / 2]); i = j + 1; }
    if ((double) r.spruenge.size() > 1 + (ende - anfang) / 80) return {};         // so many jumps are no music but a wrong track
    return r;
}
Nahttempo tempoAnNaht (const std::vector<Anschlag>& l, double t, double bpm)
{
    Nahttempo r; if (bpm <= 0) return r; const auto bei = [&l] (double x) { return (size_t) (std::lower_bound (l.begin(), l.end(), x, [] (auto& a, double y) { return a.t < y; }) - l.begin()); };
    const size_t a = bei (t - 6), m = bei (t - 0.03), b = bei (t + 6); if (m - a < 6 || b - m < 6) return r; const auto best = [&l, bpm] (size_t x, size_t y, double mitte) { double g = 0, w = 0; for (double q = bpm * 0.88; q < bpm * 1.12; q *= 1.001) { const double v = puls (l, x, y, q, mitte); if (v > g) { g = v; w = q; } } return std::make_pair (w, g); };
    const auto v = best (a, m, t - 3), n = best (m, b, t + 3); if (v.second < 0.45 || n.second < 0.45) return r; r.da = true; r.vor = v.first; r.nach = n.first;
    // does the beat go on in step? both grids are read at the seam
    double p1 = 0, p2 = 0; puls (l, a, m, r.vor, t, &p1); puls (l, m, b, r.nach, t, &p2); double d = p2 - p1; d -= std::round (d); r.versatz = d * 15000 / r.nach; return r;
}

//== attacks ===================================================================
std::vector<Paar> paare (const std::vector<Anschlag>& a, const std::vector<Anschlag>& b, double fenster)
{
    std::vector<Paar> r; std::vector<bool> weg (b.size()); size_t j = 0; std::vector<double> laut;
    for (auto& x : a)
    {
        while (j < b.size() && b[j].t < x.t - fenster) ++j;
        size_t best = b.size(); for (size_t k = j; k < b.size() && b[k].t <= x.t + fenster; ++k) if (! weg[k] && (best == b.size() || std::abs (b[k].t - x.t) < std::abs (b[best].t - x.t))) best = k;
        Paar p; p.t = x.t; p.ppq = x.ppq; if (best == b.size()) { p.art = 1; p.db = x.db; r.push_back (p); continue; }
        weg[best] = true; const auto& y = b[best]; p.ms = (y.t - x.t) * 1000; p.db = y.db - x.db; laut.push_back (y.db); if (x.hz > 0 && y.hz > 0) { const double c = 1200 * std::log2 (y.hz / x.hz); if (std::abs (c) < 1200) { p.ton = true; p.cent = c; } } r.push_back (p);
    }
    double grenze = -300; if (laut.size() >= 4) { std::nth_element (laut.begin(), laut.begin() + (std::ptrdiff_t) laut.size() / 2, laut.end()); grenze = laut[laut.size() / 2] - 12; }
    for (size_t k = 0; k < b.size(); ++k) if (! weg[k]) { Paar p; p.t = b[k].t; p.ppq = b[k].ppq; p.db = b[k].db; p.art = b[k].db < grenze ? 3 : 2; r.push_back (p); }
    std::sort (r.begin(), r.end(), [] (auto& x, auto& y) { return x.t < y.t; }); return r;
}
std::vector<Anschlag> mitTon (std::vector<Anschlag> l, const std::vector<Zelle>& karte)
{   // pitch of an attack: the middle of the clear pitches right behind it
    for (size_t i = 0; i < l.size(); ++i)
    {
        const double bis = std::min (l[i].t + 1.2, i + 1 < l.size() ? l[i + 1].t : 1e9); std::vector<double> h; for (auto k = (size_t) (l[i].t * 10) + 2; k < karte.size() && (double) (k + 1) / 10 <= bis + 0.02; ++k) if (karte[k].da && karte[k].sicher > 0.75f && karte[k].hz > 25) h.push_back (karte[k].hz);
        if (h.empty()) { l[i].hz = 0; continue; }
        std::nth_element (h.begin(), h.begin() + (std::ptrdiff_t) h.size() / 2, h.end()); l[i].hz = (float) h[h.size() / 2];
    }
    return l;
}
Hallanteil hallanteil (const std::vector<Welle>& w)
{
    // the even fall behind a sound is extended back to its start: what lies under that line is reverb, the rest is direct
    std::vector<double> l, an; for (auto& x : w) l.push_back (x.da ? dbE (enDb (bandDb (x.farbe[0])) + enDb (bandDb (x.farbe[1])) + enDb (bandDb (x.farbe[2]))) : nichts);
    for (size_t i = 5; i + 30 < l.size(); ++i)
    {
        if (l[i] < -45 || l[i] < l[i - 1] || l[i] < l[i + 1]) continue;
        size_t e = i; double tief = l[i]; while (e + 1 < l.size() && l[e + 1] > -90 && l[e + 1] < tief + 1.5 && e - i < 600) { ++e; tief = std::min (tief, l[e]); }
        // the tail is the last part: from 10 dB above its end a straight line, then as far forward as it stays straight
        if (e < i + 25 || l[i] - l[e] < 20) { i = std::max (i, e); continue; }
        double st = 0, ab = 0; bool ok = false;
        for (size_t a = i + 3; a + 15 <= e; ++a) { double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0; for (size_t j = a; j <= e; ++j) { const double x = (double) (j - i) / 100; ++n; sx += x; sy += l[j]; sxx += x * x; sxy += x * l[j]; syy += l[j] * l[j]; } st = (n * sxy - sx * sy) / (n * sxx - sx * sx); ab = (sy - st * sx) / n; double gr = 0; for (size_t j = a; j <= e; ++j) gr = std::max (gr, std::abs (l[j] - ab - st * (double) (j - i) / 100)); if (gr < 4 && st < -5 && l[a] - l[e] > 12) { ok = true; break; } if (l[a] - l[e] < 12) break; }
        if (! ok) { i = e; continue; }
        size_t v = i; while (v > 0 && i - v < 5 && l[v - 1] > l[i] - 25) --v; double ganz = 0, hall = 0; for (size_t j = v; j <= e; ++j) { const double x = enDb (l[j]); ganz += x; if (j >= i) hall += std::min (x, enDb (ab + st * (double) (j - i) / 100)); } an.push_back (hall / ganz); i = e;
    }
    if (an.size() < 3) return {};
    std::nth_element (an.begin(), an.begin() + (std::ptrdiff_t) an.size() / 2, an.end()); return { an[an.size() / 2], (int) an.size() };
}
}
