#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "fundament/HostDaten.h"

// Test plugin: never changes the sound. It only shows what the host tells a plugin.
class TestProzessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    TestProzessor();
    ~TestProzessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    bool supportsDoublePrecisionProcessing() const override { return true; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Standard"; }   // the validator demands a name
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &hostDaten; }

    int platzNummer() const noexcept { return platz; }

private:
    void timerCallback() override;
    void veroeffentlicheIds();
    template <typename T> void leereUebrige (juce::AudioBuffer<T>&);

    const std::uint64_t besitzer = Verzeichnis::neueId();
    int platz = -1;
    juce::CriticalSection idSperre;
    juce::String projektId = juce::Uuid().toDashedString(), instanzId = juce::Uuid().toDashedString();
    HostDaten hostDaten;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TestProzessor)
};
