#pragma once
#include "LevelProzessor.h"
#include "oberflaeche/Look.h"

// The song from left to right: level, ride curve, muted pauses, breaths, song parts. Everything is edited here.
class Zeitleiste final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Zeitleiste (LevelProzessor&);
    void aktualisiere (const Pegel::Ergebnis&);  // called by the window timer
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { ueber = -1; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void zeigeAlles();
    void zoom (double faktor, double um = -1);
    void schlageTeileVor();
    const Pegel::Fahrt* kurve() const { return fahrt.get(); }
    static juce::String teilName (int art);
    static juce::String zeit (double s, bool zehntel = false);

private:
    juce::Rectangle<int> flaeche() const { return getLocalBounds().withTrimmedTop (20).withTrimmedBottom (18); }
    double sekunde (int x) const { return t0 + (t1 - t0) * x / juce::jmax (1, getWidth()); }
    float xBei (double t) const { return (float) ((t - t0) / (t1 - t0) * getWidth()); }
    float yBei (double db) const { const auto f = flaeche(); return (float) juce::jmap (juce::jlimit (-66.0, 0.0, db), -66.0, 0.0, (double) f.getBottom(), (double) f.getY() + 2); }
    float yRide (double db) const { const auto f = flaeche(); return (float) ((double) f.getCentreY() - juce::jlimit (-13.0, 13.0, db) / 13.0 * (f.getHeight() / 2 - 4)); }
    int einheitBei (juce::Point<int>) const;
    int teilBei (double t) const;
    void teilMenue (int nr, double t);
    void menue (const juce::MouseEvent&);
    void korrigiere (double von, double bis, std::function<void (Pegel::Korrektur&)>);

    LevelProzessor& p;
    std::shared_ptr<const Pegel::Fahrt> fahrt; bool vorlaeufig = false;
    Pegel::Ergebnis erg;
    double t0 = 0, t1 = 60, laenge = 0; bool vonHand = false;
    std::vector<float> bild; double bildT0 = -1, bildT1 = -1; int bildStand = -1, bildEnde = -1, bildBreite = 0;
    std::vector<float> zustand;
    int ueber = -1, zieht = -1, ziehtTeil = -1; double ziehtDb = 0, ziehtStart = 0; double auswahlVon = -1, auswahlBis = -1; bool waehlt = false, schiebt = false; double schiebtT0 = 0;
    double teilZeit = 0; double letzterKopf = -1;
};
