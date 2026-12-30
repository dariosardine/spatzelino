#pragma once
#include "DynProzessor.h"
#include "Vorlagen.h"
#include "oberflaeche/Look.h"

namespace Dynamik
{
using Rechteck = juce::Rectangle<float>;
juce::Colour modulFarbe (int modul);
juce::String modulName (const Prozessor&, int modul);

// One value of the plugin: knob or choice. Works the same everywhere (see "Handgriffe" in the plan).
class Feld final : public juce::Component, public juce::SettableTooltipClient
{
public:
    struct Bindung { const Dyn::Skala* skala = nullptr; std::function<double()> lies; std::function<void (double)> setze; int regler = -1, modul = -1, zusatz = -1; juce::String name; };
    explicit Feld (Prozessor&);
    void binde (Bindung);
    void bindeFest (int modul, int fest); void bindeGlobal (int global); void bindeZusatz (int modul, int zusatz);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override; void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override; void mouseEnter (const juce::MouseEvent&) override { repaint(); } void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void pruefe();                               // repaints if the value has changed
    Bindung b; std::function<juce::String()> live; Feld* gegenlaeufig = nullptr; bool fremdbestimmt = false;   // greyed: the behaviour decides
private:
    void setze (double); void anfang(); void ende(); void tippe(); void menue(); void waehle();
    Prozessor& p; double startNorm = 0, zuletzt = -1e9, gegenStart = 0; juce::String zuletztLive; bool zieht = false, gegen = false; std::unique_ptr<juce::TextEditor> eingabe; juce::int64 radZeit = 0;
    friend class Bedienfeld;
};

class Knopf final : public juce::TextButton                    // click switches, holding listens for a moment
{
public:
    std::function<void (bool)> halten; std::function<bool()> an;
    void mouseDown (const juce::MouseEvent& e) override { juce::TextButton::mouseDown (e); if (halten && e.mods.isLeftButtonDown()) { war = an(); seit = juce::Time::getMillisecondCounter(); if (! war) halten (true); } }
    void mouseUp (const juce::MouseEvent& e) override { juce::TextButton::mouseUp (e); if (halten && seit != 0) { if (war || juce::Time::getMillisecondCounter() - seit > 350) halten (false); seit = 0; } }
private:
    bool war = false; juce::uint32 seit = 0;
};

class Bild final : public juce::Component, public juce::SettableTooltipClient       // what came in, what every module did, the sum
{
public:
    explicit Bild (Prozessor& pr) : p (pr) { setTooltip (u ("Grau: Pegel am Eingang. Farbig: was jedes Modul wegnimmt. Weiß: Summe.\nMausrad: Zoom. Klick auf die Skala rechts: anderer Bereich.")); }
    void paint (juce::Graphics&) override; void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override; void mouseDown (const juce::MouseEvent&) override;
    bool neues() { const auto j = p.spalte.load(); const bool n = j != gesehen && ! steht; gesehen = j; return n; }      // something to draw?
    bool ganzerSong = false, steht = false; double sekunden = 6; int skalaWahl = 1;
    juce::String zusammenfassung (int modul) const;                                  // a sentence from the last ten seconds
private:
    void maleSong (juce::Graphics&, Rechteck); juce::Image puffer; Prozessor& p; std::int64_t gehalten = 0, gesehen = -1;
};

class Kurvenbild final : public juce::Component, public juce::SettableTooltipClient  // static curve with a point that runs along, or the filters of the control signal
{
public:
    explicit Kurvenbild (Prozessor& pr) : p (pr) {}
    void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override; void mouseDoubleClick (const juce::MouseEvent&) override; void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    int modul = 0; bool eq = false; int band = 0; std::function<void()> bandGewaehlt;
private:
    Rechteck flaeche() const { return getLocalBounds().toFloat().reduced (8); }
    float xHz (double hz) const; double hzX (float x) const; int bandBei (juce::Point<float>) const; void gesten (bool);
    Prozessor& p; int zieht = -1; double t0 = 0, r0 = 0;
};

class Modulreihe final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Modulreihe (Prozessor& pr) : p (pr) { setTooltip (u ("Klick öffnet ein Modul, Ziehen ändert die Reihenfolge. Rechtsklick: verdoppeln, löschen, Weg.")); }
    void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override;
    int offen = 0; std::function<void (int)> waehle;           // -1 = the whole plugin
private:
    std::vector<std::pair<Rechteck, int>> karten() const;      // module, -1 whole, -2 plus
    Prozessor& p; int gezogen = -9; float zugX = 0; bool bewegt = false;
};

class Liste final : public juce::Component                      // presets
{
public:
    explicit Liste (Prozessor&); ~Liste() override { delete dialog.getComponent(); }
    void paint (juce::Graphics&) override; void resized() override; void mouseDown (const juce::MouseEvent&) override; void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void neu(); std::function<void()> geladen;
private:
    juce::Component::SafePointer<juce::Component> dialog; std::vector<int> treffer() const; juce::StringArray gruppen() const; Prozessor& p; std::vector<Vorlagen::Eintrag> e; juce::TextEditor suche; juce::TextButton sichern; juce::String gruppe { "Alle" }; float rolle = 0; juce::String zuletzt;
};

class Lernseite final : public juce::Component, public juce::SettableTooltipClient        // the learned song: picture, suggestion, warnings, values
{
public:
    explicit Lernseite (Prozessor&);
    void paint (juce::Graphics&) override; void resized() override; void mouseDown (const juce::MouseEvent&) override; void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override; juce::String getTooltip() override;
    void takt();                                                   // ten times a second
    std::function<void()> uebernommen; std::function<int()> offenesModul;
private:
    void maleSong (juce::Graphics&, Rechteck); void nimmVorschlag(); double zielDb() const { return ziel; }
    Prozessor& p; Feld betrieb, weich, art, fenster, budget, zielFeld; juce::TextButton suche, nehmen, verwerfen, zielKnopf, vergessen; double ziel = 3; int gemalt = -1; juce::String zuletzt; float rolle = 0; std::vector<bool> an; std::shared_ptr<const Dyn::Vorschlag> vor;
    struct Ort { Rechteck r; int was, nr; juce::String hilfe; }; std::vector<Ort> orte; std::vector<float> bildE, bildG; int bildNr = -1; double sprungSek = -1;
};

class Bedienfeld final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Bedienfeld (Prozessor&);
    ~Bedienfeld() override;
    void paint (juce::Graphics&) override; void resized() override;
    enum Ansicht { aufgabe, moduleSeite, labor, lernen };
    void zeige (int ansicht); void oeffne (int modul); void zeigeLabor (int seite);          // also for the tests
    void rechneProbe (bool sofort = false);
    static constexpr int breite = 1120, hoehe = 740, bildHoehe = 236;
private:
    struct Inhalt final : juce::Component { Bedienfeld& f; explicit Inhalt (Bedienfeld& b) : f (b) {} void paint (juce::Graphics& g) override { f.malStart = juce::Time::getMillisecondCounterHiRes(); f.male (g); } void paintOverChildren (juce::Graphics&) override { f.malZeit += 0.1 * (juce::Time::getMillisecondCounterHiRes() - f.malStart - f.malZeit); } };
    double takt = 33, letzterTakt = 0, malStart = 0, malZeit = 0;
    void timerCallback() override; void male (juce::Graphics&); void ordne(); void baueFelder(); void mehrMenue(); void knopf (juce::TextButton&, const char* text, const char* hilfe, std::function<void()>);
    void hoere (Knopf&, const char* text, const char* hilfe, int art); Feld& feld (int i); int hoeheJetzt() const;
    Prozessor& p; juce::Component::SafePointer<juce::Component> dialog; Inhalt inhalt; Bild bild; Kurvenbild kurve; Modulreihe reihe; Liste liste; Lernseite lernseite; juce::OwnedArray<Feld> felder; int benutzt = 0; std::vector<std::pair<juce::String, Rechteck>> titel;
    juce::Component reiterLeiste; juce::TextButton reiter[4], seiten[7], zurueck, vor, ab, abKopie, mehr, oeffnen, makeup, bassHilfe, einsingen, polL, polR, songKnopf, haltKnopf; Knopf diff, vergleich, stSignal, ausloeser, ausserhalb, modulDiff, lupe;
    juce::TooltipWindow tipps { &inhalt, 600 };
    int modul = 0, laborSeite = 0, uhr = 0, module0 = -1; juce::String satz, gemalt; Dyn::ModulWerte klirrWerte; Dyn::Klirr klirr; float stimmeGemalt = 0, kurvePunkt = 0, reiheStand = -1; juce::String kurveFuer; bool kompaktGemalt = false;
    struct Probe { bool da = false; double klirr = 0, attack = 0, release = 0, hz = 41.2, klirrHold = 0, hold = 0; juce::String woher; } probe; juce::String probeFuer; std::shared_ptr<std::atomic<int>> probeNr = std::make_shared<std::atomic<int>> (0);
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Bedienfeld)
};
}
