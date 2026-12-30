#include "dynamikkern/Kette.h"
#include "dynamikkern/Karte.h"
#include "messkern/Pruefstand.h"
#include <cstdio>
#include <cstring>
#include <functional>
#include <set>
#include <string>

using namespace Dyn;
static int fehler = 0, anzahl = 0;
static void pruefe (bool gut, const std::string& was) { ++anzahl; if (! gut) ++fehler; std::printf ("%s %s\n", gut ? "ok    " : "FEHLER", was.c_str()); }
static std::string z (const char* f, double a = 0, double b = 0, double c = 0) { char t[300]; std::snprintf (t, sizeof t, f, a, b, c); return t; }

struct G : Pruefstand::Geraet
{
    KettenWerte w; int stufen = 0; double vorausMs = 0; std::unique_ptr<Kette> k; Takt takt; int lat = 0; std::vector<double> sc; bool mitSc = false; std::int64_t zeit = 0;
    std::function<void (std::int64_t, KettenWerte&)> automation;
    G() { w.m[0].f[rErkennung] = 1; }
    ModulWerte& m (int i = 0) { return w.m[(size_t) i]; }
    void start (double rate, int) override
    {
        k = std::make_unique<Kette>(); Kette::Bau b; b.voraus = (int) std::lround (vorausMs * rate / 1000); b.stufen = stufen; b.latenz = b.voraus + Kette::feinLatenz (stufen); lat = b.latenz;
        k->bereite (rate, b); zeit = 0; takt.ppqJeSample = takt.tempo / 60 / rate;
    }
    void rechne (double* l, double* r, int n) override
    {
        for (int i = 0; i < n;)
        {
            const int s = std::min (stueck, n - i); double a[2][stueck] {}; const double* p[4] { a[0], a[0], a[1], a[1] };
            if (mitSc) for (int j = 0; j < s; ++j) { const auto x = (size_t) (zeit + j); a[0][j] = x < sc.size() ? sc[x] : 0; }
            if (automation) automation (zeit, w);
            takt.ppq = (double) zeit * takt.ppqJeSample; k->rechne (l + i, r + i, s, w, p, takt); i += s; zeit += s;
        }
    }
    int latenz() const override { return lat; }
};
static double soll (double x, double T, double R, double W) { const double u = x - T, k = 1 - 1 / R; if (2 * u <= -W) return x; if (2 * u >= W) return x - k * u; return x - k * (u + W / 2) * (u + W / 2) / (2 * W); }

int main()
{
    const double fs = 48000;
    {   // scales: there and back, text and typing
        double schlimm = 0; int tippen = 0, faelle = 0;
        const auto teste = [&] (const Skala& s) { for (int i = 0; i <= 200; ++i) { const double n = i / 200.0, v = s.wert (n), v2 = s.wert (s.norm (v)); schlimm = std::max (schlimm, std::abs (v - v2) / std::max (1.0, std::abs (v))); if (i % 20 == 0 && s.form != Skala::wahl && s.form != Skala::ratio) { double q = 0; ++faelle; if (s.lies (s.text (v), q) && std::abs (q - v) <= 0.06 * std::max (1.0, std::abs (v))) ++tippen; else if (faelle - tippen < 6) std::printf ("   %s: %g -> %s -> %g\n", s.name, v, s.text (v).c_str(), q); } } };
        for (int i = rMix; i < rPunch; ++i) teste (festeSkala (artKompressor, i)); for (int i = 0; i < zEnde; ++i) teste (zusatzSkala (i)); for (int i = 0; i < globale; ++i) if (globalBenutzt (i)) teste (globalSkala (i));
        pruefe (schlimm < 1e-9, z ("Skalen hin und zurueck, groesster Fehler %.2g", schlimm)); pruefe (tippen == faelle, z ("Angezeigter Text laesst sich wieder eintippen: %.0f von %.0f", tippen, faelle));
        const auto t = [&] (const Skala& s, const char* x, double soll) { double v = -999; s.lies (x, v); pruefe (std::abs (v - soll) < 1e-3 * std::max (1.0, std::abs (soll)), std::string ("getippt ") + x + z (" = %g", v)); };
        t (festeSkala (1, rLow), "1k", 1000); t (festeSkala (1, rLow), "A4", 440); t (festeSkala (1, rAttack), "1,5s", 1500); t (festeSkala (1, rMakeup), "2x", 6.0206); t (festeSkala (1, rRatio), "4:1", 0.75); t (festeSkala (1, rRatio), "-1:1", 2); t (festeSkala (1, rRatio), "inf", 1); t (festeSkala (1, rMix), "50 %", 50); t (festeSkala (1, rVerhalten), "opto", vOpto);
        pruefe (festeSkala (1, rVerhalten).wert (festeSkala (1, rVerhalten).norm (vBus)) == (double) vBus, "Auswahl bleibt nach Erweiterung am selben Platz (64 Plaetze)");
    }
    {   // neutral
        G g; g.m().f[rErkennung] = 0; for (int i = 1; i < 4; ++i) g.m (i) = ModulWerte (artKompressor);
        pruefe (Pruefstand::ungleicheBits (g, fs) == 0, "neutral: vier leere Module, Bit fuer Bit gleich");
        g.vorausMs = 5; pruefe (Pruefstand::ungleicheBits (g, fs) == 0, "neutral mit 5 ms Vorausschau"); g.stufen = 2; pruefe (Pruefstand::ungleicheBits (g, fs) == 0, "neutral mit 4-fach Oversampling und Vorausschau");
        g.stufen = 5; pruefe (Pruefstand::ungleicheBits (g, fs) == 0, "neutral mit 32-fach"); g.stufen = 0; g.vorausMs = 0;
        g.m().f[rThreshold] = -2; g.m().f[rRatio] = 0.75; g.m().f[rKnee] = 0; g.m().f[rMix] = 50; g.m().f[rWirk] = 5; pruefe (Pruefstand::ungleicheBits (g, fs) == 0, "Mix 50 %, Mitte und Seite, Pegel unter der Schwelle: Bit fuer Bit gleich");
        g.m().f[rVerhalten] = vRoehre; pruefe (Pruefstand::ungleicheBits (g, fs) == 0, "Verhalten Roehre unter der Schwelle: Bit fuer Bit gleich");
    }
    {   // static curve
        double schlimm = 0; int n = 0;
        for (double R : { 1.5, 2.0, 4.0, 10.0, 1e9, -10.0, -1.0, -0.3 }) for (double W : { 0.0, 6.0, 24.0, 72.0 })
        {
            G g; g.m().f[rErkennung] = 1; g.m().f[rThreshold] = -30; g.m().f[rRatio] = 1 - 1 / R; g.m().f[rKnee] = W; g.m().f[rAttack] = 0.1; g.m().f[rRelease] = 1; g.m().f[rReichweite] = 200;
            for (double x = -80; x <= 0; x += 4) { const auto k = Pruefstand::regelkurve (g, Pruefstand::Signal (2400, x), fs); schlimm = std::max (schlimm, std::abs (k.back() + x - soll (x, -30, R, W))); ++n; }
        }
        pruefe (schlimm < 0.05, z ("Kennlinie, 8 Ratios mal 4 Knees, %.0f Punkte: groesster Fehler %.4f dB", n, schlimm));
        G g; g.m().f[rErkennung] = 2; g.m().f[rThreshold] = -33.0103; g.m().f[rRatio] = 0.75; g.m().f[rKnee] = 12; schlimm = 0;
        for (auto p : Pruefstand::kennlinie (g, fs, -60, 0, 5)) schlimm = std::max (schlimm, std::abs (p.aus - soll (p.ein, -30, 4, 12)));
        pruefe (schlimm < 0.05, z ("Kennlinie mit Sinus und RMS: groesster Fehler %.4f dB", schlimm));
        for (double h : { 50.0, 100.0 }) { G q; q.m().f[rHoerpunkt] = h; q.m().f[rThreshold] = -30; q.m().f[rRatio] = 0.75; q.m().f[rKnee] = 12; q.m().f[rAttack] = 1; q.m().f[rRelease] = 20; schlimm = 0; for (double x = -60; x <= 0; x += 3) { const auto k = Pruefstand::regelkurve (q, Pruefstand::Signal (48000, x), fs); schlimm = std::max (schlimm, std::abs (k.back() + x - soll (x, -30, 4, 12))); } pruefe (schlimm < 0.05, z ("Kennlinie mit Hoerpunkt %.0f %% dahinter: groesster Fehler %.4f dB", h, schlimm)); }
        for (int form : { 2, 3 }) { G q; q.m().f[rVerhalten] = vEigen; q.m().z[zKneeForm] = form; q.m().f[rThreshold] = -30; q.m().f[rRatio] = 0.75; q.m().f[rKnee] = 20; q.m().f[rAttack] = 0; const auto k = Pruefstand::regelkurve (q, Pruefstand::Signal (100, 0), fs), u = Pruefstand::regelkurve (q, Pruefstand::Signal (100, form == 2 ? -41 : -46), fs); pruefe (std::abs (k.back() + 22.5) < 0.01 && u.back() == 0, z ("Knee-Form %.0f: darueber genau, darunter nichts (%.3f dB)", form, k.back())); }
    }
    {   // times
        double sa = 0, sr = 0; int n = 0;
        for (double r : { 44100.0, 96000.0, 192000.0, 768000.0 }) for (double a : { 0.05, 0.5, 5.0, 50.0 }) for (double e : { 5.0, 50.0, 300.0 })
        {
            if (r > 100000 && (a > 5 || e > 50)) continue;
            G g; g.m().f[rThreshold] = -30; g.m().f[rRatio] = 0.75; g.m().f[rKnee] = 0; g.m().f[rAttack] = a; g.m().f[rRelease] = e;
            const auto t = Pruefstand::sprung (g, r, -60, -10, std::max (a, e) * 0.006 + 0.01); const double einSample = 1000 / r;
            sa = std::max (sa, std::max (0.0, std::abs (t.attack90 - a) - einSample) / a); sr = std::max (sr, std::max (0.0, std::abs (t.release90 - e) - einSample) / e); ++n;
        }
        pruefe (sa < 0.05 && sr < 0.05, z ("Attack und Release bei 44,1 bis 768 kHz, %.0f Faelle: Abweichung %.2f %% und %.2f %%", n, sa * 100, sr * 100));
        for (int form : { 1, 2, 3 }) { G g; g.m().f[rVerhalten] = vEigen; g.m().z[zAttackForm] = g.m().z[zReleaseForm] = form; g.m().f[rThreshold] = -22; g.m().f[rRatio] = 1; g.m().f[rKnee] = 0; g.m().f[rAttack] = 20; g.m().f[rRelease] = 200; const auto t = Pruefstand::sprung (g, fs, -60, -12, 1.5); pruefe (std::abs (t.attack90 - 20) < 1 && std::abs (t.release90 - 200) < 10, z ("Zeitform %.0f: 20 und 200 ms eingestellt, gemessen %.2f und %.1f ms", form, t.attack90, t.release90)); }
        G g; g.m().f[rThreshold] = -30; g.m().f[rRatio] = 0.75; g.m().f[rKnee] = 0; g.m().f[rAttack] = 1; g.m().f[rRelease] = 50; g.m().f[rHold] = 100; auto t = Pruefstand::sprung (g, fs, -60, -10, 0.8); pruefe (std::abs (t.release90 - 150) < 3, z ("Hold 100 ms plus Release 50 ms: gemessen %.1f ms", t.release90));
        g.m().f[rHold] = 0; g.m().f[rHoerpunkt] = 100; g.m().f[rAttack] = 20; t = Pruefstand::sprung (g, fs, -60, -10, 0.8); pruefe (std::abs (t.attack90 - 20) < 5, z ("Attack mit Hoerpunkt dahinter: 20 ms eingestellt, gemessen %.1f ms", t.attack90));
        G n1; n1.takt.tempo = 120; n1.m().f[rThreshold] = -30; n1.m().f[rRatio] = 0.75; n1.m().f[rKnee] = 0; n1.m().f[rAttack] = 1; n1.m().z[zReleaseNote] = 7; t = Pruefstand::sprung (n1, fs, -60, -10, 1.5); pruefe (std::abs (t.release90 - 250) < 8, z ("Release als Achtel bei 120 BPM: gemessen %.1f ms", t.release90));
    }
    {   // memory: short peak leaves quickly, long loudness slowly
        const auto zeit = [&] (double laut) { G g; g.m().f[rVerhalten] = vOpto; g.m().f[rHoerpunkt] = 0; g.m().f[rThreshold] = -30; g.m().f[rRatio] = 0.75; g.m().f[rAttack] = 1; g.m().f[rRelease] = 60; const int a = (int) (0.2 * fs), l = (int) (laut * fs), e = (int) (6 * fs); Pruefstand::Signal h ((size_t) (a + l + e), -70); std::fill (h.begin() + a, h.begin() + a + l, -8); const auto k = Pruefstand::regelkurve (g, h, fs); const double tief = k[(size_t) (a + l - 1)]; for (int i = a + l; i < a + l + e; ++i) if (k[(size_t) i] > tief * 0.1) return (i - a - l) * 1000 / fs; return 6000.0; };
        const double kurz = zeit (0.01), lang = zeit (5); pruefe (lang > 4 * kurz, z ("Gedaechtnis: Release nach 10 ms Spitze %.0f ms, nach 5 s Lautstaerke %.0f ms", kurz, lang));
    }
    {   // lookahead
        G g; g.vorausMs = 5; g.m().f[rThreshold] = -30; g.m().f[rRatio] = 1; g.m().f[rKnee] = 0; g.m().f[rAttack] = 2; g.m().f[rRelease] = 50; pruefe (Pruefstand::gemesseneLatenz (g, fs) == g.latenz(), "gemeldete Latenz stimmt mit Vorausschau");
        Pruefstand::Signal h (48000, -60); std::fill (h.begin() + 24000, h.begin() + 28800, -10); const auto k = Pruefstand::regelkurve (g, h, fs); pruefe (k[24000] < -17.9 && k[24000 - 240] > -0.5 && k[28799] < -19.9, z ("Vorausschau: am Beginn der Spitze %.2f dB, 5 ms davor %.2f dB, am Ende %.2f dB", k[24000], k[24000 - 240], k[28799]));
        g.stufen = 3; pruefe (Pruefstand::gemesseneLatenz (g, fs) == g.latenz(), z ("gemeldete Latenz stimmt mit 8-fach: %.0f Samples", g.latenz()));
        G f; f.stufen = 2; f.m().f[rThreshold] = -60; f.m().f[rRatio] = 0.75; f.m().f[rMix] = 50; f.m().f[rAttack] = 50; f.m().f[rRelease] = 2000; double s = 0; const double b = Pruefstand::frequenzgang (f, fs, 1000, -20); for (double hz : { 40.0, 200.0, 5000.0, 12000.0, 18000.0 }) s = std::max (s, std::abs (Pruefstand::frequenzgang (f, fs, hz, -20) - b)); pruefe (s < 0.1, z ("Mix 50 %% mit Oversampling: Klangunterschied hoechstens %.3f dB", s));
    }
    {   // detector behind the gain together with lookahead: the loop must not swing
        double u = 0; for (int v : { (int) vRoehre, (int) vKlassisch, (int) vBus }) { G q; q.vorausMs = 30; q.m().f[rVerhalten] = v; q.m().f[rErkennung] = 1; q.m().f[rThreshold] = -30; q.m().f[rRatio] = 0.9; q.m().f[rAttack] = 1; q.m().f[rRelease] = 50; Pruefstand::Signal h2 (96000, -60); std::fill (h2.begin() + 24000, h2.end(), -10); const auto k = Pruefstand::regelkurve (q, h2, fs); double a = 0, b = -100; for (size_t i = 60000; i < k.size(); ++i) { a = std::min (a, k[i]); b = std::max (b, k[i]); } u = std::max (u, b - a); }
        pruefe (u < 0.05, z ("Hoerpunkt dahinter mit 30 ms Vorausschau schwingt nicht: %.4f dB", u));
        G t; t.m().f[rThreshold] = -30; t.m().f[rRatio] = 0.75; t.m().f[rWirk] = 4; bool getan = false; t.automation = [&] (std::int64_t s, KettenWerte& w) { if (s >= 24000 && ! getan) { w.m[0].f[rWirk] = 0; getan = true; } }; const auto k = Pruefstand::regelkurve (t, Pruefstand::Signal (48000, -10), fs); pruefe (std::abs (k.back() + 15) < 0.02, z ("von „nur rechts“ zu Stereo: %.2f dB", k.back()));
    }
    {   // aliasing and bass
        double letzte = 0; for (int st = 0; st <= 5; ++st) { G g; g.stufen = st; g.m().f[rThreshold] = -30; g.m().f[rRatio] = 0.9; g.m().f[rAttack] = 0.05; g.m().f[rRelease] = 5; letzte = Pruefstand::spiegel (g, fs, 5000, -6, 20000); std::printf ("       Spiegel unter 20 kHz bei %d-fach, 5 kHz, Attack 0,05 ms, Release 5 ms: %.1f dB\n", 1 << st, letzte); }
        pruefe (letzte < -100, z ("Spiegelfrequenzen auf hoechster Stufe: %.1f dB", letzte));
        G g; g.m().f[rErkennung] = 0; g.m().f[rThreshold] = -30; g.m().f[rRatio] = 0.75; g.m().f[rAttack] = 2; g.m().f[rRelease] = 30; for (double hz : { 41.0, 82.0 }) { const double k = Pruefstand::klirr (g, fs, hz, -10 + 3.0103), q = probiere (g.m(), hz, 20, 120).klirr; pruefe (std::abs (k - q) < 0.05 * k + 0.01, z ("Bassverzerrung %.0f Hz: angezeigt %.2f %%, gemessen %.2f %%", hz, q, k)); }
        const auto p = probiere (g.m(), 41, 20, 120); std::printf ("       wirksame Zeiten mit RMS 10 ms: Attack %.2f ms, Release %.1f ms\n", p.attack, p.release);
    }
    {   // sidechain, other modules, grid
        G g; g.mitSc = true; g.sc.assign (48000, 0.0); for (int i = 20000; i < 30000; ++i) g.sc[(size_t) i] = (i & 1) ? 0.5 : -0.5; g.m().z[zQuelle] = qSidechain1; g.m().f[rThreshold] = -26.0206; g.m().f[rRatio] = 0.5; g.m().f[rKnee] = 0; g.m().f[rAttack] = 1; g.m().f[rRelease] = 10;
        auto k = Pruefstand::regelkurve (g, Pruefstand::Signal (48000, -12), fs); pruefe (k[19000] == 0 && std::abs (k[29000] + 10) < 0.01 && std::abs (k[40000]) < 0.01, z ("externer Sidechain regelt: davor %.2f, waehrend %.2f, danach %.2f dB", k[19000], k[29000], k[40000]));
        G r; r.m().z[zQuelle] = qRaster; r.m().z[zRaster] = 10; r.m().z[zImpuls] = 50; r.m().f[rThreshold] = -12; r.m().f[rRatio] = 1; r.m().f[rKnee] = 0; r.m().f[rAttack] = 1; r.m().f[rRelease] = 60; r.takt.laeuft = true; k = Pruefstand::regelkurve (r, Pruefstand::Signal (96000, -20), fs); pruefe (k[24000 + 2000] < -11.9 && k[24000 - 100] > -0.3 && k[48000 + 2000] < -11.9, z ("Songraster: auf der Viertel %.2f dB, kurz davor %.2f dB", k[26000], k[23900]));
        G m; std::uint32_t zahl[128] {}; float st[128] {}; m.takt.notenZahl = zahl; m.takt.notenStaerke = st; m.m() = r.m(); m.m().z[zQuelle] = qMidi; m.automation = [&] (std::int64_t t, KettenWerte&) { if (t == 9600) { zahl[36] = 1; st[36] = 1; } }; k = Pruefstand::regelkurve (m, Pruefstand::Signal (24000, -20), fs); pruefe (k[9000] == 0 && k[11000] < -11.9 && k[23000] > -0.1, z ("MIDI-Note loest aus: %.2f dB", k[11000]));
        G a; a.m().f[rThreshold] = -20; a.m().f[rRatio] = 1; a.m().f[rKnee] = 0; a.m().f[rAttack] = 1; a.m (1) = a.m(); a.m (1).f[rThreshold] = -25; k = Pruefstand::regelkurve (a, Pruefstand::Signal (24000, -5), fs); pruefe (std::abs (k.back() + 20) < 0.02, z ("zwei in Reihe: zusammen %.2f dB, soll -20", k.back()));
        a.m (1).z[zWeg] = 1; a.w.weg[0] = 0; a.m (1).f[rThreshold] = -20; k = Pruefstand::regelkurve (a, Pruefstand::Signal (24000, -5), fs); pruefe (std::abs (k.back() + 15 - 6.0206) < 0.02, z ("parallel: zwei gleiche Wege sind 6 dB lauter (%.2f dB)", k.back()));
    }
    {   // stereo
        const auto spiele = [&] (G& g, double l, double r, double* aus) { g.start (fs, 512); std::vector<double> a (24000), b (24000); for (size_t i = 0; i < a.size(); ++i) { const double s = i & 1 ? 1 : -1; a[i] = s * l; b[i] = s * r; } g.rechne (a.data(), b.data(), 24000); aus[0] = inDb (a.back()  < 0 ? -a.back() : a.back()) - inDb (l); aus[1] = inDb (std::abs (b.back())) - inDb (r); };
        G g; g.m().f[rThreshold] = -20; g.m().f[rRatio] = 1; g.m().f[rKnee] = 0; g.m().f[rAttack] = 1; double e[2]; spiele (g, 1, 0.1778, e); pruefe (std::abs (e[0] + 20) < 0.02 && std::abs (e[1] + 20) < 0.02, z ("Kopplung 100 %%: links %.2f, rechts %.2f dB", e[0], e[1]));
        g.m().f[rKopplung] = 0; spiele (g, 1, 0.1778, e); pruefe (std::abs (e[0] + 20) < 0.02 && std::abs (e[1] + 5) < 0.02, z ("Kopplung 0 %%: links %.2f, rechts %.2f dB", e[0], e[1]));
        g.m().z[zKreuz] = 100; spiele (g, 1, 0.1778, e); pruefe (std::abs (e[0] + 5) < 0.02 && std::abs (e[1] + 20) < 0.02, z ("ueber Kreuz: links %.2f, rechts %.2f dB", e[0], e[1])); g.m().z[zKreuz] = 0;
        g.m().f[rWirk] = 1; spiele (g, 0.5, 0.5, e); pruefe (std::abs (e[0] + 13.979) < 0.02 && std::abs (e[1] + 13.979) < 0.02, z ("nur Mitte: Mono wird um %.2f dB leiser", e[0]));
    }
    {   // no clicks: every switch, measured as the largest jump of the gain on a steady signal
        struct Fall { const char* name; std::function<void (KettenWerte&)> tu; }; const Fall f[] {
            { "Modul aus", [] (KettenWerte& w) { w.m[0].f[rAn] = 0; } }, { "Reihenfolge", [] (KettenWerte& w) { std::swap (w.ordnung[0], w.ordnung[1]); } }, { "Bypass", [] (KettenWerte& w) { w.g[gBypass] = 1; } }, { "Verhalten", [] (KettenWerte& w) { w.m[0].f[rVerhalten] = vBus; } },
            { "Threshold", [] (KettenWerte& w) { w.m[0].f[rThreshold] = -5; } }, { "Mix", [] (KettenWerte& w) { w.m[0].f[rMix] = 0; } }, { "Makeup", [] (KettenWerte& w) { w.m[0].f[rMakeup] = 10; } }, { "Parallelweg", [] (KettenWerte& w) { w.m[0].z[zWeg] = 1; } }, { "Wirkbereich", [] (KettenWerte& w) { w.m[0].f[rWirk] = 5; } }, { "Staerke gesamt", [] (KettenWerte& w) { w.g[gStaerke] = 0; } }, { "Eingang", [] (KettenWerte& w) { w.g[gEin] = -10; } } };
        for (const auto& c : f)
        {
            G g; g.m().f[rErkennung] = 2; g.m().f[rThreshold] = -30; g.m().f[rRatio] = 0.75; g.m().f[rAttack] = 10; g.m (1) = ModulWerte (artKompressor); g.m (1).f[rThreshold] = -30; g.m (1).f[rRatio] = 0.5; bool getan = false; g.automation = [&] (std::int64_t t, KettenWerte& w) { if (t >= 24000 && ! getan) { c.tu (w); getan = true; } };
            const auto k = Pruefstand::regelkurve (g, Pruefstand::Signal (48000, -10), fs); double s = 0; for (size_t i = 23990; i < k.size(); ++i) s = std::max (s, std::abs (std::pow (10, k[i] / 20) - std::pow (10, k[i - 1] / 20))); pruefe (s < 0.006, std::string ("klickfrei: ") + c.name + z (", groesster Schritt %.5f", s));
        }
    }
    {   // equal loudness
        G g; g.m().f[rErkennung] = 2; g.m().f[rThreshold] = -30; g.m().f[rRatio] = 0.75; g.start (fs, 512); auto x = Pruefstand::rauschen (-10, 480000); for (size_t i = 0; i < x.size(); ++i) x[i] *= 0.3 + 0.7 * std::abs (std::sin ((double) i / 9000)); auto o = x, r = x; g.k->misst = 0; g.k->lautMessen = true; g.rechne (x.data(), r.data(), (int) x.size()); const double u = g.k->lautGesamt.unterschied(), mu = g.k->lautModul.unterschied();
        LautPaar p; p.bereite (fs); for (size_t i = 0; i < x.size(); ++i) p.rechne (o[i], o[i], x[i] * faktor (-u), x[i] * faktor (-u)); pruefe (std::abs (p.unterschied()) < 0.2 && std::abs (u - mu) < 0.05, z ("gleich laut: Rest %.3f LU, Modul %.2f, gesamt %.2f dB", p.unterschied(), mu, u));
    }
    {   // result does not depend on the block size; no invalid numbers with wild values
        G g; g.m().f[rVerhalten] = vStimme; g.m().f[rThreshold] = -40; g.m().f[rRatio] = 0.8; g.vorausMs = 3; g.stufen = 1; const auto x = Pruefstand::rauschen (-6, 60000); const auto a = Pruefstand::spiele (g, x, fs, 1024), b = Pruefstand::spiele (g, x, fs, 37); double s = 0; for (size_t i = 0; i < a.size(); ++i) s = std::max (s, std::abs (a[i] - b[i])); pruefe (s == 0, z ("Blockgroesse 1024 und 37: Unterschied %.3g", s));
        std::uint32_t q = 7; const auto zuf = [&] { q ^= q << 13; q ^= q >> 17; q ^= q << 5; return q / 4294967296.0; }; bool gut = true; double hoechst = 0; int laeufe = 0;
        for (int t = 0; t < 400; ++t)
        {
            G w; w.stufen = (int) (zuf() * 3); w.vorausMs = zuf() < 0.5 ? 0 : zuf() * 20; w.takt.laeuft = true;
            for (int i = 0; i < 4; ++i) { w.m (i) = ModulWerte (artKompressor); for (int k = rMix; k < rPunch; ++k) w.m (i).f[(size_t) k] = festeSkala (1, k).wert (festeSkala (1, k).form == Skala::wahl ? zuf() * 0.2 : zuf()); w.m (i).f[rVerhalten] = (int) (zuf() * (int) vAnzahl); w.m (i).f[rMakeup] = 0; for (int k = 0; k < zEnde; ++k) if (zuf() < 0.4) w.m (i).z[(size_t) k] = zusatzSkala (k).form == Skala::wahl ? (int) (zuf() * zusatzSkala (k).anzahl()) : zusatzSkala (k).wert (zuf()); w.m (i).z[zMakeupSeite] = 0; }
            const auto y = Pruefstand::spiele (w, Pruefstand::rauschen (-3, 8000, (std::uint32_t) t + 1), fs, 500); for (double v : y) { if (! std::isfinite (v)) gut = false; hoechst = std::max (hoechst, std::abs (v)); } ++laeufe;
        }
        pruefe (gut && hoechst < 1000, z ("%.0f zufaellige Einstellungen mit je 4 Modulen: keine ungueltigen Werte, hoechstens %.1f", laeufe, hoechst));
    }
    {   // calculation time
        for (int v : { (int) vSauber, (int) vStimme, (int) vRoehre }) { G g; g.m().f[rErkennung] = 0; g.m().f[rVerhalten] = v; g.m().f[rThreshold] = -40; g.m().f[rRatio] = 0.75; std::printf ("       Rechenzeit Verhalten %d: %.3f %% eines Kerns\n", v, Pruefstand::rechenzeit (g, fs)); }
        G g; g.m().f[rErkennung] = 0; std::printf ("       Rechenzeit leeres Modul: %.3f %%\n", Pruefstand::rechenzeit (g, fs)); g.w.m[0] = ModulWerte(); std::printf ("       Rechenzeit ohne Modul: %.3f %%\n", Pruefstand::rechenzeit (g, fs));
        G h; h.m().f[rThreshold] = -40; h.m().f[rRatio] = 0.75; for (int s : { 1, 2, 5 }) { h.stufen = s; std::printf ("       Rechenzeit %d-fach: %.3f %%\n", 1 << s, Pruefstand::rechenzeit (h, fs, 5)); }
    }
    {   // ---- the map: notes, attacks, vibrato, packing
        const double r = 44100; const int n = (int) (r * 12); std::vector<double> x ((size_t) n); double ph = 0; std::vector<int> schlag;
        for (int i = 0; i < n; ++i) { const double t = i / r; double v = 0; if (t < 4) { const double q = std::fmod (t, 0.5); if (q < 1 / r) schlag.push_back ((int) (t * 1000)); v = 0.5 * std::exp (-q * 14) * std::sin (2 * std::numbers::pi * 60 * t); } else if (t < 8) { ph += 2 * std::numbers::pi * 220 / r; v = 0.2 * std::sin (ph); } else { ph += 2 * std::numbers::pi * 330 * std::exp2 (40 * std::sin (2 * std::numbers::pi * 5.5 * t) / 1200) / r; v = 0.2 * (1 + 0.3 * std::sin (2 * std::numbers::pi * 5.5 * t)) * std::sin (ph); } x[(size_t) i] = v; }
        auto s = std::make_unique<Schreiber>(); s->bereite (r); s->sorge (0); for (int i = 0; i + 64 <= n; i += 64) s->rechne (x.data() + i, x.data() + i, 64, i); Karte k; double u = 0; pruefe (s->uebertrage (k, &u) && k.ms > 11900 && k.anteil() > 0.999, "Karte: jede Millisekunde gehoert"); const auto a = analysiere (k);
        double hz = 0; int z2 = 0; for (int i = 220; i < 390; ++i) { hz += k.ton[(size_t) i] * 0.1; ++z2; } hz /= z2; pruefe (std::abs (hz - 220) < 0.5, z ("Tonhoehe 220 Hz gelesen als %.2f", hz)); pruefe (std::abs (a.tiefsterTon - 60) < 2, z ("tiefster Ton 60 Hz gelesen als %.1f", a.tiefsterTon));
        int getroffen = 0; for (int q : schlag) for (auto& g : a.anschlaege) if (std::abs (g.ms - q) <= 3) { ++getroffen; break; } pruefe (getroffen >= (int) schlag.size() - 1 && a.anschlaege.size() <= schlag.size() + 3, z ("Anschlaege: %.0f von %.0f gefunden", getroffen, (double) schlag.size()));
        double vibDa = 0, vibFalsch = 0; for (auto& v : a.vibrato) (v.von >= 7.6 ? vibDa : vibFalsch) += v.bis - v.von; pruefe (vibDa > 3 && vibFalsch == 0, z ("Vibrato erkannt: %.1f s, falsch: %.1f s", vibDa, vibFalsch));
        double e = 0; int ez = 0; for (int i = 4200; i < 7800; ++i) { double q = 0; for (int b = 0; b < kBaender; ++b) { const auto v = k.band[(size_t) (i / kSchritt * kBaender + b)]; if (v) q += std::pow (10.0, (v * 0.5 - 128) / 10); } e += 10 * std::log10 (q); ++ez; } pruefe (std::abs (e / ez - (20 * std::log10 (0.2) - 3.01)) < 0.3, z ("Summe der 24 Bereiche gleich Pegel: %.2f dB", e / ez));
        const auto pk = packe (k); Karte k2; bool gut = entpacke (pk.data(), pk.size(), k2) && k2.ms == k.ms; double d = 0; if (gut) for (int i = 0; i < k.ms; ++i) if (k.pegel (i) > -90) d = std::max (d, std::abs (k2.pegel (i) - k.pegel (i))); pruefe (gut && d <= 0.051, z ("gepackt und zurueck: hoechstens %.3f dB daneben", d)); int kaputt = 0; for (size_t q = 0; q < pk.size(); q += pk.size() / 37 + 1) { Karte k3; entpacke (pk.data(), q, k3); ++kaputt; } pruefe (kaputt > 30, "abgeschnittene Karten: kein Absturz");
        // vibrato and constant compression in a real run
        const auto lauf = [&] (int zusatz, double wert, bool fuehren, double von, double bis) { KettenWerte w; auto& m = w.m[0]; m.f[rThreshold] = -30; m.f[rRatio] = 0.75; m.f[rAttack] = 10; m.f[rRelease] = 80; if (zusatz >= 0) m.z[(size_t) zusatz] = wert; auto kt = std::make_unique<Kette>(); kt->bereite (r, {}); Gelerntes gl; gl.ms = k.ms; gl.ton = k.ton; gl.vibrato.assign ((size_t) (k.ms / 100 + 1), 0); for (auto& v : a.vibrato) for (int i = (int) (v.von * 10); i < (int) (v.bis * 10); ++i) gl.vibrato[(size_t) i] = 1; double lo = 0, hi = -100, l[2][64]; Takt t; for (int i = 0; i + 64 <= n; i += 64) { for (int j = 0; j < 64; ++j) l[0][j] = l[1][j] = x[(size_t) (i + j)]; kt->fuehre (fuehren ? &gl : nullptr, i * 1000 / r, 1000 / r, true, 0); kt->rechne (l[0], l[1], 64, w, nullptr, t); const double g = kt->grGesamt.load(), sek = i / r; if (sek > von && sek < bis) { lo = std::min (lo, g); hi = std::max (hi, g); } } return std::pair { lo, hi }; };
        const auto v0 = lauf (zVibrato, 0, true, 9, 11.5), v1 = lauf (zVibrato, 100, true, 9, 11.5); pruefe (v0.second - v0.first > 2 && v1.second - v1.first < 0.4 * (v0.second - v0.first), z ("Vibrato schuetzen: Regelung bewegt sich %.2f statt %.2f dB", v1.second - v1.first, v0.second - v0.first));
    }
    {   // ---- hold in pauses, same amount of compression at any level
        const double r = 48000; const auto lauf = [&] (int zusatz, double wert, double laut, double leise, double misst) { KettenWerte w; auto& m = w.m[0]; m.f[rThreshold] = -24; m.f[rRatio] = 0.75; m.f[rAttack] = 5; m.f[rRelease] = 100; m.z[(size_t) zusatz] = wert; auto kt = std::make_unique<Kette>(); kt->bereite (r, {}); double l[2][64], g = 0; Takt t; for (int i = 0; i < (int) (r * 16); i += 64) { const double pegel = i < r * 15 ? laut : leise; for (int j = 0; j < 64; ++j) l[0][j] = l[1][j] = pegel * std::sin ((i + j) * 0.05); kt->rechne (l[0], l[1], 64, w, nullptr, t); if (i / r < misst) g = kt->grGesamt.load(); } return g; };
        const double vor = lauf (zPause, -60, 0.5, 1e-5, 14.9), nach = lauf (zPause, -60, 0.5, 1e-5, 15.9), ohne = lauf (zPause, -101, 0.5, 1e-5, 15.9); pruefe (vor < -8 && nach < vor + 4 && nach < -3 && ohne > -0.1, z ("Halten in Pausen: %.1f dB bleiben stehen, ohne %.1f", nach, ohne));
        const double a = lauf (zGleich, 100, 0.5, 0.5, 14.9), b = lauf (zGleich, 100, 0.125, 0.125, 14.9); pruefe (std::abs (a - b) < 0.2 && a < -1, z ("Gleich viel Kompression: %.2f dB laut, %.2f dB zwoelf dB leiser", a, b));
    }
    {   // ---- voice module: untouched, syllables, plosives, breaths
        const double r = 44100; const int n = (int) (r * 8); std::vector<double> x ((size_t) n), y; const auto lauf = [&] (std::vector<double>& io, const std::function<void (KettenWerte&)>& wahl, const Gelerntes* gl, double* gr = nullptr, double von = 0, double bis = 0) { KettenWerte w; w.m[0] = ModulWerte (artStimme); wahl (w); auto kt = std::make_unique<Kette>(); kt->bereite (r, {}); double l[2][64]; Takt t; for (int i = 0; i + 64 <= n; i += 64) { for (int j = 0; j < 64; ++j) l[0][j] = l[1][j] = io[(size_t) (i + j)]; kt->fuehre (gl, i * 1000 / r, 1000 / r, true, 0); kt->rechne (l[0], l[1], 64, w, nullptr, t); for (int j = 0; j < 64; ++j) io[(size_t) (i + j)] = l[0][j]; if (gr && i / r > von && i / r < bis) *gr = std::min (*gr, (double) kt->grGesamt.load()); } };
        const auto db = [&] (const std::vector<double>& v, double von, double bis) { double e = 0; int z2 = 0; for (int i = (int) (von * r); i < (int) (bis * r); ++i) { e += v[(size_t) i] * v[(size_t) i]; ++z2; } return 10 * std::log10 (e / z2); };
        for (int i = 0; i < n; ++i) { const double t = i / r, silbe = (int) (t * 4) % 2 ? 0.25 : 0.08, q = std::fmod (t, 0.25), h = std::min ({ 1.0, q / 0.02, (0.25 - q) / 0.02 }); x[(size_t) i] = silbe * h * (std::sin (2 * std::numbers::pi * 220 * t) + 0.5 * std::sin (2 * std::numbers::pi * 660 * t)); }
        y = x; lauf (y, [] (KettenWerte&) {}, nullptr); bool gleich = true; for (int i = 0; i + 64 <= n - 64; ++i) gleich &= x[(size_t) i] == y[(size_t) i]; pruefe (gleich, "Stimme frisch eingesetzt: Bit fuer Bit gleich");
        const double vorher = db (x, 6.3, 6.45) - db (x, 6.05, 6.2); y = x; lauf (y, [] (KettenWerte& w) { w.m[0].f[sSilben] = 100; w.m[0].f[sBewegung] = 0; }, nullptr); const double live = db (y, 6.3, 6.45) - db (y, 6.05, 6.2);
        auto s = std::make_unique<Schreiber>(); s->bereite (r); s->sorge (0); for (int i = 0; i + 64 <= n; i += 64) s->rechne (x.data() + i, x.data() + i, 64, i); Karte k; s->uebertrage (k, nullptr); ModulWerte sm (artStimme); sm.f[sSilben] = 100; sm.f[sBewegung] = 0; Gelerntes gl; gl.ms = k.ms; gl.passt = true; gl.betrieb = bGelernt; gl.da[0] = true; gl.kurve[0] = silbenKurve (k, sm); y = x; lauf (y, [&] (KettenWerte& w) { w.m[0] = sm; }, &gl); const double gelernt = db (y, 6.3, 6.45) - db (y, 6.05, 6.2);
        pruefe (vorher > 9 && live < vorher - 3 && gelernt < 3, z ("Silben mit 9,9 dB Unterschied: live %.1f, gelernt %.1f dB", live, gelernt));
        // a push at 60 Hz for 60 ms on top of the voice, and a voice that is simply low
        auto p1 = x; for (int i = (int) (4.0 * r); i < (int) (4.06 * r); ++i) { const double t = i / r - 4.0; p1[(size_t) i] += 0.7 * std::sin (std::numbers::pi * t / 0.06) * std::sin (2 * std::numbers::pi * 60 * t); } y = p1; lauf (y, [] (KettenWerte& w) { w.m[0].f[sPlosive] = 100; }, nullptr); const double weg = db (y, 4.01, 4.06) - db (p1, 4.01, 4.06), neben = std::abs (db (y, 5, 7) - db (p1, 5, 7));
        std::vector<double> tief = x; for (int i = 0; i < n; ++i) tief[(size_t) i] = 0.3 * std::sin (2 * std::numbers::pi * 90 * i / r) + x[(size_t) i]; y = tief; lauf (y, [] (KettenWerte& w) { w.m[0].f[sPlosive] = 100; }, nullptr); const double bass = std::abs (db (y, 2, 7) - db (tief, 2, 7)); pruefe (weg < -5 && neben < 0.02 && bass < 0.1, z ("Plosiv %.1f dB weniger, daneben %.3f dB, tiefe Stimme %.3f dB", weg, neben, bass));
        // breath: the compressor stands still
        std::vector<double> b1 ((size_t) n); std::uint32_t zf = 1; for (int i = 0; i < n; ++i) { const double t = i / r; zf ^= zf << 13; zf ^= zf >> 17; zf ^= zf << 5; b1[(size_t) i] = t > 4 && t < 5 ? 0.01 * ((double) zf / 2147483648.0 - 1) : 0.3 * std::sin (2 * std::numbers::pi * 220 * t); } Gelerntes ga; ga.ms = 8000; ga.laute.assign (801, 0); for (int i = 400; i < 500; ++i) ga.laute[(size_t) i] = 1;
        const auto komp = [] (KettenWerte& w, double at) { w.m[0].f[sAtmer] = at; auto& m = w.m[1]; m = ModulWerte (artKompressor); m.f[rThreshold] = -30; m.f[rRatio] = 0.75; m.f[rAttack] = 5; m.f[rRelease] = 80; }; double g1 = 0, g2 = 0; y = b1; lauf (y, [&] (KettenWerte& w) { komp (w, 1); }, &ga, &g1, 4.6, 4.95); y = b1; lauf (y, [&] (KettenWerte& w) { komp (w, 0); }, &ga, &g2, 4.6, 4.95); pruefe (g1 < -8 && g2 > -0.5, z ("Atmer bleiben: Regelung %.1f dB statt %.1f dB", g1, g2));
    }
    {   // ---- colour
        const auto mit = [] (int farbe_, double drive) { ModulWerte m (artFaerbung); m.z[zFarbe] = farbe_; m.f[fDrive] = drive; return m; }; const char* name[] { "Roehre", "FET", "Diode", "Uebertrager", "Band", "Glanz" };
        for (int a = 0; a < 6; ++a)
        {
            const double hz = a == 5 ? 3000 : 220; const auto k0 = klirrBei (mit (a, 0), hz, 0), k10 = klirrBei (mit (a, 10), hz, 0), k20 = klirrBei (mit (a, 20), hz, 0), k40 = klirrBei (mit (a, 40), hz, 0); auto g = mit (a, 20); g.f[fUngerade] = 0; auto u2 = mit (a, 20); u2.f[fGerade] = 0; const auto kg = klirrBei (g, hz, 0), ku = klirrBei (u2, hz, 0);
            pruefe (k0.gesamt < 1e-6 && k10.gesamt < k20.gesamt && k20.gesamt < k40.gesamt * 1.001 && kg.h[3] < 0.02 * kg.h[2] && ku.h[2] < 0.001 * ku.h[3], z ((std::string ("Farbe ") + name[a] + ": %.2f, %.2f, %.1f %% bei 10, 20, 40 dB Drive, gerade und ungerade getrennt").c_str(), k10.gesamt, k20.gesamt, k40.gesamt));
        }
        auto ei = mit (0, 0); ei.f[fEisen] = 100; const auto t = klirrBei (ei, 40, 6), h = klirrBei (ei, 1000, 6); pruefe (t.gesamt > 0.3 && h.gesamt < 0.01, z ("Uebertrager: %.2f %% bei 40 Hz, %.4f %% bei 1 kHz", t.gesamt, h.gesamt));
        const double r = 48000; const int n = 48000; const auto lauf = [&] (int stufen, const std::function<void (KettenWerte&)>& wahl, const std::function<double (double)>& ton, int voraus = 0) { KettenWerte w; wahl (w); auto kt = std::make_unique<Kette>(); Kette::Bau b; b.stufen = stufen; b.voraus = voraus; b.latenz = voraus + Kette::feinLatenz (stufen); kt->bereite (r, b); std::vector<double> y ((size_t) n); double l[2][64]; Takt tk; for (int i = 0; i + 64 <= n; i += 64) { for (int j = 0; j < 64; ++j) l[0][j] = l[1][j] = ton ((i + j) / r); kt->rechne (l[0], l[1], 64, w, nullptr, tk); for (int j = 0; j < 64; ++j) y[(size_t) (i + j)] = l[0][j]; } return std::pair { y, b.latenz }; };
        const auto rausch = [] (double t2) { return 0.3 * std::sin (t2 * 91233.7) * std::sin (t2 * 777.1); }; for (int st : { 0, 2 }) { const auto [y, lat] = lauf (st, [&] (KettenWerte& w) { w.m[0] = mit (1, 0); }, rausch); bool gleich = true; for (int i = lat; i < n - 64; ++i) gleich &= y[(size_t) i] == rausch ((i - lat) / r); pruefe (gleich, z ("Faerbung mit Drive 0 bei Oversampling %.0f: Bit fuer Bit gleich", (double) (1 << st))); }
        // tones that do not belong there: everything that is not a multiple of 5 kHz
        const auto falsch = [&] (int st, double drive) { const auto y = lauf (st, [&] (KettenWerte& w) { w.m[0] = mit (1, drive); }, [] (double t2) { return 0.126 * std::sin (2 * std::numbers::pi * 5000 * t2); }).first; double gut = 0, alles = 0; const int a0 = 9600, m = 28800; for (int i = a0; i < a0 + m; ++i) alles += y[(size_t) i] * y[(size_t) i]; for (int h2 = 1; h2 <= 4; ++h2) { double c = 0, s = 0; for (int i = a0; i < a0 + m; ++i) { const double w2 = 2 * std::numbers::pi * 5000 * h2 * i / r; c += y[(size_t) i] * std::cos (w2); s += y[(size_t) i] * std::sin (w2); } gut += 2 * (c * c + s * s) / m; } { double c = 0, s = 0; for (int i = a0; i < a0 + m; ++i) { const double w2 = 2 * std::numbers::pi * 23000 * i / r; c += y[(size_t) i] * std::cos (w2); s += y[(size_t) i] * std::sin (w2); } gut += 2 * (c * c + s * s) / m; } return 10 * std::log10 (std::max (1e-20, (alles - gut) / alles)); };
        const double f0 = falsch (0, 20), f2 = falsch (2, 20), f3 = falsch (3, 40), f4 = falsch (4, 40); pruefe (f2 < -85 && f4 < -70, z ("Falsche Toene unter 20 kHz, Ton 5 kHz: ohne %.0f dB, 4-fach %.0f, 40 dB Drive 8-fach %.0f, 16-fach ", f0, f2, f3) + z ("%.0f dB", f4));
        // the colour behind a compressor follows its movement; not audible: untouched, but others hear it
        const auto ton = [] (double t2) { return 0.4 * std::sin (2 * std::numbers::pi * 220 * t2); }; const auto [y1, l1] = lauf (0, [&] (KettenWerte& w) { w.m[0] = mit (0, 30); w.m[0].z[zHoerbar] = 1; }, ton); bool still2 = true; for (int i = 0; i < n - 64; ++i) still2 &= y1[(size_t) i] == ton (i / r); pruefe (still2, "Farbe nur fuer andere Module: Ausgang Bit fuer Bit gleich");
        double g1 = 0, g2 = 0; for (int q = 0; q < 2; ++q) { KettenWerte w; w.m[0] = mit (0, 34); w.m[0].z[zHoerbar] = 1; auto& m = w.m[1]; m = ModulWerte (artKompressor); m.f[rThreshold] = -20; m.f[rRatio] = 0.75; m.z[zQuelle] = q ? qModul : qEigen; auto kt = std::make_unique<Kette>(); kt->bereite (r, {}); double l[2][64]; Takt tk; for (int i = 0; i < 24000; i += 64) { for (int j = 0; j < 64; ++j) l[0][j] = l[1][j] = ton ((i + j) / r); kt->rechne (l[0], l[1], 64, w, nullptr, tk); } (q ? g2 : g1) = kt->grGesamt.load(); } pruefe (g2 > g1 + 3, z ("ein anderes Modul hoert auf die Farbe: %.1f statt %.1f dB", g2, g1));
    }
    {   // ---- nothing clicks: the largest jump between two samples after a change
        const auto sprung = [] (KettenWerte w, const std::function<void (KettenWerte&)>& aendere, double hz) { auto k = std::make_unique<Kette>(); k->bereite (48000, {}); double vorher = 0, nachher = 0, alt = 0; int nr = 0; Takt t; for (int b = 0; b < 600; ++b) { double l[64], r[64]; for (int i = 0; i < 64; ++i, ++nr) l[i] = r[i] = 0.25 * std::sin (2 * std::numbers::pi * hz * nr / 48000); if (b == 300) aendere (w); k->rechne (l, r, 64, w, nullptr, t); for (int i = 0; i < 64; ++i) { const double d = std::abs (l[i] - alt); alt = l[i]; if (b > 100 && b < 300) vorher = std::max (vorher, d); if (b >= 300) nachher = std::max (nachher, d); } } return nachher - vorher; };
        double farben = 0; for (double hz : { 50.0, 100.0, 101.3, 997.0 }) for (int a = 0; a < 6; ++a) for (int b = 0; b < 6; ++b) { KettenWerte w; w.m[0] = ModulWerte (artFaerbung); w.m[0].f[fDrive] = 18; w.m[0].z[zFarbe] = a; farben = std::max (farben, sprung (w, [b] (KettenWerte& v) { v.m[0].z[zFarbe] = b; }, hz)); } pruefe (farben < 0.02, z ("Farbe wechseln: Sprung hoechstens %.4f", farben));
        double andere = 0; const auto dazu = [&] (int art_, int k, double von, double bis, bool aus = false) { KettenWerte w; w.m[0] = ModulWerte (art_); w.m[0].f[(size_t) k] = von; andere = std::max (andere, sprung (w, [=] (KettenWerte& v) { if (aus) v.m[0].f[rAn] = 0; else v.m[0].f[(size_t) k] = bis; }, 50)); }; dazu (artStimme, rMakeup, 0, 12); dazu (artStimme, rMakeup, 12, 0); dazu (artStimme, rMakeup, 12, 0, true); dazu (artFaerbung, rMakeup, 12, 0, true); dazu (artFaerbung, fBass, 6, 0); dazu (artFaerbung, fBass, 0, 6); dazu (artFaerbung, fEisen, 0, 200); dazu (artFaerbung, fDrive, 40, 0); pruefe (andere < 0.02, z ("ein, aus, Makeup, Bass, Drive: Sprung hoechstens %.4f", andere));
        double w9 = 1; pruefe (zusatzSkala (zPlosivHz).text (0) == "auto" && zusatzSkala (zPlosivHz).lies ("auto", w9) && w9 == 0 && ! festBenutzt (artFaerbung, rStaerke) && ! festBenutzt (artFaerbung, fKanal), "Plosive bis: auto, leere Plaetze der Faerbung frei");
    }
    std::printf ("\n%d Pruefungen, %d Fehler\n", anzahl, fehler); return fehler ? 1 : 0;
}
