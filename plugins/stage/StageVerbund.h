#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <vector>

class SpatzelinoStageProcessor;

// Connection to the other Spatzelino plugins (message thread). Everything read here is a
// suggestion or a display: nothing changes the sound before Dario clicks.
//   from Messen: Balance.xml (level suggestion per track), Songkarte.xml (key, tempo)
//   from Level:  Spurdaten (instrument, gain, loudness of the track)
//   to all:      Buehne.xml (position, distance in metres, instrument, group, room)
namespace StageVerbund
{
    struct Vorschlag
    {
        juce::String name, rolle; double lufs = -200, weg = 0, vorschlag = 0; bool hatWeg = false;
        juce::String marke() const { return name + "|" + juce::String (lufs, 1) + "|" + (hatWeg ? juce::String (weg, 1) : juce::String ("-")) + "|" + juce::String (vorschlag, 1); }
    };
    struct Karte { juce::String ton; double bpm = 0; juce::String text() const; };

    void tick();                                             // about once per second
    const std::vector<Vorschlag>& balance();                 // newest file of Messen (empty when older than a day)
    const Karte& karte();
    bool eindeutig (const juce::String& spur, Vorschlag& out);     // false: unknown or two tracks with this name
    enum class Lage { keine, nichtsZuTun, offen, uebernommen };
    Lage lage (SpatzelinoStageProcessor&, Vorschlag& out);
    bool uebernimm (SpatzelinoStageProcessor&);              // one track; the caller sets the undo point
    int  uebernimmAlle();                                    // all open suggestions, one undo step

    struct AusLevel { bool da = false; juce::String instrument; float gain = 0, laut = -200; };
    AusLevel level (SpatzelinoStageProcessor&);

    juce::File ordner();
    void schreibeBuehne();

    // ---- where does a spot microphone sit in the main microphone? -------------------------
    // Records a few seconds of the spot and of the main pair, finds the spot in both channels
    // by cross-correlation and turns level and time difference into a pan position.
    struct Stuetze { double pan = 0, abstandMs = 0, sicher = 0; bool gut = false; };
    Stuetze findeStuetze (const std::vector<float>& stuetze, const std::vector<float>& links, const std::vector<float>& rechts, double rate);
}

// Short recording of the input, stamped with the song position (audio thread writes, no locks)
class Mitschnitt
{
public:
    void starte (int samples);                               // message thread
    void nimm (const double* l, const double* r, int n, juce::int64 zeit) noexcept;     // audio thread
    bool laeuft() const noexcept { return an.load (std::memory_order_acquire); }
    bool fertig() const noexcept { return voll.load (std::memory_order_acquire); }
    double anteil() const noexcept { return soll > 0 ? (double) stand.load() / soll : 0; }
    void stop() noexcept { an.store (false); }
    juce::int64 beginn() const noexcept { return anfang; }
    const std::vector<float>& kanal (int ch) const noexcept { return ton[ch]; }
private:
    std::vector<float> ton[2];
    std::atomic<bool> an { false }, voll { false };
    std::atomic<int> stand { 0 };
    int soll = 0; juce::int64 anfang = 0;
};
