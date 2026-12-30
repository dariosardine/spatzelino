#pragma once
#include "Bausteine.h"
#include "Werte.h"
#include <atomic>

namespace Dyn
{
// The voice module without the de-esser: evens out syllables and catches the push of P and B. Untouched samples stay bit for bit the same.
class Stimme
{
public:
    void bereite (double rate, int n);
    void still();
    void setze (const ModulWerte&);
    struct Fuehrung { const float* kurve = nullptr; int kurveN = 0; double pos = 0, jeSample = 0, grundton = 0; bool gilt = false, laut = false; } fuehrung;     // learned syllable gain in dB per ms; laut = breath or S right now: hold
    bool vorschau = false;                                                 // the signal is only a model: no plosives
    void rechne (double* const* ahead, double* const* haupt, int n, bool getrennt, double staerke, const double* anteil, int voraus) noexcept;      // anteil: on and off, per sample
    std::vector<double> regelung, tief;                                    // dB per sample: whole signal, lows
    std::atomic<float> gr { 0 }, plosiv { 0 };
private:
    double fs = 48000; ModulWerte w; bool neu = true; double hzJetzt = 0; Biquad lp, hp, weg; Biquad::Speicher zA[2][2], zH[2][2], zR[2]; double eL = 0, eU = 0, g = 0, gP = 0, schnell = 0, rest = 0, langsam = 0, frueher = 0; int seit = 1 << 28; bool drueber = false, kennt = false; bool offen = false; Gleiter mk, st; double cL = 0, cU = 0, cG = 0;
};
double silbenZiel (double pegel, double umfeld, double anteil, double ausdruck) noexcept;       // dB
}
