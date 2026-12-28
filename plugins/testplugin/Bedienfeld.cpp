#include "Bedienfeld.h"
#define U8(x) juce::String::fromUTF8 (x)

namespace { constexpr int zeile = 40, oben = 92, unten = 76, seite = 20; }

TestBedienfeld::TestBedienfeld (TestProzessor& p) : AudioProcessorEditor (p), prozessor (p)
{
    setLookAndFeel (&Look::shared());
    antworten = Bericht::antworten (prozessor.platzNummer());
    meldung = U8 ("Kopiert den Bericht aller Testplugins und speichert ihn unter Dokumente/Spatzelino.");
    knopf.onClick = [this] { kopiere(); };
    addAndMakeVisible (knopf);
    setSize (680, oben + zeile * (int) antworten.size() + unten);
    startTimerHz (4);
}

TestBedienfeld::~TestBedienfeld() { setLookAndFeel (nullptr); }

juce::File TestBedienfeld::berichtDatei()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Spatzelino").getChildFile ("Testbericht.txt");
}

void TestBedienfeld::kopiere()
{
    const auto t = Bericht::text (prozessor.platzNummer());
    juce::SystemClipboard::copyTextToClipboard (t);
    const auto f = berichtDatei();
    const bool ok = f.getParentDirectory().createDirectory().wasOk() && f.replaceWithText (t);
    meldung = ok ? U8 ("Kopiert und gespeichert.") : U8 ("Kopiert. Speichern unter Dokumente/Spatzelino ging nicht.");
    repaint();
}

void TestBedienfeld::timerCallback()
{
    antworten = Bericht::antworten (prozessor.platzNummer());
    repaint();
}

void TestBedienfeld::resized() { knopf.setBounds (getWidth() - seite - 170, getHeight() - unten + 20, 170, 36); }

void TestBedienfeld::paint (juce::Graphics& g)
{
    using namespace Look;
    g.fillAll (C::window);
    g.setColour (C::text); g.setFont (font (22.0f, 2));
    g.drawText ("Spatzelino Testplugin", seite, 18, getWidth() - 2 * seite, 28, juce::Justification::centredLeft);
    g.setColour (C::muted); g.setFont (font (14.0f));
    g.drawText (U8 ("Zeigt nur an, was Cubase meldet. Der Ton bleibt unverändert."), seite, 48, getWidth() - 2 * seite, 20, juce::Justification::centredLeft);

    card (g, juce::Rectangle<float> (seite, oben - 10.0f, (float) getWidth() - 2 * seite, (float) zeile * (float) antworten.size() + 10.0f));
    int y = oben - 5;
    for (auto& a : antworten)
    {
        const auto farbe = a.stand == Bericht::Stand::ja ? C::value : a.stand == Bericht::Stand::nein ? C::warn : a.stand == Bericht::Stand::teils ? C::amber : C::muted.withAlpha (0.5f);
        const auto kreis = juce::Rectangle<float> (seite + 16.0f, (float) y + zeile * 0.5f - 5.0f, 10.0f, 10.0f);
        g.setColour (farbe);
        if (a.stand == Bericht::Stand::wartet) g.drawEllipse (kreis.reduced (0.75f), 1.5f); else g.fillEllipse (kreis);
        g.setColour (C::muted); g.setFont (font (14.0f));
        g.drawText (a.frage, seite + 38, y, 240, zeile, juce::Justification::centredLeft);
        g.setColour (C::text); g.setFont (font (14.0f, 1));
        g.drawText (a.antwort, seite + 285, y, getWidth() - 2 * seite - 300, zeile, juce::Justification::centredLeft, true);
        y += zeile;
    }
    g.setColour (C::muted); g.setFont (font (13.0f));
    g.drawFittedText (meldung, seite, getHeight() - unten + 18, getWidth() - 2 * seite - 190, 40, juce::Justification::centredLeft, 2);
}
