#pragma once
#include "Kompressor.h"
#include "Stimme.h"
#include "Faerbung.h"
#include <memory>

namespace Dyn
{
// Doubles the rate up to five times with linear phase filters. Up and down together have a whole number of samples.
class Ueberabtastung
{
public:
    void bereite (int stufen);                                             // 0 = off
    int mal() const { return 1 << stufen; }
    int latenz() const { return gesamt; }                                  // up and down, in samples of the base rate
    int hochLatenz() const { return nurHoch; }                             // up only, in fine samples
    void hoch (const double* x, double* fein, int n) noexcept;
    void runter (double* fein, double* y, int n) noexcept;                 // destroys "fein"
    void still();
private:
    struct Stufe { std::vector<double> h, hoch, geradeR, ungeradeR; int m = 0, ph = 0, pg = 0, pu = 0; };   // h: every second tap
    std::vector<Stufe> s; Verzoegerung rest; int stufen = 0, restN = 0, gesamt = 0, nurHoch = 0; std::vector<double> puffer;
};

struct KettenWerte
{
    std::array<ModulWerte, module> m; std::array<int, module> ordnung; std::array<double, globale> g; std::array<double, wege> weg {};   // dB of the parallel ways
    bool polaritaet[2] {};
    KettenWerte();
};

struct Gelerntes;
class Kette
{
public:
    enum Hoeren { normal, original, differenz, modulDifferenz, steuersignal, ausloeser, ausserhalb };
    struct Bau { int voraus = 0, stufen = 0, latenz = 0; };                // samples, oversampling steps, reported latency

    void bereite (double rate, Bau);                                       // allocates, clears
    static int feinLatenz (int stufen);                                    // latency of the oversampling
    void still();
    // One piece, at most 64 samples. sc: four channels of the two sidechain inputs or nullptr. In place.
    void rechne (double* l, double* r, int n, const KettenWerte&, const double* const* sc, const Takt&);

    // What the learned song says for the next piece. ms: place of the first sample at the input. gilt: the map still fits to what arrives.
    void fuehre (const Gelerntes*, double ms, double msJeSample, bool gilt, double versatzDb) noexcept;
    void setzeHoeren (Hoeren h, int modul) noexcept { sollHoeren.store (h); hoerModul.store (modul); }
    int hoeren() const noexcept { return sollHoeren.load(); }
    bool hoertGerade (int h, int modul) const noexcept { return sollHoeren.load() == h && (h < modulDifferenz || hoerModul.load() == modul); }
    std::atomic<bool> lupe { false }, lautMessen { false };
    std::atomic<int> misst { -1 };                                         // module whose makeup is being measured
    LautPaar lautModul, lautGesamt;                                        // audio thread writes, look at them only when it does not measure
    std::atomic<float> ausgleich { 0 };                                    // dB, output against input, for the comparison
    Kompressor modulKern[module]; Stimme stimmKern[module]; Faerbung farbKern[module];
    bool atmerJetzt = false, sJetzt = false;                               // set from outside for every piece
    std::atomic<float> kosten[module] {};                                  // percent of one core
    std::atomic<float> grGesamt { 0 };
    double rate() const noexcept { return fs; }

private:
    void weg (const KettenWerte&, int weg, double* const* ahead, double* const* haupt, int n, const double* const* sc, const Takt&, bool getrennt);
    double fs = 48000; Bau bau; int fein = 1; Ueberabtastung os[2], osSc[4]; Verzoegerung roh[2], voraus[2], warte[2];
    Gleiter ein[2], aus[2], mix, wegPegel[wege], anteil[module];
    struct Puffer { std::vector<double> v[2]; double* p[2] {}; void bereite (int n) { for (int c = 0; c < 2; ++c) { v[c].assign ((size_t) n, 0.0); p[c] = v[c].data(); } } };
    Puffer fEin, fSc[2], haupt, ahead, wHaupt, wAhead, summe, hoerer, modulAus[module], gemischt; bool ausDa[module] {}; bool brauchtAus[module] {};
    std::atomic<int> sollHoeren { normal }, hoerModul { 0 }; int istHoeren = normal, istModul = 0; double blende = 1, strukturBlende = 1; double cBlende = 0.001;
    std::array<int, module> ordnung; std::array<int, module> wegVon {}; double staerke = 1, vergleich = 1; bool erstes = true;
    double grSumme[stueck * maxFein];
};
}
