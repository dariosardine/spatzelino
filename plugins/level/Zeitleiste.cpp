#include "Zeitleiste.h"
#define U8(x) juce::String::fromUTF8 (x)
using namespace Look;

static juce::String db (double v, bool vz = false)
{
    if (v <= -190) return U8 ("–");
    return (v < -0.049 ? U8 ("−") : vz && v > 0.049 ? juce::String ("+") : juce::String()) + juce::String (std::abs (v), 1).replaceCharacter ('.', ',');
}
juce::String Zeitleiste::zeit (double s, bool zehntel)
{
    s = juce::jmax (0.0, s);
    const int m = (int) s / 60; const double r = s - m * 60;
    return juce::String (m) + ":" + (zehntel ? juce::String (r, 1).paddedLeft ('0', 4).replaceCharacter ('.', ',') : juce::String ((int) r).paddedLeft ('0', 2));
}
juce::String Zeitleiste::teilName (int a)
{
    static const char* n[] = { "Teil", "Intro", "Strophe", "Pre-Chorus", "Refrain", "Bridge", "Solo", "Outro" };
    return n[juce::jlimit (0, 7, a)];
}

Zeitleiste::Zeitleiste (LevelProzessor& pr) : p (pr) {}

void Zeitleiste::zeigeAlles() { vonHand = false; t0 = 0; t1 = juce::jmax (10.0, laenge); repaint(); }
void Zeitleiste::zoom (double f, double um)
{
    if (um < 0) um = 0.5 * (t0 + t1);
    const double b = juce::jlimit (1.0, juce::jmax (10.0, laenge), (t1 - t0) * f);
    const double a = (um - t0) / (t1 - t0);
    t0 = juce::jlimit (0.0, juce::jmax (0.0, juce::jmax (10.0, laenge) - b), um - a * b); t1 = t0 + b;
    vonHand = b < juce::jmax (10.0, laenge) - 0.01; repaint();
}

void Zeitleiste::aktualisiere (const Pegel::Ergebnis& e)
{
    erg = e;
    const int ende = p.lerner.ende();
    laenge = (double) ende / Pegel::proSekunde;
    if (! vonHand) { t0 = 0; t1 = juce::jmax (10.0, laenge); }
    // the curve in use, or what "Anwenden" would do
    std::vector<float> z; for (auto* q : p.getParameters()) z.push_back (q->getValue());
    z.push_back ((float) p.lernStand()); z.push_back (p.lernt() ? 1.0f : 0.0f);
    const auto* b = p.bearbeitung().get(); z.push_back ((float) (reinterpret_cast<std::uintptr_t> (b) & 0xffffff)); z.push_back ((float) p.preGain());
    if (const auto f = p.fahrt(); ! p.neuesNichtAngewendet() && ! p.lernt()) { if (f != fahrt) { fahrt = f; vorlaeufig = false; repaint(); } zustand.clear(); }
    else if (z != zustand) { zustand = z; fahrt = p.lernt() ? nullptr : p.vorschau (e.gain + p.preGain()); vorlaeufig = true; repaint(); }

    const int breite = getWidth();
    if (bildStand != p.lernStand() || bildEnde != ende || ! juce::exactlyEqual (bildT0, t0) || ! juce::exactlyEqual (bildT1, t1) || bildBreite != breite)
    {
        bildStand = p.lernStand(); bildEnde = ende; bildT0 = t0; bildT1 = t1; bildBreite = breite;
        bild.assign ((size_t) juce::jmax (0, breite), -200.0f);
        for (int x = 0; x < breite; ++x)
        {
            const int von = (int) (sekunde (x) * 100), bis = juce::jmax (von + 1, (int) (sekunde (x + 1) * 100));
            double q = 0; int c = 0;
            for (int i = von; i < bis; ++i) if (auto* k = p.lerner.punkt (i); k != nullptr && k->gueltig.load() != 0) { q += juce::jmax ((double) k->quadrat[0].load(), (double) k->quadrat[1].load()); ++c; }
            if (c > 0) bild[(size_t) x] = (float) Pegel::energieDb (q / c);
        }
        repaint();
    }
    const double kopf = p.jetztSekunde.load();
    if (! juce::exactlyEqual (kopf, letzterKopf))
    {
        repaint (juce::Rectangle<int> ((int) xBei (letzterKopf) - 2, 0, 5, getHeight())); repaint (juce::Rectangle<int> ((int) xBei (kopf) - 2, 0, 5, getHeight()));
        if (p.spielt() && vonHand && letzterKopf <= t1 && letzterKopf >= t0 && (kopf > t1 || kopf < t0) && zieht < 0) { const double b2 = t1 - t0; t0 = juce::jlimit (0.0, juce::jmax (0.0, laenge - b2), kopf - 0.05 * b2); t1 = t0 + b2; }
        letzterKopf = kopf;
    }
}

int Zeitleiste::einheitBei (juce::Point<int> m) const
{
    if (fahrt == nullptr || ! flaeche().contains (m)) return -1;
    const double t = sekunde (m.x), spiel = 3 * (t1 - t0) / juce::jmax (1, getWidth());
    for (size_t i = 0; i < fahrt->einheiten.size(); ++i) if (t >= fahrt->einheiten[i].von - spiel && t <= fahrt->einheiten[i].bis + spiel) return (int) i;
    return -1;
}
int Zeitleiste::teilBei (double t) const
{
    int r = -1; const auto& l = p.bearbeitung()->teile;
    for (size_t i = 0; i < l.size(); ++i) if (l[i].ab <= t) r = (int) i;
    return r;
}

void Zeitleiste::mouseMove (const juce::MouseEvent& e)
{
    const int u = einheitBei (e.getPosition());
    if (u != ueber) { ueber = u; repaint(); }
    const auto f = flaeche();
    setMouseCursor (u >= 0 ? juce::MouseCursor::UpDownResizeCursor : e.y >= f.getBottom() ? juce::MouseCursor::IBeamCursor : juce::MouseCursor::NormalCursor);
    if (u >= 0) setTooltip ({});
    else if (e.y < f.getY()) setTooltip (U8 ("Songteile: Rechtsklick für Name und eigenes Ziel. Grenzen lassen sich ziehen."));
    else if (e.y >= f.getBottom()) setTooltip (U8 ("Ziehen: Abschnitt auswählen, zum Beispiel um nur dort zu messen."));
    else setTooltip (p.hatGelernt() ? U8 ("Mausrad: Zoom. Wort nach oben oder unten ziehen: lauter oder leiser. Rechtsklick: mehr.") : juce::String());
}
void Zeitleiste::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { menue (e); return; }
    if (p.gesperrt() || ! p.hatGelernt()) return;
    const auto f = flaeche();
    if (e.y >= f.getBottom()) { waehlt = true; auswahlVon = auswahlBis = sekunde (e.x); return; }
    if (e.y < f.getY())
    {
        const auto& l = p.bearbeitung()->teile;
        for (size_t i = 0; i < l.size(); ++i) if (l[i].ab > 0.01 && std::abs (xBei (l[i].ab) - (float) e.x) < 6) { ziehtTeil = (int) i; teilZeit = l[i].ab; return; }
        return;
    }
    zieht = einheitBei (e.getPosition());
    if (zieht >= 0) ziehtStart = ziehtDb = (double) fahrt->einheiten[(size_t) zieht].hand;
    else { schiebt = true; schiebtT0 = t0; }
}
void Zeitleiste::mouseDrag (const juce::MouseEvent& e)
{
    if (waehlt) { auswahlBis = juce::jlimit (0.0, laenge, sekunde (e.x)); repaint(); }
    else if (ziehtTeil >= 0) { teilZeit = juce::jlimit (0.5, laenge, sekunde (e.x)); repaint(); }
    else if (zieht >= 0) { ziehtDb = juce::jlimit (-12.0, 12.0, std::round ((ziehtStart - e.getDistanceFromDragStartY() * (e.mods.isShiftDown() ? 0.02 : 0.1)) * 10) / 10); repaint(); }
    else if (schiebt && vonHand) { const double b = t1 - t0; t0 = juce::jlimit (0.0, juce::jmax (0.0, laenge - b), schiebtT0 - e.getDistanceFromDragStartX() * b / juce::jmax (1, getWidth())); t1 = t0 + b; repaint(); }
}
void Zeitleiste::korrigiere (double von, double bis, std::function<void (Pegel::Korrektur&)> was)
{
    p.bearbeite ([&] (LevelProzessor::Bearbeitung& b)
    {
        const double m = 0.5 * (von + bis);
        Pegel::Korrektur k { von - 0.004, bis + 0.004, 0, false };
        for (auto& h : b.hand) if (m >= h.von && m < h.bis) { k.db = h.db; k.gewollt = h.gewollt; }
        std::erase_if (b.hand, [&] (auto& h) { const double c = 0.5 * (h.von + h.bis); return c >= k.von && c <= k.bis; });
        was (k);
        b.hand.push_back (k);
        std::erase_if (b.hand, [] (auto& h) { return std::abs (h.db) < 0.01 && ! h.gewollt && h.bis - h.von < 0.02; });
    });
}
void Zeitleiste::mouseUp (const juce::MouseEvent&)
{
    if (waehlt)
    {
        waehlt = false;
        if (auswahlBis < auswahlVon) std::swap (auswahlVon, auswahlBis);
        if (auswahlBis - auswahlVon < 0.3) { auswahlVon = auswahlBis = -1; repaint(); return; }
        juce::PopupMenu m; m.setLookAndFeel (&getLookAndFeel());
        const double a = auswahlVon, b = auswahlBis;
        m.addSectionHeader (zeit (a, true) + " bis " + zeit (b, true));
        m.addItem (1, "Nur hier messen"); m.addItem (2, U8 ("Hier ist alles gewollt (kein Ride)")); m.addItem (3, U8 ("Wieder regeln")); m.addSeparator(); m.addItem (4, U8 ("Hineinzoomen"));
        juce::Component::SafePointer<Zeitleiste> ich (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [ich, a, b] (int r)
        {
            if (ich == nullptr) return;
            auto& z = *ich;
            if (r == 1) z.p.bearbeite ([=] (auto& x) { x.messVon = a; x.messBis = b; });
            if (r == 2 || r == 3) z.p.bearbeite ([=] (auto& x) { std::erase_if (x.hand, [=] (auto& h) { return h.von >= a - 0.1 && h.bis <= b + 0.1; }); if (r == 2) x.hand.push_back ({ a, b, 0, true }); });
            if (r == 4) { z.t0 = a; z.t1 = b; z.vonHand = true; }
            z.auswahlVon = z.auswahlBis = -1; z.repaint();
        });
        return;
    }
    if (ziehtTeil >= 0) { const int i = ziehtTeil; const double t = teilZeit; ziehtTeil = -1; p.bearbeite ([=] (auto& b) { if (i < (int) b.teile.size()) b.teile[(size_t) i].ab = t; std::sort (b.teile.begin(), b.teile.end(), [] (auto& x, auto& y) { return x.ab < y.ab; }); }); return; }
    if (zieht >= 0 && fahrt != nullptr && zieht < (int) fahrt->einheiten.size() && std::abs (ziehtDb - ziehtStart) > 0.05)
    {
        const auto e = fahrt->einheiten[(size_t) zieht]; const int t = teilBei (0.5 * (e.von + e.bis));
        const double teil = t >= 0 ? p.bearbeitung()->teile[(size_t) t].db : 0.0, d = ziehtDb - teil;
        korrigiere (e.von, e.bis, [d] (auto& k) { k.db = d; });
    }
    zieht = -1; schiebt = false; repaint();
}
void Zeitleiste::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const int i = einheitBei (e.getPosition()); i >= 0 && ! p.gesperrt())
    {
        const auto x = fahrt->einheiten[(size_t) i];
        const double m = 0.5 * (x.von + x.bis);
        p.bearbeite ([m] (auto& b) { std::erase_if (b.hand, [m] (auto& h) { return m >= h.von && m < h.bis && ! h.gewollt; }); });
    }
    else if (flaeche().contains (e.getPosition())) zeigeAlles();
}
void Zeitleiste::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (! p.hatGelernt()) return;
    if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY)) { const double b = t1 - t0, d = (double) (std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY) * b * 0.5; t0 = juce::jlimit (0.0, juce::jmax (0.0, laenge - b), t0 - d); t1 = t0 + b; repaint(); }
    else zoom (std::pow (0.5, (double) w.deltaY * 1.5), sekunde (e.x));
}

void Zeitleiste::teilMenue (int nr, double t)
{
    juce::PopupMenu m; m.setLookAndFeel (&getLookAndFeel());
    const auto& l = p.bearbeitung()->teile;
    if (nr >= 0)
    {
        m.addSectionHeader (teilName (l[(size_t) nr].art) + " ab " + zeit (l[(size_t) nr].ab));
        juce::PopupMenu a, z;
        for (int i = 0; i < 8; ++i) a.addItem (100 + i, teilName (i), true, l[(size_t) nr].art == i);
        for (int i = 12; i >= -12; --i) z.addItem (200 + i + 12, db (i, true) + " dB", true, (int) std::lround (l[(size_t) nr].db) == i);
        m.addSubMenu ("Name", a); m.addSubMenu ("Eigenes Ziel", z); m.addItem (1, U8 ("Grenze entfernen"));
        m.addSeparator();
    }
    m.addItem (2, "Neuer Teil ab " + zeit (t, true)); m.addItem (3, U8 ("Songteile vorschlagen")); m.addItem (4, "An alle Spuren geben", ! l.empty()); m.addItem (5, "Alle entfernen", ! l.empty());
    juce::Component::SafePointer<Zeitleiste> ich (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [ich, nr, t] (int r)
    {
        if (ich == nullptr || r == 0) return;
        auto& q = ich->p;
        if (r >= 200) q.bearbeite ([=] (auto& b) { b.teile[(size_t) nr].db = r - 212; });
        else if (r >= 100) q.bearbeite ([=] (auto& b) { b.teile[(size_t) nr].art = r - 100; });
        else if (r == 1) q.bearbeite ([=] (auto& b) { b.teile.erase (b.teile.begin() + nr); });
        else if (r == 2) q.bearbeite ([=] (auto& b) { if (b.teile.empty()) b.teile.push_back ({ 0, 0, 0 }); b.teile.push_back ({ t, 0, 0 }); std::sort (b.teile.begin(), b.teile.end(), [] (auto& x, auto& y) { return x.ab < y.ab; }); });
        else if (r == 3) ich->schlageTeileVor();
        else if (r == 4)
        {
            // names and borders are the same for all tracks, the own targets stay where they are
            const auto teile = q.bearbeitung()->teile;
            for (auto* o : Verbund::alle()) if (o != &q) o->bearbeite ([&] (auto& b) { auto neu = teile; for (auto& x : neu) { x.db = 0; for (auto& alt : b.teile) if (std::abs (alt.ab - x.ab) < 1) x.db = alt.db; } b.teile = neu; });
        }
        else if (r == 5) q.bearbeite ([] (auto& b) { b.teile.clear(); });
    });
}
void Zeitleiste::schlageTeileVor()
{
    const auto v = Verbund::songteile (p);
    if (v.empty()) return;
    p.bearbeite ([&] (auto& b) { b.teile.clear(); for (auto& x : v) b.teile.push_back ({ x.ab, x.art, 0 }); });
}

void Zeitleiste::menue (const juce::MouseEvent& e)
{
    if (! p.hatGelernt() || p.gesperrt()) return;
    const auto f = flaeche(); const double t = sekunde (e.x);
    if (e.y < f.getY()) { teilMenue (teilBei (t), t); return; }
    juce::PopupMenu m; m.setLookAndFeel (&getLookAndFeel());
    const int i = einheitBei (e.getPosition());
    bool pause = false; if (fahrt != nullptr) for (auto& s : fahrt->stumm) pause = pause || (t * 100 >= s.von && t * 100 < s.bis);
    const auto& b = *p.bearbeitung();
    int offen = -1; for (size_t k = 0; k < b.offen.size(); ++k) if (std::abs (b.offen[k] - t) < 0.02 * (t1 - t0) + 0.3) offen = (int) k;
    if (i >= 0)
    {
        const auto& x = fahrt->einheiten[(size_t) i];
        m.addSectionHeader (zeit (x.von, true) + " bis " + zeit (x.bis, true) + ", " + db (x.pegel) + " dB");
        m.addItem (1, U8 ("Gewollt: hier nicht regeln"), true, x.gewollt); m.addItem (2, U8 ("Korrektur von Hand entfernen"), std::abs (x.hand) > 0.01f);
        juce::PopupMenu k; for (int d : { 6, 3, 2, 1, -1, -2, -3, -6 }) k.addItem (300 + d, db (d, true) + " dB"); m.addSubMenu (U8 ("Von Hand ändern"), k);
        m.addSeparator();
    }
    if (pause) m.addItem (3, U8 ("Diese Pause offen lassen"));
    if (offen >= 0) m.addItem (4, U8 ("Pause wieder stumm schalten"));
    m.addItem (5, "Neuer Songteil ab hier"); m.addItem (6, U8 ("Songteile vorschlagen"));
    if (b.messBis > b.messVon) m.addItem (7, U8 ("Wieder den ganzen Song messen"));
    m.addItem (8, U8 ("Alle Korrekturen von Hand entfernen"), ! b.hand.empty() || ! b.offen.empty());
    m.addSeparator(); m.addItem (9, "Ganzen Song zeigen", vonHand);
    juce::Component::SafePointer<Zeitleiste> ich (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [ich, i, t, offen] (int r)
    {
        if (ich == nullptr || r == 0) return;
        auto& z = *ich; auto& q = z.p;
        Pegel::Einheit x {}; if (i >= 0 && z.fahrt != nullptr && i < (int) z.fahrt->einheiten.size()) x = z.fahrt->einheiten[(size_t) i];
        if (r == 1) z.korrigiere (x.von, x.bis, [] (auto& k) { k.gewollt = ! k.gewollt; });
        if (r == 2) q.bearbeite ([m = 0.5 * (x.von + x.bis)] (auto& b2) { std::erase_if (b2.hand, [m] (auto& h) { return m >= h.von && m < h.bis; }); });
        if (r > 200) z.korrigiere (x.von, x.bis, [r] (auto& k) { k.db = juce::jlimit (-12.0, 12.0, k.db + r - 300); });
        if (r == 3) q.bearbeite ([t] (auto& b2) { b2.offen.push_back (t); });
        if (r == 4) q.bearbeite ([offen] (auto& b2) { b2.offen.erase (b2.offen.begin() + offen); });
        if (r == 5) q.bearbeite ([t] (auto& b2) { if (b2.teile.empty()) b2.teile.push_back ({ 0, 0, 0 }); b2.teile.push_back ({ t, 0, 0 }); std::sort (b2.teile.begin(), b2.teile.end(), [] (auto& a, auto& c) { return a.ab < c.ab; }); });
        if (r == 6) z.schlageTeileVor();
        if (r == 7) q.bearbeite ([] (auto& b2) { b2.messVon = b2.messBis = 0; });
        if (r == 8) q.bearbeite ([] (auto& b2) { b2.hand.clear(); b2.offen.clear(); });
        if (r == 9) z.zeigeAlles();
    });
}

void Zeitleiste::paint (juce::Graphics& g)
{
    const auto f = flaeche(); const auto ff = f.toFloat();
    g.setColour (juce::Colour (0xff0e1015)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
    juce::Path rund; rund.addRoundedRectangle (getLocalBounds().toFloat(), 8.0f); g.reduceClipRegion (rund);

    if (! p.hatGelernt())
    {
        g.setColour (C::muted); g.setFont (font (15.0f));
        g.drawFittedText (p.lernt() ? U8 ("Jetzt den Song in Cubase abspielen") : U8 ("Noch nichts gelernt.\nKlick auf „Lernen“ und spiel den Song einmal ab, oder exportiere ihn."), getLocalBounds().reduced (20), juce::Justification::centred, 3);
        return;
    }
    const auto b = p.bearbeitung();
    const bool stilleAn = p.wert ("stille") > 0.5 && (Verbund::zentral() & Verbund::ausStille) == 0, rideAn = p.wert ("ride") > 0.5 && ! b->gewollt && (Verbund::zentral() & Verbund::ausRide) == 0;

    // song parts
    g.setColour (C::cardHi); g.fillRect (0, 0, getWidth(), 20);
    static const juce::uint32 farben[] = { 0xff5a6072, 0xff4cc9f0, 0xff5b9ee0, 0xfff5c33b, 0xffc86dd7, 0xff4cc38a, 0xfff2994a, 0xff9aa1b2 };
    g.setFont (font (12.0f, 1));
    for (size_t i = 0; i < b->teile.size(); ++i)
    {
        auto ab = [&] (size_t k) { return (int) k == ziehtTeil ? teilZeit : b->teile[k].ab; };
        const float x0 = xBei (ab (i)), x1 = i + 1 < b->teile.size() ? xBei (ab (i + 1)) : (float) getWidth();
        if (x1 < 0 || x0 > (float) getWidth()) continue;
        const auto c = juce::Colour (farben[juce::jlimit (0, 7, b->teile[i].art)]);
        g.setColour (c.withAlpha (0.30f)); g.fillRect (x0 + 1, 2.0f, x1 - x0 - 2, 16.0f);
        g.setColour (c.withAlpha (0.5f)); g.fillRect (x0, 0.0f, 1.0f, (float) f.getBottom());
        g.setColour (C::text);
        juce::String t = teilName (b->teile[i].art); if (std::abs (b->teile[i].db) > 0.01) t << " " << db (b->teile[i].db, true) << " dB";
        if (x1 - x0 > 24) g.drawText (t, juce::Rectangle<float> (juce::jmax (x0, 0.0f) + 6, 1, juce::jmin (x1, (float) getWidth()) - juce::jmax (x0, 0.0f) - 8, 18), juce::Justification::centredLeft, true);
    }
    if (b->teile.empty()) { g.setColour (C::muted); g.setFont (font (12.0f)); g.drawText (U8 ("Songteile: Rechtsklick"), 8, 1, 200, 18, juce::Justification::centredLeft); g.drawText (U8 ("Grau: vorher   Grün: nachher   Violett: Ride   Blau: Atmer"), getWidth() - 420, 1, 412, 18, juce::Justification::centredRight); }

    // grid
    g.setFont (font (11.0f));
    for (int d : { -12, -24, -36, -48 }) { g.setColour (C::line.withAlpha (0.45f)); g.fillRect (0.0f, yBei (d), (float) getWidth(), 1.0f); g.setColour (C::muted.withAlpha (0.8f)); g.drawText (U8 ("−") + juce::String (-d), 4, (int) yBei (d) - 13, 30, 12, juce::Justification::centredLeft); }

    // muted pauses
    if (fahrt != nullptr && stilleAn)
        for (auto& s : fahrt->stumm)
        {
            const float x0 = xBei (s.von / 100.0), x1 = xBei (s.bis / 100.0);
            if (x1 < 0 || x0 > (float) getWidth()) continue;
            g.setColour (juce::Colour (0xff262a36)); g.fillRect (x0, ff.getY(), juce::jmax (1.0f, x1 - x0), ff.getHeight());
            if (x1 - x0 > 44) { g.setColour (C::muted); g.setFont (font (11.0f)); g.drawText ("still", juce::Rectangle<float> (x0, ff.getBottom() - 16, x1 - x0, 14), juce::Justification::centred); }
        }
    // level: outline before, filled after
    if (! bild.empty())
    {
        juce::Path vor, nach; Pegel::Leser l1, l2, l3, l4;
        const double fest = p.wert ("gain"), pre = p.preGain();
        nach.startNewSubPath (0, ff.getBottom()); bool drin = false;
        for (int x = 0; x < (int) bild.size(); ++x)
        {
            const double v = bild[(size_t) x], t = sekunde (x);
            double d = vorlaeufig ? erg.gain : fest;
            double o = 1;
            if (fahrt != nullptr) { d += l1 (fahrt->hand, t, 0) + (rideAn ? l2 (fahrt->ride, t, 0) : 0.0); o = l3 (fahrt->atmer, t, 1) * (stilleAn ? l4 (fahrt->pausen, t, 1) : 1.0); }
            const float yn = v < -190 || o < 1e-4 ? ff.getBottom() : yBei (v + pre + d + Pegel::inDb (o));
            nach.lineTo ((float) x, yn);
            if (v > -66) { if (! drin) vor.startNewSubPath ((float) x, yBei (v + pre)); else vor.lineTo ((float) x, yBei (v + pre)); drin = true; } else drin = false;
        }
        nach.lineTo ((float) getWidth(), ff.getBottom()); nach.closeSubPath();
        g.setGradientFill (juce::ColourGradient (C::value.withAlpha (vorlaeufig ? 0.35f : 0.55f), 0, ff.getY(), C::value.withAlpha (0.12f), 0, ff.getBottom(), false)); g.fillPath (nach);
        g.setColour (C::muted.withAlpha (0.55f)); g.strokePath (vor, juce::PathStrokeType (0.8f));
    }
    // breaths
    if (fahrt != nullptr)
    {
        g.setColour (juce::Colour (0xff4cc9f0).withAlpha (0.8f));
        const auto& k = fahrt->atmer;
        for (size_t i = 0; i + 1 < k.size(); ++i) if (k[i].w < 0.999 && std::abs (k[i].w - k[i + 1].w) < 1e-9) g.fillRect (xBei (k[i].t), ff.getBottom() - 4, juce::jmax (1.5f, xBei (k[i + 1].t) - xBei (k[i].t)), 3.0f);
    }
    // target
    if (erg.genug && (int) p.wert ("messart") != 1) { g.setColour (C::accent.withAlpha (0.55f)); const float d[2] = { 5, 4 }; g.drawDashedLine ({ 0, yBei (p.wert ("ziel")), (float) getWidth(), yBei (p.wert ("ziel")) }, d, 2, 1.0f); }

    // units and ride
    if (fahrt != nullptr)
    {
        for (size_t i = 0; i < fahrt->einheiten.size(); ++i)
        {
            const auto& e = fahrt->einheiten[i]; const float x0 = xBei (e.von), x1 = xBei (e.bis);
            if (x1 < 0 || x0 > (float) getWidth()) continue;
            if (e.gewollt) { g.setColour (C::amber.withAlpha (0.12f)); g.fillRect (x0, ff.getY(), x1 - x0, ff.getHeight()); }
            if ((int) i == ueber || (int) i == zieht) { g.setColour (juce::Colours::white.withAlpha (0.07f)); g.fillRect (x0, ff.getY(), x1 - x0, ff.getHeight()); }
        }
        const bool etwas = (rideAn && ! fahrt->ride.empty()) || ! fahrt->hand.empty() || zieht >= 0;
        if (etwas || p.wert ("ride") > 0.5)
        {
            g.setColour (C::accent.withAlpha (0.25f)); g.fillRect (0.0f, yRide (0), (float) getWidth(), 1.0f);
            juce::Path r; Pegel::Leser l1, l2;
            for (int x = 0; x <= getWidth(); ++x)
            {
                const double t = sekunde (x); double d = l1 (fahrt->hand, t, 0) + (rideAn ? l2 (fahrt->ride, t, 0) : 0.0);
                if (zieht >= 0 && zieht < (int) fahrt->einheiten.size() && t >= fahrt->einheiten[(size_t) zieht].von && t <= fahrt->einheiten[(size_t) zieht].bis) d += ziehtDb - ziehtStart;
                if (x == 0) r.startNewSubPath (0, yRide (d)); else r.lineTo ((float) x, yRide (d));
            }
            g.setColour (C::accent.withAlpha (0.25f)); g.strokePath (r, juce::PathStrokeType (5.0f));
            g.setColour (vorlaeufig ? C::accent.withAlpha (0.7f) : C::accent); g.strokePath (r, juce::PathStrokeType (1.8f));
            g.setColour (C::muted); g.setFont (font (11.0f)); g.drawText ("+13 dB", getWidth() - 50, (int) yRide (13) - 1, 46, 12, juce::Justification::centredRight);
        }
        const int z = zieht >= 0 ? zieht : ueber;
        if (z >= 0 && z < (int) fahrt->einheiten.size())
        {
            const auto& e = fahrt->einheiten[(size_t) z];
            juce::String t = zeit (e.von, true) + U8 ("   Pegel ") + db (e.pegel + p.preGain()) + "   Ride " + db (rideAn ? (double) e.ride : 0.0, true) + "   Hand " + db (zieht >= 0 ? ziehtDb : (double) e.hand, true) + " dB";
            if (e.gewollt) t << "   gewollt"; if (e.gebunden) t << U8 ("   ohne Lücke");
            const int w = 390; const int x = juce::jlimit (4, juce::jmax (4, getWidth() - w - 4), (int) xBei (0.5 * (e.von + e.bis)) - w / 2);
            const juce::Rectangle<int> k (x, f.getY() + 4, w, 20);
            g.setColour (juce::Colour (0xee1c1f28)); g.fillRoundedRectangle (k.toFloat(), 5); g.setColour (C::text); g.setFont (font (12.5f, 1)); g.drawText (t, k, juce::Justification::centred);
        }
    }
    // measured section
    if (b->messBis > b->messVon)
    {
        g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRect (0.0f, ff.getY(), juce::jmax (0.0f, xBei (b->messVon)), ff.getHeight()); g.fillRect (xBei (b->messBis), ff.getY(), juce::jmax (0.0f, (float) getWidth() - xBei (b->messBis)), ff.getHeight());
        g.setColour (C::amber); g.fillRect (xBei (b->messVon), ff.getY(), 1.5f, ff.getHeight()); g.fillRect (xBei (b->messBis), ff.getY(), 1.5f, ff.getHeight());
        g.setFont (font (11.5f, 1)); g.drawText (U8 ("nur hier wird gemessen"), (int) juce::jmax (0.0f, xBei (b->messVon)) + 6, f.getBottom() - 34, 200, 14, juce::Justification::centredLeft);
    }
    if (erg.spitzeBei >= 0 && (erg.einzelneSpitze || erg.spitzeBremst))      // where is the peak that holds everything down
    {
        const float x = xBei (erg.spitzeBei + (b->messBis > b->messVon ? 0.0 : 0.0)); juce::Path d; d.addTriangle (x - 5, ff.getY(), x + 5, ff.getY(), x, ff.getY() + 8); g.setColour (C::amber); g.fillPath (d);
    }
    if (const int pn = p.passtNichtBei.load(); pn >= 0) { g.setColour (C::warn); const float x = xBei (pn); g.fillRect (x, ff.getY(), 2.0f, ff.getHeight()); }

    // time ruler
    g.setColour (C::cardHi); g.fillRect (0, f.getBottom(), getWidth(), 18);
    static const double schritte[] = { 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300 }; double s = 600; for (double q : schritte) if ((t1 - t0) / q <= getWidth() / 70.0) { s = q; break; }
    g.setFont (font (11.5f));
    for (double t = std::ceil (t0 / s) * s; t < t1; t += s) { g.setColour (C::line); g.fillRect (xBei (t), (float) f.getBottom(), 1.0f, 5.0f); g.setColour (C::muted); g.drawText (zeit (t, s < 1), (int) xBei (t) + 3, f.getBottom() + 2, 60, 14, juce::Justification::centredLeft); }
    if (auswahlBis > auswahlVon || waehlt) { const float x0 = xBei (juce::jmin (auswahlVon, auswahlBis)), x1 = xBei (juce::jmax (auswahlVon, auswahlBis)); g.setColour (C::accent.withAlpha (0.2f)); g.fillRect (x0, 0.0f, x1 - x0, (float) getHeight()); }

    const float kx = xBei (p.jetztSekunde.load());
    g.setColour (juce::Colours::white.withAlpha (p.spielt() ? 0.9f : 0.4f)); g.fillRect (kx - 0.5f, 0.0f, 1.2f, (float) getHeight());
}
