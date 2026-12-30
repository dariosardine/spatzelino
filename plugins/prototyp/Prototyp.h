#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "fundament/HostDaten.h"

// Counts how many automation points the host really sends (JUCE keeps only the last of a block).
struct PrototypHost final : HostDaten
{
    void spatzelinoProcessData (void* daten, int modus) override;
    std::atomic<int> bloeckeMitPunkten { 0 }, punkte { 0 }, hoechstens { 0 }, letzterModus { 0 }, inneresPunkte { 0 };
};

class Prototyp final : public juce::AudioProcessor, private juce::Timer
{
public:
    enum Betrieb { durchlauf, klick, latenz, detektor, kurveSchreiben, kurveLesen, midiAus, abdruck, hallWeg };
    static constexpr int anzahlRegler = 1000, minuten = 10;
    Prototyp();
    ~Prototyp() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { rechne (b, m); }
    void processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) override { rechne (b, m); }
    bool supportsDoublePrecisionProcessing() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Spatzelino Prototyp"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Standard"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &host; }

    juce::String bericht();
    void befehl (const juce::String& zeile);             // "<Nr. or * or channel name> <parameter> <value>"
    static double sollKurve (double sekunden) { return 0.5 + 0.45 * std::sin (juce::MathConstants<double>::twoPi * sekunden / 2.0); }
    int nummer = 0;
    juce::AudioParameterChoice* betrieb = nullptr;

private:
    template <typename T> void rechne (juce::AudioBuffer<T>&, juce::MidiBuffer&);
    void timerCallback() override;
    void leereAbdruck();
    static juce::File ordner();

    const std::uint64_t besitzer = Verzeichnis::neueId();
    int platz = -1;
    PrototypHost host;
    juce::AudioParameterInt *versatz = nullptr, *kartengroesse = nullptr;
    juce::AudioParameterFloat *kurve = nullptr, *anzeige = nullptr;

    double fs = 48000; int block = 0;
    std::vector<double> schlange; size_t zeiger = 0;                       // delay line for "latenz"
    std::atomic<std::int64_t> position { 0 }; std::atomic<bool> laeuft { false };
    bool liefVorher = false; int naechsterBlock = 0;
    // detector
    std::atomic<int> klicks { 0 }, klickMin { 0 }, klickMax { 0 }, klickZuletzt { 0 };
    // buses
    struct Bus { std::atomic<int> kanaele { 0 }; std::atomic<float> spitze { 0 }; };
    std::array<Bus, 3> ein; std::array<Bus, 2> aus;
    // curve
    std::atomic<int> gelesen { 0 }, geschrieben { 0 }; std::atomic<double> fehlerSumme { 0 }, fehlerMax { 0 };
    // fingerprint: two passes over the song, frames of 10 ms
    struct Rahmen { double energie = 0; std::uint64_t pruef = 0; int n = 0; };
    std::array<std::vector<Rahmen>, 2> spuren; int lauf = 1; std::atomic<int> laeufe { 0 }; int rahmenlaenge = 441;
    std::atomic<int> noten { 0 }, bloeckeOffline { 0 }, latenzWechsel { 0 };
    std::atomic<double> standMs { 0 }; juce::int64 befehlZeit = 0; juce::String letzterBericht; int takt = 0;
    std::atomic<std::uint32_t> prozessor { 0 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Prototyp)
};
