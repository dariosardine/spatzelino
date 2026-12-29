#include "VerbundSeite.h"
#include "SharedStage.h"
#include "oberflaeche/Look.h"

namespace
{
    juce::String T (const char* s) { return juce::String::fromUTF8 (s); }
    juce::String zahl (double v, int stellen = 1, bool plus = true)
    { return (plus && v > 0 ? "+" : "") + juce::String (v, stellen).replaceCharacter ('.', ',').replaceCharacters ("-", juce::String::fromUTF8 ("−")); }
}

VerbundSeite::VerbundSeite (SpatzelinoStageProcessor& p) : proc (p)
{
    auto knopf = [this] (juce::TextButton& b, const char* text, const char* tip)
    { b.setButtonText (T (text)); b.setTooltip (T (tip)); b.setMouseClickGrabsKeyboardFocus (false); addAndMakeVisible (b); };
    knopf (nimm, "Übernehmen", "Stellt den Pegel dieser Spur nach dem Vorschlag von Messen. Ein Schritt, mit Rückgängig wieder weg.");
    knopf (nimmAlle, "Alle Spuren", "Übernimmt die offenen Vorschläge aller Spuren in einem Schritt. Rückgängig macht alles zusammen zurück.");
    knopf (einmessen, "Stütze einmessen", "Findet diese Spur im Hauptmikrofon und schlägt den Pan dazu vor. Danach etwa 8 Sekunden abspielen, in denen dieses Instrument gut zu hören ist.");
    knopf (einmessenNimm, "Übernehmen", "Setzt den gemessenen Pan");
    rolle.addItemList ({ "Nein", "Links", "Mitte", "Rechts", "Stereopaar" }, 1);
    rolle.setTooltip (T ("Gehört diese Spur zum Hauptmikrofon (z. B. Decca-Tree)? Links, Mitte und Rechts werden dann passend gepannt."));
    rolle.setMouseClickGrabsKeyboardFocus (false);
    addAndMakeVisible (rolle);
    mitte.setSliderStyle (juce::Slider::LinearHorizontal);
    mitte.setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 20);
    mitte.setRange (-24.0, 6.0, 0.1);
    mitte.setDoubleClickReturnValue (true, 0.0);
    mitte.textFromValueFunction = [] (double v) { return zahl (v) + " dB"; };
    mitte.valueFromTextFunction = [] (const juce::String& t) { return t.replaceCharacter (',', '.').replaceCharacters (juce::String::fromUTF8 ("−"), "-").retainCharacters ("-0123456789.").getDoubleValue(); };
    mitte.updateText();
    mitte.setTooltip (T ("Pegel des mittleren Hauptmikrofons gegen links und rechts. Weniger Mitte = breiter und weiter weg."));
    mitte.setMouseClickGrabsKeyboardFocus (false);
    addAndMakeVisible (mitte);

    nimm.onClick = [this]
    {
        SharedStage::get().commitUndoPoint();
        const bool ok = StageVerbund::uebernimm (proc);
        SharedStage::get().commitUndoPoint();
        if (melde) melde (T (ok ? "Pegel nach dem Vorschlag gestellt. In Messen neu abspielen, um das Ergebnis zu sehen." : "Nichts zu übernehmen."));
        timerCallback();
    };
    nimmAlle.onClick = [this]
    {
        const int n = StageVerbund::uebernimmAlle();
        if (melde) melde (juce::String (n) + T (n == 1 ? " Spur gestellt" : " Spuren gestellt") + T (n > 0 ? ", Rückgängig macht alles in einem Schritt zurück." : "."));
        timerCallback();
    };
    rolle.onChange = [this]
    {
        const int r = rolle.getSelectedId() - 1;
        if (r < 0 || r == proc.getHauptmikrofon()) return;
        SharedStage::get().commitUndoPoint();
        proc.setHauptmikrofon (r);
        if (r >= 1 && r <= 3) proc.setParameterValue ("pan", r == 1 ? -100.0f : r == 3 ? 100.0f : 0.0f);
        SharedStage::get().commitUndoPoint();
        timerCallback();
    };
    mitte.onValueChange = [this] { if (auto* c = mitRolle (2)) c->setParameterValue ("level", (float) mitte.getValue()); };
    einmessen.onClick = [this] { messeStuetze(); };
    einmessenNimm.onClick = [this]
    {
        SharedStage::get().commitUndoPoint();
        proc.setParameterValue ("pan", (float) (std::round (ergebnis.pan * 10.0) / 10.0));
        SharedStage::get().commitUndoPoint();
        lauf = Lauf::aus; stuetzeText = T ("Pan übernommen.");
        timerCallback();
    };
}

SpatzelinoStageProcessor* VerbundSeite::mitRolle (int r)
{
    SpatzelinoStageProcessor* da = nullptr; int n = 0;
    SharedStage::get().forEach ([&] (SpatzelinoStageProcessor* p) { if (p->isTrackMode() && p->getHauptmikrofon() == r) { da = p; ++n; } });
    return n == 1 ? da : nullptr;
}

void VerbundSeite::messeStuetze()
{
    auto* paar = mitRolle (4); auto* l = mitRolle (1); auto* r = mitRolle (3);
    if (paar == nullptr && (l == nullptr || r == nullptr))
    { stuetzeText = T ("Zuerst das Hauptmikrofon festlegen: auf dessen Spur „Stereopaar“, oder auf zwei Spuren „Links“ und „Rechts“."); repaint(); return; }
    const int n = (int) (8.0 * juce::jmax (1.0, proc.getSampleRate()));
    for (auto* p : { &proc, paar, paar == nullptr ? l : nullptr, paar == nullptr ? r : nullptr }) if (p != nullptr) p->mitschnitt.starte (n);
    lauf = Lauf::nimmtAuf;
    timerCallback();
}

void VerbundSeite::werteAus()
{
    auto* paar = mitRolle (4); auto* l = paar != nullptr ? paar : mitRolle (1); auto* r = paar != nullptr ? paar : mitRolle (3);
    if (l == nullptr || r == nullptr) { lauf = Lauf::aus; stuetzeText = T ("Das Hauptmikrofon ist nicht mehr da."); return; }
    if (! proc.mitschnitt.fertig() || ! l->mitschnitt.fertig() || ! r->mitschnitt.fertig()) return;
    // the same piece of the song from all recordings
    const auto a = juce::jmax (proc.mitschnitt.beginn(), l->mitschnitt.beginn(), r->mitschnitt.beginn());
    auto schnitt = [a] (SpatzelinoStageProcessor& p, int ch) -> std::vector<float>
    {
        const auto& q = p.mitschnitt.kanal (ch); const auto ab = a - p.mitschnitt.beginn();
        if (ab < 0 || ab >= (juce::int64) q.size()) return {};
        return { q.begin() + (std::ptrdiff_t) ab, q.end() };
    };
    auto s = schnitt (proc, 0); const auto s2 = schnitt (proc, 1);
    for (size_t i = 0; i < s.size() && i < s2.size(); ++i) s[i] = 0.5f * (s[i] + s2[i]);
    lauf = Lauf::rechnet;
    juce::Component::SafePointer<VerbundSeite> ich (this);
    juce::Thread::launch ([ich, s = std::move (s), li = schnitt (*l, 0), re = schnitt (*r, paar != nullptr ? 1 : 0), rate = proc.getSampleRate()]
    {
        const auto e = StageVerbund::findeStuetze (s, li, re, rate);
        juce::MessageManager::callAsync ([ich, e]
        {
            if (ich == nullptr) return;
            ich->ergebnis = e; ich->lauf = e.gut ? Lauf::da : Lauf::aus;
            ich->stuetzeText = e.gut ? T ("Im Hauptmikrofon bei Pan ") + zahl (e.pan, 0) + T (" %, ") + zahl (e.abstandMs, 1, false) + T (" ms später als in der Stütze.")
                                     : T ("Nicht sicher gefunden. Eine Stelle wählen, an der dieses Instrument deutlich zu hören ist.");
            ich->timerCallback();
        });
    });
}

void VerbundSeite::timerCallback()
{
    if (lauf == Lauf::nimmtAuf) werteAus();
    StageVerbund::Vorschlag v;
    const auto lage = StageVerbund::lage (proc, v);
    juce::String neu[3];
    switch (lage)
    {
        case StageVerbund::Lage::keine:
            neu[0] = StageVerbund::balance().empty() ? T ("Noch keine Messung. „Spatzelino Messen“ auf die Spuren setzen, den Song abspielen und dort die Seite Balance öffnen.")
                                                     : T ("Für diese Spur gibt es keinen eindeutigen Vorschlag (Spurname nicht oder mehrfach vorhanden)."); break;
        case StageVerbund::Lage::nichtsZuTun: neu[0] = v.rolle + ", " + zahl (v.lufs, 1, false) + " LUFS\n" + T ("Passt, kein Vorschlag."); break;
        case StageVerbund::Lage::offen:       neu[0] = v.rolle + ", " + zahl (v.lufs, 1, false) + " LUFS\n" + T ("Vorschlag: ") + zahl (v.vorschlag) + " dB"; break;
        case StageVerbund::Lage::uebernommen: neu[0] = v.rolle + ", " + zahl (v.lufs, 1, false) + " LUFS\n" + T ("Vorschlag übernommen. Neu abspielen, dann misst Messen neu."); break;
    }
    int alle = 0;
    SharedStage::get().forEach ([&alle] (SpatzelinoStageProcessor* p) { StageVerbund::Vorschlag w; if (StageVerbund::lage (*p, w) == StageVerbund::Lage::offen) ++alle; });
    nimm.setEnabled (lage == StageVerbund::Lage::offen);
    nimmAlle.setEnabled (alle > 0);
    nimmAlle.setButtonText (alle > 0 ? T ("Alle Spuren (") + juce::String (alle) + ")" : T ("Alle Spuren"));

    const auto lv = StageVerbund::level (proc);
    neu[1] = lv.da ? T ("Level: ") + (lv.instrument.isNotEmpty() ? lv.instrument + ", " : juce::String()) + "Gain " + zahl (lv.gain) + " dB" : T ("Level: auf dieser Spur nichts gelernt.");
    const auto karte = StageVerbund::karte().text();
    neu[1] << "\n" << (karte.isNotEmpty() ? T ("Songkarte: ") + karte : T ("Songkarte: noch leer (in Messen festlegen)."));
    neu[1] << "\n" << T ("Entfernung im Raum: ") << zahl (proc.meterJetzt.load(), 1, false) << " m";

    rolle.setSelectedId (proc.getHauptmikrofon() + 1, juce::dontSendNotification);
    auto* c = mitRolle (2);
    mitte.setEnabled (c != nullptr);
    if (c != nullptr && ! mitte.isMouseButtonDown()) mitte.setValue (c->apvts.getRawParameterValue ("level")->load(), juce::dontSendNotification);
    einmessen.setEnabled (proc.getHauptmikrofon() == 0 && lauf != Lauf::rechnet);
    einmessenNimm.setVisible (lauf == Lauf::da);
    neu[2] = lauf == Lauf::nimmtAuf ? (proc.mitschnitt.anteil() > 0 ? T ("Hört zu: ") + juce::String (juce::roundToInt (100.0 * proc.mitschnitt.anteil())) + " %" : T ("Jetzt etwa 8 Sekunden abspielen …"))
           : lauf == Lauf::rechnet ? T ("Rechnet …") : stuetzeText;
    bool anders = false;
    for (int i = 0; i < 3; ++i) if (neu[i] != zeile[i]) { zeile[i] = neu[i]; anders = true; }
    if (anders) repaint();
}

void VerbundSeite::paint (juce::Graphics& g)
{
    static const char* const titel[] = { "BALANCE AUS MESSEN", "SPUR UND SONG", "HAUPTMIKROFON" };
    for (int i = 0; i < 3; ++i)
    {
        auto r = feld[i];
        g.setColour (Look::C::accent); g.setFont (Look::font (12.0f, 2));
        g.drawText (T (titel[i]), r.removeFromTop (18), juce::Justification::centredLeft);
        g.setColour (Look::C::text); g.setFont (Look::font (13.0f));
        if (i == 2) r = r.withTop (einmessen.getBottom() + 6);
        else        r = r.withTrimmedTop (4).withTrimmedBottom (i == 0 ? 40 : 0);
        g.drawFittedText (zeile[i], r, juce::Justification::topLeft, i == 2 ? 3 : 6, 1.0f);
    }
    g.setColour (Look::C::muted); g.setFont (Look::font (12.0f));
    g.drawText (T ("Diese Spur"), rolle.getBounds().translated (-86, 0).withWidth (82), juce::Justification::centredLeft);
    g.drawText (T ("Mittenanteil"), mitte.getBounds().translated (-86, 0).withWidth (82), juce::Justification::centredLeft);
}

void VerbundSeite::resized()
{
    auto r = getLocalBounds().reduced (4, 2);
    const int b = (r.getWidth() - 40) / 3;
    feld[0] = r.removeFromLeft (b); r.removeFromLeft (20);
    feld[1] = r.removeFromLeft (juce::jmax (180, b - 40)); r.removeFromLeft (20);
    feld[2] = r;
    auto k = feld[0]; k = k.removeFromBottom (32);
    nimm.setBounds (k.removeFromLeft (118)); k.removeFromLeft (8); nimmAlle.setBounds (k.removeFromLeft (130));
    auto h = feld[2].withTrimmedTop (22);
    auto z1 = h.removeFromTop (28); z1.removeFromLeft (86); rolle.setBounds (z1.removeFromLeft (juce::jmin (150, z1.getWidth())));
    h.removeFromTop (6);
    auto z2 = h.removeFromTop (26); z2.removeFromLeft (86); mitte.setBounds (z2.removeFromLeft (juce::jmin (268, z2.getWidth())));
    h.removeFromTop (6);
    auto z3 = h.removeFromTop (28);
    einmessen.setBounds (z3.removeFromLeft (136)); z3.removeFromLeft (8);
    einmessenNimm.setBounds (z3.removeFromLeft (juce::jmin (118, z3.getWidth())));
}
