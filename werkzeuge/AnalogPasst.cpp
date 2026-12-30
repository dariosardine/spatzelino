// Fits our compressor to recordings of a real device: input and output of the same music. Prints numbers only.
// AnalogPasst <in.wav>,<out.wav>,<limit 0/1>,<from s>,<to s> ... -- <evaluations> <detector 1..3> <stages 1/2> <listens behind 0..100> [start values]
// Free data of an LA-2A: Colburn and Hawley, SignalTrain LA2A Dataset 1.1, CC BY 4.0, https://zenodo.org/records/3824876
#include "dynamikkern/Kompressor.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <random>
#include <string>
using namespace Dyn;
struct Stelle { std::vector<double> x, ein, soll; bool limit = false; int t = 0; std::string wer; };
std::vector<double> lies (const std::string& d, double von, double bis, double& fs)
{
    std::ifstream f (d, std::ios::binary); char h[12]; f.read (h, 12); std::vector<double> r; std::uint32_t rate = 44100; std::uint16_t kan = 1, bit = 32;
    while (f) { char id[4]; std::uint32_t l = 0; f.read (id, 4); f.read ((char*) &l, 4); if (! f) break; if (! std::strncmp (id, "fmt ", 4)) { std::vector<char> q (l); f.read (q.data(), l); std::memcpy (&kan, &q[2], 2); std::memcpy (&rate, &q[4], 4); std::memcpy (&bit, &q[14], 2); } else if (! std::strncmp (id, "data", 4)) { f.seekg ((std::streamoff) (von * rate) * kan * 4, std::ios::cur); std::vector<float> q ((size_t) ((bis - von) * rate) * kan); f.read ((char*) q.data(), (std::streamsize) (q.size() * 4)); for (size_t i = 0; i < q.size(); i += kan) r.push_back (q[i]); break; } else f.seekg (l, std::ios::cur); }
    fs = rate; return r;
}
int main (int n, char** v)
{
    std::vector<Stelle> alle; double fs = 44100; int i = 1; std::vector<std::string> knopf;
    for (; i < n && std::strcmp (v[i], "--"); ++i)
    {
        std::vector<std::string> t (1); for (char* p = v[i]; *p; ++p) if (*p == ',') t.emplace_back(); else t.back() += *p; Stelle s; s.x = lies (t[0], std::atof (t[3].c_str()), std::atof (t[4].c_str()), fs); const auto y = lies (t[1], std::atof (t[3].c_str()), std::atof (t[4].c_str()), fs);
        s.limit = t[2] == "1"; const auto p = t[1].rfind ("__"); s.wer = t[1].substr (p + 2, 2); const auto q = std::find (knopf.begin(), knopf.end(), s.wer); s.t = (int) (q - knopf.begin()); if (q == knopf.end()) knopf.push_back (s.wer);
        const int b = (int) (fs * 0.005); for (int k = 0; k + b <= (int) s.x.size(); k += b) { double e = 0, a = 0; for (int j = k; j < k + b; ++j) { e += s.x[(size_t) j] * s.x[(size_t) j]; a += y[(size_t) j] * y[(size_t) j]; } s.ein.push_back (e / b); s.soll.push_back (a / b); } alle.push_back (std::move (s));
    }
    const int laeufe = std::atoi (v[i + 1]), erk = std::atoi (v[i + 2]), stufen = std::atoi (v[i + 3]); const double hoer = std::atof (v[i + 4]);
    //                       ratio C, ratio L, knee, attack, release, memory, tempo, smooth, window, peaks, end C, end L, tilt, attack form, release form, knee form, thresholds ...
    std::vector<double> a { 0.67, 0.85, 20, 10, 200, 60, 0, 0, 10, 0, 0, 0, 0, 0, 0, 0 }, lo { 0.3, 0.4, 0, 0.1, 5, 0, -100, 0, 1, 0, 0, 0, -3, 0, 0, 0 }, hi { 1.0, 1.0, 60, 100, 5000, 100, 100, 100, 100, 100, 1, 1, 3, 3, 3, 3.99 }, w { 0.05, 0.05, 4, 0.3, 0.3, 10, 15, 8, 0.3, 10, 0.1, 0.1, 0.3, 0.6, 0.6, 0.8 };
    for (size_t k = 0; k < knopf.size(); ++k) { a.push_back (-25 - 0.8 * (std::atof (knopf[k].c_str()) - 65)); lo.push_back (-75); hi.push_back (0); w.push_back (2); }
    for (size_t k = 0; k < a.size() && i + 5 + (int) k < n; ++k) a[k] = std::atof (v[i + 5 + (int) k]);
    const auto messe = [&] (const std::vector<double>& p, bool zeige)
    {
        std::vector<std::vector<double>> d (alle.size()); double verst = 0, gew = 0;
        for (size_t s = 0; s < alle.size(); ++s)
        {
            const auto& q = alle[s]; ModulWerte m (artKompressor); m.f[rVerhalten] = vEigen; m.f[rErkennung] = erk; m.f[rHoerpunkt] = hoer; m.f[rThreshold] = p[16 + (size_t) q.t]; m.f[rRatio] = q.limit ? p[1] : p[0]; m.f[rKnee] = p[2]; m.f[rAttack] = p[3]; m.f[rRelease] = p[4]; m.z[zGedaechtnis] = p[5]; m.z[zStufen] = stufen; m.z[zTempoGr] = p[6]; m.z[zGlaettung] = p[7]; m.z[zFenster] = p[8]; m.z[zSpitzenanteil] = p[9]; m.z[zRatioEnde] = std::max (m.f[rRatio], q.limit ? p[11] : p[10]); m.z[zNeigung] = p[12]; m.z[zAttackForm] = std::floor (p[13]); m.z[zReleaseForm] = std::floor (p[14]); m.z[zKneeForm] = std::floor (p[15]);
            auto k = std::make_unique<Kompressor>(); k->bereite (fs, 0); k->setze (m, 120, 0); const int b = (int) (fs * 0.005); d[s].assign (q.ein.size(), 0); double e = 0; int z = 0; size_t nr = 0;
            for (size_t o = 0; o < q.x.size() && nr < d[s].size();) { const int c = (int) std::min<size_t> ({ (size_t) stueck, q.x.size() - o, (size_t) (b - z) }); const double* h[2] { &q.x[o], &q.x[o] }; k->rechne (h, c, {}, 1); for (int j = 0; j < c; ++j) { const double g = k->aktiv() ? q.x[o + (size_t) j] * k->nass[0][j] : q.x[o + (size_t) j]; e += g * g; } o += (size_t) c; z += c; if (z == b) { d[s][nr] = q.ein[nr] > 1e-5 ? 10 * std::log10 (q.soll[nr] / std::max (1e-20, e / b)) : 1e9; ++nr; e = 0; z = 0; } }
            for (size_t j = 400; j < nr; ++j) if (d[s][j] < 1e8) { verst += d[s][j]; gew += 1; }
        }
        verst /= gew; double summe = 0; for (size_t s = 0; s < alle.size(); ++s) { double f = 0; std::vector<double> ab; double sch = 0; for (size_t j = 400; j < d[s].size(); ++j) if (d[s][j] < 1e8) { const double e = d[s][j] - verst; sch += e; f += e * e / (1 + std::abs (e) * 0.3); ab.push_back (std::abs (e)); } f /= (double) ab.size(); summe += f; if (zeige) { std::sort (ab.begin(), ab.end()); std::printf ("   %s %s: Mittel daneben %+.2f dB, Haelfte unter %.2f dB, 95 %% unter %.2f dB\n", alle[s].wer.c_str(), alle[s].limit ? "Limit" : "Compress", sch / (double) ab.size(), ab[ab.size() / 2], ab[ab.size() * 95 / 100]); } }
        if (zeige) std::printf ("   Verstaerkung %.2f dB\n", verst); return summe / (double) alle.size();
    };
    std::mt19937 zufall (7); std::normal_distribution<double> nv; double best = messe (a, false), schritt = 1; int glueck = 0;
    for (int l = 0; l < laeufe; ++l)
    {
        auto p = a; const int wie = 1 + (int) (zufall() % 4); for (int q = 0; q < wie; ++q) { const size_t k = zufall() % a.size(); const bool log = k == 3 || k == 4 || k == 8; p[k] = std::clamp (log ? p[k] * std::exp (w[k] * schritt * nv (zufall)) : p[k] + w[k] * schritt * nv (zufall), lo[k], hi[k]); }
        const double e = messe (p, false); if (e < best) { best = e; a = p; ++glueck; } if (l % 50 == 49) { schritt = std::clamp (schritt * (glueck > 8 ? 1.4 : glueck < 4 ? 0.75 : 1), 0.08, 2.0); glueck = 0; }
    }
    std::printf ("Erkennung %d, Stufen %d, Hoerpunkt %.0f: Fehler %.4f\n  ", erk, stufen, hoer, best); for (double q : a) std::printf (" %.4g", q); std::printf ("\n"); messe (a, true);
}
