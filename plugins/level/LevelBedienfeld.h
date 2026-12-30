#pragma once
#include "LevelProzessor.h"
#include "Uebersicht.h"
#include "Zeitleiste.h"
#include "oberflaeche/Look.h"

class LevelBedienfeld final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int breite = 1120, hoehe = 772;
    explicit LevelBedienfeld (LevelProzessor&);
    ~LevelBedienfeld() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (Look::C::window); }
    void aktualisiere();                         // also used by the tests
    void zeigeReiter (int);                      // 0 ride, 1 pauses, 2 measuring, 3 before and after
    void zeigeAlleSpuren (bool);
    static double zufallChance (int richtig, int runden);   // how often pure guessing gets at least this many

private:
    using APVTS = juce::AudioProcessorValueTreeState;
    struct Regler final : juce::Slider
    {
        juce::String id, name; LevelProzessor* p = nullptr; std::unique_ptr<APVTS::SliderAttachment> a;
        void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && menue) menue(); else juce::Slider::mouseDown (e); }
        std::function<void()> menue;
    };
    struct Auswahl { juce::ComboBox b; juce::String id; std::unique_ptr<APVTS::ComboBoxAttachment> a; };
    struct Schalter { juce::TextButton b; juce::String id; std::unique_ptr<APVTS::ButtonAttachment> a; };
    struct Inhalt final : juce::Component { LevelBedienfeld& f; explicit Inhalt (LevelBedienfeld& x) : f (x) {} void paint (juce::Graphics& g) override { f.zeichne (g); } };

    void timerCallback() override;
    void ordneAn();
    void baue (Regler&, const char* id, const char* name, const char* hilfe, bool bipolar = false);
    void baue (Auswahl&, const char* id, const char* hilfe);
    void baue (Schalter&, const char* id, const char* text, const char* hilfe);
    void knopf (juce::TextButton&, const juce::String& text, const char* hilfe, std::function<void()>);
    void schlossMenue (const juce::String& id, juce::Component&);
    void vorlagenMenue();
    void mehrMenue();
    void speichereVorlage();
    void ladeReferenz();
    void blindtest (int antwort);                // -1 start or stop, 0 before, 1 with the plugin
    void zeichne (juce::Graphics&);
    void zeichneLernen (juce::Graphics&);
    void zeichneAnzeige (juce::Graphics&);
    void zeichneVergleich (juce::Graphics&);
    void zeichneMarken (juce::Graphics&);
    bool rideAnGrenze (juce::Graphics&, int);
    juce::String einheit() const;
    bool rideAktiv() const { return p.wert ("ride") > 0.5 && ! p.bearbeitung()->gewollt; }

    LevelProzessor& p;
    Inhalt inhalt { *this };
    juce::TooltipWindow hilfe { &inhalt, 600 };
    Zeitleiste leiste; Uebersicht spuren;
    Regler gain, ziel, anteil, spitzen, lowcut, slaute, toleranz, vunull, spanne, hoch, runter, zeitebene, tempoHoch, tempoRunter, dynamik, schutz, staerke, weich,
           stilleDb, pauseSchwelle, pauseKurz, schliessen, oeffnen, vorlauf, nachlauf, abstand, atmer, atmerEmpf, kSchwelle, kRatio, kKnie, musik, musikGrenze, bass, bassHz;
    Auswahl messwert, messart, stereo, autoModus;
    Schalter spitzenAn, lowcutAn, raster, pregain, ride, tempoGleich, toene, stille, live;
    juce::TextButton lernen, abschnitt, anwenden, zurueck, vor, sperre, mehr, ab, vorlage, vorschlag, alleSpuren, reiter[5], hoerDiff, hoerVorher, gewollt, zoomPlus, zoomMinus, zoomAlles, blind, blindMit, blindOhne;
    std::vector<Regler*> regler; std::vector<Schalter*> schalter; std::vector<Auswahl*> auswahlen;
    int tab = 0; bool alle = false;
    int blindRunde = 0, blindRichtig = 0, blindJetzt = 0; juce::String blindText;
    static constexpr int blindRunden = 10;
    std::unique_ptr<juce::FileChooser> waehler; std::unique_ptr<juce::AlertWindow> frage;

    Pegel::Ergebnis erg, ergNach; Pegel::Schwankung schwankung; double nachSpanne = 0, vorSpanne = 0;
    juce::String meldung; int meldungZeit = 0, takt = 0;
    float anzeigeEin[2] { -100, -100 }, anzeigeAus[2] { -100, -100 }, halteAus = -100; int halten = 0;
    double anzeigeRms = -100;
    Spurdaten::Regelung echt; bool echtDa = false; juce::uint32 echtGelesen = 0;      // what Spatzelino Dynamik on this track really does
    const void* schwankungFuer = nullptr; std::vector<float> schwankungWerte;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelBedienfeld)
};
