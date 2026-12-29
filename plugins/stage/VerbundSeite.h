#pragma once
#include "PluginProcessor.h"
#include "StageVerbund.h"

// Page "Verbund": what Messen, Level and the song card know about this track, and the main
// microphone tools. Everything is a suggestion with a button, nothing happens by itself.
class VerbundSeite : public juce::Component, private juce::Timer
{
public:
    explicit VerbundSeite (SpatzelinoStageProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override { if (isVisible()) { startTimerHz (4); timerCallback(); } else stopTimer(); }
    std::function<void (const juce::String&)> melde;         // text for the status line

    static SpatzelinoStageProcessor* mitRolle (int rolle);   // main microphone track in this program, nullptr = none or several
private:
    void timerCallback() override;
    void messeStuetze();
    void werteAus();

    SpatzelinoStageProcessor& proc;
    juce::TextButton nimm, nimmAlle, einmessen, einmessenNimm;
    juce::ComboBox rolle;
    juce::Slider mitte;
    juce::String zeile[3], stuetzeText;
    juce::Rectangle<int> feld[3];
    enum class Lauf { aus, nimmtAuf, rechnet, da } lauf = Lauf::aus;
    StageVerbund::Stuetze ergebnis;
};
