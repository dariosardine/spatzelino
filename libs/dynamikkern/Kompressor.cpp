#include "Kompressor.h"
#include <memory>

namespace Dyn
{
void Kompressor::bereite (double r, int v, int n)
{
    speicher.assign ((size_t) n * 8, 0.0); for (int c = 0; c < 2; ++c) { nass[c] = speicher.data() + n * c; trocken[c] = nass[c] + 2 * n; steuer[c] = nass[c] + 4 * n; regelung[c] = nass[c] + 6 * n; }
    fs = r; vorausMax = v; kLaut.leere(); for (auto& c : k) for (auto& f : c.f) f.bereite (v);
    for (auto* g : { &makeup[0], &makeup[1], &mix, &trockenPegel, &staerke }) g->bereite (r);
    cCrest = 1 - std::exp (-1 / (0.2 * r)); cRuhig = koeff90 (0.35 * r); cVibrato = 1 / (0.05 * r); cMerk = 1 / (0.4 * r); cLern = 1 / (0.05 * r); neu = true; still();
}
void Kompressor::still()
{
    for (auto& c : k) { c.m.rms = c.m.avg = 0; c.m.zs.still(); for (auto& b : c.b) b.still(); for (auto& f : c.f) f.still(); c.glatt = c.s2 = c.s3 = c.g = c.aus = c.merk = 0; }
    for (auto& m : koppelMessung) { m.rms = m.avg = 0; m.zs.still(); }
    filter.still(); trockenFilter.still(); kLaut.still(); koppelFilter.still();
    pk = rm = 0; zaehler = 0; schnell = langsam = -200; impuls = 0; notenBereit = false; faktorAttack = 1; zufall = 1; mitte = -18; ruhig[0] = ruhig[1] = -200; vibratoIst = 0; lernIst = -1; halbIst = 0;
    for (auto* g : { &makeup[0], &makeup[1], &mix, &trockenPegel, &staerke }) g->frisch = true;
}

void Kompressor::setze (const ModulWerte& m, double t, int v)
{
    v = std::min (v, vorausMax);
    if (! neu && m == roh && v == voraus && (t == tempo || m.z[zReleaseNote] == 0)) return;
    const auto alt = w; const bool erstes = neu;
    roh = m; w = m; tempo = t; voraus = v; neu = false;
    verhaltenEinsetzen ((int) w.f[rVerhalten], w);

    linie.schwelle = w.f[rThreshold]; linie.k = w.f[rRatio]; linie.knee = w.f[rKnee]; linie.form = (int) w.z[zKneeForm];
    // A behaviour only lets the ratio grow, it never starts a compression by itself
    linie.kEnde = w.f[rRatio] > 0 || (int) w.f[rVerhalten] == vEigen ? w.z[zRatioEnde] : 0;
    hoer = w.f[rHoerpunkt] * 0.01;
    if ((int) w.z[zQuelle] != qEigen && w.z[zQuelleMix] >= 100) hoer = 0;                // a foreign signal has no "behind"
    if (hoer > 0) rueck.baue (linie, hoer);
    faktorAttack = hoer > 0 ? 1 - hoer * std::min (linie.steigung(), 0.97 / hoer) : 1;   // the loop makes the attack faster, this takes it back

    const double ms = fs * 0.001;
    attack.setze ((int) w.z[zAttackForm], w.f[rAttack] * ms);
    double rel = w.f[rRelease]; if (const double n = notenSchlaege ((int) w.z[zReleaseNote]); n > 0) rel = n * 60000 / std::max (20.0, t);
    w.f[rRelease] = rel;
    release.setze ((int) w.z[zReleaseForm], rel * ms); releaseSpitze.setze ((int) w.z[zReleaseForm], w.z[zRelease2] * ms);
    hold = holdFest = (w.f[rHold] + w.z[zVerzug]) * ms; zaehler = 0; halbIst = 0;
    pause = w.z[zPause] <= -100.5 ? -1000 : w.z[zPause]; cMitte = koeff90 (w.z[zGleichZeit] * fs);
    vorausAttack = std::min (voraus, (int) std::ceil (w.f[rAttack] * ms)); vorausStart = voraus - vorausAttack;
    cFenster = 1 - std::exp (-2 / (w.z[zFenster] * ms));                                  // same length as a plain window
    cGlatt = koeff90 (w.z[zGlaettung] * 0.2 * ms);
    const double lang = std::max (rel, 50.0);
    cAuf2 = koeff90 (std::min (3 * lang, 1500.0) * ms); cAb2 = koeff90 (std::min (8 * lang, 25000.0) * ms);
    cAuf3 = koeff90 (std::min (15 * lang, 8000.0) * ms); cAb3 = koeff90 (std::min (40 * lang, 25000.0) * ms);
    const double g = w.z[zGewicht] * 0.12; versatzDauer = std::min (0.0, -g); versatzSpitze = std::min (0.0, g);   // up to 12 dB

    wirk = (int) w.f[rWirk]; istMs = wirk == 1 || wirk == 2 || wirk == 5;
    makeup[0].setze (faktor (w.f[rMakeup])); makeup[1].setze (faktor (w.f[rMakeup] + (wirk == 5 ? w.z[zMakeupSeite] : 0)));
    mix.setze (w.f[rMix] * 0.01); trockenPegel.setze (w.z[zTrocken] <= -60 ? 0 : faktor (w.z[zTrocken]));

    const auto anders = [&] (int von, int bis) { for (int i = von; i < bis; ++i) if (alt.z[(size_t) i] != w.z[(size_t) i]) return true; return false; };
    if (erstes || alt.f[rLow] != w.f[rLow] || alt.f[rHigh] != w.f[rHigh] || anders (zGlockeHz, zEqAn + 1) || anders (zEq, zEqEnde)
        || anders (zKopplungLow, zKopplungHigh + 1) || anders (zTrockenLow, zTrockenHigh + 1)) baueFilter();
    if (kLaut.anzahl() == 0) kLaut.lautheit (fs);
    // a channel that was not in use takes over from the one that was
    const auto halb = [] (int x) { return x >= 1 && x <= 4; }; const auto kanal = [] (int x) { return x == 1 || x == 3 ? 0 : 1; };
    if (const int alteWirk = (int) alt.f[rWirk]; ! erstes && alteWirk != wirk)
    {
        if (halb (alteWirk)) { const int q = kanal (alteWirk); const auto mess = k[1 - q].m; k[1 - q] = k[q]; k[1 - q].m = mess; }
        if (halb (wirk)) { auto& u = k[1 - kanal (wirk)]; for (auto& b : u.b) b.still(); u.glatt = u.s2 = u.s3 = u.g = u.aus = 0; }
    }
    const bool warGleich = gleich;
    gleich = wirk == 0 && w.f[rKopplung] >= 100 && w.z[zKopplungAnschlag] < 0 && w.z[zKreuz] == 0 && ! koppelt;
    if (warGleich && ! gleich) { const auto mess = k[1].m; k[1] = k[0]; k[1].m = mess; }    // the second channel slept, wake it where the first one is
}

void Kompressor::baueFilter (const ModulWerte& w, double fs, SteuerFilter& filter)
{
    filter.leere(); const auto& z = w.z;
    if (w.f[rLow] > 0) filter.schnitt (true, fs, w.f[rLow], 2);
    if (w.f[rHigh] < 21900) filter.schnitt (false, fs, w.f[rHigh], 2);
    if (z[zGlockeDb] != 0) filter.fuege (Biquad::baue (Biquad::glocke, fs, z[zGlockeHz], z[zGlockeQ], z[zGlockeDb]));
    if (z[zNeigung] != 0) filter.neigung (fs, z[zNeigung]);
    switch ((int) z[zKurve])
    {
        case 1: filter.fuege (Biquad::baue (Biquad::tiefShelf, fs, 150, 0.6, -9)); break;
        case 2: filter.fuege (Biquad::baue (Biquad::hochShelf, fs, 3000, 0.6, 9)); break;
        case 3: filter.fuege (Biquad::baue (Biquad::glocke, fs, 6000, 0.8, 8)); break;
        case 4: filter.lautheit (fs); break;
        default: break;
    }
    if (z[zEqAn] > 0.5)
        for (int b = 0; b < eqBaender; ++b)
        {
            const double* p = &z[(size_t) (zEq + b * 6)]; const double hz = p[eHz], db = p[eDb], q = p[eQ]; const int kan = (int) p[eKanal];
            static const int ordnung[] = { 1, 2, 3, 4, 6, 8, 12, 16, 32 }; const int o = ordnung[std::clamp ((int) p[eFlanke], 0, 8)];
            switch ((int) p[eTyp])
            {
                case eqLowCut: filter.schnitt (true, fs, hz, o, kan); break;
                case eqHighCut: if (hz < fs * 0.49) filter.schnitt (false, fs, hz, o, kan); break;
                case eqLowShelf: filter.fuege (Biquad::baue (Biquad::tiefShelf, fs, hz, q, db), kan); break;
                case eqHighShelf: filter.fuege (Biquad::baue (Biquad::hochShelf, fs, hz, q, db), kan); break;
                case eqGlocke: filter.fuege (Biquad::baue (Biquad::glocke, fs, hz, q, db), kan); break;
                case eqNotch: filter.fuege (Biquad::baue (Biquad::sperre, fs, hz, q), kan); break;
                case eqBandpass: filter.fuege (Biquad::baue (Biquad::bandpass, fs, hz, q), kan); break;
                case eqNeigung: filter.neigung (fs, std::clamp (db, -6.0, 6.0), hz, kan); break;
                case eqAllpass: filter.fuege (Biquad::baue (Biquad::allpass, fs, hz, q), kan); break;
                default: break;
            }
        }
}
void Kompressor::baueFilter()
{
    baueFilter (w, fs, filter); const auto& z = w.z;
    koppelFilter.leere(); koppelt = z[zKopplungLow] > 0 || z[zKopplungHigh] < 21900;
    if (z[zKopplungLow] > 0) koppelFilter.schnitt (true, fs, z[zKopplungLow], 2);
    if (z[zKopplungHigh] < 21900) koppelFilter.schnitt (false, fs, z[zKopplungHigh], 2);
    trockenFilter.leere();
    if (z[zTrockenLow] > 0) trockenFilter.schnitt (true, fs, z[zTrockenLow], 2);
    if (z[zTrockenHigh] < 21900) trockenFilter.schnitt (false, fs, z[zTrockenHigh], 2);
}

double Kompressor::pegel (Kanal& c, double x, double& spitze) noexcept
{
    const double a = std::abs (x); double e = a;
    switch ((int) w.f[rErkennung])
    {
        case 2: case 4: c.m.rms += cFenster * (x * x - c.m.rms); e = std::sqrt (c.m.rms); break;
        case 3: c.m.avg += cFenster * (a - c.m.avg); e = c.m.avg * 1.1107207345395915; break;      // a sine reads like RMS
        case 5: e = c.m.zs (x); break;
        default: break;
    }
    const double L = inDb (e), p = w.z[zSpitzenanteil] * 0.01; spitze = a == e ? L : p > 0 || w.z[zZweiWege] > 0.5 ? inDb (a) : L;
    return p > 0 ? L + p * (std::max (spitze, L) - L) : L;
}

void Kompressor::passeAn()
{
    double tA = 1, tR = 1; const double m = w.z[zMaterial] * 0.01;
    if (m > 0)
    {
        // crest factor of the last 200 ms: a sine has 2, a drum far more (Giannoulis, Massberg, Reiss 2012)
        const double f = std::min (1.0, 2 * rm / std::max (pk, 1e-20));
        const double aZiel = std::clamp (w.z[zAttackMax] * f, w.z[zAttackMin], std::max (w.z[zAttackMin], w.z[zAttackMax]));
        const double rZiel = std::clamp (w.z[zReleaseMax] * f, w.z[zReleaseMin], std::max (w.z[zReleaseMin], w.z[zReleaseMax]));
        if (rm > 1e-14) { tA = std::pow (std::max (w.f[rAttack], 0.005) / aZiel, m); tR = std::pow (w.f[rRelease] / rZiel, m); }
    }
    if (w.z[zTempoGr] != 0) { const double q = std::exp2 (std::clamp (-std::min (k[0].g, k[1].g), 0.0, 30.0) * w.z[zTempoGr] * 0.001); tA *= q; tR *= q; }
    anzeige.attack.store ((float) (w.f[rAttack] / tA), std::memory_order_relaxed); anzeige.release.store ((float) (w.f[rRelease] / tR), std::memory_order_relaxed);
    attack.schneller (tA * faktorAttack); release.schneller (tR);
}

double Kompressor::bewege (Kanal& c, double z, double zs) noexcept
{
    // A detector behind the gain must not hear a delayed gain, otherwise the loop swings. Then the finished movement waits.
    if (voraus > 0 && hoer <= 0) { z = c.f[0].schritt (z, vorausStart, vorausAttack); if (w.z[zZweiWege] > 0.5) zs = c.f[1].schritt (zs, vorausStart, vorausAttack); }
    double g = c.b[0].schritt (z, attack, release, hold);
    if (w.z[zZweiWege] > 0.5)
    {
        const double g2 = c.b[1].schritt (zs, attack, releaseSpitze, hold);
        anzeige.anteil.store (g2 < g ? 1.0f : 0.0f, std::memory_order_relaxed); g = std::min (g, g2);
    }
    if (const double m = w.z[zGedaechtnis] * 0.01; m > 0 && w.z[zStufen] > 0.5)
    {
        // slow stores that only fill while the level stays high; they hold the end of the release
        const double g0 = g;
        c.s2 += (g0 < c.s2 ? cAuf2 : cAb2) * (g0 - c.s2); g = std::min (g, m * 0.7 * c.s2);
        if (w.z[zStufen] > 1.5) { c.s3 += (g0 < c.s3 ? cAuf3 : cAb3) * (g0 - c.s3); g = std::min (g, m * 0.4 * c.s3); }
        if (g > -1e-4 && g0 == 0) { g = c.s2 = c.s3 = 0; }
    }
    if (cGlatt < 1) { c.glatt += cGlatt * (g - c.glatt); if (g == 0 && c.glatt > -1e-6) c.glatt = 0; g = c.glatt; }
    c.g = g; if (voraus > 0 && hoer > 0) g = c.f[0].schritt (g, vorausStart, vorausAttack);
    c.aus = g; return g;
}

void Kompressor::rechne (const double* const* hoert, int n, const Takt& takt, double gesamt)
{
    const int quelle = (int) w.z[zQuelle]; const bool impulse = quelle == qMidi || quelle == qRaster;
    const double fremd = quelle == qEigen ? 0 : w.z[zQuelleMix] * 0.01, rausch = w.z[zRauschen] < -120.5 ? 0 : faktor (w.z[zRauschen]);
    const double raster = notenSchlaege ((int) w.z[zRaster]), impulsLaenge = w.z[zImpuls] * 0.001 * fs;
    staerke.setze (w.f[rStaerke] * 0.01 * gesamt);
    if (quelle == qMidi && takt.notenZahl)
        for (int i = 0; i < 128; ++i)
        {
            if (notenBereit && takt.notenZahl[i] != notenAlt[i] && (w.z[zMidiNote] < -0.5 || (int) std::lround (w.z[zMidiNote]) == i)) { impuls = impulsLaenge; impulsStaerke = takt.notenStaerke[i]; }
            notenAlt[i] = takt.notenZahl[i];
        }
    notenBereit = quelle == qMidi;
    const bool haelfte = wirk >= 1 && wirk <= 4; const int nur = haelfte ? (wirk == 1 || wirk == 3 ? 0 : 1) : -1;
    const double kopp = haelfte ? 0 : w.f[rKopplung] * 0.01, koppA = haelfte || w.z[zKopplungAnschlag] < 0 ? kopp : w.z[zKopplungAnschlag] * 0.01, kreuz = w.z[zKreuz] * 0.01;
    const bool zwei = w.z[zZweiWege] > 0.5, kLautheit = (int) w.f[rErkennung] == 4; const bool addieren = w.z[zMischart] > 0.5;
    const double cSchnell = 1 - std::exp (-1 / (0.002 * fs)), cLangsam = 1 - std::exp (-1 / (0.06 * fs));
    double tiefste = 0, lautester = -200; bool still_ = true;
    if (w.z[zTonFenster] > 0.5 && fuehrung.halbeSchwingung != halbIst)
    {
        halbIst = fuehrung.halbeSchwingung; const double hs = halbIst > 0 ? halbIst * 0.001 * fs : 0;
        cFenster = 1 - std::exp (-2 / (hs > 0 ? hs : w.z[zFenster] * 0.001 * fs)); hold = std::max (holdFest, hs);
    }
    const double gleichAnteil = w.z[zGleich] * 0.01, vibratoTeil = w.z[zVibrato] * 0.01; const bool vib = vibratoTeil > 0 && fuehrung.vibrato, lernt = fuehrung.gilt && fuehrung.kurve != nullptr && fuehrung.kurveN > 1; if (lernIst < 0) lernIst = lernt ? 1 : 0;       // right from the start, without fading in

    // Without a curve and with everything at rest there is nothing to calculate
    if (linie.k <= 0 && linie.kEnde <= 0 && ! immerRechnen && ! lernt && lernIst == 0 && k[0].g == 0 && k[1].g == 0 && k[0].aus == 0 && k[1].aus == 0 && k[0].glatt == 0 && k[1].glatt == 0 && makeup[0].steht() && makeup[1].steht() && mix.steht() && trockenPegel.steht()
        && (haelfte ? makeup[nur].ist == 1 : makeup[0].ist == 1 && makeup[1].ist == 1) && ! addieren && trockenPegel.ist == 1 && ! trockenGefiltert())
    {
        double h = 0; for (int i = 0; i < n; ++i) h = std::max (h, std::max (std::abs (hoert[0][i]), std::abs (hoert[1][i])));
        for (int j = 0; j < 2; ++j) { std::fill (nass[j], nass[j] + n, 1.0); std::fill (trocken[j], trocken[j] + n, 0.0); std::fill (regelung[j], regelung[j] + n, 0.0); }
        laut = false; staerke.ist = staerke.ziel; anzeige.gr.store (0, std::memory_order_relaxed); anzeige.pegel.store ((float) inDb (h), std::memory_order_relaxed);
        for (auto& c : k) for (auto& b : c.b) b.still();
        return;
    }

    for (int i = 0; i < n; ++i)
    {
        double a = hoert[0][i], b = hoert[1][i];
        if (impulse)
        {
            double p = 0;
            if (quelle == qRaster) { if (takt.laeuft && raster > 0) { const double t = takt.ppq + i * takt.ppqJeSample, r = t - std::floor (t / raster + 1e-9) * raster; if (r < impulsLaenge * takt.ppqJeSample) p = 1; } }
            else if (impuls >= 1) { impuls -= 1; p = impulsStaerke; }
            p *= fremd; a = a * (1 - fremd) + (a < 0 ? -p : p); b = b * (1 - fremd) + (b < 0 ? -p : p);
        }
        if (istMs) { const double m = (a + b) * 0.5, s = (a - b) * 0.5; a = m; b = s; }
        if (rausch > 0) { zufall ^= zufall << 13; zufall ^= zufall >> 17; zufall ^= zufall << 5; const double r = rausch * ((double) zufall / 2147483648.0 - 1); a += r; b += r; }
        if (hoer > 0) { if (k[0].g != 0) a *= std::exp (hoer * k[0].g * nep); if (k[1].g != 0) b *= std::exp (hoer * k[1].g * nep); }
        if (vorschau) { a *= vorschauF[0]; b *= vorschauF[1]; } else if (filter.anzahl() > 0) filter.rechne (a, b, istMs);
        steuer[0][i] = a; steuer[1][i] = b;
        double ka = 0, kb = 0; if (koppelt) { ka = a; kb = b; if (! vorschau) koppelFilter.rechne (ka, kb, true); }
        if (kLautheit && ! vorschau) kLaut.rechne (a, b, true);
        double sp[2], L[2] { pegel (k[0], a, sp[0]), pegel (k[1], b, sp[1]) };
        if (kreuz > 0) { const double l0 = L[0], p0 = sp[0]; L[0] += kreuz * (L[1] - L[0]); L[1] += kreuz * (l0 - L[1]); sp[0] += kreuz * (sp[1] - sp[0]); sp[1] += kreuz * (p0 - sp[1]); }
        if (kopp > 0 || koppA > 0)
        {
            const auto bilde = [&] (double x, double y)
            {
                switch ((int) w.z[zKopplungArt])
                {
                    case 1: return inDb ((std::exp (x * nep) + std::exp (y * nep)) * 0.5);
                    case 2: return 0.5 * inDb ((std::exp (2 * x * nep) + std::exp (2 * y * nep)) * 0.5);
                    default: return std::max (x, y);
                }
            };
            double q0 = L[0], q1 = L[1], p0 = sp[0], p1 = sp[1];
            if (koppelt) { Kanal& c0 = k[0]; Kanal& c1 = k[1]; std::swap (c0.m, koppelMessung[0]); std::swap (c1.m, koppelMessung[1]); q0 = pegel (c0, ka, p0); q1 = pegel (c1, kb, p1); std::swap (c0.m, koppelMessung[0]); std::swap (c1.m, koppelMessung[1]); }
            const double g = bilde (q0, q1), gs = zwei ? bilde (p0, p1) : g; double c = kopp;
            if (koppA != kopp) { schnell += cSchnell * (g - schnell); langsam += cLangsam * (g - langsam); c += (koppA - kopp) * std::clamp ((schnell - langsam) / 6, 0.0, 1.0); }
            for (int j = 0; j < 2; ++j) { L[j] = koppelt ? std::max (L[j], L[j] + c * (g - L[j])) : L[j] + c * (g - L[j]); sp[j] += c * (gs - sp[j]); }
        }
        if (vibratoTeil > 0)
        {
            vibratoIst = std::clamp (vibratoIst + (vib ? cVibrato : -cVibrato), 0.0, 1.0);
            for (int j = 0; j < 2; ++j) { ruhig[j] = ruhig[j] < -199 || std::abs (L[j] - ruhig[j]) > 12 ? L[j] : ruhig[j] + cRuhig * (L[j] - ruhig[j]); const double v = vibratoIst * vibratoTeil; L[j] += v * (ruhig[j] - L[j]); sp[j] += v * (ruhig[j] - sp[j]); }
        }
        const double hoechster = std::max (L[0], L[1]);
        if (gleichAnteil > 0)            // the threshold follows the slow level of the track
        {
            if (hoechster > std::max (-60.0, mitte - 30)) mitte += cMitte * (hoechster - mitte);
            const double d = gleichAnteil * (mitte + 18); for (int j = 0; j < 2; ++j) { L[j] -= d; sp[j] -= d; }
        }
        const bool halt = hoechster < pause || fuehrung.halten;
        if (w.z[zMaterial] > 0) { const double q = std::max (a * a, b * b); pk = std::max (q, pk + cCrest * (q - pk)); rm += cCrest * (q - rm); }
        if (--zaehler <= 0) { zaehler = 16; passeAn(); }

        const double st = staerke.schritt(), mx = mix.schritt(), tr = trockenPegel.schritt(), m0 = makeup[0].schritt(), m1 = makeup[1].schritt();
        for (int j = 0; j < 2; ++j)
        {
            double g = 0;
            if (nur >= 0 && j != nur) { regelung[j][i] = 0; nass[j][i] = 1; trocken[j][i] = 0; continue; }
            if (j == 1 && gleich) { k[1].g = k[0].g; k[1].aus = k[0].aus; regelung[1][i] = regelung[0][i]; nass[1][i] = nass[0][i]; trocken[1][i] = trocken[0][i]; continue; }
            const double x = L[j] + (zwei ? versatzDauer : 0), y = sp[j] + versatzSpitze;
            const double z = hoer > 0 ? rueck (x) : linie (x), zs = zwei ? (hoer > 0 ? rueck (y) : linie (y)) : 0;
            double roh_;
            if (halt) { auto& c = k[j]; roh_ = c.aus + cVibrato * (c.merk - c.aus); c.aus = c.g = c.b[0].g = c.b[1].g = c.b[0].y1 = roh_; if (cGlatt < 1) c.glatt = roh_; }     // back to what was normal before the level fell
            else { roh_ = bewege (k[j], z, zs); if (pause > -999 || fuehrung.kannHalten) k[j].merk += cMerk * (roh_ - k[j].merk); }
            if (lernt || lernIst > 0)
            {
                if (j == 0 || nur == 1) lernIst = std::clamp (lernIst + (lernt ? cLern : -cLern), 0.0, 1.0);
                if (lernt)
                {
                    const double ort = std::clamp (fuehrung.pos + i * fuehrung.jeSample, 0.0, fuehrung.kurveN - 1.001); const int o = (int) ort; const double a0 = fuehrung.kurve[o], a1 = fuehrung.kurve[o + 1];
                    lernWert = a0 + (a1 - a0) * (ort - o); if (fuehrung.versatzDb != 0 && lernWert < -0.02) lernWert = std::min (0.0, lernWert - std::min (linie.k, 1.0) * fuehrung.versatzDb);
                }
                roh_ += lernIst * (lernWert - roh_);
            }
            g = begrenze (roh_ * st);
            regelung[j][i] = g; tiefste = std::min (tiefste, g); lautester = std::max (lautester, L[j]);
            const double wet = faktor (g) * (j == 0 ? m0 : m1);
            nass[j][i] = mx * wet; trocken[j][i] = addieren ? tr : (1 - mx) * tr;
            if (! addieren && (mx == 1 || (wet == 1 && tr == 1 && ! trockenGefiltert()))) { nass[j][i] = mx == 1 ? wet : 1; trocken[j][i] = 0; }    // nothing to do: exactly 1
            if (nass[j][i] != 1 || trocken[j][i] != 0) still_ = false;
        }
    }
    laut = ! still_;
    anzeige.gr.store ((float) tiefste, std::memory_order_relaxed); anzeige.pegel.store ((float) lautester, std::memory_order_relaxed);
}

Pruefwert probiere (const ModulWerte& m, double hz, double ueber, double tempo)
{
    constexpr double fs = 48000; auto k = std::make_unique<Kompressor>(); Pruefwert e;
    auto w = m; w.f[rMix] = 100; w.f[rMakeup] = 0; w.z[zQuelle] = qEigen; w.z[zRauschen] = -121; w.f[rStaerke] = 100; w.f[rWirk] = 0;
    k->bereite (fs, 0); double x[2][stueck]; const double* p[2] { x[0], x[1] }; const Takt t;
    const double pegel = w.f[rThreshold] + ueber, amp = faktor (pegel + 3.0103);
    {   // sine: how much does the movement of the gain bend the wave?
        const int perioden = std::max (4, (int) std::ceil (hz * 0.15)), laenge = (int) std::lround (perioden * fs / hz); const double f = perioden * fs / laenge, om = 2 * std::numbers::pi * f / fs;
        const int vor = (int) (fs * std::clamp (0.004 * std::max (w.f[rAttack], w.f[rRelease]), 0.3, 1.5)); double c[12] {}, s[12] {};
        for (int i = 0; i < vor + laenge; i += stueck)
        {
            const int n = std::min (stueck, vor + laenge - i); for (int j = 0; j < n; ++j) x[0][j] = x[1][j] = amp * std::sin (om * (i + j));
            k->setze (w, tempo, 0); k->rechne (p, n, t, 1);
            for (int j = 0; j < n; ++j) if (i + j >= vor) { const double y = x[0][j] * k->nass[0][j], ph = om * (i + j); for (int h = 1; h < 12; ++h) { c[h] += y * std::cos (h * ph); s[h] += y * std::sin (h * ph); } }
        }
        double q = 0; for (int h = 2; h < 12; ++h) q += c[h] * c[h] + s[h] * s[h];
        e.klirr = 100 * std::sqrt (q / std::max (1e-30, c[1] * c[1] + s[1] * s[1]));
    }
    {   // step: how long does it really take?
        k->still(); w.f[rLow] = 0; w.z[zGlockeDb] = 0; w.z[zNeigung] = 0; w.z[zKurve] = 0; w.z[zEqAn] = 0; w.f[rHigh] = 22000;
        const int an = (int) (fs * std::clamp (0.004 * w.f[rAttack], 0.05, 4.0)), ab = (int) (fs * std::clamp (0.004 * w.f[rRelease], 0.05, 6.0));
        std::vector<float> g; g.reserve ((size_t) (an + ab)); const double laut = faktor (pegel);
        for (int i = 0; i < an + ab; i += stueck)
        {
            const int n = std::min (stueck, an + ab - i); for (int j = 0; j < n; ++j) x[0][j] = x[1][j] = ((i + j) & 1 ? -1 : 1) * (i + j < an ? laut : 1e-5);
            k->setze (w, tempo, 0); k->rechne (p, n, t, 1); for (int j = 0; j < n; ++j) g.push_back ((float) k->regelung[0][j]);
        }
        const float ziel = g[(size_t) an - 1];
        for (int i = 0; i < an; ++i) if (g[(size_t) i] <= ziel * 0.9f) { e.attack = i * 1000 / fs; break; }
        for (int i = an; i < an + ab; ++i) if (g[(size_t) i] >= ziel * 0.1f) { e.release = (i - an) * 1000 / fs; break; }
    }
    return e;
}
}
