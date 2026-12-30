#pragma once
#include <array>
#include <atomic>
#include <string>
#ifdef __GNUC__
 #pragma GCC diagnostic ignored "-Wfloat-equal"   // comparing with an exact 0 or 1 is what keeps the plugin bit for bit neutral
#endif

// All values of the dynamics plugin and their scales. Pure C++.
// Fixed parameters (docs/DYNAMIK-REGLER.md) are stored as 0..1; a scale turns them into real units.
// The meaning of an existing scale must never change, otherwise old automation plays other values.
namespace Dyn
{
constexpr int module = 12, festeJeModul = 24, wege = 5, eqBaender = 8, frei = 64;

struct Skala
{
    enum Form { linear, logarithmisch, logNull, wahl, ratio, hoerpunkt };
    const char* name; Form form; double lo, hi, start; int stellen; const char* einheit; const char* wahlen; const char* hilfe;
    double wert (double norm) const;             // 0..1 to real unit; choices give the index
    double norm (double wert) const;
    std::string text (double wert) const;        // "-18.0 dB", "4:1", "aus"
    bool lies (const std::string&, double& wert) const;   // typed by hand: 3, 1k, A4, 2x, 50 %
    int anzahl() const;                          // number of choices
    std::string wahltext (int) const;
};
constexpr int wahlPlaetze = 64;                  // a choice always has 64 places, so that new entries never move old ones

// 24 fixed places per module, in the order of docs/dynamik-regler.txt
enum Fest { rAn, rArt, rMix, rStaerke, rMakeup, rWirk, rLow, rHigh, rWert1, rThreshold = rWert1, rRatio, rKnee, rAttack, rRelease, rHold,
            rVerhalten, rErkennung, rHoerpunkt, rKopplung, rReichweite, rPunch, rRest13, rRest14, rRest15, rRest16 };
enum StimmFest { sAtmer = rWert1 + 6, sPlosive, sSilben, sBewegung };      // fixed places of the voice module; 1 to 6, 11 and 12 belong to the de-esser and wait
enum FarbFest { fDrive = rWert1, fGerade, fUngerade, fRegelung, fHoehen, fEisen, fBass, fRauschen, fToleranz, fPunkt, fSauber, fKanal };      // tolerance (9, 12) comes with the other devices
enum Art { artLeer, artKompressor, artGate, artStimme, artAnschlag, artAufwaerts, artBaender, artSpektral, artAusweichen, artSpitzen, artFaerbung };

// everything else of a compressor, lives in the project and can be put on a free automation place
enum Zusatz { zFenster, zSpitzenanteil, zZweiWege, zGewicht, zRelease2, zKneeForm, zRatioEnde, zAnhebung,
              zAttackForm, zReleaseForm, zTempoGr, zGlaettung, zGedaechtnis, zStufen, zMaterial, zAttackMin, zAttackMax, zReleaseMin, zReleaseMax, zReleaseNote,
              zKopplungArt, zKopplungAnschlag, zKreuz, zKopplungLow, zKopplungHigh,
              zQuelle, zQuelleMix, zMidiNote, zRaster, zImpuls, zGlockeHz, zGlockeDb, zGlockeQ, zNeigung, zKurve, zRauschen, zEqAn,
              zMischart, zTrocken, zTrockenLow, zTrockenHigh, zMakeupSeite, zWeg,
              zEq, zEqEnde = zEq + eqBaender * 6,
              zPause = zEqEnde, zVerzug, zGleich, zGleichZeit, zTonFenster, zVibrato, zPlosivHz, zFarbe, zHoerbar, zEnde };     // stage 2; new ones only behind the end
enum EqTeil { eTyp, eHz, eDb, eQ, eFlanke, eKanal };
enum EqTyp { eqAus, eqLowCut, eqHighCut, eqLowShelf, eqHighShelf, eqGlocke, eqNotch, eqBandpass, eqNeigung, eqAllpass };
enum Quelle { qEigen = 0, qModul = 1, qSidechain1 = 13, qSidechain2 = 14, qMidi = 15, qRaster = 16 };
enum Verhalten { vSauber, vVielseitig, vGeschmeidig, vDruckvoll, vRoehrenOpto, vRoehre, vKlassisch, vOpto, vStimme, vMastering, vBus, vPumpen, vEigen, vAnzahl };

enum Betrieb { bLive, bGelernt, bBeste, bGemischt };
enum Global { gEin, gAus, gBypass, gBetrieb, gVorausschau, gStaerke, gMix, gBudget, gOversampling, gWeichheit, gDichte, gAnschlag, gAusklang, gRuhe, gSchaerfe, gFaerbung,
              gLautheit, gDifferenz, gSeite, gBalance, gObergrenze, gRes1, gRes2, gRes3, globale };

const Skala& festeSkala (int art, int fest);     // scale of a fixed module parameter for this kind of module
const Skala& zusatzSkala (int zusatz);
inline bool istEq (int zusatz) { return zusatz >= zEq && zusatz < zEqEnde; }
const Skala& globalSkala (int global);
bool globalBenutzt (int global);                 // the others belong to later stages
bool festBenutzt (int art, int fest);

struct ModulWerte                                // real units
{
    std::array<double, festeJeModul> f {}; std::array<double, zEnde> z {};
    ModulWerte (int art = artLeer);              // start values
    bool operator== (const ModulWerte&) const = default;
};
// Which laboratory values belong to a behaviour. "Eigen" uses the values of the module.
bool gehoertZumVerhalten (int zusatz);
void verhaltenEinsetzen (int verhalten, ModulWerte&);   // writes the values of the behaviour into f and z, only for reading or for opening it
const char* verhaltenSatz (int verhalten);
double notenSchlaege (int wahl);                 // note value in quarter notes, 0 = off
}
