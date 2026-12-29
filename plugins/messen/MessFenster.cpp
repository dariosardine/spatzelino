#include "MessFenster.h"
using namespace Look; using namespace Mess; using namespace Zeichne;

const std::vector<Seiten::Seite>& Seiten::alle()
{
    static const std::vector<Seite> s {
        { "Übersicht", { { "zahlen", 0, 0, 7, 4 }, { "pegel", 7, 0, 2, 7 }, { "gonio", 9, 0, 3, 4 }, { "spektrum", 0, 4, 7, 4.5f }, { "phase", 9, 4, 3, 4.5f }, { "dynamik", 7, 7, 2, 0 }, { "verlauf", 0, 8.5f, 9, 3.5f }, { "pruefung", 9, 8.5f, 3, 3.5f } } },
        { "Lautheit", { { "zahlen", 0, 0, 5, 4.5f }, { "pegel", 5, 0, 2, 4.5f }, { "streaming", 7, 0, 5, 4.5f }, { "verlauf", 0, 4.5f, 8.5f, 4 }, { "histo", 8.5f, 4.5f, 3.5f, 4 }, { "teile", 0, 8.5f, 7, 3.5f }, { "dynamik", 7, 8.5f, 5, 3.5f } } },
        { "Spektrum", { { "spektrum", 0, 0, 12, 7 }, { "spektrogramm", 0, 7, 7, 5 }, { "terzen", 7, 7, 5, 5 } } },
        { "Stereo", { { "gonio", 0, 0, 4, 6.5f }, { "raum", 4, 0, 4, 6.5f }, { "phase", 8, 0, 4, 6.5f }, { "breite", 0, 6.5f, 7, 5.5f }, { "oszi", 7, 6.5f, 5, 5.5f } } },
        { "Zeit", { { "wellen", 0, 0, 12, 3.5f }, { "oszi", 0, 3.5f, 7, 4.5f }, { "dynamik", 7, 3.5f, 5, 4.5f }, { "spektrogramm", 0, 8, 12, 4 } } },
        { "Referenz", { { "referenz", 0, 0, 6.5f, 6.5f }, { "richtung", 6.5f, 0, 5.5f, 6.5f }, { "spektrum", 0, 6.5f, 7, 5.5f }, { "staende", 7, 6.5f, 5, 5.5f } } },
        { "Spuren", { { "spuren", 0, 0, 7.5f, 6.5f }, { "balance", 7.5f, 0, 4.5f, 6.5f }, { "verdeckt", 0, 6.5f, 6, 5.5f }, { "kette", 6, 6.5f, 6, 5.5f } } },
        { "Ton", { { "stimm", 0, 0, 3.5f, 6 }, { "tonart", 3.5f, 0, 4.5f, 6 }, { "klang", 8, 0, 4, 6 }, { "schlaege", 0, 6, 5.5f, 6 }, { "stimmung", 5.5f, 6, 6.5f, 6 } } },
        { "Takt", { { "timing", 0, 0, 7, 4 }, { "tempokurve", 0, 4, 7, 4 }, { "naehte", 0, 8, 7, 4 }, { "vergleich", 7, 0, 5, 12 } } },
        { "Analyse", { { "analyse", 0, 0, 7, 12 }, { "spektrogramm", 7, 0, 5, 6 }, { "datei", 7, 6, 5, 6 } } },
        { "Prüfen", { { "pruefung", 0, 0, 5, 7.5f }, { "datei", 5, 0, 7, 7.5f }, { "fehler", 0, 7.5f, 5, 4.5f }, { "technik", 5, 7.5f, 7, 4.5f } } },
        { "Eigene", {} } };
    return s;
}
Seiten::Seiten (MessProzessor& pr, Blick& bl, bool z) : p (pr), b (bl), zweit (z) {}
void Seiten::zeige (int s)
{
    jetzt = juce::jlimit (0, (int) alle().size() - 1, s); gross = nullptr; l.clear(); r.clear(); tausch.clear(); if (jetzt == (int) alle().size() - 1) { baueFrei(); return; }
    for (auto& q : alle()[(size_t) jetzt].l) { if (q.h <= 0) continue; auto a = baueAnzeige (q.id, p, b); if (a == nullptr) continue; r.push_back ({ q.x / 12, q.y / 12, q.w / 12, q.h / 12 }); addAndMakeVisible (*a); a->gross = [this] (Anzeige* x) { gross = gross == x ? nullptr : x; resized(); }; l.push_back (std::move (a)); }
    if (jetzt == 0) for (size_t i = 0; i < l.size(); ++i) if (l[i]->id == "pegel") r[i].setHeight (8.5f / 12);
    resized();
}
void Seiten::baueFrei()
{
    static const std::vector<std::vector<juce::Rectangle<float>>> raster { { { 0, 0, 1, 1 } }, { { 0, 0, 1, 0.5f }, { 0, 0.5f, 1, 0.5f } }, { { 0, 0, 1, 0.55f }, { 0, 0.55f, 0.5f, 0.45f }, { 0.5f, 0.55f, 0.5f, 0.45f } }, { { 0, 0, 0.5f, 0.5f }, { 0.5f, 0, 0.5f, 0.5f }, { 0, 0.5f, 0.5f, 0.5f }, { 0.5f, 0.5f, 0.5f, 0.5f } }, { { 0, 0, 0.34f, 0.5f }, { 0.34f, 0, 0.33f, 0.5f }, { 0.67f, 0, 0.33f, 0.5f }, { 0, 0.5f, 0.34f, 0.5f }, { 0.34f, 0.5f, 0.33f, 0.5f }, { 0.67f, 0.5f, 0.33f, 0.5f } }, { { 0, 0, 0.34f, 0.34f }, { 0.34f, 0, 0.33f, 0.34f }, { 0.67f, 0, 0.33f, 0.34f }, { 0, 0.34f, 0.34f, 0.33f }, { 0.34f, 0.34f, 0.33f, 0.33f }, { 0.67f, 0.34f, 0.33f, 0.33f }, { 0, 0.67f, 0.34f, 0.33f }, { 0.34f, 0.67f, 0.33f, 0.33f }, { 0.67f, 0.67f, 0.33f, 0.33f } } };
    static const char* start[] = { "spektrum", "zahlen", "gonio", "verlauf", "phase", "pegel", "spektrogramm", "dynamik", "wellen" }; l.clear(); r.clear(); tausch.clear(); gross = nullptr; const auto& f = raster[(size_t) juce::jlimit (0, 5, (int) p.zahl ("freiRaster", 3))];
    for (size_t i = 0; i < f.size(); ++i)
    {
        const auto key = "frei" + juce::String ((int) i); auto a = baueAnzeige (p.einst.getProperty (key, start[i]).toString(), p, b); if (a == nullptr) a = baueAnzeige (start[i], p, b); r.push_back (f[i]); a->platzImTitel = 32; addAndMakeVisible (*a); a->gross = [this] (Anzeige* x) { gross = gross == x ? nullptr : x; resized(); }; l.push_back (std::move (a));
        auto t = std::make_unique<juce::TextButton> (U8 ("⋯")); t->setTooltip ("Andere Anzeige oder anderes Raster"); t->setWantsKeyboardFocus (false);
        t->onClick = [this, key, k = t.get()] { juce::PopupMenu m, ra; std::map<juce::String, juce::PopupMenu> g; juce::StringArray re; int n = 1; for (auto& x : anzeigenArten()) { const auto gr = U8 (x.gruppe); if (! re.contains (gr)) re.add (gr); g[gr].addItem (n++, U8 (x.name), true, p.einst.getProperty (key).toString() == x.id); } for (auto& x : re) m.addSubMenu (x, g[x]); static const char* rn[] = { "1 Anzeige", "2 Anzeigen", "3 Anzeigen", "4 Anzeigen", "6 Anzeigen", "9 Anzeigen" }; for (int i2 = 0; i2 < 6; ++i2) ra.addItem (1000 + i2, rn[i2], true, i2 == (int) p.zahl ("freiRaster", 3)); m.addSeparator(); m.addSubMenu ("Raster", ra); m.setLookAndFeel (&shared()); juce::Component::SafePointer<Seiten> ich (this); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (*k), [ich, key] (int w) { if (ich == nullptr || w == 0) return; if (w >= 1000) ich->p.setze ("freiRaster", w - 1000); else ich->p.setze (key.toRawUTF8(), juce::String (anzeigenArten()[(size_t) w - 1].id)); juce::MessageManager::callAsync ([ich] { if (ich != nullptr) ich->baueFrei(); }); }); };
        addAndMakeVisible (*t); tausch.push_back (std::move (t));
    }
    resized();
}
void Seiten::resized()
{
    const auto a = getLocalBounds().toFloat(); if (a.isEmpty()) return;
    for (size_t i = 0; i < l.size(); ++i) { const bool da = gross == nullptr || gross == l[i].get(); l[i]->setVisible (da); if (da) { const auto q = gross != nullptr ? a : juce::Rectangle<float> (a.getX() + r[i].getX() * a.getWidth(), a.getY() + r[i].getY() * a.getHeight(), r[i].getWidth() * a.getWidth(), r[i].getHeight() * a.getHeight()); l[i]->setBounds (q.reduced (4).toNearestInt()); } if (i < tausch.size()) { tausch[i]->setVisible (da); tausch[i]->setBounds (l[i]->getX() + (l[i]->titelWeg ? 8 : l[i]->titelBreite() + 20), l[i]->getY() + 8, 26, 19); tausch[i]->toFront (false); } }
}
void Seiten::bildNeu() { for (auto& a : l) if (a->isVisible()) a->neu(); }
int Seiten::brauchtRoh() const { int n = 0; for (auto& a : l) if (a->isVisible()) n = juce::jmax (n, a->brauchtRoh()); return n; }

struct MessFenster::Zweites : juce::DocumentWindow
{
    MessFenster& f; struct In : juce::Component { Seiten s; juce::ComboBox w; In (MessFenster& q) : s (q.p, q.b, true) { addAndMakeVisible (s); addAndMakeVisible (w); int i = 1; for (auto& x : Seiten::alle()) w.addItem (U8 (x.name), i++); w.onChange = [this, &q] { s.zeige (w.getSelectedId() - 1); q.p.setze ("seite2", w.getSelectedId() - 1); }; w.setSelectedId ((int) q.p.zahl ("seite2", 2) + 1); setLookAndFeel (&shared()); } ~In() override { setLookAndFeel (nullptr); } void paint (juce::Graphics& g) override { g.fillAll (C::window); } void resized() override { auto r = getLocalBounds().reduced (8); w.setBounds (r.removeFromTop (28).removeFromLeft (180)); r.removeFromTop (4); s.setBounds (r); } } in;
    explicit Zweites (MessFenster& q) : DocumentWindow ("Spatzelino Messen", C::window, closeButton | maximiseButton), f (q), in (q) { setUsingNativeTitleBar (true); setContentNonOwned (&in, false); setResizable (true, false); setAlwaysOnTop (true); centreWithSize (1100, 700); setVisible (true); }
    void closeButtonPressed() override { juce::Component::SafePointer<MessFenster> ich (&f); juce::MessageManager::callAsync ([ich] { if (ich != nullptr) ich->zweites.reset(); }); }
};

MessFenster::MessFenster (MessProzessor& pr) : AudioProcessorEditor (pr), p (pr), seiten (pr, b, false)
{
    setLookAndFeel (&shared()); tips.setLookAndFeel (&shared()); ++p.fenster; { const std::lock_guard sl (p.kern.schloss); p.kern.wirdGezeigt = true; }
    int i = 0; for (auto& s : Seiten::alle()) { auto k = std::make_unique<juce::TextButton> (U8 (s.name)); k->setRadioGroupId (77, juce::dontSendNotification); k->setWantsKeyboardFocus (false); k->onClick = [this, i] { zeige (i); }; addAndMakeVisible (*k); reiter.push_back (std::move (k)); ++i; }
    knopf (hoeren, U8 ("Hören"), "Mono, Mitte, Seite, ein Kanal oder ein Frequenzbereich. Das ändert, was du hörst, aber nie den Export.", [this] { hoerMenue(); });
    knopf (halten, "Anhalten", "Hält die Messung an, der Ton läuft weiter", [this] { p.setze ("haelt", halten.getToggleState() ? 1 : 0); }); halten.setClickingTogglesState (true); halten.setToggleState (p.zahl ("haelt", 0) > 0.5, juce::dontSendNotification);
    knopf (neu, "Neu messen", "Setzt die laufende Messung zurück. Rechts daneben unter „Mehr“ löschst du auch die Messung des Songs.", [this] { p.ruecksetzen(); for (int c = 0; c < 2; ++c) b.halt[c] = b.haltTp[c] = 0; });
    knopf (mehr, "Mehr", "Bericht speichern, Werte kopieren, zweites Fenster, Einstellungen", [this] { mehrMenue(); });
    addAndMakeVisible (seiten); int w = p.fensterB, h = p.fensterH;       // read first: setResizeLimits already resizes to the minimum
    setResizable (true, true); setResizeLimits (820, 520, 4000, 2600); if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) { w = juce::jmin (w, (int) (0.95 * d->userBounds.getWidth())); h = juce::jmin (h, (int) (0.86 * d->userBounds.getHeight())); }
    lies (true); zeige ((int) p.zahl ("seite", 0)); setSize (juce::jmax (820, w), juce::jmax (520, h)); startTimerHz (30);
}
MessFenster::~MessFenster() { stopTimer(); zweites.reset(); if (--p.fenster == 0) { p.hoeren = MessProzessor::normal; p.blind.laeuft = false; const std::lock_guard sl (p.kern.schloss); p.kern.wirdGezeigt = false; } tips.setLookAndFeel (nullptr); setLookAndFeel (nullptr); }
void MessFenster::knopf (juce::TextButton& k, const juce::String& t, const char* h, std::function<void()> f) { k.setButtonText (t); k.setTooltip (U8 (h)); k.setWantsKeyboardFocus (false); k.setMouseClickGrabsKeyboardFocus (false); k.onClick = std::move (f); addAndMakeVisible (k); }
void MessFenster::zeige (int s) { seiten.zeige (s); for (int i = 0; i < (int) reiter.size(); ++i) reiter[(size_t) i]->setToggleState (i == seiten.seite(), juce::dontSendNotification); if ((int) p.zahl ("seite", 0) != seiten.seite()) p.setze ("seite", seiten.seite()); }
void MessFenster::resized()
{
    auto r = getLocalBounds().reduced (10, 8); auto o = r.removeFromTop (30); mehr.setBounds (o.removeFromRight (62)); o.removeFromRight (6); neu.setBounds (o.removeFromRight (98)); o.removeFromRight (6); halten.setBounds (o.removeFromRight (80)); o.removeFromRight (6); hoeren.setBounds (o.removeFromRight (120)); r.removeFromTop (5); auto t = r.removeFromTop (28); const int bw = juce::jmin (112, t.getWidth() / (int) reiter.size()); for (auto& k : reiter) k->setBounds (t.removeFromLeft (bw).reduced (2, 0)); r.removeFromTop (5); r.removeFromBottom (20); seiten.setBounds (r);
    if (std::abs (getWidth() - p.fensterB) > 6 || std::abs (getHeight() - p.fensterH) > 6) { p.fensterB = getWidth(); p.fensterH = getHeight(); }
}
void MessFenster::paint (juce::Graphics& g)
{
    g.fillAll (C::window); text (g, "SPATZELINO", { 16, 8, 120, 30 }, 17, C::text, 2); text (g, "MESSEN", { 126, 9, 70, 30 }, 12, C::accent, 1); text (g, p.spurname(), { 198, 9, (float) juce::jmax (40, hoeren.getX() - 210), 30 }, 13, C::muted);
    auto u = getLocalBounds().toFloat().removeFromBottom (24).reduced (16, 0); static const char* n[] = { "", "in Mono", "nur die Mitte", "nur die Seite", "nur links", "nur rechts", "nur einen Frequenzbereich", "die Referenz", "den Ton vor der Kette", "den Testton" }; const int h = p.hoeren.load(); const bool blind = p.blind.laeuft; const auto f = h == 0 && ! blind ? C::value : C::amber; g.setColour (f); g.fillEllipse (u.removeFromLeft (14).withSizeKeepingCentre (7, 7)); text (g, blind ? juce::String ("Blindtest") : h == 0 ? "Bit-perfekt: Ausgang gleich Eingang" : U8 ("Du hörst ") + U8 (n[h]) + U8 (". Klick auf „Hören beenden“ schaltet es aus."), u, 12, h == 0 ? C::text : C::amber, 0);
    text (g, (p.letzteMeldung.isNotEmpty() ? p.letzteMeldung + "   " : juce::String()) + (p.laedt.load() > 0 ? (p.fortschritt.load() > 0 ? juce::String (p.fortschritt.load()) + " Songs gemessen ...   " : juce::String ("Datei wird gemessen ...   ")) : juce::String()) + (b.verloren > 0 ? U8 ("Lücke in der Messung: Computer überlastet   ") : juce::String()) + juce::String (p.isUsingDoublePrecision() ? "64" : "32") + " Bit, " + db (b.rate / 1000, 1) + " kHz, keine Latenz", u, 11.5f, C::muted, 0, juce::Justification::centredRight);
}
void MessFenster::hoerMenue()
{
    if (p.hoeren.load() != MessProzessor::normal) { p.hoeren = MessProzessor::normal; p.blind.laeuft = false; return; }
    juce::PopupMenu m, ba; static const char* n[] = { "Mono", "Mitte", "Seite", "Nur links", "Nur rechts" }; for (int i = 0; i < 5; ++i) m.addItem (i + 1, n[i]); static const struct { const char* n; double a, e; } l[] = { { "Tiefbass, 20 bis 60 Hz", 20, 60 }, { "Bass, 60 bis 150 Hz", 60, 150 }, { "Tiefe Mitten, 150 bis 400 Hz", 150, 400 }, { "Mitten, 400 Hz bis 2 kHz", 400, 2000 }, { "Präsenz, 2 bis 6 kHz", 2000, 6000 }, { "Höhen, 6 bis 20 kHz", 6000, 20000 } }; for (int i = 0; i < 6; ++i) ba.addItem (100 + i, U8 (l[i].n)); m.addSubMenu ("Nur ein Bereich", ba); m.setLookAndFeel (&shared()); juce::Component::SafePointer<MessFenster> ich (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (hoeren), [ich] (int w) { if (ich == nullptr || w == 0) return; auto& q = ich->p; if (w >= 100) { q.bereichVon = l[w - 100].a; q.bereichBis = l[w - 100].e; q.hoeren = MessProzessor::bereich; } else q.hoeren = w; });
}
void MessFenster::mehrMenue()
{
    juce::PopupMenu m, k; m.addItem (1, "Bericht speichern"); k.addItem (2, "Als Text"); k.addItem (3, U8 ("Als Tabelle für Excel (CSV)")); m.addSubMenu ("Kopieren", k); m.addItem (5, "Bild speichern"); m.addSeparator(); m.addItem (6, U8 ("Eigenes Fenster für den zweiten Bildschirm"), true, zweites != nullptr); m.addItem (7, "Beim Start von Cubase automatisch neu messen", true, p.zahl ("startNeu", 0) > 0.5); m.addSeparator(); m.addItem (8, U8 ("Messung des Songs löschen")); m.addItem (9, "Alle Spuren neu messen"); m.addItem (10, "Ordner mit Berichten zeigen"); m.setLookAndFeel (&shared()); juce::Component::SafePointer<MessFenster> ich (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (mehr), [ich] (int w)
    {
        if (ich == nullptr || w == 0) return; auto& q = ich->p; const auto datei = [&q] (const juce::String& e) { const auto o = MessProzessor::ordner(); o.createDirectory(); return o.getNonexistentChildFile (juce::File::createLegalFileName ("Messung " + q.spurname()) + " " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M"), e); };
        if (w == 1) { const auto f = datei (".html"); q.letzteMeldung = f.replaceWithText (q.berichtHtml()) ? "Gespeichert: " + f.getFileName() : "Konnte nicht speichern"; }
        else if (w == 2) { juce::SystemClipboard::copyTextToClipboard (q.berichtText()); q.letzteMeldung = "Werte kopiert"; } else if (w == 3) { juce::SystemClipboard::copyTextToClipboard (q.berichtCsv()); q.letzteMeldung = "Tabelle kopiert"; } else if (w == 5) { const auto i = ich->createComponentSnapshot (ich->getLocalBounds(), true, 2.0f); const auto f = datei (".png"); juce::FileOutputStream o (f); q.letzteMeldung = o.openedOk() && juce::PNGImageFormat().writeImageToStream (i, o) ? "Bild gespeichert: " + f.getFileName() : "Konnte nicht speichern"; }
        else if (w == 6) { if (ich->zweites != nullptr) ich->zweites.reset(); else ich->zweites = std::make_unique<Zweites> (*ich); } else if (w == 7) q.setze ("startNeu", q.zahl ("startNeu", 0) > 0.5 ? 0 : 1); else if (w == 8) q.kern.vergissSong(); else if (w == 9) { for (auto* x : MessProzessor::alle()) { x->ruecksetzen(); x->kern.vergissSong(); } } else if (w == 10) { MessProzessor::ordner().createDirectory(); MessProzessor::ordner().startAsProcess(); }
        ich->repaint();
    });
}
void MessFenster::lies (bool langsam)
{
    const auto jetzt = juce::Time::getMillisecondCounterHiRes() / 1000; const int roh = juce::jmax (seiten.brauchtRoh(), zweites != nullptr ? zweites->in.s.brauchtRoh() : 0); const float f = 0.88f;
    {
        const std::lock_guard sl (p.kern.schloss); auto& k = p.kern; b.m = k.m; b.s = k.s; b.psr = k.psr; b.korr = k.korr; b.rate = k.rate; b.bpm = k.bpm; b.ppq = k.ppq; b.takt = k.takt; b.nenner = k.nenner; b.sek = (double) k.position / k.rate; b.spielt = k.laeuft; b.gleich = std::abs (k.gleich[0]) > std::abs (k.gleich[1]) ? k.gleich[0] : k.gleich[1]; b.verloren = k.verloren; b.bits = k.bitsBenutzt; b.ueberVoll = k.ueberVoll; b.ton = k.ton; b.stimmung = k.stimmung;
        for (int c = 0; c < 2; ++c) { b.spitze[c] = juce::jmax ((float) k.spitzeJetzt[c], b.spitze[c] * f); k.spitzeJetzt[c] = 0; const float t = (float) k.tpJetzt[c]; k.tpJetzt[c] = 0; b.tp[c] = juce::jmax (t, b.tp[c] * f); b.haltTp[c] = juce::jmax (b.haltTp[c], t); if (b.spitze[c] >= b.halt[c]) { b.halt[c] = b.spitze[c]; b.haltSeit[c] = jetzt; } else if (jetzt - b.haltSeit[c] > 2.5) b.halt[c] *= 0.97f; b.rms[c] = (float) std::sqrt (k.mitte300[c]); b.rms600[c] = (float) std::sqrt (k.rms600[c]); b.vu[c] = (float) k.vu[c]; b.ppm1[c] = (float) k.ppm1[c]; b.ppm2[c] = (float) k.ppm2[c]; }
        b.live = k.live; b.oben = k.halt; const double g = juce::jmax (1e-9, k.summenGewicht); for (size_t i = 0; i < spalten; ++i) { b.mittelL[i] = k.summe.ll[i] / g; b.mittelR[i] = k.summe.rr[i] / g; b.mittelX[i] = k.summe.lr[i] / g; } b.terz = k.terz; b.terzMax = k.terzMax; b.ruhe = k.ruhe;
        b.rohL.resize ((size_t) roh); b.rohR.resize ((size_t) roh); if (roh > 0) k.hoere (b.rohL.data(), b.rohR.data(), roh);
        if (langsam) { b.karte = k.song; b.wellen = k.wellen; b.schlaege = k.anschlaege; b.ereignisse = k.ereignisse; b.strom = k.strom; }
    }
    if (! langsam) return; b.karte.resize (songEnde (b.karte)); if (b.wellen.size() > b.karte.size() * 10) b.wellen.resize (b.karte.size() * 10); b.seit = werteAus (b.strom, 0, b.strom.size()); b.song = werteAus (b.karte, 0, songEnde (b.karte)); b.songM = verlauf (b.karte, 0, b.karte.size(), 4); b.songS = verlauf (b.karte, 0, b.karte.size(), 30); b.bild = klangbild (b.karte, 0, b.karte.size()); b.ziel = p.zielbereich(); b.teile = p.teile(); b.tonarten = tonarten (chroma (b.karte, 0, b.karte.size())); b.tempo = tempo (b.schlaege, 0, 1e9); sucheBrummen (b.ruhe, b.song.rmsLaut, b.brummen, b.brummDb); b.ausklang = ausklang (b.wellen); b.hall = hallanteil (b.wellen); b.hinweise = p.pruefung(); if (b.auswahlBis > b.auswahlVon + 0.4) b.auswahl = werteAus (b.karte, (size_t) (b.auswahlVon * 10), (size_t) (b.auswahlBis * 10)); ++b.nummer;
}
void MessFenster::timerCallback()
{
    ++uhr; bool la = false; if (uhr % 15 == 0) { size_t n = 0; int st = 0; { const std::lock_guard sl (p.kern.schloss); n = p.kern.strom.size() + p.kern.song.size(); st = p.kern.stand; } la = n != gemessen || st != kernStand || p.refStand != refStand; if (n > 40000 && uhr % 60 != 0) la = la && st != kernStand; if (la) { gemessen = n; kernStand = st; refStand = p.refStand; } }
    lies (la); seiten.bildNeu(); if (zweites != nullptr) zweites->in.s.bildNeu(); const bool h = p.hoeren.load() != 0; hoeren.setButtonText (h ? U8 ("Hören beenden") : U8 ("Hören")); hoeren.setToggleState (h, juce::dontSendNotification); if (uhr % 10 == 0) repaint (0, 0, getWidth(), 40); repaint (0, getHeight() - 26, getWidth(), 26);
}
