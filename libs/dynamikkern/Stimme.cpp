#include "Stimme.h"
namespace Dyn
{
double silbenZiel (double L, double U, double anteil, double ausdruck) noexcept
{
    if (L < U - 20 || L < -65) return 0; const double d = L - U, frei = ausdruck * 6; const double zuViel = d > frei ? d - frei : d < -frei ? d + frei : 0; return std::clamp (-anteil * zuViel, -6.0, 6.0);
}
void Stimme::bereite (double r, int n) { fs = r; regelung.assign ((size_t) n, 0.0); tief.assign ((size_t) n, 0.0); cL = 1 - std::exp (-1 / (0.05 * r)); cU = 1 - std::exp (-1 / (1.2 * r)); cG = 1 - std::exp (-1 / (0.03 * r)); hp = Biquad::baue (Biquad::hochpass, r, 250, 0.707); neu = true; mk.bereite (r); st.bereite (r); still(); }
void Stimme::still() { for (auto& a : zA) for (auto& b : a) b = {}; for (auto& a : zH) for (auto& b : a) b = {}; for (auto& b : zR) b = {}; eL = eU = g = gP = schnell = rest = langsam = frueher = 0; seit = 1 << 28; drueber = kennt = false; offen = false; mk.frisch = st.frisch = true; }
void Stimme::setze (const ModulWerte& m)
{
    const double hz = m.z[zPlosivHz] > 0 ? m.z[zPlosivHz] : fuehrung.grundton > 60 ? std::clamp (fuehrung.grundton * 0.9, 70.0, 200.0) : 110; if (! neu && m == w && std::abs (hz - hzJetzt) < 0.5) return;
    w = m; neu = false; if (hz != hzJetzt) { hzJetzt = hz; lp = Biquad::baue (Biquad::tiefpass, fs, hz, 0.707); weg = Biquad::baue (Biquad::hochpass, fs, hz, 0.707); }
}
void Stimme::rechne (double* const* A, double* const* H, int n, bool getrennt, double staerke, const double* anteil, int voraus) noexcept
{
    st.setze (staerke * w.f[rStaerke] * 0.01); mk.setze (faktor (w.f[rMakeup])); const double silben = w.f[sSilben] * 0.01, ausdruck = w.f[sBewegung] * 0.01, plo = vorschau ? 0 : w.f[sPlosive] * 0.01;
    double tiefste = 0, tiefP = 0; const bool lernt = fuehrung.gilt && fuehrung.kurve != nullptr && fuehrung.kurveN > 1; const double cS = 1 - std::exp (-1 / (0.003 * fs)), cR = 1 - std::exp (-1 / (0.04 * fs)), cW = 1 - std::exp (-1 / (0.2 * fs)), cF = 1 - std::exp (-1 / (0.02 * fs)), cAn = 1 - std::exp (-1 / (0.001 * fs));
    if (silben == 0 && plo == 0 && g == 0 && gP == 0 && mk.steht() && mk.ist == 1) { std::fill (regelung.begin(), regelung.begin() + n, 0.0); std::fill (tief.begin(), tief.begin() + n, 0.0); gr = 0; plosiv = 0; return; }
    for (int i = 0; i < n; ++i)
    {
        const double s = st.schritt() * anteil[i], mq = mk.schritt(), ms = mq == 1 ? 1.0 : 1 + (mq - 1) * anteil[i], a = A[0][i], b = A[1][i], e = std::max (a * a, b * b); eL += cL * (e - eL); const double L = 0.5 * inDb (std::sqrt (std::max (eL, 1e-20))) * 2;
        double ziel = g;
        if (lernt) { const double o = std::clamp (fuehrung.pos + i * fuehrung.jeSample, 0.0, fuehrung.kurveN - 1.001); const int k = (int) o; ziel = fuehrung.kurve[k] + (fuehrung.kurve[k + 1] - fuehrung.kurve[k]) * (o - k); }
        else if (! fuehrung.laut) { if (L > -65) { if (! offen) { eU = L; offen = true; } if (L > eU - 20) eU += cU * (L - eU); else eU += cU * 0.2 * (L - eU); } ziel = silbenZiel (L, offen ? eU : L, silben, ausdruck); }
        g += (lernt ? 5 * cG : cG) * (ziel - g); if (std::abs (g) < 1e-5 && ziel == 0) g = 0;
        // P and B: a sudden push in the lows that the rest of the voice does not follow
        double t = 0;
        if (plo > 0 || gP != 0)
        {
            const double m = (a + b) * 0.5, tl = lp (m, zR[0]), rl = hp (m, zR[1]); const double et = tl * tl, er = rl * rl; schnell += (et > schnell ? cS : cR * 0.5) * (et - schnell); rest += cF * (er - rest);
            const double T = 0.5 * std::log (std::max (schnell, 1e-20)) / nep, R = 0.5 * std::log (std::max (rest, 1e-20)) / nep, W = 0.5 * std::log (std::max (langsam, 1e-20)) / nep; const double ruhe = std::max ({ W, R - 6, -70.0 });
            const bool ueber = T > -50 && T > W + 10 && T > R + 3 && plo > 0; if (! kennt) { langsam = std::max (langsam, schnell); kennt = T > -50 && ! ueber; } else if (ueber && ! drueber && seit > (int) (0.12 * fs)) seit = 0;      // only the edge starts a catch, a low voice that stays does not
            drueber = ueber; if (seit < (1 << 28)) ++seit;
            const bool an = seit < (int) (0.12 * fs) + voraus; if (! an || T < W + 10) langsam += cW * (et - langsam);
            if (an) { t = -plo * std::clamp (T - ruhe, 0.0, 24.0); if (voraus > 0) t = std::min (t, gP); } gP += (t < gP ? cAn : cR) * (t - gP); if (std::abs (gP) < 1e-4 && t == 0) gP = 0;
        }
        const double G = std::clamp (g * s, -12.0, 12.0), P = gP * std::min (s, 2.0); regelung[(size_t) i] = G; tief[(size_t) i] = P; tiefste = std::abs (G) > std::abs (tiefste) ? G : tiefste; tiefP = std::min (tiefP, P);
        const double fg = G == 0 && ms == 1 ? 1.0 : faktor (G) * ms, fp = P == 0 ? 0.0 : faktor (P) - 1;
        for (int c = 0; c < 2; ++c)
        {
            if (getrennt) { double& x = A[c][i]; const double l = plo > 0 || P != 0 ? weg (x, zA[c][0]) : x; if (fp != 0) x += fp * (x - l); if (fg != 1) x *= fg; }
            double& y = H[c][i]; const double l = plo > 0 || P != 0 ? weg (y, zH[c][0]) : y; if (fp != 0) y += fp * (y - l); if (fg != 1) y *= fg;
        }
    }
    gr.store ((float) tiefste, std::memory_order_relaxed); plosiv.store ((float) tiefP, std::memory_order_relaxed);
}
}
