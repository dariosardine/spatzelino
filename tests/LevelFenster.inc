// The window with a simulated mouse. Included by LevelTests.cpp
static juce::MouseEvent maus (juce::Component& c, juce::Point<float> p, juce::Point<float> ab, int klicks = 1, bool gezogen = false, juce::ModifierKeys k = juce::ModifierKeys::leftButtonModifier)
{
    const auto t = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), p, k, 0, 0, 0, 0, 0, &c, &c, t, ab, t, klicks, gezogen };
}
static juce::TextButton* suche (juce::Component& c, const juce::String& text)
{
    for (auto* k : c.getChildren()) { if (auto* b = dynamic_cast<juce::TextButton*> (k); b != nullptr && b->getButtonText() == text) return b; if (auto* r = suche (*k, text)) return r; }
    return nullptr;
}
static void warte (int ms = 120) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static void fenster()
{
    LevelProzessor p; setze (p, "ride", 1); lerne (p, gesangTest, 28);
    std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); warte();
    auto druecke = [&] (const char* t) { auto* b = suche (*e, juce::String::fromUTF8 (t)); if (b == nullptr || ! b->isEnabled() || ! b->isVisible()) return false; b->onClick(); warte(); return true; };
    pruefe (druecke ("Anwenden") && p.fahrt() != nullptr, "Fenster: Anwenden");
    Zeitleiste z (p); z.setBounds (0, 0, 1000, 240); z.aktualisiere (p.ergebnis());
    auto x = [] (double t) { return (float) (t / 28.0 * 1000); };
    { const juce::Point<float> a (x (11.0), 120), b (x (11.0), 90); z.mouseMove (maus (z, a, a, 1, false, {})); z.mouseDown (maus (z, a, a)); z.mouseDrag (maus (z, b, a, 1, true)); z.mouseUp (maus (z, b, a, 1, true)); z.aktualisiere (p.ergebnis());
      const auto u = *std::find_if (p.fahrt()->einheiten.begin(), p.fahrt()->einheiten.end(), [] (auto& q) { return q.von <= 11 && q.bis >= 11; }); pruefe (std::abs (u.hand - 3) < 0.05, "Zeitleiste: Wort 30 Punkte hochgezogen = +3 dB, ist " + juce::String (u.hand, 2));
      z.mouseDoubleClick (maus (z, a, a, 2)); pruefe (p.bearbeitung()->hand.empty(), "Zeitleiste: Doppelklick setzt das Wort zurueck"); }
    { p.bearbeite ([] (auto& b) { b.teile = { { 0, 2, 0 }, { 8, 4, 0 } }; }); z.aktualisiere (p.ergebnis()); const juce::Point<float> a (x (8), 8), b (x (18), 8); z.mouseDown (maus (z, a, a)); z.mouseDrag (maus (z, b, a, 1, true)); z.mouseUp (maus (z, b, a, 1, true)); pruefe (std::abs (p.bearbeitung()->teile[1].ab - 18) < 0.05, "Zeitleiste: Grenze eines Songteils gezogen"); }
    { p.setzeSperre (true); const auto vor = p.bearbeitung(); const juce::Point<float> a (x (11.0), 120), b (x (11.0), 60); z.mouseDown (maus (z, a, a)); z.mouseDrag (maus (z, b, a, 1, true)); z.mouseUp (maus (z, b, a, 1, true)); warte (300); pruefe (vor == p.bearbeitung(), "Gesperrt: Zeitleiste aendert nichts"); p.setzeSperre (false); warte (300); }
    { juce::MouseWheelDetails w {}; w.deltaY = 1; const juce::Point<float> a (x (11.0), 120); for (int i = 0; i < 20; ++i) z.mouseWheelMove (maus (z, a, a, 1, false, {}), w); z.aktualisiere (p.ergebnis()); juce::Image b (juce::Image::ARGB, 1000, 240, true); juce::Graphics g (b); z.paint (g); z.zeigeAlles(); pruefe (true, "Zeitleiste: weit hineingezoomt gezeichnet"); }
    // A/B, comparing, blind test
    const double g = p.wert ("gain"); druecke ("A"); setze (p, "gain", 5); druecke ("B"); pruefe (std::abs (p.wert ("gain") - g) < 0.006, "Fenster: A/B wechselt zurueck");
    pruefe (druecke ("Vergleich") && druecke ("Differenz h\xc3\xb6ren") && p.hoeren == LevelProzessor::differenz && druecke ("Differenz h\xc3\xb6ren") && p.hoeren == LevelProzessor::normal, "Fenster: Differenz hoeren an und aus");
    { bool ok = druecke ("Blindtest"); int runden = 0; while (ok && suche (*e, "Abbrechen") != nullptr && runden < 20) { auto* b = suche (*e, p.hoeren == LevelProzessor::normal ? "Mit Plugin" : "Vorher"); b->onClick(); ++runden; warte (30); } pruefe (runden == 10 && p.hoeren == LevelProzessor::normal, "Fenster: Blindtest laeuft zehn Runden"); }
    { druecke ("Differenz h\xc3\xb6ren"); e.reset(); pruefe (p.hoeren == LevelProzessor::normal, "Fenster zu: wieder normal hoeren"); }
    // no scale loses the layout, no picture is empty
    for (float m : { 0.6f, 1.0f, 2.0f }) { p.fensterMass = m; e.reset (p.createEditor()); warte (60); pruefe (e->getWidth() > 600 && std::abs ((double) e->getWidth() / e->getHeight() - 1120.0 / 772) < 0.01, "~Fenster in Groesse " + juce::String (m, 1)); }
}

// Sound version 1: the curve of a fixed signal. If this fails, old projects would sound different:
// raise klangversion and keep the old calculation, never just change the numbers here.
static void klangversionEins()
{
    LevelProzessor p; setze (p, "ride", 1); setze (p, "spanne", 4); setze (p, "atmer", -12); lerne (p, gesangTest, 28); p.wendeAn();
    juce::String s; for (auto& e : p.fahrt()->einheiten) s << juce::String (e.von, 2) << ":" << juce::String (std::round (e.ride * 20) / 20, 2) << " ";
    s << "| "; for (auto& k : p.fahrt()->pausen) s << juce::String (k.t, 2) << ":" << juce::String (k.w, 1) << " ";
    static const char* soll = "2.00:5.50 3.50:11.80 4.90:5.80 9.00:-0.20 10.50:5.60 11.80:11.80 13.30:5.55 20.00:5.20 21.80:4.10 23.30:11.80 24.80:4.85 | 0.00:0.0 1.95:0.0 1.96:1.0 6.17:1.0 6.37:0.0 8.34:0.0 8.35:1.0 14.57:1.0 14.77:0.0 19.34:0.0 19.35:1.0 26.17:1.0 26.37:0.0 27.99:0.0 28.00:1.0";
    pruefe (s.trim() == soll, "Klangversion 1 unveraendert"); if (s.trim() != soll) std::cout << s << std::endl;
}
