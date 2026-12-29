#pragma once
#include "LevelProzessor.h"
#include "oberflaeche/Look.h"

// All tracks with Spatzelino Level: learn and apply together, groups, switches for the project, report
class Uebersicht final : public juce::Component
{
public:
    explicit Uebersicht (LevelProzessor&);
    void aktualisiere();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    static juce::Colour gruppenFarbe (int nr) { return Look::groupPalette (nr * 5 + 1); }

private:
    juce::TextButton& knopf (juce::TextButton&, const char* text, const char* hilfe);
    void zeilenMenue (const Verbund::Zeile&);
    int zeilenHoehe() const { return 26; }
    juce::Rectangle<int> liste() const { return getLocalBounds().withTrimmedTop (92).withTrimmedBottom (54); }

    LevelProzessor& p;
    juce::TextButton namen, lernen, anwenden, paare, kit, rideAus, stilleAus, allesAus, bericht;
    std::vector<Verbund::Zeile> zeilen; std::set<LevelProzessor*> gewaehlt;
    int start = 0; juce::String meldung; int meldungZeit = 0;
};
