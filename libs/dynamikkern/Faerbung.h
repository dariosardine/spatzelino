#pragma once
#include "Bausteine.h"
#include "Werte.h"
#include <atomic>

namespace Dyn
{
// Colour: only what a device adds is calculated and put on top of the signal. At drive 0 nothing is touched.
// 0 VU is a sine with -18 dBFS peak, the same as in Level.
class Faerbung
{
public:
    void bereite (double rate);
    void still();
    void setze (const ModulWerte&);
    bool neutral() const noexcept { return ruht && ganzStill(); }                         // everything exactly untouched
    // gr: gain reduction in dB of the modules before (negative), per sample. strom 0 = heard, 1 = ahead
    void rechne (double* const* x, int n, const double* gr, int strom, const double* anteil) noexcept;      // anteil: on and off, per sample
    bool vorschau = false;                                                 // the signal is only a model of levels: no filters, no noise
    std::atomic<float> gr { 0 };                                           // how much quieter the loudest point became, dB
private:
    bool ganzStill() const noexcept { for (auto* g : { &gerade[0], &ungerade[0], &eisen[0], &mk[0], &fall[0], &bassG[0] }) if (! g->steht()) return false; return true; }
    struct Kanal { double uAlt = 0, oAlt = 0, gAlt = 0, tief = 0, dc = 0, fluss = 0, sAlt = 0, vor = 0, nach = 0, fall = 0, bass = 0; Biquad::Speicher glanz; };
    double fs = 48000; ModulWerte w; bool neu = true, ruht = true; int art = 0; Kanal ka[2][2]; Gleiter drive[2], gerade[2], ungerade[2], eisen[2], mk[2], mix[2], fall[2], bassG[2], tiefC[2], wechsel[2]; int artIst[2] { -1, -1 };
    double cBass = 0, cDc = 0, cFluss = 0, gFluss = 1, cBand = 0, cFall = 0, rausch = 0; Biquad glanz; std::uint32_t zufall = 1;
};
struct Klirr { double gesamt = 0, h[12] {}; };               // percent
Klirr klirrBei (const ModulWerte&, double hz, double dbUeberNull);         // runs a copy with a sine; not for the audio thread
}
