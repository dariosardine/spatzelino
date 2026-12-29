#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <functional>
#include <vector>
class LevelProzessor;

// All Spatzelino Level instances of the open project. Cubase keeps every instance of a plugin in one
// process, so they can talk directly. Message thread only, except the three switches.
namespace Verbund
{
constexpr double gleichGenug = 0.03;      // dB. The gain knob has steps of 0.01 and the saved measurement is packed, so less than this is no news
    void melde (LevelProzessor*, bool an);
    std::vector<LevelProzessor*> alle();                                 // in the order of the mixer
    LevelProzessor* vorgaenger (const LevelProzessor&);                  // the first Level on the same channel, before this one

    struct Zeile
    {
        LevelProzessor* p; juce::String name, instrument, status, warnung;
        juce::uint32 farbe = 0; double gemessen = -200, gain = 0, vorschlag = 0, ziel = 0, danach = -200; bool kannAnwenden = false, bus = false; int gruppe = 0;
    };
    std::vector<Zeile> uebersicht();

    void lerneAlle();                                                    // buses wait until the single tracks are applied
    void beendeAlle();
    int  wendeAlleAn();                                                  // number of tracks that were changed
    bool busWartet (const LevelProzessor&);

    // Groups: one gain, one ride, one silence for all members. 0 = no group
    std::vector<LevelProzessor*> gruppe (int nr);
    int freieGruppe();
    void koppele (const std::vector<LevelProzessor*>&, int nr);
    bool wendeGruppeAn (int nr, LevelProzessor& fuehrt);
    struct Paar { LevelProzessor* a; LevelProzessor* b; };
    std::vector<Paar> paare();                                           // found by name, a suggestion

    // switches for the whole project: 1 ride, 2 silence, 4 everything
    enum Aus { ausRide = 1, ausStille = 2, ausAlles = 4 };
    std::atomic<int>& zentral();

    struct TeilVorschlag { double ab; int art; double pegel; };
    std::vector<TeilVorschlag> songteile (const LevelProzessor& ich);    // from loudness and instrumentation of all tracks

    juce::String bericht();                                              // plain text table
    juce::File schreibeBericht();
}
