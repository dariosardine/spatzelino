#include "LevelBedienfeld.h"
#define U8(x) juce::String::fromUTF8 (x)
using namespace Look;

namespace
{
    const juce::Rectangle<int> kPegel { 16, 64, 208, 388 }, kLernen { 236, 64, 432, 388 }, kMessung { 680, 64, 264, 388 },
                               kVergleich { 16, 464, 412, 150 }, kCheck { 440, 464, 504, 150 };
    const juce::Rectangle<int> kKurve { 252, 104, 400, 92 }, kAnzeige { 252, 210, 400, 62 };

    juce::String db (double v, bool vz = false)
    {
        if (v <= -190) return U8 ("–");
        auto s = juce::String (std::abs (v), 1).replaceCharacter ('.', ',');
        return (v < -0.049 ? U8 ("−") : vz && v > 0.049 ? juce::String ("+") : juce::String()) + s;
    }
    void titel (juce::Graphics& g, juce::Rectangle<int> k, const juce::String& t)
    {
        g.setColour (C::muted); g.setFont (font (12.0f, 1));
        g.drawText (t, k.getX() + 16, k.getY() + 12, k.getWidth() - 32, 16, juce::Justification::centredLeft);
    }
}

LevelBedienfeld::LevelBedienfeld (LevelProzessor& pr) : AudioProcessorEditor (pr), p (pr)
{
    setLookAndFeel (&Look::shared());
    baue (gain, "gain", "Fester Gain", "Hebt oder senkt die ganze Spur um einen festen Wert. Bei 0 dB bleibt jedes Bit unverändert.\nDoppelklick: 0 dB", true);
    baue (ziel, "ziel", "Ziellautstärke", "Auf diesen Wert stellt „Anwenden“ die Spur.\nÜblich: −18 dBFS. Bei Messart „Anschlag“ sind −10 dBFS üblich, weil dort die Spitzen zählen.");
    baue (spitzen, "spitzen", "Grenze", "Keine Spitze landet nach dem Anwenden über diesem Wert. Dafür wird der Gain kleiner, das Signal wird nie begrenzt.");
    baue (anteil, "anteil", "Laute Stellen", "So viel Prozent der aktiven Zeit zählen, und zwar die lautesten. 10 % heißt: Der Refrain bestimmt den Wert, eine leise Strophe nicht.");
    baue (lowcut, "lowcut", "Low-Cut", "Alles darunter zählt bei der Messung nicht mit. Der Klang bleibt unverändert. Wirkt beim nächsten Lernen.");
    baue (slaute, "slaute", "S-Laute ign.", "Scharfe S-Laute zählen bei der Messung weniger. Der Klang bleibt unverändert. Wirkt beim nächsten Lernen.");
    baue (toleranz, "toleranz", "Toleranz", "Liegt die Spur so nah am Ziel, bleibt der Gain, wie er ist.");
    baue (vunull, "vunull", "0 VU bei", "Eichung der VU-Anzeige. Üblich: Ein Sinuston mit −18 dBFS zeigt 0 VU.");
    baue (messwert, "messwert", "Womit gemessen wird. RMS: mittlere Leistung. VU: träge Nadel wie am Mischpult. LUFS: gehörte Lautstärke nach ITU-R BS.1770.");
    baue (messart, "messart", "Durchschnitt: Gesang, Bass, Flächen.\nAnschlag: Kick, Snare, Toms, Percussion. Hier zählen die Spitzen der kräftigen Schläge.\nGemischt: Klavier, Akustikgitarre, Overheads. Hier gilt der Spitzen-Schutz immer.");
    baue (stereo, "stereo", "Bei Stereospuren: nur den lauteren Kanal messen oder den Durchschnitt beider.");
    baue (spitzenAn, "spitzenAn", "Spitzen-Schutz", "Macht den Gain kleiner, falls sonst eine Spitze über der Grenze landen würde.");
    baue (lowcutAn, "lowcutAn", "Mess-Low-Cut", "Tiefes Rumpeln zählt bei der Messung nicht mit.");
    baue (raster, "raster", "Verlustfrei-Raster", "Gain nur in Schritten von 6,02 dB. Dann entsteht gar keine Rundung und alles ist exakt umkehrbar. Das Ziel wird auf etwa ±3 dB getroffen.");
    baue (pregain, "pregain", "Pre-Gain-Modus", "Zeigt dir den Wert, den du in Cubase im Mixer unter Pre bei Gain einträgst. Der Gain im Plugin bleibt bei 0 dB.");

    for (auto* b : { &lernen, &anwenden, &zurueck, &vor, &sperre, &alles }) { b->setMouseClickGrabsKeyboardFocus (false); b->setWantsKeyboardFocus (false); addAndMakeVisible (b); }
    lernen.setTooltip (U8 ("Danach den Song einmal abspielen. Beim Stoppen ist das Lernen fertig. Am Klang ändert sich dabei nichts."));
    zurueck.setTooltip (U8 ("Rückgängig")); vor.setTooltip (U8 ("Wiederholen"));
    sperre.setTooltip (U8 ("Schützt alle Regler und den Gain vor versehentlichen Änderungen. Automation aus Cubase wirkt weiter."));
    alles.setTooltip (U8 ("Stellt alle Regler auf den Startwert. Gelerntes bleibt erhalten."));
    sperre.setClickingTogglesState (true);
    lernen.onClick = [this] { if (p.lernt()) p.beendeLernen(); else p.lerneNeu(); aktualisiere(); };
    anwenden.onClick = [this] { p.wendeAn(); aktualisiere(); };
    zurueck.onClick = [this] { p.zurueck(); aktualisiere(); };
    vor.onClick = [this] { p.vor(); aktualisiere(); };
    sperre.onClick = [this] { p.setzeSperre (sperre.getToggleState()); aktualisiere(); };
    alles.onClick = [this] { p.setzeAllesZurueck(); aktualisiere(); };

    raster.b.onClick = [this] { p.rasteEin(); aktualisiere(); };
    p.merkeStand();
    p.fensterOffen = true;
    setSize (960, 656);
    aktualisiere();
    startTimerHz (20);
}

LevelBedienfeld::~LevelBedienfeld() { stopTimer(); p.fensterOffen = false; setLookAndFeel (nullptr); }

void LevelBedienfeld::baue (Regler& r, const char* id, const char* name, const char* h, bool bipolar)
{
    r.name = U8 (name);
    r.s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    r.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 96, 20);
    r.s.setTooltip (U8 (h));
    r.s.setTitle (r.name);
    if (bipolar) r.s.getProperties().set ("bipolar", true);
    r.a = std::make_unique<APVTS::SliderAttachment> (p.werte, id, r.s);
    auto* par = p.werte.getParameter (id);
    r.s.setDoubleClickReturnValue (true, (double) par->convertFrom0to1 (par->getDefaultValue()));
    addAndMakeVisible (r.s);
    r.s.sendLookAndFeelChange();          // the value box was made before the window look was known
}
void LevelBedienfeld::baue (Auswahl& a, const char* id, const char* h)
{
    a.b.addItemList (p.werte.getParameter (id)->getAllValueStrings(), 1);
    a.b.setTooltip (U8 (h));
    a.a = std::make_unique<APVTS::ComboBoxAttachment> (p.werte, id, a.b);
    addAndMakeVisible (a.b);
}
void LevelBedienfeld::baue (Schalter& s, const char* id, const char* text, const char* h)
{
    s.b.setButtonText (U8 (text)); s.b.setClickingTogglesState (true); s.b.setTooltip (U8 (h));
    s.b.setMouseClickGrabsKeyboardFocus (false); s.b.setWantsKeyboardFocus (false);
    s.a = std::make_unique<APVTS::ButtonAttachment> (p.werte, id, s.b);
    addAndMakeVisible (s.b);
}

juce::String LevelBedienfeld::einheit() const
{
    if ((int) p.wert ("messart") == 1) return U8 ("dBFS Schlagspitze");
    switch ((int) p.wert ("messwert")) { case 0: return "dBFS RMS"; case 1: return "dBFS (VU)"; case 2: return "dBFS Peak"; default: return "LUFS"; }
}

void LevelBedienfeld::resized()
{
    zurueck.setBounds (612, 18, 34, 30); vor.setBounds (650, 18, 34, 30); alles.setBounds (694, 18, 124, 30); sperre.setBounds (828, 18, 116, 30);
    // level
    gain.s.setBounds (kPegel.getX() + 34, 112, 140, 150);
    ziel.s.setBounds (kPegel.getX() + 54, 296, 100, 106);
    // learning
    lernen.setBounds (kLernen.getX() + 16, 398, 196, 40); anwenden.setBounds (kLernen.getX() + 220, 398, 196, 40);
    // measurement
    const int x = kMessung.getX() + 16, b = kMessung.getWidth() - 32;
    messwert.b.setBounds (x + 88, 100, b - 88, 26); messart.b.setBounds (x + 88, 132, b - 88, 26); stereo.b.setBounds (x + 88, 164, b - 88, 26);
    const int w = b / 3;
    anteil.s.setBounds (x, 216, w, 70); toleranz.s.setBounds (x + w, 216, w, 70); vunull.s.setBounds (x + 2 * w, 216, w, 70);
    spitzen.s.setBounds (x, 304, w, 70); lowcut.s.setBounds (x + w, 304, w, 70); slaute.s.setBounds (x + 2 * w, 304, w, 70);
    spitzenAn.b.setBounds (x, 386, b / 2 - 3, 26); lowcutAn.b.setBounds (x + b / 2 + 3, 386, b / 2 - 3, 26);
    raster.b.setBounds (x, 416, b / 2 - 3, 26); pregain.b.setBounds (x + b / 2 + 3, 416, b / 2 - 3, 26);
}

void LevelBedienfeld::aktualisiere()
{
    std::vector<float> w;
    for (auto* q : p.getParameters()) w.push_back (q->getValue());
    w.push_back ((float) p.preGain());
    const int ende = p.lerner.ende();
    const bool l = p.lernt();
    if (w != letzteWerte || l != letztesLernen || (l ? takt % 10 == 0 : ende != letztesEnde))
    {
        erg = p.ergebnis();
        kurve.clear();
        const int breite = kKurve.getWidth();
        int erster = 0;
        while (erster < ende) { auto* q = p.lerner.punkt (erster); if (q != nullptr && q->gueltig.load() != 0) break; ++erster; }
        const int n = ende - erster;
        if (n > 0)
        {
            kurve.assign ((size_t) breite, -200.0f);
            for (int i = 0; i < breite; ++i)
            {
                const int von = erster + (int) ((std::int64_t) n * i / breite), bis = juce::jmax (von + 1, erster + (int) ((std::int64_t) n * (i + 1) / breite));
                double e = 0; int z = 0;
                for (int j = von; j < bis; ++j) if (auto* q = p.lerner.punkt (j); q != nullptr && q->gueltig.load() != 0) { e += juce::jmax ((double) q->quadrat[0].load(), (double) q->quadrat[1].load()); ++z; }
                if (z > 0) kurve[(size_t) i] = (float) Pegel::energieDb (e / z);
            }
        }
        letzteWerte = w; letztesEnde = ende; letztesLernen = l;
    }
    const bool frei = ! p.gesperrt(), pre = p.wert ("pregain") > 0.5;
    for (auto* r : { &gain, &ziel, &anteil, &spitzen, &lowcut, &slaute, &toleranz, &vunull }) r->s.setEnabled (frei);
    for (auto* a : { &messwert, &messart, &stereo }) a->b.setEnabled (frei);
    for (auto* s : { &spitzenAn, &lowcutAn, &raster, &pregain }) s->b.setEnabled (frei);
    alles.setEnabled (frei); zurueck.setEnabled (frei && p.kannZurueck()); vor.setEnabled (frei && p.kannVor());
    sperre.setToggleState (p.gesperrt(), juce::dontSendNotification);
    sperre.setButtonText (p.gesperrt() ? "Gesperrt" : "Sperren");
    spitzen.s.setAlpha (p.wert ("spitzenAn") > 0.5 || (int) p.wert ("messart") == 2 ? 1.0f : 0.4f);
    lowcut.s.setAlpha (p.wert ("lowcutAn") > 0.5 ? 1.0f : 0.4f);
    vunull.s.setAlpha ((int) p.wert ("messwert") == 1 ? 1.0f : 0.4f);
    lernen.setButtonText (l ? U8 ("Lernen beenden") : p.hatGelernt() ? "Neu lernen" : "Lernen");
    lernen.setToggleState (l, juce::dontSendNotification);
    const double unterschied = pre ? erg.gain : erg.gain - p.wert ("gain");
    const bool neu = erg.genug && std::abs (unterschied) > 0.006;
    anwenden.setButtonText (pre ? U8 ("In Cubase eingetragen") : l ? U8 ("Vorläufig anwenden") : U8 ("Anwenden"));
    anwenden.setTooltip (pre ? U8 ("Klick hier, nachdem du den Wert in Cubase eingetragen hast. Das Plugin rechnet ihn dann ein, ohne neues Lernen.") : U8 ("Stellt den Gain so ein, dass die Spur das Ziel trifft. Erst jetzt ändert sich der Klang."));
    anwenden.setEnabled (frei && neu);
}

void LevelBedienfeld::timerCallback()
{
    ++takt;
    auto fall = [] (float& a, std::atomic<float>& q) { const float n = (float) Pegel::inDb ((double) q.exchange (0)); a = juce::jmax (n, a - 1.2f, -100.0f); };
    for (int c = 0; c < 2; ++c) { fall (anzeigeEin[c], p.pegelEin[c]); fall (anzeigeAus[c], p.pegelAus[c]); }
    const float m = juce::jmax (anzeigeAus[0], anzeigeAus[1]);
    if (m >= halteAus) { halteAus = m; halten = 30; } else if (--halten < 0) halteAus = juce::jmax (m, halteAus - 1.5f);
    anzeigeRms = juce::jmax (-100.0, Pegel::energieDb ((double) p.rmsEin.load()));
    if (takt % 10 == 0 && ! juce::Component::isMouseButtonDownAnywhere()) p.merkeStand();   // the history keeps finished moves only
    aktualisiere();
    repaint (kLernen);
    if (takt % 5 == 0) repaint();
}

void LevelBedienfeld::paint (juce::Graphics& g)
{
    g.fillAll (C::window);
    g.setColour (C::text); g.setFont (font (20.0f, 2)); g.drawText ("SPATZELINO", 16, 20, 140, 26, juce::Justification::centredLeft);
    g.setColour (C::accent); g.setFont (font (13.0f, 1)); g.drawText ("LEVEL", 142, 22, 60, 24, juce::Justification::centredLeft);
    juce::String spur;
    if (p.platzNummer() >= 0) spur = Verzeichnis::kopf().plaetze[p.platzNummer()].kanalName.lies();
    g.setColour (C::muted); g.setFont (font (14.0f)); g.drawText (spur, 216, 21, 380, 24, juce::Justification::centredLeft, true);

    for (auto& k : { kPegel, kLernen, kMessung, kVergleich, kCheck }) card (g, k.toFloat());
    titel (g, kPegel, "PEGEL"); titel (g, kMessung, "MESSUNG");
    g.setFont (font (12.5f)); g.setColour (C::muted);
    for (auto* r : { &gain, &ziel, &anteil, &toleranz, &vunull, &spitzen, &lowcut, &slaute })
        g.drawText (r->name, r->s.getX() - 30, r->s.getY() - 16, r->s.getWidth() + 60, 15, juce::Justification::centred);
    const int x = kMessung.getX() + 16;
    g.drawText ("Messwert", x, 100, 84, 26, juce::Justification::centredLeft); g.drawText ("Messart", x, 132, 84, 26, juce::Justification::centredLeft); g.drawText ("Stereo", x, 164, 84, 26, juce::Justification::centredLeft);
    if (std::abs (p.preGain()) > 0.001) { g.setColour (C::amber); g.drawText (U8 ("Pre-Gain ") + db (p.preGain(), true) + " dB eingerechnet", kPegel.getX() + 8, 422, kPegel.getWidth() - 16, 16, juce::Justification::centred); }
    else if (p.wert ("raster") > 0.5) { g.setColour (C::amber); g.drawText (U8 ("Raster: wirksam ") + db (std::round (p.wert ("gain") / Pegel::rasterDb) * Pegel::rasterDb, true) + " dB", kPegel.getX() + 8, 422, kPegel.getWidth() - 16, 16, juce::Justification::centred); }
    else if ((int) p.wert ("messart") == 1 && p.wert ("ziel") < -14) g.drawText (U8 ("Bei Anschlag üblich: −10"), kPegel.getX() + 8, 422, kPegel.getWidth() - 16, 16, juce::Justification::centred);

    zeichneLernen (g); zeichneVergleich (g); zeichneCheck (g);

    // guarantee
    const auto gar = p.garantie();
    const auto t = gar == LevelProzessor::Garantie::stumm ? U8 ("Ungültiges Signal am Eingang: stummgeschaltet") : gar == LevelProzessor::Garantie::bitPerfekt ? U8 ("Bit-perfekt: Ausgang gleich Eingang")
                 : gar == LevelProzessor::Garantie::verlustfrei ? U8 ("Verlustfrei: keine Rundung, exakt umkehrbar") : U8 ("Genau eine Rundung pro Sample");
    const auto f = gar == LevelProzessor::Garantie::stumm ? C::warn : C::value;
    g.setColour (f); g.fillEllipse (18.0f, 630.0f, 8.0f, 8.0f);
    g.setFont (font (13.0f)); g.setColour (gar == LevelProzessor::Garantie::stumm ? C::warn : C::text); g.drawText (t, 34, 624, 420, 20, juce::Justification::centredLeft);
    g.setColour (C::muted);
    g.drawText (juce::String (p.isUsingDoublePrecision() ? "64" : "32") + " Bit, " + juce::String (p.getSampleRate() / 1000, 1).replaceCharacter ('.', ',') + " kHz, keine Latenz", 600, 624, 344, 20, juce::Justification::centredRight);
}

void LevelBedienfeld::zeichneLernen (juce::Graphics& g)
{
    titel (g, kLernen, "LERNEN");
    const bool l = p.lernt();
    const auto r = kKurve.toFloat();
    g.setColour (juce::Colour (0xff0e1015)); g.fillRoundedRectangle (r, 8.0f);
    auto y = [&r] (double d) { return (float) juce::jmap (juce::jlimit (-60.0, 0.0, d), -60.0, 0.0, (double) r.getBottom() - 4, (double) r.getY() + 4); };
    if (! kurve.empty())
    {
        juce::Path f;
        f.startNewSubPath (r.getX(), r.getBottom());
        for (size_t i = 0; i < kurve.size(); ++i) f.lineTo (r.getX() + (float) i, kurve[i] < -60 ? r.getBottom() : y (kurve[i] + p.preGain()));
        f.lineTo (r.getRight(), r.getBottom()); f.closeSubPath();
        juce::Graphics::ScopedSaveState s (g);
        juce::Path rund; rund.addRoundedRectangle (r, 8.0f); g.reduceClipRegion (rund);
        g.setGradientFill (juce::ColourGradient (C::accent.withAlpha (0.75f), 0, r.getY(), C::accent.withAlpha (0.15f), 0, r.getBottom(), false));
        g.fillPath (f);
        if (erg.genug && (int) p.wert ("messart") != 1)
        {
            g.setColour (C::value); const float d[2] = { 4, 3 };
            g.drawDashedLine ({ r.getX(), y (erg.gemessen), r.getRight(), y (erg.gemessen) }, d, 2, 1.2f);
        }
    }
    else
    {
        g.setColour (C::muted); g.setFont (font (13.0f));
        g.drawFittedText (l ? U8 ("Jetzt den Song in Cubase abspielen") : U8 ("Noch nichts gelernt.\nKlick auf „Lernen“ und spiel den Song einmal ab."), kKurve.reduced (10), juce::Justification::centred, 2);
    }

    zeichneAnzeige (g);

    // result in words
    auto z = juce::Rectangle<int> (kLernen.getX() + 16, 284, 400, 30);
    g.setFont (font (22.0f, 2));
    if (erg.genug)
    {
        const bool pre = p.wert ("pregain") > 0.5;
        g.setColour (C::text); g.drawText (db (erg.gemessen) + " " + einheit(), z, juce::Justification::centredLeft);
        g.setColour (C::value); g.drawText (db (erg.gain, true) + " dB", z, juce::Justification::centredRight);
        g.setFont (font (12.5f)); g.setColour (C::muted);
        z.translate (0, 26); z.setHeight (18);
        g.drawText (U8 ("gemessen, ") + juce::String (juce::roundToInt (erg.aktivSekunden)) + " s aktiv" + (l ? U8 (", vorläufig") : juce::String()), z, juce::Justification::centredLeft);
        g.drawText (pre ? U8 ("in Cubase bei Pre → Gain ändern") : juce::String ("vorgeschlagener Gain"), z, juce::Justification::centredRight);
    }
    else
    {
        g.setColour (C::muted); g.setFont (font (15.0f, 1));
        g.drawText (l ? (p.spielt() ? U8 ("Hört zu …") : U8 ("Wartet auf die Wiedergabe")) : p.hatGelernt() ? U8 ("Nicht genug gehört") : juce::String(), z, juce::Justification::centredLeft);
        if (! l && p.hatGelernt()) { g.setFont (font (12.5f)); g.drawText (U8 ("Bitte eine Stelle abspielen, an der das Instrument spielt."), z.translated (0, 24), juce::Justification::centredLeft); }
    }
    // one hint, the most important one
    juce::String h; auto f = C::amber;
    if (p.filterGeaendert()) h = U8 ("Low-Cut oder S-Laute geändert: bitte neu lernen.");
    else if (erg.genug && erg.amAnschlag) h = U8 ("Mehr als 48 dB geht nicht. Bitte die Aufnahme prüfen.");
    else if (erg.genug && erg.spitzeBremst) h = U8 ("Spitzen-Schutz: bleibt ") + db (erg.fehltZumZiel) + U8 (" dB unter dem Ziel, damit keine Spitze zu hoch wird.");
    else if (erg.genug && erg.inToleranz) { h = U8 ("Nah genug am Ziel, der Gain bleibt."); f = C::value; }
    else if (erg.genug && ! l && std::abs (p.wert ("pregain") > 0.5 ? erg.gain : erg.gain - p.wert ("gain")) < 0.006) { h = U8 ("Angewendet. Die Spur liegt auf dem Ziel."); f = C::value; }
    g.setColour (f); g.setFont (font (12.5f)); g.drawFittedText (h, kLernen.getX() + 16, 334, 400, 40, juce::Justification::centredLeft, 2);
}

void LevelBedienfeld::zeichneAnzeige (juce::Graphics& g)
{
    const int links = kAnzeige.getX() + 52, breite = kAnzeige.getWidth() - 52 - 48;
    const bool vu = (int) p.wert ("messwert") == 1;
    auto xp = [&] (double d) { return (float) links + (float) breite * (float) ((juce::jlimit (-60.0, 0.0, d) + 60) / 60); };
    auto balken = [&] (int y, float* w, const char* name, float zahl)
    {
        g.setColour (C::muted); g.setFont (font (12.0f)); g.drawText (name, kAnzeige.getX(), y - 3, 50, 16, juce::Justification::centredLeft);
        for (int c = 0; c < 2; ++c)
        {
            juce::Rectangle<float> r ((float) links, (float) (y + c * 6), (float) breite, 4.0f);
            g.setColour (C::control); g.fillRoundedRectangle (r, 2.0f);
            const float e = xp (w[c]);
            if (e > r.getX() + 1) { g.setGradientFill (juce::ColourGradient (C::value.withAlpha (0.7f), r.getX(), 0, w[c] > -1 ? C::warn : C::value, r.getRight(), 0, false)); g.fillRoundedRectangle (r.withRight (e), 2.0f); }
        }
        g.setColour (C::text); g.setFont (font (12.0f, 1)); g.drawText (zahl <= -99 ? U8 ("–") : db (zahl), links + breite + 6, y - 3, 42, 16, juce::Justification::centredRight);
    };
    balken (kAnzeige.getY() + 4, anzeigeEin, "Eingang", juce::jmax (anzeigeEin[0], anzeigeEin[1]));
    balken (kAnzeige.getY() + 24, anzeigeAus, "Ausgang", halteAus);
    const float zx = xp (p.wert ("ziel"));
    g.setColour (C::accent); g.fillRect (zx - 0.75f, (float) kAnzeige.getY(), 1.5f, 38.0f);
    g.setFont (font (10.5f)); g.setColour (C::muted);
    for (int d : { -60, -48, -36, -24, -12, 0 })
        g.drawText (d == 0 ? "0" : U8 ("−") + juce::String (-d), (int) xp (d) - 16, kAnzeige.getY() + 40, 32, 12, juce::Justification::centred);
    if (vu && anzeigeRms > -90)
    {
        g.setColour (C::text); g.setFont (font (12.0f, 1));
        g.drawText (db (anzeigeRms + 3.01 - p.wert ("vunull"), true) + " VU", kLernen.getRight() - 116, kLernen.getY() + 12, 100, 16, juce::Justification::centredRight);
    }
}

void LevelBedienfeld::zeichneVergleich (juce::Graphics& g)
{
    titel (g, kVergleich, "VORHER UND NACHHER");
    const int x = kVergleich.getX() + 16; int y = kVergleich.getY() + 38;
    g.setFont (font (12.0f)); g.setColour (C::muted);
    g.drawText ("Vorher", x + 180, y - 22, 90, 16, juce::Justification::centredRight); g.drawText ("Nachher", x + 285, y - 22, 95, 16, juce::Justification::centredRight);
    const bool da = p.hatGelernt() && erg.aktivSekunden > 0;
    const double gn = p.wert ("raster") > 0.5 ? std::round (p.wert ("gain") / Pegel::rasterDb) * Pegel::rasterDb : p.wert ("gain");
    auto zeile = [&] (const juce::String& n, double a, double b, const char* e)
    {
        g.setColour (C::muted); g.setFont (font (13.0f)); g.drawText (n, x, y, 180, 20, juce::Justification::centredLeft);
        g.setColour (C::text); g.setFont (font (13.0f, 1));
        g.drawText (da ? db (a) + e : U8 ("–"), x + 180, y, 90, 20, juce::Justification::centredRight); g.drawText (da ? db (b) + e : U8 ("–"), x + 285, y, 95, 20, juce::Justification::centredRight);
        y += 24;
    };
    zeile (U8 ("Laute Stellen (RMS)"), erg.laut, erg.laut + gn, " dBFS");
    zeile (U8 ("Leise Stellen (RMS)"), erg.leise, erg.leise + gn, " dBFS");
    zeile (U8 ("Höchste Spitze"), erg.hoechsteSpitze, erg.hoechsteSpitze + gn, " dBFS");
    zeile (U8 ("Dynamik laut zu leise"), erg.laut - erg.leise, erg.laut - erg.leise, " dB");
}

void LevelBedienfeld::zeichneCheck (juce::Graphics& g)
{
    titel (g, kCheck, "AUFNAHME-CHECK");
    g.setColour (C::muted); g.setFont (font (12.0f)); g.drawText (U8 ("meldet nur, ändert nichts"), kCheck.getRight() - 216, kCheck.getY() + 12, 200, 16, juce::Justification::centredRight);
    int y = kCheck.getY() + 38;
    const bool da = p.hatGelernt() && erg.aktivSekunden > 0;
    auto zeile = [&] (const juce::String& n, bool schlecht, const juce::String& gut, const juce::String& text)
    {
        g.setColour (! da ? C::muted.withAlpha (0.5f) : schlecht ? C::amber : C::value);
        const auto k = juce::Rectangle<float> ((float) kCheck.getX() + 18, (float) y + 6, 8, 8);
        if (da) g.fillEllipse (k); else g.drawEllipse (k.reduced (0.5f), 1.2f);
        g.setColour (C::muted); g.setFont (font (13.0f)); g.drawText (n, kCheck.getX() + 36, y, 130, 20, juce::Justification::centredLeft);
        g.setColour (C::text); g.setFont (font (13.0f, 1)); g.drawText (! da ? U8 ("–") : schlecht ? text : gut, kCheck.getX() + 168, y, kCheck.getWidth() - 184, 20, juce::Justification::centredLeft, true);
        y += 24;
    };
    zeile (U8 ("Übersteuerung"), erg.uebersteuert, "keine gefunden", juce::String (erg.uebersteuertStellen) + U8 (" Stellen mit abgeschnittener Welle"));
    zeile (U8 ("Gleichspannung"), erg.gleichspannung, U8 ("unauffällig"), db (erg.gleichspannungDb) + U8 (" dBFS, bitte Interface prüfen"));
    zeile (U8 ("Grundrauschen"), erg.rauscht, erg.grundrauschen > -190 ? db (erg.grundrauschen) + " dBFS in Pausen" : U8 ("keine Pause gehört"), db (erg.grundrauschen) + U8 (" dBFS in Pausen, eher hoch"));
    zeile (U8 ("Aufnahmepegel"), erg.zuLeise, "in Ordnung", U8 ("sehr leise, Spitze nur ") + db (erg.hoechsteSpitze) + " dBFS");
}
