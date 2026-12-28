#pragma once
#include "Prozessor.h"
#include "Bericht.h"
#include "oberflaeche/Look.h"

class TestBedienfeld final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TestBedienfeld (TestProzessor&);
    ~TestBedienfeld() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    static juce::File berichtDatei();

private:
    void timerCallback() override;
    void kopiere();
    TestProzessor& prozessor;
    std::vector<Bericht::Antwort> antworten;
    juce::TextButton knopf { "Bericht kopieren" };
    juce::String meldung;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TestBedienfeld)
};
