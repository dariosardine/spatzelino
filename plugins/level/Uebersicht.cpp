#include "Uebersicht.h"
#define U8(x) juce::String::fromUTF8 (x)
using namespace Look;

static juce::String db (double v, bool vz = false)
{
    if (v <= -190) return U8 ("–");
    return (v < -0.049 ? U8 ("−") : vz && v > 0.049 ? juce::String ("+") : juce::String()) + juce::String (std::abs (v), 1).replaceCharacter ('.', ',');
}
static const int sp[] = { 16, 236, 470, 548, 616, 694, 772, 812 };      // name, instrument, before, gain, after, target, group, status

juce::TextButton& Uebersicht::knopf (juce::TextButton& b, const char* t, const char* h)
{
    b.setButtonText (U8 (t)); b.setTooltip (U8 (h)); b.setMouseClickGrabsKeyboardFocus (false); b.setWantsKeyboardFocus (false); addAndMakeVisible (b); return b;
}
Uebersicht::Uebersicht (LevelProzessor& pr) : p (pr)
{
    knopf (namen, "Presets nach Namen", "Lädt für jede Spur ohne Preset das passende Instrument, erkannt am Spurnamen. Geht vor oder nach dem Lernen. Am Klang ändert sich dadurch nichts, solange noch nichts angewendet ist.").onClick = [this]
    {
        aktualisiere();              // a track may be gone since the last picture
        int n = 0; juce::String g; for (auto& z : zeilen) if (z.p->genreId().isNotEmpty()) g = z.p->genreId();
        for (auto& z : zeilen) if (! z.p->hatVorlage() && ! z.p->gesperrt()) if (auto* i = Vorlagen::erkenne (z.p->spurname())) { z.p->ladeVorlage (i->id, g); ++n; }
        meldung = n == 0 ? U8 ("Keine Spur ohne Preset mit bekanntem Namen gefunden.") : juce::String (n) + (n == 1 ? " Preset geladen." : " Presets geladen. Bitte kurz durchsehen."); meldungZeit = 60; aktualisiere();
    };
    knopf (lernen, "Alle lernen", "Danach den Song einmal abspielen oder exportieren. Alle Spuren messen gleichzeitig. Busse warten, bis die Einzelspuren angewendet sind.").onClick = [this]
    {
        aktualisiere(); bool l = false; for (auto& z : zeilen) l = l || z.p->lernt();
        if (l) Verbund::beendeAlle(); else Verbund::lerneAlle();
        aktualisiere();
    };
    knopf (anwenden, "Alle anwenden", "Stellt jede fertig gelernte Spur auf ihr Ziel. Gesperrte Spuren bleiben, wie sie sind. In einem fertigen Mix verschiebt das die Balance der Fader.").onClick = [this]
    {
        const int n = Verbund::wendeAlleAn(); meldung = n == 0 ? U8 ("Nichts anzuwenden.") : juce::String (n) + (n == 1 ? " Spur angewendet." : " Spuren angewendet."); meldungZeit = 60; aktualisiere();
    };
    knopf (paare, "Paare koppeln", "Spuren, die laut Name ein Mikrofonpaar sind, bekommen denselben Gain und denselben Ride. Bitte nur bei echten Mikrofonpaaren, nicht bei zwei Aufnahmen.").onClick = [this]
    {
        const auto l = Verbund::paare(); juce::PopupMenu m; m.setLookAndFeel (&getLookAndFeel()); int i = 1;
        m.addSectionHeader (U8 ("Welche Paare koppeln?")); for (auto& x : l) m.addItem (i++, x.a->spurname() + "  +  " + x.b->spurname());
        if (l.size() > 1) { m.addSeparator(); m.addItem (9999, "Alle"); }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (paare), [l] (int r) { for (size_t k = 0; k < l.size(); ++k) if (r == 9999 || r == (int) k + 1) Verbund::koppele ({ l[k].a, l[k].b }, Verbund::freieGruppe()); });
    };
    knopf (kit, "Kit gemeinsam", "Ein Gain für alle Schlagzeug-Mikrofone: Die Balance der Aufnahme bleibt. Aus heißt: jedes Mikrofon auf sein eigenes Ziel.").onClick = [this]
    {
        aktualisiere(); std::vector<LevelProzessor*> l; int alt = 0; bool gleich = true;
        for (auto& z : zeilen) if (auto* i = Vorlagen::instrument (z.p->instrumentId()); i != nullptr && juce::String (i->gruppe) == "Schlagzeug") { if (l.empty()) alt = z.p->gruppe(); gleich = gleich && z.p->gruppe() == alt; l.push_back (z.p); }
        if (l.size() > 1) Verbund::koppele (l, gleich && alt > 0 ? 0 : Verbund::freieGruppe());
        else { meldung = U8 ("Dafür brauchen mindestens zwei Spuren ein Schlagzeug-Preset."); meldungZeit = 80; }
    };
    auto schalter = [this] (juce::TextButton& b, const char* t, const char* h, int bit) { knopf (b, t, h).onClick = [bit] { Verbund::zentral().fetch_xor (bit); }; };
    schalter (rideAus, "Ride aus", "Schaltet den Ride auf allen Spuren aus und wieder ein. Die Einstellungen bleiben genau gleich.", Verbund::ausRide);
    schalter (stilleAus, "Stille aus", "Schaltet die Stille in Pausen auf allen Spuren aus und wieder ein.", Verbund::ausStille);
    schalter (allesAus, "Alles aus", "Alle Spuren laufen ohne Spatzelino Level. Noch ein Klick, und alles ist wie vorher.", Verbund::ausAlles);
    knopf (bericht, "Bericht speichern", "Schreibt eine Liste aller Spuren nach Dokumente/Spatzelino/Level/Berichte.").onClick = [this]
    {
        const auto f = Verbund::schreibeBericht(); meldung = f == juce::File() ? U8 ("Der Bericht ließ sich nicht speichern.") : "Gespeichert: " + f.getFileName(); meldungZeit = 160;
    };
}
void Uebersicht::resized()
{
    namen.setBounds (16, 14, 170, 34); lernen.setBounds (194, 14, 130, 34); anwenden.setBounds (332, 14, 134, 34); paare.setBounds (486, 14, 124, 34); kit.setBounds (618, 14, 124, 34);
    rideAus.setBounds (getWidth() - 16 - 3 * 108, 14, 100, 34); stilleAus.setBounds (getWidth() - 16 - 2 * 108, 14, 100, 34); allesAus.setBounds (getWidth() - 16 - 108 + 8, 14, 100, 34);
    bericht.setBounds (getWidth() - 176, getHeight() - 44, 160, 32);
}
void Uebersicht::aktualisiere()
{
    zeilen = Verbund::uebersicht();
    const int sichtbar = liste().getHeight() / zeilenHoehe(); start = juce::jlimit (0, juce::jmax (0, (int) zeilen.size() - sichtbar), start);
    bool l = false, a = false; for (auto& z : zeilen) { l = l || z.p->lernt(); a = a || z.kannAnwenden; }
    lernen.setButtonText (l ? "Lernen beenden" : "Alle lernen"); lernen.setToggleState (l, juce::dontSendNotification); anwenden.setEnabled (a);
    paare.setEnabled (! Verbund::paare().empty());
    const int m = Verbund::zentral(); rideAus.setToggleState ((m & Verbund::ausRide) != 0, juce::dontSendNotification); stilleAus.setToggleState ((m & Verbund::ausStille) != 0, juce::dontSendNotification); allesAus.setToggleState ((m & Verbund::ausAlles) != 0, juce::dontSendNotification);
    if (meldungZeit > 0 && --meldungZeit == 0) meldung = {};
    repaint();
}
void Uebersicht::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) { start -= juce::roundToInt (w.deltaY * 10); aktualisiere(); }
void Uebersicht::mouseDown (const juce::MouseEvent& e)
{
    aktualisiere();
    if (! liste().contains (e.getPosition())) { gewaehlt.clear(); repaint(); return; }
    const int i = start + (e.y - liste().getY()) / zeilenHoehe();
    if (i < 0 || i >= (int) zeilen.size()) { gewaehlt.clear(); repaint(); return; }
    auto* q = zeilen[(size_t) i].p;
    if (e.mods.isPopupMenu()) { if (gewaehlt.count (q) == 0) gewaehlt = { q }; zeilenMenue (zeilen[(size_t) i]); }
    else if (e.mods.isCommandDown() || e.mods.isShiftDown()) { if (gewaehlt.count (q) > 0) gewaehlt.erase (q); else gewaehlt.insert (q); }
    else gewaehlt = { q };
    repaint();
}
void Uebersicht::zeilenMenue (const Verbund::Zeile& z)
{
    juce::PopupMenu m; m.setLookAndFeel (&getLookAndFeel());
    m.addSectionHeader (gewaehlt.size() > 1 ? juce::String ((int) gewaehlt.size()) + " Spuren" : z.name);
    m.addItem (1, "Lernen"); m.addItem (2, "Anwenden"); m.addSeparator();
    m.addItem (3, "Als Gruppe koppeln: gleicher Gain und Ride", gewaehlt.size() > 1); m.addItem (4, U8 ("Aus der Gruppe nehmen"), z.gruppe > 0); m.addSeparator();
    juce::PopupMenu inst; juce::String g; juce::PopupMenu u; int nr = 100;
    for (auto& i : Vorlagen::instrumente()) { if (g != i.gruppe) { if (g.isNotEmpty()) inst.addSubMenu (g, u); u = {}; g = i.gruppe; } u.addItem (nr++, U8 (i.name)); }
    inst.addSubMenu (g, u); m.addSubMenu ("Preset", inst);
    juce::PopupMenu gen; nr = 500; for (auto& x : Vorlagen::genres()) gen.addItem (nr++, U8 (x.name)); m.addSubMenu (U8 ("Genre für alle Spuren"), gen);
    m.addSeparator(); m.addItem (6, "Sperren", true, z.p->gesperrt());
    std::vector<LevelProzessor*> l (gewaehlt.begin(), gewaehlt.end());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [l, erster = z.p] (int r)
    {
        const auto da = Verbund::alle(); auto lebt = [&da] (LevelProzessor* x) { return std::find (da.begin(), da.end(), x) != da.end(); };     // the project may have changed meanwhile
        if (r == 0 || ! lebt (erster)) return;
        if (r == 3) { std::vector<LevelProzessor*> k; for (auto* x : l) if (lebt (x)) k.push_back (x); Verbund::koppele (k, Verbund::freieGruppe()); return; }
        if (r >= 500) { const juce::String id = Vorlagen::genres()[(size_t) (r - 500)].id; for (auto* x : da) if (x->hatVorlage() && x->instrumentId().isNotEmpty()) x->ladeVorlage (x->instrumentId(), id); return; }
        for (auto* x : l)
        {
            if (! lebt (x)) continue;
            if (r == 1) x->lerneNeu(); else if (r == 2) { if (x->gruppe() > 0) Verbund::wendeGruppeAn (x->gruppe(), *x); else x->wendeAn(); }
            else if (r == 4) x->setzeGruppe (0); else if (r == 6) x->setzeSperre (! x->gesperrt());
            else if (r >= 100) x->ladeVorlage (Vorlagen::instrumente()[(size_t) (r - 100)].id, x->genreId());
        }
    });
}
void Uebersicht::paint (juce::Graphics& g)
{
    card (g, getLocalBounds().toFloat());
    const int b = getWidth(), h = zeilenHoehe();
    g.setFont (font (12.0f, 1)); g.setColour (C::muted);
    static const char* kopf[] = { "SPUR", "PRESET", "VORHER", "GAIN", "NACHHER", "ZIEL", "", "STATUS UND HINWEIS" };
    for (int i = 0; i < 8; ++i) g.drawText (U8 (kopf[i]), sp[i], 66, (i < 7 ? sp[i + 1] : b) - sp[i] - (i >= 2 && i <= 5 ? 14 : 4), 18, i >= 2 && i <= 5 ? juce::Justification::centredRight : juce::Justification::centredLeft);
    const auto l = liste();
    juce::Graphics::ScopedSaveState s (g); 
    for (int i = start; i < (int) zeilen.size() && (i - start + 1) * h <= l.getHeight(); ++i)
    {
        const auto& z = zeilen[(size_t) i]; const int y = l.getY() + (i - start) * h;
        if (gewaehlt.count (z.p) > 0) { g.setColour (C::accent.withAlpha (0.18f)); g.fillRoundedRectangle (8.0f, (float) y, (float) b - 16, (float) h - 1, 5); }
        else if (i % 2 == 0) { g.setColour (C::cardHi); g.fillRoundedRectangle (8.0f, (float) y, (float) b - 16, (float) h - 1, 5); }
        if (z.farbe != 0) { g.setColour (juce::Colour (z.farbe).withAlpha (1.0f)); g.fillRoundedRectangle (10.0f, (float) y + 5, 3, (float) h - 11, 1.5f); }
        g.setFont (font (13.5f, z.p == &p ? 1 : 0)); g.setColour (C::text); g.drawText (z.name.isEmpty() ? U8 ("ohne Namen") : z.name, sp[0] + 4, y, sp[1] - sp[0] - 14, h, juce::Justification::centredLeft, true);
        g.setFont (font (13.0f)); g.setColour (C::muted); g.drawText (z.instrument, sp[1], y, sp[2] - sp[1] - 4, h, juce::Justification::centredLeft, true);
        auto w = [&] (int k, const juce::String& t, juce::Colour c) { g.setColour (c); g.drawText (t, sp[k], y, sp[k + 1] - sp[k] - 14, h, juce::Justification::centredRight); };
        w (2, db (z.gemessen), C::text); w (3, db (z.gain, true), C::value); w (4, db (z.danach), C::text); w (5, db (z.ziel), C::muted);
        if (z.gruppe > 0) { g.setColour (gruppenFarbe (z.gruppe)); g.fillEllipse ((float) sp[6], (float) y + 5, 16, 16); g.setColour (juce::Colours::black); g.setFont (font (11.5f, 2)); g.drawText (juce::String (z.gruppe), sp[6], y + 5, 16, 16, juce::Justification::centred); }
        g.setFont (font (13.0f)); g.setColour (z.warnung.isNotEmpty() ? C::amber : z.status == "angewendet" ? C::value : C::text);
        g.drawText (z.status + (z.warnung.isNotEmpty() ? U8 (": ") + z.warnung : juce::String()), sp[7], y, b - sp[7] - 14, h, juce::Justification::centredLeft, true);
    }
    g.setColour (C::muted); g.setFont (font (13.0f));
    const auto t = meldung.isNotEmpty() ? meldung : Verbund::zentral() != 0 ? U8 ("Achtung: Auf allen Spuren ist gerade etwas abgeschaltet.") : juce::String ((int) zeilen.size()) + U8 (" Spuren. Klick wählt aus, Strg oder Umschalt für mehrere, Rechtsklick für alles Weitere.");
    if (meldung.isEmpty() && Verbund::zentral() != 0) g.setColour (C::amber);
    g.drawText (t, 16, getHeight() - 42, b - 210, 28, juce::Justification::centredLeft, true);
}
