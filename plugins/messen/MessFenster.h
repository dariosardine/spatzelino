#pragma once
#include "Anzeigen.h"

// The window: pages of displays, a page of your own, and the same pages in a second window for another screen.
class Seiten : public juce::Component
{
public:
    Seiten (MessProzessor&, Blick&, bool zweites);
    void zeige (int seite); int seite() const { return jetzt; }
    void paint (juce::Graphics&) override {}
    void resized() override;
    void bildNeu(); int brauchtRoh() const;
    struct Platz { const char* id; float x, y, w, h; }; struct Seite { const char* name; std::vector<Platz> l; };
    static const std::vector<Seite>& alle(); void baueFrei();
private:
    MessProzessor& p; Blick& b; int jetzt = -1; bool zweit; std::vector<std::unique_ptr<Anzeige>> l; std::vector<juce::Rectangle<float>> r; Anzeige* gross = nullptr; std::vector<std::unique_ptr<juce::TextButton>> tausch;
};
class MessFenster : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MessFenster (MessProzessor&); ~MessFenster() override;
    void paint (juce::Graphics&) override; void resized() override;
    void timerCallback() override; void zeige (int s); void lies (bool langsam);
    Blick b;
private:
    void hoerMenue(); void mehrMenue(); void knopf (juce::TextButton&, const juce::String&, const char*, std::function<void()>);
    MessProzessor& p; Seiten seiten; std::vector<std::unique_ptr<juce::TextButton>> reiter; juce::TextButton hoeren, halten, neu, mehr; juce::TooltipWindow tips { this, 600 };
    struct Zweites; std::unique_ptr<Zweites> zweites; int uhr = 0, refStand = -1, kernStand = -1; size_t gemessen = 0; double hoerSeit = 0; std::unique_ptr<juce::FileChooser> wahl;
};
