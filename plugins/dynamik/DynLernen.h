#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dynamikkern/Karte.h"
#include <mutex>

namespace Dynamik
{
// Learns the song at the input of one instance, calculates ahead and suggests. The recorder is fed by the audio thread,
// everything slow happens on one thread of its own. New results change the sound only while the song stands still.
class Lernwerk
{
public:
    struct Ergebnis                                        // never changed once it exists
    {
        std::shared_ptr<const Dyn::Karte> karte; std::shared_ptr<const Dyn::Analyse> analyse; std::shared_ptr<const Dyn::Vorschau> vorschau; Dyn::Urteil urteil; double unterschied = -1; int versatzMs = 0;      // compared with the time before
    };
    struct Quelle { juce::String kanalUid, instanzId; Dyn::KettenWerte werte; double tempo = 120; Dyn::Umstand umstand; bool lernt = false; };       // what the thread needs to know
    explicit Lernwerk (std::function<Quelle()> q) : quelle (std::move (q)) {}
    ~Lernwerk();

    Dyn::Schreiber schreiber;
    std::shared_ptr<const Ergebnis> stand() const { const std::scoped_lock l (schloss); return ergebnis; }
    bool hatKarte() const { const auto s = stand(); return s && s->karte && s->karte->ms > 0; }
    int nummer() const { return nr.load(); }                // rises with every new result
    bool arbeitet() const { return laufend.load() > 0; }

    // message thread, about five times a second
    void takt (bool songLaeuft, bool export_, bool gebraucht);
    void vergiss();                                        // forget the map. All of these may also be called by an export thread
    void rechneSofort();                                   // blocks: only before an export and in tests
    void frageVorschlag (int klangart); std::shared_ptr<const Dyn::Vorschlag> vorschlag() const { const std::scoped_lock l (schloss); return vor; } bool sucht() const { return suchtV.load(); } void verwirfVorschlag() { const std::scoped_lock l (schloss); vor.reset(); }
    void frageSchwelle (int modul, double db); bool holeSchwelle (int& modul, double& threshold);

    // audio thread, under the callback lock
    const Dyn::Gelerntes* gelerntes() const { return aktiv.get(); }
    bool wartetAufTausch() const { return bereit.load(); }
    void tausche (bool warte);                             // under the callback lock: takes the new curves; waits only in an export

    juce::MemoryBlock gepackt() const { const std::scoped_lock l (schloss); return paket; }
    void lade (const void*, size_t);
private:
    void arbeite (std::function<void()>); void uebernimm (const Quelle&); void rechne (const Quelle&, bool nurKurve = false); void setze (std::shared_ptr<const Ergebnis>);
    std::function<Quelle()> quelle; mutable std::mutex schloss; mutable std::recursive_mutex steuerung; std::atomic<bool> verworfen { false }; std::shared_ptr<const Ergebnis> ergebnis; std::shared_ptr<const Dyn::Vorschlag> vor; juce::MemoryBlock paket;
    std::unique_ptr<Dyn::Gelerntes> aktiv, naechstes; std::atomic<bool> bereit { false }, suchtV { false }, abbruch { false }; std::atomic<int> nr { 0 }, laufend { 0 };
    int stillSeit = 0, ruheSeit = 0, uhr = 0; juce::String gesehen, gerechnetFuer; juce::Time levelZeit; std::atomic<bool> schwelleDa { false }; int schwelleModul = 0; double schwelleWert = 0;
    std::unique_ptr<juce::ThreadPool> pool;
};
juce::String abdruck (const Lernwerk::Quelle&);
int klangartFuer (const juce::String& levelInstrument);
}
