#include "Anzeigen.h"
using namespace Look; using namespace Mess;

//== tools =====================================================================
namespace Zeichne
{
juce::String db (double v, int st, bool vz)
{
    if (v <= -145 || ! std::isfinite (v)) return U8 ("–");
    auto s = (st <= 0 ? juce::String (juce::roundToInt (std::abs (v))) : juce::String (std::abs (v), st)).replaceCharacter ('.', ','); const bool null = s.containsOnly ("0,"); return (v < 0 && ! null ? U8 ("−") : vz && ! null ? juce::String ("+") : juce::String()) + s;
}
juce::String zeit (double s, bool zehntel) { const int m = (int) (s / 60); const double r = s - m * 60; return juce::String (m) + ":" + (zehntel ? juce::String (r, 1).paddedLeft ('0', 4).replaceCharacter ('.', ',') : juce::String ((int) r).paddedLeft ('0', 2)); }
juce::Colour hitze (float v)
{
    static const juce::uint32 f[] = { 0xff0b0c10, 0xff1d1a3a, 0xff4b2f86, 0xff8f55b8, 0xffd884b4, 0xfff6c79a, 0xfffff6df }; v = juce::jlimit (0.0f, 0.9999f, v) * 6; const int i = (int) v; return juce::Colour (f[i]).interpolatedWith (juce::Colour (f[i + 1]), v - (float) i);
}
void text (G& g, const juce::String& t, R r, float gr, juce::Colour c, int w, juce::Justification j) { g.setColour (c); g.setFont (font (gr, w)); g.drawFittedText (t, r.toNearestInt(), j, juce::jmax (1, (int) (r.getHeight() / (gr * 1.1f) + 0.15f)), 0.75f); }
void leer (G& g, R r, const juce::String& t) { text (g, t, r.reduced (12), 13, C::muted, 0, juce::Justification::centred); }
void hzAchse (G& g, R r, double von, double bis)
{
    float letzte = -100; g.setFont (font (10.5f));
    for (double d : { 10., 100., 1000., 10000. }) for (int k = 1; k < 10; ++k)
    {
        const double hz = d * k; if (hz < von * 0.999 || hz > bis * 1.001) continue; const float x = hzX (hz, r, von, bis);
        g.setColour (C::line.withAlpha (k == 1 ? 0.9f : 0.35f)); g.fillRect (x, r.getY(), 1.0f, r.getHeight());
        if ((k == 1 || k == 2 || k == 5) && x - letzte > 26 && x < r.getRight() + 2) { g.setColour (C::muted); g.drawText (hz >= 1000 ? juce::String ((int) (hz / 1000)) + "k" : juce::String ((int) hz), R (x - 18, r.getBottom() + 1, 36, 13), juce::Justification::centred); letzte = x; }
    }
}
}
using namespace Zeichne;

static juce::String gross_ (const juce::String&);
void Anzeige::paint (juce::Graphics& g)
{
    card (g, getLocalBounds().toFloat().reduced (0.5f)); int rechts = 0; for (auto& k : knoepfe) if (k->isVisible()) rechts += k->getWidth() + 5;
    if (! titelWeg) text (g, gross_ (titel), R (13, 9, (float) juce::jmax (40, getWidth() - rechts - 26), 18), 11.5f, C::muted, 1);
    const auto r = innen(); if (r.getWidth() > 30 && r.getHeight() > 20) { juce::Graphics::ScopedSaveState st (g); g.reduceClipRegion (getLocalBounds().reduced (2)); male (g, r); }
}
juce::TextButton& Anzeige::knopf (const juce::String& t, const char* h, std::function<void()> f)
{
    auto k = std::make_unique<juce::TextButton> (t); k->setTooltip (U8 (h)); k->setWantsKeyboardFocus (false); k->setMouseClickGrabsKeyboardFocus (false); k->onClick = [this, f] { f(); legeKnoepfe(); repaint(); };
    addAndMakeVisible (*k); knoepfe.push_back (std::move (k)); return *knoepfe.back();
}
juce::TextButton& Anzeige::schalter (const char* i, const juce::String& t, const char* h, bool sonst)
{
    auto& k = knopf (t, h, [] {}); k.setClickingTogglesState (true); k.setToggleState (z (i, sonst) > 0.5, juce::dontSendNotification); k.onClick = [this, i, &k] { p.setze (i, k.getToggleState() ? 1 : 0); repaint(); }; return k;
}
juce::TextButton& Anzeige::wahl (const char* i, juce::StringArray n, const char* h, int sonst)
{
    auto& k = knopf (n[juce::jlimit (0, n.size() - 1, (int) z (i, sonst))], h, [] {});
    k.onClick = [this, i, n, &k, sonst] { juce::PopupMenu m; for (int j = 0; j < n.size(); ++j) m.addItem (j + 1, n[j], true, j == (int) z (i, sonst)); juce::Component::SafePointer<Anzeige> ich (this); m.setLookAndFeel (&shared()); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (k), [ich, i, n, &k] (int w) { if (ich == nullptr || w == 0) return; ich->p.setze (i, w - 1); k.setButtonText (n[w - 1]); ich->resized(); ich->repaint(); }); };
    return k;
}
static juce::String gross_ (const juce::String& t) { return t.toUpperCase().replace (U8 ("ä"), U8 ("Ä")).replace (U8 ("ö"), U8 ("Ö")).replace (U8 ("ü"), U8 ("Ü")); }
int Anzeige::titelBreite() const { return (int) juce::GlyphArrangement::getStringWidth (font (11.5f, 1), gross_ (titel)); }
void Anzeige::legeKnoepfe()
{   // If title and buttons do not fit side by side, the title gives way. Only then the left buttons.
    const auto breite = [] (juce::TextButton& k) { return juce::jmax (30, (int) juce::GlyphArrangement::getStringWidth (font (11.0f, 1), k.getButtonText()) + 16); };
    int x = getWidth() - 9, summe = 0; for (auto& k : knoepfe) if (! k->getProperties().contains ("weg")) summe += breite (*k) + 5; titelWeg = summe > 0 && summe + 24 + titelBreite() + platzImTitel > getWidth(); const int links = titelWeg ? 8 + platzImTitel : 0;
    for (auto it = knoepfe.rbegin(); it != knoepfe.rend(); ++it) { auto& k = **it; if (k.getProperties().contains ("weg")) { k.setVisible (false); continue; } const int w = breite (k); x -= w; k.setBounds (x, 7, w, 21); k.setVisible (x >= links || it == knoepfe.rbegin()); x -= 5; }
}

namespace
{
//== loudness ==================================================================
struct Zahlen : Anzeige
{
    Zahlen (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Lautheit", "Gehörte Lautstärke nach ITU-R BS.1770 und EBU R128.\nSong: gilt für das, was im Song an jeder Stelle zuletzt gespielt wurde. Änderst du eine Stelle, spiel nur sie noch einmal.\nLaufend: alles seit „Neu messen“.")
    { wahl ("lautWas", { "Song", "Laufend" }, "Was die großen Zahlen zeigen"); wahl ("lufsZiel", ziele(), "Ziel für die Gesamtlautheit. Ohne Ziel wird nichts bewertet."); }
    static juce::StringArray ziele() { juce::StringArray s { "Kein Ziel" }; for (int i = -31; i <= -3; ++i) s.add (U8 ("−") + juce::String (-i) + " LUFS"); return s; }
    void legeAus (juce::Rectangle<int>) override { legeKnoepfe(); }
    void male (G& g, R r) override
    {
        const auto& w = z ("lautWas", 0) < 0.5 ? b.song : b.seit; const int zi = (int) z ("lufsZiel", 0); const double ziel = zi > 0 ? -32 + zi : 0;
        const bool hoch = r.getHeight() > r.getWidth() * 0.9f; auto o = hoch ? r.removeFromTop (r.getHeight() * 0.36f) : r.removeFromLeft (r.getWidth() * 0.36f); const float gr = juce::jlimit (22.0f, 74.0f, juce::jmin (o.getHeight() * 0.5f, o.getWidth() * 0.27f));
        const auto f = ziel < 0 && w.i > -70 ? (std::abs (w.i - ziel) <= 1 ? C::value : w.i > ziel ? C::warn : C::amber) : C::text;
        text (g, db (w.i), o.removeFromTop (o.getHeight() * 0.62f), gr, f, 2, juce::Justification::centredBottom); text (g, U8 ("LUFS gesamt") + (ziel < 0 && w.i > -70 ? ", " + db (w.i - ziel, 1, true) + " LU zum Ziel" : juce::String()), o.removeFromTop (20), 12, C::muted, 0, juce::Justification::centred);
        struct Z { juce::String n, w, e; juce::Colour c; }; const auto tpF = w.spitze() > p.tpGrenze() ? C::warn : C::value;
        const Z l[] = { { "Momentan", db (b.m), "LUFS", C::value }, { "Kurz (3 s)", db (b.s), "LUFS", C::value }, { "True Peak", db (w.spitze()), "dBTP", tpF }, { "Umfang (LRA)", w.lra > 0 ? db (w.lra) : U8 ("–"), "LU", C::value }, { "Momentan max.", db (w.mMax), "LUFS", C::text }, { "Kurz max.", db (w.sMax), "LUFS", C::text }, { U8 ("Spitze − Lautheit (PLR)"), w.plr > 0 ? db (w.plr) : U8 ("–"), "dB", C::text }, { "Gemessen", zeit (w.sekunden), "min", C::text } };
        const int sp = r.getWidth() > 420 && ! hoch ? 4 : 2, ze = juce::jlimit (1, 8 / sp, (int) (r.getHeight() / 34)); const float bw = r.getWidth() / (float) sp, h = r.getHeight() / (float) ze;       // little room: only the most important values
        for (int i = 0; i < sp * ze; ++i) { R q (r.getX() + bw * (float) (i % sp), r.getY() + h * (float) (i / sp), bw, h); q.reduce (6, 2); const float hz = juce::jmin (26.0f, h * 0.45f, bw * 0.2f); auto c = q.withSizeKeepingCentre (q.getWidth(), hz + 18); text (g, l[i].w + " " + l[i].e, c.removeFromTop (hz + 3), hz * 0.86f, l[i].c, 1); text (g, l[i].n, c, 11, C::muted); }
    }
};

struct Pegel_ : Anzeige
{
    Pegel_ (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Pegel", "Hell: Spitze. Kräftig: RMS über 300 ms. Strich: gehaltene Spitze.\nK-20, K-14 und K-12: Skalen nach Bob Katz, 0 liegt bei −20, −14 oder −12 dBFS.\nPPM: träge Spitzenanzeige wie im Rundfunk. VU: Nadel wie am Mischpult.\nKlick setzt die Halteanzeige zurück.")
    { wahl ("skala", { "dBFS", "K-20", "K-14", "K-12", "PPM DIN", "PPM EBU", "VU" }, "Skala"); wahl ("vuNull", { U8 ("0 VU = −18"), U8 ("0 VU = −20"), U8 ("0 VU = −16"), U8 ("0 VU = −14"), U8 ("0 VU = −12"), U8 ("0 VU = −24") }, "Welcher Pegel eines Sinustons 0 VU zeigt"); schalter ("aes17", "+3", "RMS nach AES17: Ein voller Sinus zeigt 0 statt −3 dB"); }
    void legeAus (juce::Rectangle<int>) override { if (z ("skala", 0) > 5.5) knoepfe[1]->getProperties().remove ("weg"); else knoepfe[1]->getProperties().set ("weg", 1); legeKnoepfe(); }
    void mouseDown (const juce::MouseEvent& e) override { if (e.y > 34) { auto& q = const_cast<Blick&> (b); for (int c = 0; c < 2; ++c) q.halt[c] = q.haltTp[c] = 0; repaint(); } }
    void male (G& g, R r) override
    {
        const int sk = (int) z ("skala", 0); if (sk == 6) { nadel (g, r); return; }
        const float nullDb = sk == 1 ? -20.0f : sk == 2 ? -14.0f : sk == 3 ? -12.0f : sk == 4 ? -9.0f : sk == 5 ? -18.0f : 0.0f, oben = sk == 0 ? 3.0f : sk < 4 ? -nullDb : sk == 4 ? 5.0f : 12.0f, unten = sk == 0 ? -60.0f : sk < 4 ? -40.0f : sk == 4 ? -50.0f : -36.0f;
        auto fuss = r.removeFromBottom (34); const float mitte = juce::jmin (30.0f, r.getWidth() * 0.24f), bw = juce::jmin (46.0f, (r.getWidth() - mitte) / 2 - 2), x0 = r.getCentreX() - mitte / 2 - bw; const auto y = [&] (float d) { return r.getY() + r.getHeight() * juce::jlimit (0.0f, 1.0f, (oben - (d - nullDb)) / (oben - unten)); };
        const float aes = z ("aes17", 0) > 0.5 ? 3.01f : 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            R s (c == 0 ? x0 : x0 + bw + mitte, r.getY(), bw, r.getHeight()); g.setColour (C::window); g.fillRoundedRectangle (s, 4);
            const float sp = sk >= 4 ? (float) dbA (sk == 4 ? b.ppm1[c] : b.ppm2[c]) : (float) dbA (b.spitze[c]), rm = (float) dbA (b.rms[c]) + aes;
            juce::ColourGradient v (C::value, 0, s.getBottom(), C::warn, 0, y (nullDb), false); v.addColour (juce::jlimit (0.01, 0.99, (double) ((s.getBottom() - y (nullDb - (sk == 0 ? 6.0f : 0.0f))) / juce::jmax (1.0f, s.getBottom() - y (nullDb)))), sk == 0 ? C::amber : C::value);
            g.setGradientFill (v); g.setOpacity (0.38f); g.fillRoundedRectangle (s.withTop (y (sp)), 4); if (sk < 4) { g.setOpacity (1); g.fillRoundedRectangle (s.withTop (y (sk == 0 ? rm : (float) dbA (b.rms600[c]) + aes)), 4); }
            const float h = (float) dbA (b.halt[c]); g.setColour (h > -0.05f ? C::warn : C::text); g.fillRect (s.getX(), y (h) - 1, s.getWidth(), 2.0f);
            const double tp = dbA (b.haltTp[c]); text (g, db (tp), R (s.getX() - 10, fuss.getY() + 2, bw + 20, 15), 12, tp > p.tpGrenze() ? C::warn : C::value, 1, juce::Justification::centred); text (g, c == 0 ? "L" : "R", R (s.getX(), fuss.getY() + 17, bw, 13), 10.5f, C::muted, 0, juce::Justification::centred);
        }
        text (g, "dBTP", R (x0 + bw - 4, fuss.getY() + 2, mitte + 8, 15), 9.5f, C::muted, 0, juce::Justification::centred);
        float zuletzt = -99; for (float d = oben; d >= unten; d -= sk == 0 ? 6.0f : 4.0f) { const float dd = sk == 0 ? std::floor (d / 6) * 6 : d; const float yy = y (dd + nullDb); if (yy < r.getY() - 1 || yy > r.getBottom() || yy < zuletzt + 11) continue; zuletzt = yy; text (g, dd > 0 ? "+" + juce::String ((int) dd) : juce::String ((int) dd).replace ("-", U8 ("−")), R (x0 + bw, yy - 6, mitte, 12), 10, juce::approximatelyEqual (dd, 0.0f) ? C::text : C::muted, 0, juce::Justification::centred); }
    }
    void nadel (G& g, R r)
    {
        static const float eich[] = { -18, -20, -16, -14, -12, -24 }; const float n = eich[juce::jlimit (0, 5, (int) z ("vuNull", 0))]; const bool neben = r.getWidth() > r.getHeight() * 1.3f;
        for (int c = 0; c < 2; ++c)
        {
            auto q = (neben ? r.withWidth (r.getWidth() / 2).translated (r.getWidth() / 2 * (float) c, 0) : r.withHeight (r.getHeight() / 2).translated (0, r.getHeight() / 2 * (float) c)).reduced (5); const float ra = juce::jmin (q.getWidth() * 0.62f, q.getHeight() * 0.95f); juce::Point<float> m (q.getCentreX(), q.getCentreY() + ra * 0.55f);
            g.setColour (C::cardHi); g.fillRoundedRectangle (q, 8); const auto w = [] (float vu) { const float a = std::pow (10.0f, juce::jlimit (-40.0f, 3.5f, vu) / 20) / std::pow (10.0f, 3.0f / 20); return -0.85f + 1.7f * a; };
            juce::Path bo; bo.addCentredArc (m.x, m.y, ra, ra, 0, w (-20), w (0), true); g.setColour (C::muted); g.strokePath (bo, juce::PathStrokeType (1.5f)); juce::Path ro; ro.addCentredArc (m.x, m.y, ra, ra, 0, w (0), w (3), true); g.setColour (C::warn); g.strokePath (ro, juce::PathStrokeType (3));
            for (int v : { -20, -10, -7, -5, -3, -1, 0, 1, 2, 3 }) { const float a = w ((float) v); const juce::Point<float> d (std::sin (a), -std::cos (a)); g.setColour (v >= 0 ? C::warn : C::muted); g.drawLine ({ m + d * (ra - 6), m + d * (ra + 3) }, 1); if (v == -20 || v == -10 || v == -5 || v == 0 || v == 3) { const auto pt = m + d * (ra + 12); text (g, juce::String (std::abs (v)), R (pt.x - 12, pt.y - 7, 24, 14), 10, v >= 0 ? C::warn : C::muted, 0, juce::Justification::centred); } }
            const float vu = (float) dbA (b.vu[c] * juce::MathConstants<double>::halfPi) - n, a = w (vu); const juce::Point<float> d (std::sin (a), -std::cos (a)); g.setColour (C::text); g.drawLine ({ m + d * ra * 0.25f, m + d * (ra - 2) }, 2); text (g, juce::String (c == 0 ? "L  " : "R  ") + db (juce::jmax (-40.0f, vu), 1, true) + " VU", q.removeFromBottom (18), 11, C::muted, 0, juce::Justification::centred);
        }
    }
};

struct Verlauf : Anzeige
{
    Blick& s; Verlauf (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Lautheit über den Song", ""), s (bl) { titel = U8 ("Lautheit über den Song"); setTooltip (U8 ("Lautheit an jeder Stelle des Songs. Fläche: momentan, Linie: über 3 s.\nRote Marken: True Peak über der Grenze oder Fehler.\nMit der Maus ziehen: Bereich messen. Rechtsklick: Songteil setzen.")); schalter ("vMom", "Momentan", "Momentane Lautheit als Fläche", true); schalter ("vMono", "Korrelation", "Stereo-Korrelation unten einblenden", true); }
    void legeAus (juce::Rectangle<int>) override { legeKnoepfe(); }
    R feld() const { return innen().withTrimmedBottom (16).withTrimmedLeft (30); } double ende() const { return juce::jmax (10.0, (double) b.songM.size() / 10); }
    void male (G& g, R) override
    {
        auto r = feld(); if (b.songM.empty()) { leer (g, r, U8 ("Spiel den Song einmal ab. Danach steht hier sein ganzer Verlauf.")); return; }
        const double e = ende(); const auto x = [&] (double t) { return r.getX() + r.getWidth() * (float) (t / e); }; const float ob = -3, un = -45; const auto y = [&] (float d) { return r.getY() + r.getHeight() * juce::jlimit (0.0f, 1.0f, (ob - d) / (ob - un)); };
        for (int d = -9; d >= -45; d -= 9) { g.setColour (C::line.withAlpha (0.5f)); g.fillRect (r.getX(), y ((float) d), r.getWidth(), 1.0f); text (g, U8 ("−") + juce::String (-d), R (r.getX() - 30, y ((float) d) - 7, 26, 14), 10, C::muted, 0, juce::Justification::centredRight); }
        for (size_t i = 0; i < b.teile.size(); ++i) { const double a = b.teile[i].ab, z2 = i + 1 < b.teile.size() ? b.teile[i + 1].ab : e; if (a >= e) break; R q (x (a), r.getY(), x (juce::jmin (e, z2)) - x (a), 16); g.setColour (groupPalette ((int) (juce::DefaultHashFunctions::generateHash (b.teile[i].name, 16)) + 3).withAlpha (0.25f)); g.fillRect (q.reduced (0.5f, 0)); if (q.getWidth() > 24) text (g, b.teile[i].name, q.reduced (4, 0), 10.5f, C::text); }
        const int n = (int) r.getWidth(); juce::Path fl, li; bool an = false; fl.startNewSubPath (r.getX(), r.getBottom());
        for (int i = 0; i <= n; ++i) { const auto a = (size_t) ((double) i / n * (double) b.songM.size()), z2 = juce::jmax (a + 1, (size_t) ((double) (i + 1) / n * (double) b.songM.size())); float m = -200, k = -200; for (size_t j = a; j < z2 && j < b.songM.size(); ++j) { m = juce::jmax (m, b.songM[j]); k = juce::jmax (k, b.songS[j]); } fl.lineTo (r.getX() + (float) i, y (m)); if (k > -70) { if (an) li.lineTo (r.getX() + (float) i, y (k)); else li.startNewSubPath (r.getX() + (float) i, y (k)); an = true; } else an = false; }
        fl.lineTo (r.getRight(), r.getBottom()); fl.closeSubPath(); if (z ("vMom", 1) > 0.5) { g.setGradientFill ({ C::value.withAlpha (0.35f), 0, r.getY(), C::value.withAlpha (0.05f), 0, r.getBottom(), false }); g.fillPath (fl); } g.setColour (C::accent); g.strokePath (li, juce::PathStrokeType (1.8f));
        if (b.song.i > -70) { g.setColour (C::text.withAlpha (0.5f)); const float yy = y ((float) b.song.i); for (float q = r.getX(); q < r.getRight(); q += 8) g.fillRect (q, yy, 4.0f, 1.0f); }
        if (const int zi = (int) z ("lufsZiel", 0); zi > 0) { g.setColour (C::amber.withAlpha (0.7f)); g.fillRect (r.getX(), y ((float) (zi - 32)), r.getWidth(), 1.0f); }
        if (z ("vMono", 1) > 0.5) for (int i = 0; i < n; i += 2) { const auto a = (size_t) ((double) i / n * (double) b.karte.size()); if (a >= b.karte.size() || ! b.karte[a].da) continue; const auto& c = b.karte[a]; const double nn = std::sqrt ((double) c.q[0] * c.q[1]); if (nn < 1e-9) continue; const float ko = (float) (c.lr / nn); g.setColour (ko < 0 ? C::warn : ko < 0.3f ? C::amber : C::value.withAlpha (0.35f)); g.fillRect (r.getX() + (float) i, r.getBottom() - 3, 2.0f, 3.0f); }
        for (auto& f : b.ereignisse) if (f.t < e) { g.setColour (f.art == Fehler::spitze ? C::amber : C::warn); const float q = x (f.t); juce::Path d; d.addTriangle (q - 3, r.getY() + 17, q + 3, r.getY() + 17, q, r.getY() + 23); g.fillPath (d); }
        if (b.auswahlBis > b.auswahlVon) { R q (x (b.auswahlVon), r.getY(), x (b.auswahlBis) - x (b.auswahlVon), r.getHeight()); g.setColour (C::text.withAlpha (0.08f)); g.fillRect (q); const juce::String t = zeit (b.auswahlVon, true) + " bis " + zeit (b.auswahlBis, true) + U8 ("   ") + db (b.auswahl.i) + " LUFS   TP " + db (b.auswahl.spitze()) + "   LRA " + db (b.auswahl.lra) + "   Korr. " + db (b.auswahl.korrelation, 2); R k (juce::jlimit (r.getX(), juce::jmax (r.getX(), r.getRight() - 400), q.getX()), r.getY() + 26, 400, 20); g.setColour (C::control); g.fillRoundedRectangle (k, 5); text (g, t, k, 11.5f, C::text, 1, juce::Justification::centred); }
        if (b.sek < e) { g.setColour (C::text); g.fillRect (x (b.sek), r.getY(), 1.5f, r.getHeight()); }
        double st = 600; for (double q : { 300., 120., 60., 30., 15., 10., 5. }) if (r.getWidth() * (float) (q / e) > 42) st = q; for (double t = 0; t <= e; t += st) if (x (t) < r.getRight() - 14 || t == 0) text (g, zeit (t), R (x (t) - 18, r.getBottom() + 2, 36, 13), 10, C::muted, 0, juce::Justification::centred);
    }
    double bei (int x) const { const auto r = feld(); return juce::jlimit (0.0, ende(), (double) ((float) x - r.getX()) / r.getWidth() * ende()); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.y < 34) return;
        if (e.mods.isPopupMenu())
        {
            const double t = bei (e.x); juce::PopupMenu m, n; static const char* na[] = { "Intro", "Strophe", "Pre-Chorus", "Refrain", "Bridge", "Solo", "Outro" }; for (int i = 0; i < 7; ++i) n.addItem (i + 1, na[i]); m.addSubMenu ("Songteil ab " + zeit (t), n); m.addItem (20, U8 ("Teil hier entfernen"), ! b.teile.empty()); m.addItem (21, U8 ("Eigene Songteile löschen"), ! p.eigeneTeile.empty()); m.setLookAndFeel (&shared());
            juce::Component::SafePointer<Verlauf> ich (this); m.showMenuAsync ({}, [ich, t] (int w) { if (ich == nullptr || w == 0) return; auto& q = ich->p; if (w == 21) { q.eigeneTeile.clear(); q.setze ("teile", 0); return; } auto l = q.teile(); if (w == 20) { for (size_t i = l.size(); i-- > 0;) if (l[i].ab <= t) { l.erase (l.begin() + (std::ptrdiff_t) i); break; } } else { std::erase_if (l, [t] (auto& a) { return std::abs (a.ab - t) < 1; }); l.push_back ({ t, na[w - 1] }); std::sort (l.begin(), l.end(), [] (auto& a, auto& c) { return a.ab < c.ab; }); } q.eigeneTeile = l; q.setze ("teile", (int) l.size()); }); return;
        }
        ab = bei (e.x); s.auswahlVon = s.auswahlBis = 0; repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() || e.mouseWasClicked()) return; const double t = bei (e.x); s.auswahlVon = juce::jmin (ab, t); s.auswahlBis = juce::jmax (ab, t); if (s.auswahlBis - s.auswahlVon > 0.4) s.auswahl = werteAus (b.karte, (size_t) (s.auswahlVon * 10), (size_t) (s.auswahlBis * 10)); repaint(); }
    double ab = 0;
};

struct Histo : Anzeige
{
    Histo (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Verteilung", "Wie viel Zeit der Song in welcher Lautheit verbringt. Schmaler Berg: gleichmäßig. Breiter Berg: viel Dynamik.\nHell markiert: der Bereich, aus dem der Lautheitsumfang (LRA) entsteht.") {}
    void male (G& g, R r) override
    {
        if (b.songS.empty()) { leer (g, r, "Noch nichts gemessen"); return; } auto a = r.removeFromBottom (15); std::array<int, 60> n {}; int gr = 1; for (float v : b.songS) if (v > -60 && v < 0) gr = juce::jmax (gr, ++n[(size_t) (v + 60)]);
        const float bw = r.getWidth() / 50; for (int i = 10; i < 60; ++i) { const double v = i - 60; const bool in = v >= b.song.lraTief - 0.5 && v <= b.song.lraHoch; const float h = r.getHeight() * (float) n[(size_t) i] / (float) gr; g.setColour (in ? C::accent : C::accent.withAlpha (0.3f)); g.fillRect (r.getX() + bw * (float) (i - 10) + 0.5f, r.getBottom() - h, bw - 1, h); if (i % 10 == 0) text (g, U8 ("−") + juce::String (60 - i), R (r.getX() + bw * (float) (i - 10) - 14, a.getY() + 1, 28, 13), 10, C::muted, 0, juce::Justification::centred); }
        text (g, "LRA " + db (b.song.lra) + " LU", r.removeFromTop (16), 12, C::text, 1, juce::Justification::centredRight);
    }
};

struct Streaming : Anzeige
{
    Streaming (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Streaming", "Was die Dienste mit diesem Song machen, wenn ihre Lautstärke-Anpassung an ist.\nOffiziell: vom Dienst genannt. Gemessen: von anderen nachgemessen, kann sich ändern.\n„Gebremst“: Die Spitzen lassen kein Anheben zu.\nDie Zahlen sind kein Ziel. Lauter gemischte Songs werden nur leiser gedreht.") {}
    void male (G& g, R r) override
    {
        const auto& w = b.song; const auto& l = dienste(); const float h = juce::jmin (30.0f, r.getHeight() / (float) (l.size() + 1)); const float c1 = r.getWidth() * 0.34f, c2 = r.getWidth() * 0.18f; const auto zeile = [&] (const juce::String& a, const juce::String& x, const juce::String& y, const juce::String& z2, juce::Colour f, juce::Colour f2) { auto q = r.removeFromTop (h); text (g, a, q.removeFromLeft (c1), 12.5f, f == C::muted ? f : C::text, f == C::muted ? 0 : 1); text (g, x, q.removeFromLeft (c2), 12, C::muted); text (g, y, q.removeFromLeft (c2 * 1.15f), 12.5f, f, 1); text (g, z2, q, 11.5f, f2); };
        zeile ("Dienst", "Ziel", "Anpassung", "Ergebnis", C::muted, C::muted);
        for (auto& d : l) { if (w.i <= -70) { zeile (U8 (d.name), db (d.ziel, 0) + " LUFS", U8 ("–"), {}, C::muted, C::muted); continue; } const auto e = beimDienst (d, w.i, w.spitze()); zeile (U8 (d.name), db (d.ziel, 0) + " LUFS", db (e.aenderung, 1, true) + " dB", e.begrenzt ? U8 ("gebremst, ") + db (e.lufs) + " LUFS" : ! d.lauter && w.i < d.ziel ? "bleibt leiser, " + db (e.lufs) + " LUFS" : db (e.lufs) + " LUFS, " + db (e.spitze) + " dBTP", e.aenderung < -3 ? C::amber : C::value, e.spitze > 0 ? C::warn : C::muted); }
    }
};

struct Teile : Anzeige
{
    Teile (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Songteile", "Jeder Teil des Songs mit seinen eigenen Werten. Die Teile kommen aus Spatzelino Level oder von dir: Rechtsklick in „Lautheit über den Song“.\nWächst der Refrain gegenüber der Strophe?") {}
    int stand = -1; std::vector<std::pair<MessProzessor::Teil, Werte>> l;
    void male (G& g, R r) override
    {
        if (b.nummer != stand) { stand = b.nummer; l.clear(); for (size_t i = 0; i < b.teile.size(); ++i) l.push_back ({ b.teile[i], werteAus (b.karte, (size_t) (b.teile[i].ab * 10), i + 1 < b.teile.size() ? (size_t) (b.teile[i + 1].ab * 10) : b.karte.size()) }); }
        if (l.empty()) { leer (g, r, U8 ("Noch keine Songteile. Rechtsklick in „Lautheit über den Song“ setzt welche.")); return; }
        const float h = juce::jmin (26.0f, r.getHeight() / (float) (l.size() + 1)); static const char* k[] = { "Teil", "Start", "LUFS", "zu Song", "TP", "LRA", "PLR", "Korr.", "Breite" }; const float bw = r.getWidth() / 10; auto q = r.removeFromTop (h); for (int i = 0; i < 9; ++i) text (g, k[i], R (q.getX() + (i == 0 ? 0 : bw * (float) (i + 1)), q.getY(), i == 0 ? bw * 2 : bw, h), 11, C::muted);
        for (auto& [t, w] : l) { q = r.removeFromTop (h); if (b.sek >= t.ab && (&t == &l.back().first || b.sek < (&t + 0)->ab + w.sekunden + 0.2)) { g.setColour (C::cardHi); g.fillRoundedRectangle (q.expanded (4, 0), 5); } const juce::String v[] = { t.name, zeit (t.ab), db (w.i), db (w.i > -70 ? w.i - b.song.i : -200, 1, true), db (w.spitze()), db (w.lra), db (w.plr), db (w.korrelation, 2), juce::String (juce::roundToInt (w.breite * 100)) + " %" }; for (int i = 0; i < 9; ++i) text (g, v[i], R (q.getX() + (i == 0 ? 0 : bw * (float) (i + 1)), q.getY(), i == 0 ? bw * 2 - 4 : bw - 2, h), 12.5f, i == 2 || i == 3 ? C::value : C::text, i == 0 ? 1 : 0); }
    }
};

//== spectrum ==================================================================
static juce::Path kurve (const std::array<float, spalten>& d, R r, float oben, float unten, double von, double bis, float glatt, bool zu)
{
    juce::Path pf; bool an = false; const int a = juce::jmax (0, (int) hzSpalte (von) - 1), e = juce::jmin (spalten - 1, (int) hzSpalte (bis) + 1); std::array<double, spalten + 1> su; su[0] = 0; for (int i = 0; i < spalten; ++i) su[(size_t) i + 1] = su[(size_t) i] + enDb (d[(size_t) i]);
    const int h = (int) (glatt * 24); float px = 0;
    for (int c = a; c <= e; ++c) { const int l = juce::jmax (0, c - h), m = juce::jmin (spalten - 1, c + h); const float v = h > 0 ? (float) dbE ((su[(size_t) m + 1] - su[(size_t) l]) / (m - l + 1)) : d[(size_t) c]; const float x = hzX (spalteHz (c), r, von, bis), y = r.getY() + r.getHeight() * juce::jlimit (-0.05f, 1.02f, (oben - v) / (oben - unten)); if (! an) { if (zu) { pf.startNewSubPath (x, r.getBottom() + 2); pf.lineTo (x, y); } else pf.startNewSubPath (x, y); an = true; } else pf.lineTo (x, y); px = x; }
    if (zu && an) { pf.lineTo (px, r.getBottom() + 2); pf.closeSubPath(); } return pf;
}
struct Spektrum_ : Anzeige
{
    juce::Point<float> maus { -1, -1 }; bool zieht = false; float zx = 0;
    Spektrum_ (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Spektrum", "Welche Frequenzen wie laut sind. Ein voller Sinuston steht bei 0 dB.\nNeigung 4,5 dB: Ein ausgewogener Mix sieht damit ungefähr waagerecht aus.\nHell: jetzt. Linie: Schnitt seit „Neu messen“. Dünn: höchster Wert.\nMit Umschalt ziehen: nur diesen Bereich hören. Doppelklick: wieder alles hören. Rechtsklick: Standbild merken.")
    {
        wahl ("quelle", { "L+R", "Links", "Rechts", "Mitte", "Seite", U8 ("L und R"), U8 ("Mitte und Seite") }, "Welches Signal"); wahl ("mittelung", { "schnell", "mittel", "langsam", "Schnitt" }, "Wie träge das Bild ist", 1); wahl ("aufloesung", { "niedrig", "mittel", "hoch", "sehr hoch" }, "Feiner in den Bässen, dafür träger", 1); wahl ("neigung", { "0 dB", "3 dB", "4,5 dB", "6 dB" }, "Neigung pro Oktave, Drehpunkt 1 kHz", 2); wahl ("glatt", { "fein", "1/12 Okt.", "1/6 Okt.", "1/3 Okt.", "1 Okt." }, U8 ("Glättung").toRawUTF8(), 0); schalter ("tasten", "Noten", "Klaviatur unter dem Spektrum und Noten statt Hertz"); schalter ("maxLinie", "Max", "Höchste Werte als dünne Linie", true); schalter ("zielAn", "Referenz", "Zielbereich aus den Referenzen einblenden, gleich laut gerechnet", true);
        wahl ("einzeln", { "Mehrfach", "Einfach" }, "Mehrfach: lange Messfenster für Bässe, kurze für Höhen. Einfach: ein Fenster für alles");
    }
    void legeAus (juce::Rectangle<int>) override { legeKnoepfe(); }
    R feld() const { return innen().withTrimmedLeft (26).withTrimmedBottom (z ("tasten", 0) > 0.5 ? 34.0f : 15.0f); }
    float neig() const { static const float n[] = { 0, 3, 4.5f, 6 }; return n[juce::jlimit (0, 3, (int) z ("neigung", 2))]; } float glatt() const { static const float n[] = { 0, 1 / 12.0f, 1 / 6.0f, 1 / 3.0f, 1 }; return n[juce::jlimit (0, 4, (int) z ("glatt", 0))]; }
    static std::array<float, spalten> hole (const std::array<double, spalten>& l, const std::array<double, spalten>& r, const std::array<double, spalten>& x, int q, float n) { std::array<float, spalten> d; for (size_t i = 0; i < spalten; ++i) { const double e = q == 1 ? l[i] : q == 2 ? r[i] : q == 3 ? 0.25 * (l[i] + r[i] + 2 * x[i]) : q == 4 ? 0.25 * (l[i] + r[i] - 2 * x[i]) : 0.5 * (l[i] + r[i]); d[i] = (float) dbE (juce::jmax (0.0, e)) + n * (float) (((double) i - hzSpalte (1000)) / 48); } return d; }
    void male (G& g, R) override
    {
        const auto r = feld(); const float ob = 6, un = -84, n = neig(), gl = glatt(); const int q = (int) z ("quelle", 0); const double hi = juce::jmin (20000.0, b.rate / 2); juce::ignoreUnused (hi);
        for (int d = 0; d >= -80; d -= 12) { const float y = r.getY() + r.getHeight() * (ob - (float) d) / (ob - un); g.setColour (C::line.withAlpha (0.5f)); g.fillRect (r.getX(), y, r.getWidth(), 1.0f); text (g, d == 0 ? "0" : U8 ("−") + juce::String (-d), R (r.getX() - 28, y - 7, 24, 14), 10, C::muted, 0, juce::Justification::centredRight); }
        const bool ta = z ("tasten", 0) > 0.5; if (! ta) hzAchse (g, r); else klaviatur (g, r);
        g.saveState(); g.reduceClipRegion (r.toNearestInt()); const bool schnitt = (int) z ("mittelung", 1) == 3; const auto& L = schnitt ? b.mittelL : b.live.ll; const auto& Re = schnitt ? b.mittelR : b.live.rr; const auto& X = schnitt ? b.mittelX : b.live.lr;
        if (z ("zielAn", 1) > 0.5 && b.ziel.da && b.bild.da)
        {   // the range of the references, moved to the loudness of this song
            juce::Path o; bool an = false; const float vs = (float) (b.song.i - 10); std::vector<juce::Point<float>> u; const auto punkt = [&] (int k, float v) { const double hz = bandHz (k); return juce::Point<float> (hzX (hz, r), r.getY() + r.getHeight() * (ob - (v + vs + n * (float) std::log2 (hz / 1000))) / (ob - un)); };
            const float korr = angleich (n); for (int k = 0; k < baender; ++k) { if (b.ziel.mittel[(size_t) k] < -90) continue; const auto a = punkt (k, b.ziel.hoch[(size_t) k] + korr); if (an) o.lineTo (a); else o.startNewSubPath (a); an = true; u.push_back (punkt (k, b.ziel.tief[(size_t) k] + korr)); } for (size_t i = u.size(); i-- > 0;) o.lineTo (u[i]); if (an) { o.closeSubPath(); g.setColour (C::value.withAlpha (0.13f)); g.fillPath (o); g.setColour (C::value.withAlpha (0.35f)); g.strokePath (o, juce::PathStrokeType (1)); }
        }
        const auto flaeche = [&] (int w, juce::Colour c) { const auto d = hole (L, Re, X, w, n); auto k = kurve (d, r, ob, un, 20, 20000, gl, true); g.setGradientFill ({ c.withAlpha (0.5f), 0, r.getY(), c.withAlpha (0.08f), 0, r.getBottom(), false }); g.fillPath (k); g.setColour (c); g.strokePath (kurve (d, r, ob, un, 20, 20000, gl, false), juce::PathStrokeType (1.4f)); };
        if (q == 5) { flaeche (1, C::accent); flaeche (2, C::value); } else if (q == 6) { flaeche (3, C::accent); flaeche (4, C::value); } else flaeche (q, C::accent);
        if (! schnitt && q < 5) { g.setColour (C::text.withAlpha (0.75f)); g.strokePath (kurve (hole (b.mittelL, b.mittelR, b.mittelX, q, n), r, ob, un, 20, 20000, juce::jmax (gl, 1 / 12.0f), false), juce::PathStrokeType (1.3f)); }
        if (z ("maxLinie", 1) > 0.5 && q < 4) { std::array<double, spalten> null {}; auto d = q == 3 ? hole (b.oben.lr, b.oben.lr, null, 0, n) : hole (b.oben.ll, b.oben.rr, null, q, n); g.setColour (C::muted.withAlpha (0.6f)); g.strokePath (kurve (d, r, ob, un, 20, 20000, gl, false), juce::PathStrokeType (0.8f)); }
        int i = 0; for (auto& s : p.standbilder) { if (s.sichtbar) { auto d = s.db; for (size_t k = 0; k < spalten; ++k) d[k] += n * (float) (((double) k - hzSpalte (1000)) / 48); g.setColour (groupPalette (i * 3 + 1)); g.strokePath (kurve (d, r, ob, un, 20, 20000, juce::jmax (gl, 1 / 12.0f), false), juce::PathStrokeType (1.2f)); text (g, s.name, R (r.getRight() - 150, r.getY() + 4 + 14 * (float) i, 146, 13), 10.5f, groupPalette (i * 3 + 1), 1, juce::Justification::centredRight); } ++i; }
        if (p.hoeren.load() == MessProzessor::bereich) { R f (hzX (p.bereichVon, r), r.getY(), hzX (p.bereichBis, r) - hzX (p.bereichVon, r), r.getHeight()); g.setColour (C::amber.withAlpha (0.15f)); g.fillRect (f); g.setColour (C::amber); g.drawRect (f, 1.0f); }
        g.restoreState();
        if (r.contains (maus)) { const double hz = xHz (maus.x, r); double ce = 0; const auto no = notenName (hz, p.kammerton(), &ce); const auto d = hole (L, Re, X, q < 5 ? q : 0, 0); const float v = d[(size_t) juce::jlimit (0, spalten - 1, (int) std::lround (hzSpalte (hz)))]; g.setColour (C::text.withAlpha (0.4f)); g.fillRect (maus.x, r.getY(), 1.0f, r.getHeight()); const juce::String t = (hz < 1000 ? db (hz, hz < 100 ? 1 : 0) + " Hz" : db (hz / 1000, 2) + " kHz") + "   " + juce::String (no) + " " + db (ce, 0, true) + " ct   " + db (v) + " dB"; R k (juce::jlimit (r.getX(), r.getRight() - 210, maus.x + 8), juce::jmax (r.getY(), maus.y - 26), 210, 20); g.setColour (C::control); g.fillRoundedRectangle (k, 5); text (g, t, k, 11.5f, C::text, 1, juce::Justification::centred); }
    }
    float angleich (float n) const
    {   // the bands of the song map hold energy, the curve shows heights of tones: shift the target so that both agree on average
        const auto d = hole (b.mittelL, b.mittelR, b.mittelX, 0, n); double s = 0; int k = 0; for (int q = (int) (hzSpalte (60) / proBand); q < (int) (hzSpalte (10000) / proBand); ++q) { double e = 0; for (int c = 0; c < proBand; ++c) e += enDb (d[(size_t) (q * proBand + c)]); const double hz = bandHz (q), a = dbE (e / proBand), z2 = b.bild.mittel[(size_t) q] + b.song.i - 10 + n * std::log2 (hz / 1000); if (a > -120 && z2 > -120) { s += a - z2; ++k; } } return k > 0 ? (float) (s / k) : 0.0f;
    }
    void klaviatur (G& g, R r)
    {
        const float y = r.getBottom() + 3; for (int m = 16; m < 136; ++m) { const double a = p.kammerton() * std::pow (2.0, (m - 69.5) / 12), e = a * std::pow (2.0, 1 / 12.0); if (e < 20 || a > 20000) continue; const float x = hzX (juce::jmax (20.0, a), r), x2 = hzX (juce::jmin (20000.0, e), r); const int t = m % 12; const bool sw = t == 1 || t == 3 || t == 6 || t == 8 || t == 10; const double en = 0.5 * (b.live.ll[(size_t) juce::jlimit (0, spalten - 1, (int) hzSpalte (a * 1.0293))] + b.live.rr[(size_t) juce::jlimit (0, spalten - 1, (int) hzSpalte (a * 1.0293))]); const float st = juce::jlimit (0.0f, 1.0f, (float) (dbE (en) + 60 + neig() * std::log2 (a / 1000)) / 50); g.setColour ((sw ? juce::Colour (0xff20232c) : juce::Colour (0xffc9ccd6)).interpolatedWith (C::accent, st)); g.fillRect (x + 0.3f, y, x2 - x - 0.6f, sw ? 11.0f : 17.0f); if (t == 0) text (g, "C" + juce::String (m / 12 - 1), R (x - 2, y + 17, 26, 12), 9.5f, C::muted); }
    }
    void mouseMove (const juce::MouseEvent& e) override { maus = e.position; repaint(); } void mouseExit (const juce::MouseEvent&) override { maus = { -1, -1 }; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! feld().contains (e.position)) return;
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m; m.addItem (1, "Standbild merken"); int i = 0; for (auto& s : p.standbilder) { juce::PopupMenu u; u.addItem (100 + i * 2, s.sichtbar ? "Ausblenden" : "Einblenden"); u.addItem (101 + i * 2, U8 ("Löschen")); m.addSubMenu (s.name, u); ++i; } m.setLookAndFeel (&shared()); juce::Component::SafePointer<Spektrum_> ich (this);
            m.showMenuAsync ({}, [ich] (int w) { if (ich == nullptr || w == 0) return; auto& q = ich->p; if (w == 1) { MessProzessor::Standbild s; s.name = juce::Time::getCurrentTime().formatted ("%H:%M") + " Uhr"; s.db = hole (ich->b.mittelL, ich->b.mittelR, ich->b.mittelX, 0, 0); if (q.standbilder.size() < 20) q.standbilder.push_back (s); } else { const auto i2 = (size_t) ((w - 100) / 2); if (i2 < q.standbilder.size()) { if (w % 2 == 0) q.standbilder[i2].sichtbar = ! q.standbilder[i2].sichtbar; else q.standbilder.erase (q.standbilder.begin() + (std::ptrdiff_t) i2); } } q.setze ("standbilder", (int) q.standbilder.size()); }); return;
        }
        zieht = e.mods.isShiftDown(); zx = e.position.x;
    }
    void mouseDrag (const juce::MouseEvent& e) override { maus = e.position; if (zieht && ! e.mouseWasClicked()) { const auto r = feld(); const double a = xHz (juce::jmax (r.getX(), juce::jmin (zx, e.position.x)), r), c = xHz (juce::jmin (r.getRight(), juce::jmax (zx, e.position.x)), r); p.bereichVon = a; p.bereichBis = juce::jmax (c, a * 1.1); p.hoeren = MessProzessor::bereich; } repaint(); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (p.hoeren.load() == MessProzessor::bereich) p.hoeren = MessProzessor::normal; else Anzeige::mouseDoubleClick (e); }
};

struct Terzen : Anzeige
{
    Terzen (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Terzbänder", "") { titel = U8 ("Terzbänder"); setTooltip (U8 ("Energie in Terzbändern mit den Mittenfrequenzen nach IEC 61260, aus dem Spektrum gerechnet.\nBalken: jetzt, Strich: höchster Wert.")); }
    void male (G& g, R r) override
    {
        auto a = r.removeFromBottom (14); const int von = 1, bis = terzen; const float bw = r.getWidth() / (float) (bis - von); const auto y = [&] (double d) { return r.getY() + r.getHeight() * juce::jlimit (0.0f, 1.0f, (float) (-d) / 70); };
        for (int i = von; i < bis; ++i) { const float x = r.getX() + bw * (float) (i - von); const double d = dbE (b.terz[(size_t) i]), m = dbE (b.terzMax[(size_t) i]); g.setColour (C::window); g.fillRect (x + 1, r.getY(), bw - 2, r.getHeight()); g.setGradientFill ({ C::accent, 0, r.getY(), C::accent.withAlpha (0.45f), 0, r.getBottom(), false }); g.fillRect (x + 1, y (d), bw - 2, r.getBottom() - y (d)); g.setColour (C::text); g.fillRect (x + 1, y (m), bw - 2, 1.0f); if (i % 3 == 0 || bw > 34) { static const char* na[] = { "16", "20", "25", "31,5", "40", "50", "63", "80", "100", "125", "160", "200", "250", "315", "400", "500", "630", "800", "1k", "1,25k", "1,6k", "2k", "2,5k", "3,15k", "4k", "5k", "6,3k", "8k", "10k", "12,5k", "16k", "20k", "25k", "31,5k" }; text (g, na[i], R (x - 12, a.getY() + 1, bw + 24, 12), 9.5f, C::muted, 0, juce::Justification::centred); } }
    }
};

struct Spektrogramm : Anzeige
{
    juce::Image bild; int nr = -1, x = 0; juce::uint32 letzte = 0; std::shared_ptr<const MessProzessor::Datei> datei; const juce::StringArray quellen { U8 ("Läuft"), "Song", "Datei" };
    Spektrogramm (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Spektrogramm", "Frequenzen über die Zeit: hell ist laut, die Skala rechts zeigt dBFS.\nLäuft: die letzten Sekunden. Song: alles, was schon gespielt wurde. Datei: die zuletzt geprüfte Datei.\nIst oben alles schwarz, endet dort der Inhalt der Aufnahme. Das kleine Dreieck unten zeigt die Stelle der höchsten Spitze.") { wahl ("sgWas", quellen, "Was gezeigt wird"); wahl ("sgKanal", { "L+R", "L", "R" }, "Beide Kanäle oder nur einer"); wahl ("sgTiefe", { "60 dB", "80 dB", "100 dB", "120 dB" }, "Wie leise Töne noch sichtbar sind", 3); }
    void legeAus (juce::Rectangle<int>) override { legeKnoepfe(); bild = {}; nr = -1; }
    void neu() override { const auto t = quellen[juce::jlimit (0, 2, (int) z ("sgWas", 0))]; if (knoepfe[0]->getButtonText() != t) { knoepfe[0]->setButtonText (t); legeKnoepfe(); bild = {}; nr = -1; } repaint(); }
    void male (G& g, R r) override
    {
        const int was = (int) z ("sgWas", 0), kan = (int) z ("sgKanal", 0); const auto d0 = p.datei; const bool ganz = was > 0; const float ti = 60 + 20 * (float) z ("sgTiefe", 3), un = ganz ? 14.0f : 0.0f;
        auto sk = r.removeFromRight (40).withTrimmedBottom (un).reduced (0, 4); r = r.withTrimmedLeft (30).withTrimmedBottom (un); const int w = juce::jmax (8, (int) r.getWidth()), h = juce::jmax (8, (int) r.getHeight());
        const double rate = was == 2 && d0 != nullptr ? d0->rate : b.rate, ob = rate > 50000 ? juce::jmin (rate / 2, 96000.0) : juce::jmin (rate / 2, 24000.0), sp = std::log (ob / 20); const auto spalte = [&] (double y, int hh) { return hzSpalte (20 * std::exp (sp * (1 - y / hh))); };
        const auto farbe = [ti] (double e) { return hitze (((float) dbE (e) + ti) / ti); }; const auto aus = [kan] (double l, double q) { return kan == 1 ? l : kan == 2 ? q : 0.5 * (l + q); }; static const auto en = [] { std::array<double, 256> e; e[0] = 0; for (int v = 1; v < 256; ++v) e[(size_t) v] = enDb (bandDb ((std::uint8_t) v)); return e; }();
        if (was == 2)
        {
            if (d0 == nullptr || d0->fein[0].empty()) { leer (g, r, U8 ("Noch keine Datei gemessen. Zieh eine auf „Analyse“ oder „Prüfen“.")); return; }
            if (datei != d0 || bild.isNull())
            {
                datei = d0; const int n = MessProzessor::Datei::feinN, hh = juce::jmin (h * 2, 640); bild = juce::Image (juce::Image::RGB, n, hh, true); juce::Image::BitmapData d (bild, juce::Image::BitmapData::writeOnly);
                for (int y = 0; y < hh; ++y) { const int a = juce::jlimit (0, spalten - 1, (int) spalte (y + 1, hh)), e = juce::jlimit (0, spalten - 1, (int) spalte (y, hh)); for (int i = 0; i < n; ++i) { double m = 0; for (int q = a; q <= e; ++q) { const auto k = (size_t) (i * spalten + q); m = juce::jmax (m, aus (en[d0->fein[0][k]], en[d0->fein[1][k]])); } d.setPixelColour (i, y, farbe (m)); } }
            }
            g.drawImage (bild, r);
        }
        else if (ganz)
        {
            if (b.karte.empty()) { leer (g, r, U8 ("Spiel den Song einmal ab.")); return; }
            if (nr != b.nummer || bild.isNull())
            {
                nr = b.nummer; const int hh = juce::jmin (h, 400); bild = juce::Image (juce::Image::RGB, w, hh, true); juce::Image::BitmapData d (bild, juce::Image::BitmapData::writeOnly);
                for (int i = 0; i < w; ++i)
                {
                    const auto a = (size_t) ((double) i / w * (double) b.karte.size()), e = juce::jmax (a + 1, (size_t) ((double) (i + 1) / w * (double) b.karte.size())); std::array<double, baender> m {};
                    for (size_t k = a; k < e && k < b.karte.size(); ++k) if (b.karte[k].da) for (size_t q = 0; q < baender; ++q) { const double l = en[b.karte[k].links[q]]; m[q] = juce::jmax (m[q], aus (l, juce::jmax (0.0, en[b.karte[k].band[q]] - l))); }
                    for (int y = 0; y < hh; ++y) { const double c = spalte (y + 0.5, hh) / proBand - 0.5; const int k = juce::jlimit (0, baender - 2, (int) c); const double u = juce::jlimit (0.0, 1.0, c - k); d.setPixelColour (i, y, farbe (2 * std::exp (std::log (m[(size_t) k] + 1e-20) * (1 - u) + std::log (m[(size_t) k + 1] + 1e-20) * u))); }
                }
            }
            g.drawImage (bild, r); const double e = juce::jmax (1.0, (double) b.karte.size() / 10); if (b.sek < e) { g.setColour (C::text); g.fillRect (r.getX() + r.getWidth() * (float) (b.sek / e), r.getY(), 1.5f, r.getHeight()); }
        }
        else
        {
            if (bild.isNull() || bild.getWidth() != w || bild.getHeight() != h) { bild = juce::Image (juce::Image::RGB, w, h, true); bild.clear (bild.getBounds(), C::window); x = 0; }
            const auto jetzt = juce::Time::getMillisecondCounter(); const int schritt = juce::jlimit (1, 6, (int) ((jetzt - letzte) / 16)); letzte = jetzt;
            { juce::Image::BitmapData d (bild, juce::Image::BitmapData::readWrite); std::vector<juce::Colour> f ((size_t) h); for (int y = 0; y < h; ++y) { const auto k = (size_t) juce::jlimit (0, spalten - 2, (int) spalte (y + 0.5, h)); f[(size_t) y] = farbe (juce::jmax (aus (b.live.ll[k], b.live.rr[k]), aus (b.live.ll[k + 1], b.live.rr[k + 1]))); } for (int s = 0; s < schritt; ++s) { for (int y = 0; y < h; ++y) d.setPixelColour (x, y, f[(size_t) y]); x = (x + 1) % w; } }
            const auto q = r.toNearestInt(); g.drawImage (bild, q.getX(), q.getY(), w - x, h, x, 0, w - x, h); if (x > 0) g.drawImage (bild, q.getX() + w - x, q.getY(), x, h, 0, 0, x, h);
        }
        if (ganz) { const double e = was == 2 ? d0->sekunden : juce::jmax (1.0, (double) b.karte.size() / 10); const int n = r.getWidth() > 300 ? 6 : 3; for (int i = 0; i <= n; ++i) text (g, zeit (e * i / n), R (r.getX() + r.getWidth() * (float) i / (float) n - 18, r.getBottom() + 1, 36, 13), 10, C::muted, 0, juce::Justification::centred); }
        if (ganz) { const double e = was == 2 ? d0->sekunden : juce::jmax (1.0, (double) b.karte.size() / 10), t = was == 2 ? d0->w.tpBei : b.song.tpBei; if (t >= 0) { const float x0 = r.getX() + r.getWidth() * (float) (t / e); juce::Path m; m.addTriangle (x0 - 5, r.getBottom() + 5, x0 + 5, r.getBottom() + 5, x0, r.getBottom() - 3); g.setColour (C::value); g.fillPath (m); } }       // the place of the highest peak
        float zuletzt = 1e9f; for (int hz : { 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 40000, 80000 }) { if (hz >= ob) break; const float y = r.getBottom() - r.getHeight() * (float) (std::log (hz / 20.0) / sp); if (y > zuletzt - 11) continue; zuletzt = y; text (g, hz >= 1000 ? juce::String (hz / 1000) + "k" : juce::String (hz), R (r.getX() - 30, y - 6, 26, 12), 10, C::muted, 0, juce::Justification::centredRight); }
        const auto ba = sk.removeFromLeft (16).withTrimmedLeft (8); for (int y = 0; y < (int) ba.getHeight(); ++y) { g.setColour (hitze (1 - (float) y / ba.getHeight())); g.fillRect (ba.getX(), ba.getY() + (float) y, ba.getWidth(), 1.5f); }
        const int st = ba.getHeight() > 110 ? 20 : ba.getHeight() > 50 ? (int) ti / 2 : (int) ti; for (int q = 0; q <= (int) ti; q += st) text (g, db (-q, 0), R (sk.getX() + 2, ba.getY() + ba.getHeight() * (float) q / ti - 6, 24, 12), 9.5f, C::muted);
    }
};

//== stereo ====================================================================
struct Gonio : Anzeige
{
    juce::Image bild;
    Gonio (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Stereobild", "Senkrechter Strich: Mono. Breiter Ball: breites Stereo. Waagerecht: gegenphasig, das verschwindet in Mono.\nPunkte, Strahlen (Pegel pro Richtung) oder Lissajous (links gegen rechts).") { wahl ("gonio", { "Punkte", "Strahlen", "Lissajous" }, "Darstellung"); schalter ("gonioAuto", U8 ("Auto-Größe"), "Leise Stellen vergrößern", true); }
    void legeAus (juce::Rectangle<int>) override { legeKnoepfe(); bild = {}; } int brauchtRoh() const override { return 2048; } float gross_ = 1;
    void male (G& g, R r) override
    {
        const int art = (int) z ("gonio", 0); const bool halb = art == 1; const float s = halb ? juce::jmin (r.getWidth() / 2, r.getHeight()) * 0.94f : juce::jmin (r.getWidth(), r.getHeight()) * 0.47f; const juce::Point<float> m (r.getCentreX(), halb ? r.getBottom() - 6 : r.getCentreY());
        g.setColour (C::line); if (art == 2) { g.drawRect (R (m.x - s, m.y - s, 2 * s, 2 * s), 1.0f); g.drawLine (m.x - s, m.y + s, m.x + s, m.y - s, 1); g.drawLine (m.x - s, m.y - s, m.x + s, m.y + s, 0.5f); } else { juce::Path k; if (halb) k.addCentredArc (m.x, m.y, s, s, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true); else k.addEllipse (m.x - s, m.y - s, 2 * s, 2 * s); g.strokePath (k, juce::PathStrokeType (1)); g.drawLine (m.x, m.y - s, m.x, halb ? m.y : m.y + s, 1); const float d = s * 0.7071f; g.drawLine (m.x, m.y, m.x - d, m.y - d, 1); g.drawLine (m.x, m.y, m.x + d, m.y - d, 1); if (! halb) { g.drawLine (m.x, m.y, m.x - d, m.y + d, 0.5f); g.drawLine (m.x, m.y, m.x + d, m.y + d, 0.5f); } }
        text (g, "L", R (m.x - s * (art == 2 ? 1 : 0.7071f) - 16, m.y - s * (art == 2 ? 0 : 0.7071f) - 14, 14, 14), 11, C::muted); text (g, "R", R (m.x + s * (art == 2 ? 0 : 0.7071f) + 4, m.y - s * (art == 2 ? 1 : 0.7071f) - 14, 14, 14), 11, C::muted);
        float sp = 1e-4f; for (size_t i = 0; i < b.rohL.size(); ++i) sp = juce::jmax (sp, std::abs (b.rohL[i]), std::abs (b.rohR[i])); const float ziel = z ("gonioAuto", 1) > 0.5 ? juce::jlimit (1.0f, 30.0f, 0.9f / sp) : 1.0f; gross_ += (ziel < gross_ ? 0.3f : 0.03f) * (ziel - gross_);
        const int w = juce::jmax (4, (int) r.getWidth()), h = juce::jmax (4, (int) r.getHeight()); if (art != 1) { if (bild.isNull() || bild.getWidth() != w || bild.getHeight() != h) bild = juce::Image (juce::Image::ARGB, w, h, true); bild.multiplyAllAlphas (0.82f); juce::Image::BitmapData d (bild, juce::Image::BitmapData::readWrite);
            for (size_t i = 0; i < b.rohL.size(); ++i) { const float l = b.rohL[i] * gross_, q = b.rohR[i] * gross_; const float X = art == 2 ? l : (q - l) * 0.7071f, Y = art == 2 ? q : (l + q) * 0.7071f; const int px = (int) (m.x - r.getX() + X * s), py = (int) (m.y - r.getY() - Y * s); if (px < 0 || py < 0 || px >= w || py >= h) continue; const bool clip = std::abs (b.rohL[i]) >= 1 || std::abs (b.rohR[i]) >= 1; const auto alt = d.getPixelColour (px, py); d.setPixelColour (px, py, (clip ? C::warn : C::value).withAlpha (juce::jmin (1.0f, alt.getFloatAlpha() + 0.4f))); } }
        if (art != 1) g.drawImageAt (bild, (int) r.getX(), (int) r.getY());
        else { std::array<float, 90> f {}; for (size_t i = 0; i < b.rohL.size(); ++i) { const float X = (b.rohR[i] - b.rohL[i]) * 0.7071f, Y = (b.rohL[i] + b.rohR[i]) * 0.7071f, a = std::sqrt (X * X + Y * Y); float w2 = std::atan2 (X, Y); if (w2 > juce::MathConstants<float>::halfPi) w2 -= juce::MathConstants<float>::pi; if (w2 < -juce::MathConstants<float>::halfPi) w2 += juce::MathConstants<float>::pi; auto& q = f[(size_t) juce::jlimit (0, 89, (int) ((w2 / juce::MathConstants<float>::pi + 0.5f) * 90))]; q = juce::jmax (q, a); } juce::Path k; k.startNewSubPath (m); for (int i = 0; i < 90; ++i) { strahl[(size_t) i] = juce::jmax (f[(size_t) i], strahl[(size_t) i] * 0.9f); const float a = ((float) i + 0.5f) / 90 * juce::MathConstants<float>::pi - juce::MathConstants<float>::halfPi, l = juce::jmin (1.0f, strahl[(size_t) i] * gross_ * 0.8f) * s; k.lineTo (m.x + std::sin (a) * l, m.y - std::cos (a) * l); } k.closeSubPath(); g.setColour (C::value.withAlpha (0.35f)); g.fillPath (k); g.setColour (C::value); g.strokePath (k, juce::PathStrokeType (1.2f)); }
    }
    std::array<float, 90> strahl {};
};
struct Phase : Anzeige
{
    Phase (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Phase und Mono", "Oben: Korrelation. +1 ist Mono, 0 sehr breit, unter 0 löscht sich in Mono etwas aus.\nKurve: Korrelation pro Frequenz. Balken: wie viel dB in Mono verloren gehen. −3 dB ist bei breiten Klängen normal, deutlich mehr ist ein Problem.") {}
    void male (G& g, R r) override
    {
        auto o = r.removeFromTop (30); auto t = o.removeFromTop (14); text (g, "Korrelation jetzt", t, 11, C::muted); text (g, db (b.korr, 2, true), t, 13, b.korr < 0 ? C::warn : b.korr < 0.3 ? C::amber : C::value, 1, juce::Justification::centredRight); auto ba = o.removeFromTop (9).reduced (0, 1); g.setColour (C::window); g.fillRoundedRectangle (ba, 3); const float mi = ba.getCentreX(), x = mi + ba.getWidth() / 2 * (float) b.korr; g.setColour (b.korr < 0 ? C::warn : b.korr < 0.3 ? C::amber : C::value); g.fillRoundedRectangle (R (juce::jmin (mi, x), ba.getY(), juce::jmax (2.0f, std::abs (x - mi)), ba.getHeight()), 3);
        auto un = r.removeFromBottom (15); juce::ignoreUnused (un); r.removeFromTop (6); auto a = r.removeFromTop (r.getHeight() * 0.55f), e = r.withTrimmedTop (8); a = a.withTrimmedLeft (24); e = e.withTrimmedLeft (24); g.setColour (C::line); g.fillRect (a.getX(), a.getCentreY(), a.getWidth(), 1.0f); text (g, "+1", R (a.getX() - 24, a.getY() - 3, 20, 12), 10, C::muted, 0, juce::Justification::centredRight); text (g, "0", R (a.getX() - 24, a.getCentreY() - 6, 20, 12), 10, C::muted, 0, juce::Justification::centredRight); text (g, U8 ("−1"), R (a.getX() - 24, a.getBottom() - 9, 20, 12), 10, C::muted, 0, juce::Justification::centredRight);
        juce::Path k; bool an = false; const int n = 60; const float bw = e.getWidth() / n; text (g, "Mono", R (e.getX() - 28, e.getY() - 2, 26, 12), 9, C::muted, 0, juce::Justification::centredRight);
        for (int i = 0; i < n; ++i) { const double f1 = 20 * std::pow (1000.0, (double) i / n), f2 = 20 * std::pow (1000.0, (double) (i + 1) / n); double l = 0, re = 0, xx = 0; for (int c = (int) hzSpalte (f1); c <= (int) hzSpalte (f2) && c < spalten; ++c) { l += b.live.ll[(size_t) c]; re += b.live.rr[(size_t) c]; xx += b.live.lr[(size_t) c]; } const double nn = std::sqrt (l * re); if (l + re < 1e-9) { an = false; continue; } const float ko = nn > 0 ? (float) juce::jlimit (-1.0, 1.0, xx / nn) : 1.0f, px = a.getX() + a.getWidth() * ((float) i + 0.5f) / n, py = a.getCentreY() - a.getHeight() / 2 * ko; if (an) k.lineTo (px, py); else k.startNewSubPath (px, py); an = true;
            const float v = (float) (dbE (0.25 * (l + re + 2 * xx) + 1e-15) - dbE (0.5 * (l + re))), h = e.getHeight() * juce::jlimit (0.0f, 1.0f, -v / 12); g.setColour (v < -6 ? C::warn : v < -4 ? C::amber : C::value.withAlpha (0.5f)); g.fillRect (e.getX() + bw * (float) i + 0.5f, e.getY(), bw - 1, juce::jmax (1.0f, h)); }
        g.setColour (C::accent); g.strokePath (k, juce::PathStrokeType (1.8f)); hzAchse (g, e);
    }
};
struct Raum : Anzeige
{
    juce::Image bild; Raum (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Raumbild", "Wo im Stereobild welche Frequenz liegt: unten Bass, oben Höhen, links und rechts wie auf den Lautsprechern.\nTiefe Töne gehören meist in die Mitte.") {} void legeAus (juce::Rectangle<int>) override { bild = {}; }
    void male (G& g, R r) override
    {
        r = r.withTrimmedLeft (28).withTrimmedBottom (14); const int w = juce::jmax (8, (int) r.getWidth() / 2), h = juce::jmax (8, (int) r.getHeight() / 2); if (bild.isNull() || bild.getWidth() != w || bild.getHeight() != h) bild = juce::Image (juce::Image::ARGB, w, h, true); bild.multiplyAllAlphas (0.88f);
        { juce::Image::BitmapData d (bild, juce::Image::BitmapData::readWrite); for (int y = 0; y < h; ++y) { const auto c = (size_t) juce::jlimit (0, spalten - 1, (int) hzSpalte (20 * std::pow (1000.0, 1 - (y + 0.5) / h))); const double l = std::sqrt (b.live.ll[c]), re = std::sqrt (b.live.rr[c]), s = l + re; if (s < 1e-6) continue; const float st = juce::jlimit (0.0f, 1.0f, (float) (dbE (0.5 * (l * l + re * re)) + 4.5 * ((double) c - hzSpalte (1000)) / 48 + 66) / 50); if (st <= 0) continue; const double pan = (re - l) / s, nn = l * re, ko = nn > 0 ? juce::jlimit (-1.0, 1.0, b.live.lr[c] / nn) : 1; const double br = 0.015 + 0.35 * (1 - ko) * 0.5 * (1 - std::abs (pan)); const int a = juce::jmax (0, (int) ((0.5 + 0.5 * pan - br) * w)), e = juce::jmin (w - 1, (int) ((0.5 + 0.5 * pan + br) * w)); for (int x = a; x <= e; ++x) { const float u = 1 - (float) std::abs ((x + 0.5) / w - (0.5 + 0.5 * pan)) / (float) br; const auto alt = d.getPixelColour (x, y); const float al = juce::jmax (alt.getFloatAlpha(), st * juce::jmax (0.15f, u)); d.setPixelColour (x, y, hitze (0.3f + 0.7f * st).withAlpha (al)); } } }
        g.setColour (C::window); g.fillRect (r); g.drawImage (bild, r); g.setColour (C::line); g.fillRect (r.getCentreX(), r.getY(), 1.0f, r.getHeight()); text (g, "L", R (r.getX(), r.getBottom() + 1, 20, 12), 10.5f, C::muted); text (g, "R", R (r.getRight() - 20, r.getBottom() + 1, 20, 12), 10.5f, C::muted, 0, juce::Justification::centredRight); text (g, "Mitte", R (r.getCentreX() - 30, r.getBottom() + 1, 60, 12), 10.5f, C::muted, 0, juce::Justification::centred);
        for (int hz : { 50, 200, 1000, 5000 }) text (g, hz >= 1000 ? juce::String (hz / 1000) + "k" : juce::String (hz), R (r.getX() - 28, r.getBottom() - r.getHeight() * (float) (std::log (hz / 20.0) / std::log (1000.0)) - 6, 24, 12), 10, C::muted, 0, juce::Justification::centredRight);
    }
};
struct Breite : Anzeige
{
    Breite (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Breite pro Frequenz", "Anteil des Seitensignals: 0 % ist Mono, 50 % sehr breit.\nFläche: dieser Song im Schnitt. Linie: deine Referenzen.") {}
    void male (G& g, R r) override
    {
        r = r.withTrimmedBottom (15).withTrimmedLeft (28); for (int d = 0; d <= 60; d += 20) { const float y = r.getBottom() - r.getHeight() * (float) d / 65; g.setColour (C::line.withAlpha (0.5f)); g.fillRect (r.getX(), y, r.getWidth(), 1.0f); text (g, juce::String (d) + " %", R (r.getX() - 30, y - 6, 27, 12), 9.5f, C::muted, 0, juce::Justification::centredRight); } hzAchse (g, r); if (! b.bild.da) { leer (g, r, U8 ("Spiel den Song einmal ab.")); return; }
        const auto pfad = [&] (const Klangbild& k, bool zu) { juce::Path q; bool an = false; float px = 0; for (int i = 8; i < baender - 6; ++i) { const double hz = bandHz (i); if (hz < 20 || hz > 20000) continue; float v = 0; int n = 0; for (int j = i - 1; j <= i + 1; ++j) if (j >= 0 && j < baender) { v += k.breite[(size_t) j]; ++n; } const float x = hzX (hz, r), y = r.getBottom() - r.getHeight() * juce::jmin (1.0f, v / (float) n / 0.65f); if (! an) { if (zu) { q.startNewSubPath (x, r.getBottom()); q.lineTo (x, y); } else q.startNewSubPath (x, y); an = true; } else q.lineTo (x, y); px = x; } if (zu && an) { q.lineTo (px, r.getBottom()); q.closeSubPath(); } return q; };
        g.setColour (C::accent.withAlpha (0.35f)); g.fillPath (pfad (b.bild, true)); g.setColour (C::accent); g.strokePath (pfad (b.bild, false), juce::PathStrokeType (1.5f)); if (b.ziel.da) { g.setColour (C::value); g.strokePath (pfad (b.ziel, false), juce::PathStrokeType (1.5f)); }
    }
};

//== time ======================================================================
struct Oszi : Anzeige
{
    Oszi (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Oszilloskop", "Die Schwingung selbst.\nTonhöhe: bleibt beim Grundton stehen. Takt: zeigt eine feste Länge im Takt des Songs, gut für Kick und Bass.") { wahl ("osziArt", { U8 ("Tonhöhe"), "Frei", "1/4", "1/2", "1 Takt", "2 Takte" }, "Womit das Bild stehen bleibt"); wahl ("osziQuelle", { "L und R", "Mitte", "Seite" }, "Signal"); wahl ("osziBand", { "Alles", "Unter 120 Hz", U8 ("Über 120 Hz") }, "Frequenzbereich"); schalter ("osziAuto", U8 ("Auto-Größe"), "Passt die Höhe an", true); }
    void legeAus (juce::Rectangle<int>) override { legeKnoepfe(); } int art() const { return (int) z ("osziArt", 0); }
    double laenge() const { const double be = b.bpm > 0 ? 60 / b.bpm : 0.5; switch (art()) { case 0: return b.ton.hz > 0 ? juce::jmin (0.12, 3 / b.ton.hz) : 0.03; case 1: return 0.03; case 2: return be; case 3: return be * 2; case 4: return be * b.takt; default: return be * b.takt * 2; } }
    int brauchtRoh() const override { return juce::jmin (Messwerk::rohLaenge - 4096, (int) ((laenge() * 2 + 0.05) * b.rate)); } float gr = 1, alt = 0;
    void male (G& g, R r) override
    {
        g.setColour (C::line); g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.0f); const int n = (int) b.rohL.size(), l = juce::jmin (n - 8, (int) (laenge() * b.rate)); if (l < 16) return; const int qu = (int) z ("osziQuelle", 0), ba = (int) z ("osziBand", 0); std::array<std::vector<float>, 2> y; y[0].resize ((size_t) n); y[1].resize ((size_t) n); for (int i = 0; i < n; ++i) { const float a = b.rohL[(size_t) i], c = b.rohR[(size_t) i]; y[0][(size_t) i] = qu == 0 ? a : qu == 1 ? 0.5f * (a + c) : 0.5f * (a - c); y[1][(size_t) i] = c; }
        if (ba > 0) for (auto& s : y) { Bq f1 = tiefpass (120, b.rate), f2 = f1; for (auto& v : s) { const double t = f2 (f1 (v)); v = ba == 1 ? (float) t : v - (float) t; } }
        int ab = n - l; if (art() < 2) { for (int i = n - l; i > juce::jmax (1, n - 2 * l - 100); --i) if (y[0][(size_t) i - 1] < 0 && y[0][(size_t) i] >= 0) { ab = i; if (art() == 1) break; int j = i; float ho = 0; while (j < juce::jmin (n, i + l / 3)) ho = juce::jmax (ho, y[0][(size_t) j++]); if (ho > alt * 0.85f) { alt = ho; break; } alt *= 0.995f; } }
        else if (b.ppq >= 0 && b.bpm > 0) { const double la = laenge() * b.bpm / 60, rest = std::fmod (b.ppq, la) * 60 / b.bpm * b.rate; ab = juce::jlimit (0, n - l, n - (int) rest - l); if (rest > 1 && n - (int) rest >= 0) stehend = (float) (rest / l); }
        float sp = 1e-4f; for (int i = ab; i < ab + l; ++i) sp = juce::jmax (sp, std::abs (y[0][(size_t) i]), qu == 0 ? std::abs (y[1][(size_t) i]) : 0.0f); const float zi = z ("osziAuto", 1) > 0.5 ? juce::jlimit (1.0f, 50.0f, 0.9f / sp) : 1.0f; gr += 0.2f * (zi - gr);
        for (int k = qu == 0 ? 1 : 0; k >= 0; --k) { juce::Path pf; const int w = (int) r.getWidth(); if (l < w * 2) { for (int i = 0; i < l; ++i) { const float x = r.getX() + r.getWidth() * (float) i / (float) l, yy = r.getCentreY() - r.getHeight() / 2 * juce::jlimit (-1.0f, 1.0f, y[(size_t) k][(size_t) (ab + i)] * gr); if (i == 0) pf.startNewSubPath (x, yy); else pf.lineTo (x, yy); } g.setColour (k == 0 ? C::value : C::accent); g.strokePath (pf, juce::PathStrokeType (1.6f)); } else { g.setColour ((k == 0 ? C::value : C::accent).withAlpha (0.8f)); for (int x = 0; x < w; ++x) { float lo = 9, hi = -9; for (int i = (int) ((double) x / w * l); i <= (int) ((double) (x + 1) / w * l) && i < l; ++i) { lo = juce::jmin (lo, y[(size_t) k][(size_t) (ab + i)]); hi = juce::jmax (hi, y[(size_t) k][(size_t) (ab + i)]); } const float y1 = r.getCentreY() - r.getHeight() / 2 * juce::jmin (1.0f, hi * gr), y2 = r.getCentreY() - r.getHeight() / 2 * juce::jmax (-1.0f, lo * gr); g.fillRect (r.getX() + (float) x, y1, 1.0f, juce::jmax (1.0f, y2 - y1)); } } }
        text (g, art() < 2 ? db (laenge() * 1000, 1) + " ms" : juce::String(), r.removeFromBottom (14), 10.5f, C::muted, 0, juce::Justification::centredRight);
    }
    float stehend = 0;
};
struct Wellen : Anzeige
{
    Wellen (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Wellenform", "Die Farbe zeigt, was gerade klingt: Violett Bass, Türkis Mitten, Hell Höhen.\nLäuft: die letzten Sekunden. Song: alles.") { wahl ("wfWas", { U8 ("Läuft"), "Song" }, "Laufend oder der ganze Song"); wahl ("wfSek", { "5 s", "10 s", "20 s" }, U8 ("Länge").toRawUTF8(), 1); } void legeAus (juce::Rectangle<int>) override { legeKnoepfe(); }
    void male (G& g, R r) override
    {
        if (b.wellen.empty()) { leer (g, r, U8 ("Noch nichts gespielt")); return; } const bool song = z ("wfWas", 0) > 0.5; static const int se[] = { 5, 10, 20 }; const double l = song ? (double) b.wellen.size() / 100 : se[juce::jlimit (0, 2, (int) z ("wfSek", 1))], ab = song ? 0 : juce::jmax (0.0, juce::jmin (b.sek, (double) b.wellen.size() / 100) - l); const int w = (int) r.getWidth();
        for (int x = 0; x < w; ++x) { const auto a = (std::int64_t) ((ab + l * x / w) * 100), e = juce::jmax (a + 1, (std::int64_t) ((ab + l * (x + 1) / w) * 100)); int lo = 0, hi = 0; double f[3] {}; for (auto i = a; i < e && i < (std::int64_t) b.wellen.size(); ++i) { const auto& q = b.wellen[(size_t) i]; if (! q.da) continue; lo = juce::jmin (lo, (int) q.tief); hi = juce::jmax (hi, (int) q.hoch); for (int k = 0; k < 3; ++k) f[k] += enDb (bandDb (q.farbe[k])); } const double s = f[0] + f[1] * 3 + f[2] * 12 + 1e-15; g.setColour (juce::Colour::fromFloatRGBA ((float) ((f[0] * 0.70 + f[1] * 3 * 0.30 + f[2] * 12) / s), (float) ((f[0] * 0.42 + f[1] * 3 * 0.80 + f[2] * 12) / s), (float) ((f[0] * 0.92 + f[1] * 3 * 0.76 + f[2] * 12 * 0.94) / s), 1)); const float y1 = r.getCentreY() - r.getHeight() / 2 * (float) hi / 32767, y2 = r.getCentreY() - r.getHeight() / 2 * (float) lo / 32767; g.fillRect (r.getX() + (float) x, y1, 1.0f, juce::jmax (1.0f, y2 - y1)); }
        if (song) { g.setColour (C::text); g.fillRect (r.getX() + r.getWidth() * (float) juce::jmin (1.0, b.sek / l), r.getY(), 1.5f, r.getHeight()); }
        g.setColour (C::warn); for (auto& f : b.ereignisse) if (f.art != Fehler::spitze && f.t >= ab && f.t < ab + l) g.fillRect (r.getX() + r.getWidth() * (float) ((f.t - ab) / l), r.getY(), 1.0f, 7.0f);
    }
};
struct Dynamik : Anzeige
{
    Dynamik (MessProzessor& pr, Blick& bl) : Anzeige (pr, bl, "Dynamik", "PSR: Abstand von Spitze und Lautheit in den letzten 3 s. Unter 8 dB ist dicht, unter 6 dB sehr dicht.\nPLR: dasselbe für den ganzen Song. DR: nach dem Verfahren von DR14 gerechnet.\nPunch: wie weit die lauten Momente in jedem Bereich über dem Durchschnitt liegen.") {} int stand = -1; std::array<float, 6> pu {}, zi {};
    void male (G& g, R r) override
    {
        const auto& w = b.song; auto o = r.removeFromTop (juce::jmin (58.0f, r.getHeight() * 0.4f)); const juce::String n[] = { "PSR jetzt", "PSR min.", "PLR", "DR", "Crest", "LRA" }; const double v[] = { b.psr, w.psrMin, w.plr, w.dr, w.crest, w.lra }; for (int i = 0; i < 6; ++i) { R q (o.getX() + o.getWidth() * (float) i / 6, o.getY(), o.getWidth() / 6, o.getHeight()); auto c = q.withSizeKeepingCentre (q.getWidth(), 42); const auto f = i < 2 && v[i] > 0 ? (v[i] < 6 ? C::warn : v[i] < 8 ? C::amber : C::value) : C::text; text (g, v[i] > 0 ? db (v[i], i == 3 ? 0 : 1) : U8 ("–"), c.removeFromTop (25), 19, f, 1); text (g, n[i], c, 11, C::muted); }
        if (stand != b.nummer) { stand = b.nummer; punch(); } if (r.getHeight() < 96) return; text (g, "PUNCH PRO BEREICH", r.removeFromTop (18), 10.5f, C::muted, 1); static const char* na[] = { "Tiefbass", "Bass", "Tiefe Mitten", "Mitten", U8a, "Höhen" }; const float h = juce::jmin (24.0f, r.getHeight() / 6); for (int i = 0; i < 6; ++i) { auto q = r.removeFromTop (h); text (g, U8 (na[i]), q.removeFromLeft (84), 11.5f, C::text); auto t = q.removeFromRight (46); auto s = q.reduced (0, h * 0.28f); g.setColour (C::window); g.fillRoundedRectangle (s, 3); g.setColour (C::accent); g.fillRoundedRectangle (s.withWidth (s.getWidth() * juce::jlimit (0.0f, 1.0f, pu[(size_t) i] / 15)), 3); text (g, db (pu[(size_t) i]) + " dB", t, 11.5f, C::value, 0, juce::Justification::centredRight); }
    }
    static constexpr const char* U8a = "Präsenz";
    void punch() { static const double gr[] = { 20, 60, 150, 400, 2000, 6000, 16000 }; for (int k = 0; k < 6; ++k) { std::vector<float> l; const int a = (int) (hzSpalte (gr[k]) / proBand), e = (int) (hzSpalte (gr[k + 1]) / proBand); double s = 0; for (size_t i = 0; i < b.karte.size(); ++i) { if (! b.karte[i].da || b.songM[i] < b.song.i - 15) continue; double q = 0; for (int j = a; j < e; ++j) q += enDb (bandDb (b.karte[i].band[(size_t) j])); s += q; l.push_back ((float) q); } if (l.size() < 20) { pu[(size_t) k] = 0; continue; } std::nth_element (l.begin(), l.begin() + (std::ptrdiff_t) (l.size() * 95 / 100), l.end()); pu[(size_t) k] = (float) juce::jmax (0.0, dbE (l[l.size() * 95 / 100]) - dbE (s / (double) l.size())); } }
};
}
void anzeigenTeil1 (std::vector<AnzeigenArt>& l)
{
    l.insert (l.end(), { { "zahlen", "Lautheit", "Lautheit", mache<Zahlen> }, { "pegel", "Pegel", "Lautheit", mache<Pegel_> }, { "verlauf", "Lautheit über den Song", "Lautheit", mache<Verlauf> }, { "histo", "Verteilung", "Lautheit", mache<Histo> }, { "streaming", "Streaming", "Lautheit", mache<Streaming> }, { "teile", "Songteile", "Lautheit", mache<Teile> },
        { "spektrum", "Spektrum", "Frequenzen", mache<Spektrum_> }, { "terzen", "Terzbänder", "Frequenzen", mache<Terzen> }, { "spektrogramm", "Spektrogramm", "Frequenzen", mache<Spektrogramm> }, { "gonio", "Stereobild", "Stereo", mache<Gonio> }, { "phase", "Phase und Mono", "Stereo", mache<Phase> }, { "raum", "Raumbild", "Stereo", mache<Raum> }, { "breite", "Breite pro Frequenz", "Stereo", mache<Breite> },
        { "oszi", "Oszilloskop", "Zeit", mache<Oszi> }, { "wellen", "Wellenform", "Zeit", mache<Wellen> }, { "dynamik", "Dynamik", "Zeit", mache<Dynamik> } });
}
const std::vector<AnzeigenArt>& anzeigenArten() { static const std::vector<AnzeigenArt> l = [] { std::vector<AnzeigenArt> x; anzeigenTeil1 (x); anzeigenTeil2 (x); return x; }(); return l; }
std::unique_ptr<Anzeige> baueAnzeige (const juce::String& id, MessProzessor& p, Blick& b) { for (auto& a : anzeigenArten()) if (id == a.id) { auto x = a.baue (p, b); x->id = id; return x; } return {}; }
