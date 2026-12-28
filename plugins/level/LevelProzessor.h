#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "fundament/HostDaten.h"
#include "klangkern/Pegelmessung.h"

// Spatzelino Level, phase 1: measure, fixed gain, protection of the peaks.
// Basic rules: without a click the sound never changes; at 0 dB the samples are not touched at all.
class LevelProzessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    static constexpr int klangversion = 1;       // raise it only if the sound of old projects would change

    LevelProzessor();
    ~LevelProzessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override           { verarbeite (b, false); }
    void processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer&) override          { verarbeite (b, false); }
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override   { verarbeite (b, true); }
    void processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer&) override  { verarbeite (b, true); }
    bool supportsDoublePrecisionProcessing() const override { return true; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypass; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Spatzelino Level"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Standard"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &hostDaten; }

    //==============================================================================
    // For the window (message thread)
    juce::AudioProcessorValueTreeState werte;
    double wert (const char* id) const { return (double) werte.getRawParameterValue (id)->load(); }

    void lerneNeu();                             // waits for playback, then measures
    void beendeLernen();
    bool lernt() const noexcept { return lerner.laeuft(); }
    bool vorlaeufig() const noexcept { return lerner.laeuft(); }
    bool hatGelernt() const noexcept { return lerner.ende() > 0; }
    bool spielt() const noexcept { return laeuft.load(); }
    bool filterGeaendert() const;                // low cut or S sounds changed after learning
    Pegel::Ergebnis ergebnis() const;            // calculated from the learned points and the controls
    bool wendeAn();                              // sets the gain (or notes the pre-gain), false = locked or nothing to do
    double preGain() const noexcept { return preEingerechnet; }

    bool gesperrt() const noexcept { return sperre; }
    void setzeSperre (bool s) { sperre = s; }

    // history: the window reports settled states, undo and redo walk through them
    void merkeStand();
    bool kannZurueck() const { return stelle > 0; }
    bool kannVor() const { return stelle + 1 < (int) verlauf.size(); }
    void zurueck();
    void vor();
    void setzeAllesZurueck();
    void rasteEin();                             // grid on: the knob shows the gain that is really used

    enum class Garantie { bitPerfekt, verlustfrei, eineRundung, stumm };
    Garantie garantie() const;

    std::atomic<bool> fensterOffen { false };
    std::atomic<float> pegelEin[2] {}, pegelAus[2] {};   // highest sample since the last look
    std::atomic<float> rmsEin { 0 };
    std::atomic<bool> ungueltig { false };       // the input delivered NaN or infinity: muted
    int platzNummer() const noexcept { return platz; }
    Pegel::Lerner lerner;

private:
    void timerCallback() override;
    template <typename T> void verarbeite (juce::AudioBuffer<T>&, bool umgangen);
    static juce::AudioProcessorValueTreeState::ParameterLayout parameter();
    double sollFaktor (bool umgangen) const noexcept;

    struct Stand { std::vector<float> w; double pre; bool operator== (const Stand& o) const { return w == o.w && juce::exactlyEqual (pre, o.pre); } };
    Stand jetzt() const;
    void stelleHer (const Stand&);

    HostDaten hostDaten;
    const std::uint64_t besitzer = Verzeichnis::neueId();
    int platz = -1;
    juce::AudioProcessorParameter* bypass = nullptr;
    std::atomic<float>* pGain = nullptr; std::atomic<float>* pRaster = nullptr; std::atomic<float>* pBypass = nullptr;

    juce::CriticalSection zustandSperre;
    juce::String projektId = juce::Uuid().toDashedString(), instanzId = juce::Uuid().toDashedString();
    std::atomic<double> preEingerechnet { 0 };
    std::atomic<bool> sperre { false };
    Pegel::Lerner::Filter gelerntMit;
    std::vector<Stand> verlauf; int stelle = -1;

    // audio thread
    double faktor = 1, schritt = 0, zielFaktor = 1; int rampe = 0, rampenLaenge = 960;
    std::atomic<bool> frisch { true }; std::int64_t freieZeit = 0;
    std::atomic<bool> laeuft { false };
    std::atomic<std::int64_t> letztePosition { 0 };
    double rate = 48000;
    bool warAmSpielen = false; int stillSeit = 0;
    juce::MemoryBlock gepackt; int gepacktFuer = -1; std::atomic<int> datenStand { 0 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelProzessor)
};
