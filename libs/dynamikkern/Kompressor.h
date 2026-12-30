#pragma once
#include "Bausteine.h"
#include "Werte.h"
#include <atomic>

namespace Dyn
{
constexpr int stueck = 64;                       // samples calculated at once, at most
constexpr int maxFein = 32;                      // oversampling

struct Takt                                      // where the song is, for one piece
{
    double ppq = 0, ppqJeSample = 0, tempo = 120; bool laeuft = false;
    const std::uint32_t* notenZahl = nullptr; const float* notenStaerke = nullptr;       // 128 each: counts note-ons, last velocity
};

struct Anzeige                                   // written by the audio thread, read by the window
{
    std::atomic<float> gr { 0 }, pegel { -200 }, attack { 0 }, release { 0 }, anteil { 0 };   // dB, dB, ms, ms, 0 = duration 1 = peak
};

// One compressor. It only calculates gains; the chain applies them.
class Kompressor
{
public:
    void bereite (double abtastrate, int vorausHoechstens, int samplesJeStueck = stueck);
    void still();
    void setze (const ModulWerte&, double tempo, int voraus);              // cheap if nothing changed
    // hoert: what the module listens to, two channels. Results: wet factor and dry factor per sample.
    void rechne (const double* const* hoert, int n, const Takt&, double staerkeGesamt);

    // results of the last piece
    double *nass[2] {}, *trocken[2] {}, *steuer[2] {}, *regelung[2] {};   // factor, factor, control signal, dB
    bool aktiv() const noexcept { return laut; } // false: all factors are exactly 1 and 0
    bool ms() const noexcept { return istMs; }
    bool trockenGefiltert() const noexcept { return trockenFilter.anzahl() > 0; }
    void filtereTrocken (double& a, double& b) noexcept { trockenFilter.rechne (a, b, false); }
    const ModulWerte& werte() const noexcept { return w; }
    // ---- what the learned song knows, set for every piece
    struct Fuehrung
    {
        double halbeSchwingung = 0; bool vibrato = false, halten = false, kannHalten = false;                  // ms of the note that sounds now, 0 = unknown
        const float* kurve = nullptr; int kurveN = 0; double pos = 0, jeSample = 0, versatzDb = 0;   // learned gain in dB per ms without "Stärke"; place in ms; live level against the map
        bool gilt = false;                                                 // the curve decides, otherwise the live movement
    } fuehrung;
    bool vorschau = false; double vorschauF[2] { 1, 1 };                   // calculating ahead: the signal is only a model, these factors stand for the filters
    Anzeige anzeige; bool immerRechnen = false;  // also without a curve, when somebody listens to the control signal
    static void baueFilter (const ModulWerte&, double fs, SteuerFilter&);   // everything in front of the detector
    double statisch (double pegel) const noexcept { return begrenze (linie (pegel) * w.f[rStaerke] * 0.01); }   // for the picture of the curve

private:
    std::vector<double> speicher;
    struct Messung { double rms = 0, avg = 0; ZwischenSpitze zs; };
    struct Kanal { Messung m; Bewegung b[2]; double glatt = 0, s2 = 0, s3 = 0, g = 0, aus = 0, merk = 0; Fenster f[2]; };
    double pegel (Kanal&, double x, double& spitze) noexcept;
    double bewege (Kanal&, double z, double zSpitze) noexcept;
    double begrenze (double g) const noexcept { return std::clamp (g, -w.f[rReichweite], w.z[zAnhebung]); }
    void baueFilter();
    void passeAn();                                                        // times that follow the material

    double fs = 48000; int vorausMax = 0, voraus = 0, vorausAttack = 0, vorausStart = 0; double tempo = 120;
    ModulWerte roh, w; bool neu = true, istMs = false, laut = false, gleich = true;
    SteuerFilter filter, trockenFilter, kLaut, koppelFilter; bool koppelt = false;
    Kennlinie linie; RueckKurve rueck; double hoer = 0; Kanal k[2]; Messung koppelMessung[2];
    double cFenster = 1, cGlatt = 1, cAuf2 = 0, cAb2 = 0, cAuf3 = 0, cAb3 = 0, versatzSpitze = 0, versatzDauer = 0, hold = 0;
    Zeitform attack, release, releaseSpitze; double faktorAttack = 1;
    double pk = 0, rm = 0, cCrest = 0; int zaehler = 0;                    // follows the material
    double schnell = -200, langsam = -200;                                 // coupling for transients
    std::uint32_t notenAlt[128] {}; bool notenBereit = false; double impuls = 0, impulsStaerke = 1; std::uint32_t zufall = 1;
    double pause = -200, mitte = -18, cMitte = 0, ruhig[2] { -200, -200 }, cRuhig = 0, vibratoIst = 0, cVibrato = 0, cMerk = 0, lernIst = 0, cLern = 0, halbIst = 0, holdFest = 0, lernWert = 0;
    Gleiter makeup[2], mix, trockenPegel, staerke; int wirk = 0;
};

struct Pruefwert { double klirr = 0, attack = 0, release = 0; };           // percent, ms, ms
// Calculated by letting a copy of the compressor really run. Takes a few milliseconds, not for the audio thread.
Pruefwert probiere (const ModulWerte&, double hz, double dbUeberSchwelle, double tempo);
}
