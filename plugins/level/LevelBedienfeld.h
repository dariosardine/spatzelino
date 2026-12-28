#pragma once
#include "LevelProzessor.h"
#include "oberflaeche/Look.h"

class LevelBedienfeld final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit LevelBedienfeld (LevelProzessor&);
    ~LevelBedienfeld() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void aktualisiere();                         // also used by the tests

private:
    using APVTS = juce::AudioProcessorValueTreeState;
    struct Regler
    {
        juce::Slider s; juce::String name;
        std::unique_ptr<APVTS::SliderAttachment> a;
    };
    struct Auswahl { juce::ComboBox b; std::unique_ptr<APVTS::ComboBoxAttachment> a; };
    struct Schalter { juce::TextButton b; std::unique_ptr<APVTS::ButtonAttachment> a; };

    void timerCallback() override;
    void baue (Regler&, const char* id, const char* name, const char* hilfe, bool bipolar = false);
    void baue (Auswahl&, const char* id, const char* hilfe);
    void baue (Schalter&, const char* id, const char* text, const char* hilfe);
    void zeichneLernen (juce::Graphics&);
    void zeichneAnzeige (juce::Graphics&);
    void zeichneVergleich (juce::Graphics&);
    void zeichneCheck (juce::Graphics&);
    juce::String einheit() const;

    LevelProzessor& p;
    juce::TooltipWindow hilfe { this, 600 };
    Regler gain, ziel, anteil, spitzen, lowcut, slaute, toleranz, vunull;
    Auswahl messwert, messart, stereo;
    Schalter spitzenAn, lowcutAn, raster, pregain;
    juce::TextButton lernen, anwenden, zurueck { juce::String::fromUTF8 ("↶") }, vor { juce::String::fromUTF8 ("↷") }, sperre { "Sperren" }, alles { juce::String::fromUTF8 ("Zurücksetzen") };

    Pegel::Ergebnis erg;
    std::vector<float> kurve;                    // learned level for the picture, dB
    std::vector<float> letzteWerte; int letztesEnde = -1; bool letztesLernen = false; int takt = 0;
    float anzeigeEin[2] { -100, -100 }, anzeigeAus[2] { -100, -100 }, halteAus = -100; int halten = 0;
    double anzeigeRms = -100;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelBedienfeld)
};
