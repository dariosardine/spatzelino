#include "DynBedienfeld.h"
using namespace Dyn;
using juce::Justification;
namespace Dynamik
{
namespace C = Look::C;
namespace
{
juce::String zahl (double v, int st = 1) { const auto t = st == 0 ? juce::String (juce::roundToInt (std::abs (v))) : juce::String (std::abs (v), st); return (v < 0 && t.getDoubleValue() > 0 ? u ("−") : juce::String()) + t.replaceCharacter ('.', ','); }
juce::String zeit (double s) { return juce::String ((int) s / 60) + ":" + juce::String ((int) s % 60).paddedLeft ('0', 2); }
const Skala fensterSkala { "Erlaubt", Skala::linear, 0, 24, 0, 1, "dB", nullptr, "So viel darf die Spur im Mix schwanken. 0 nimmt den Wert aus Level oder den üblichen für dieses Instrument." };
const Skala zielSkala { "im Schnitt", Skala::linear, 0.5, 12, 3, 1, "dB", nullptr, "So viel soll das offene Modul im Schnitt wegnehmen. „Threshold finden“ rechnet den passenden Threshold aus." };
const std::string& artTexte() { static const std::string t = [] { std::string s = "wie in Level"; for (auto& k : klangarten()) s += std::string ("|") + k.name; return s; }(); return t; }
const Skala& artSkala() { static const Skala s { "Instrument", Skala::wahl, 0, 1, 0, 0, "", artTexte().c_str(), "Davon hängen Startwerte und erlaubte Schwankung ab." }; return s; }
const char* betriebSatz[] { "Live: reagiert wie jeder Kompressor. Die Karte dient nur der Vorschau.", "Gelernt: alles wie eingestellt, aber jeder Anschlag ist vorher bekannt. Ohne Latenz.", "Beste Kurve: gleicht mit der kleinsten Bewegung aus. Für Sauberes, nicht für Charakter.", "Gemischt: Zeitpunkte aus der Karte, Pegel live. Für Instrumente, die nie zweimal gleich spielen." };
}
Lernseite::Lernseite (Prozessor& pr) : p (pr), betrieb (pr), weich (pr), art (pr), fenster (pr), budget (pr), zielFeld (pr)
{
    for (auto* f : { &betrieb, &weich, &art, &fenster, &budget, &zielFeld }) addAndMakeVisible (f); betrieb.bindeGlobal (gBetrieb); weich.bindeGlobal (gWeichheit); budget.bindeGlobal (gBudget); budget.live = [this] { return p.g (gBudget) > 0 ? juce::String() : juce::String ("(10)"); }; auto* q = &p;
    art.binde ({ &artSkala(), [q] { return q->klangart.load() + 1.0; }, [q] (double v) { q->klangart = (int) v - 1; }, -1, -1, -1, "Instrument" });
    fenster.binde ({ &fensterSkala, [q] { return q->eigenesFenster.load(); }, [q] (double v) { q->eigenesFenster = v; }, -1, -1, -1, "Erlaubt" }); fenster.live = [q] { bool l = false; const double f = q->fensterJetzt (l); return q->eigenesFenster.load() > 0 ? juce::String() : "(" + zahl (f, 1) + (l ? " aus Level)" : ")"); };
    zielFeld.binde ({ &zielSkala, [this] { return ziel; }, [this] (double v) { ziel = v; }, -1, -1, -1, "im Schnitt" });
    const auto knopf = [this] (juce::TextButton& b, const char* t, const char* h, std::function<void()> f) { addAndMakeVisible (b); b.setButtonText (u (t)); b.setTooltip (u (h)); b.setWantsKeyboardFocus (false); b.setMouseClickGrabsKeyboardFocus (false); b.onClick = std::move (f); };
    knopf (suche, "Vorschlag machen", "Rechnet aus, wie wenig Kompression reicht, prüft sich selbst und erklärt jeden Schritt. Ändert noch nichts.", [this] { p.lern->frageVorschlag (p.klangartJetzt()); });
    knopf (nehmen, "Übernehmen", "Ersetzt die Module durch die angehakten Stufen. Rückgängig geht oben mit dem Pfeil.", [this] { nimmVorschlag(); }); knopf (verwerfen, "Verwerfen", "", [this] { p.lern->verwirfVorschlag(); });
    knopf (zielKnopf, "Threshold finden", "Stellt den Threshold des offenen Moduls so, dass es im Schnitt genau so viel wegnimmt.", [this] { if (const int m = offenesModul ? offenesModul() : -1; m >= 0 && p.art (m) == artKompressor && p.f (m, rRatio) > 0) p.lern->frageSchwelle (m, ziel); });
    knopf (vergessen, "Karte löschen", "Vergisst alles Gelernte. Danach den Song einmal abspielen oder exportieren.", [this] { p.lern->vergiss(); });
}
void Lernseite::resized()
{
    betrieb.setBounds (14, 40, 150, 62); weich.setBounds (166, 32, 88, 76); art.setBounds (256, 40, 170, 62); fenster.setBounds (430, 32, 100, 76); budget.setBounds (532, 32, 90, 76); zielFeld.setBounds (636, 32, 86, 76); zielKnopf.setBounds (726, 48, 132, 28); vergessen.setBounds (getWidth() - 128, 48, 114, 28);
    suche.setBounds (14, 296, 150, 28); nehmen.setBounds (172, 296, 110, 28); verwerfen.setBounds (288, 296, 100, 28);
}
void Lernseite::takt()
{
    const auto v = p.lern->vorschlag(); if (v != vor) { vor = v; an.assign (v ? v->zeilen.size() : 0, true); rolle = 0; repaint(); }
    nehmen.setVisible (vor && ! vor->zeilen.empty()); verwerfen.setVisible (vor != nullptr); suche.setEnabled (p.lern->hatKarte() && ! p.lern->sucht()); suche.setButtonText (p.lern->sucht() ? u ("Rechnet ...") : u ("Vorschlag machen")); const int m = offenesModul ? offenesModul() : -1; zielKnopf.setEnabled (p.lern->hatKarte() && ! p.lern->sucht() && m >= 0 && p.art (m) == artKompressor && p.f (m, rRatio) > 0); weich.setVisible ((int) p.g (gBetrieb) == bBeste); vergessen.setEnabled (p.lern->hatKarte());
    for (auto* f : { &betrieb, &weich, &art, &fenster, &budget, &zielFeld }) f->pruefe();
    juce::String z; z << p.lern->nummer() << (int) p.lern->arbeitet() << (int) p.karteStimmt.load() << (int) p.laeuft.load() << (int) p.g (gBetrieb) << (p.laeuft.load() ? juce::String (p.lern->schreiber.letzteMs() / 250) : juce::String()) << (int) p.gewollteWarnungen.size() << m; if (z != zuletzt) { zuletzt = z; repaint(); }
}
void Lernseite::nimmVorschlag()
{
    if (! vor) return; p.merkeStand(); auto s = Prozessor::start(); const auto j = p.jetzt(); for (int i = 0; i < ersterModul; ++i) s.n[(size_t) i] = j.n[(size_t) i]; int nr = 0; s.n[(size_t) modulRegler (0, rArt)] = (float) festeSkala (artKompressor, rArt).norm (artLeer);
    for (size_t i = 0; i < vor->zeilen.size(); ++i)
    {
        if (i < an.size() && ! an[i]) continue; const auto& w = vor->zeilen[i].werte; for (int k = 0; k < festeJeModul; ++k) if (festBenutzt (artKompressor, k)) s.n[(size_t) modulRegler (nr, k)] = (float) festeSkala (artKompressor, k).norm (w.f[(size_t) k]); for (int k = 0; k < zEnde; ++k) s.z[(size_t) nr][(size_t) k] = w.z[(size_t) k]; ++nr;
    }
    if (nr == 0) return; p.lade (s, false); p.merkeStand(); p.lern->verwirfVorschlag(); if (uebernommen) uebernommen();
}
void Lernseite::maleSong (juce::Graphics& g, Rechteck r)
{
    g.setColour (juce::Colour (0xff0f1116)); g.fillRoundedRectangle (r, 10); auto f = r.reduced (12, 8); f.removeFromRight (40); const auto e = p.lern->stand(); g.setFont (Look::font (13)); g.setColour (C::muted);
    if (! e || ! e->karte || e->karte->ms < 500)
    {
        const int ms = p.lern->schreiber.letzteMs(); g.drawFittedText (p.laeuft.load() && ms > 0 ? u ("Hört zu ... ") + zeit (ms * 0.001) + u ("\nNach dem Stopp erscheint hier dein Song.") : u ("Noch nichts gelernt. Spiele den Song einmal ab oder exportiere ihn einmal.\nDanach siehst du hier die Regelung des ganzen Songs, bevor du ihn abspielst."), f.toNearestInt(), Justification::centred, 3); return;
    }
    const auto& k = *e->karte; const int w = juce::jmax (10, (int) f.getWidth()); const bool da = e->vorschau && e->vorschau->ms == k.ms && ! e->vorschau->gr.empty();
    if (bildNr != p.lern->nummer() || (int) bildE.size() != w)
    {
        bildNr = p.lern->nummer(); bildE.assign ((size_t) w, -200.0f); bildG.assign ((size_t) w, 0.0f);
        for (int x = 0; x < w; ++x) { const int a = (int) ((std::int64_t) x * k.ms / w), b = std::max (a + 1, (int) ((std::int64_t) (x + 1) * k.ms / w)); for (int i = a; i < b; ++i) if (k.gehoert (i)) { bildE[(size_t) x] = std::max (bildE[(size_t) x], (float) k.hoechste (i)); if (da) bildG[(size_t) x] = std::min (bildG[(size_t) x], e->vorschau->gr[(size_t) i]); } }
    }
    auto welle = f.removeFromTop (f.getHeight() * 0.42f); f.removeFromTop (6); float tief = 3; for (float v : bildG) tief = std::max (tief, -v); const auto x0 = f.getX();
    g.setColour (juce::Colour (0xff3a4056)); for (int x = 0; x < w; ++x) { const float h = welle.getHeight() * juce::jlimit (0.0f, 1.0f, 1 + bildE[(size_t) x] / 60); if (h > 0) g.fillRect (x0 + (float) x, welle.getBottom() - h, 1.0f, h); }
    g.setColour (C::accent.withAlpha (0.65f)); for (int x = 0; x < w; ++x) if (const float h = f.getHeight() * -bildG[(size_t) x] / tief; h > 0.3f) g.fillRect (x0 + (float) x, f.getY(), 1.0f, h);
    g.setFont (Look::font (10.5f)); g.setColour (C::muted); g.drawText ("0 dB", Rechteck (f.getRight() + 5, f.getY() - 6, 40, 14), Justification::left); g.drawText (zahl (-tief, 0), Rechteck (f.getRight() + 5, f.getBottom() - 10, 40, 14), Justification::left);
    static const char* tn[] = { "Teil", "Intro", "Strophe", "Pre-Chorus", "Refrain", "Bridge", "Solo", "Outro" }; for (auto& t : k.teile) { const float x = x0 + (float) (t.first * 1000 / k.ms) * (float) w; g.setColour (C::line.brighter (0.3f)); g.drawVerticalLine ((int) x, welle.getY(), f.getBottom()); g.setColour (C::muted); g.drawText (tn[juce::jlimit (0, 7, t.second)], Rechteck (x + 3, welle.getY() - 2, 80, 12), Justification::left); }
    if (da) { int nr = 0; g.setFont (Look::font (10.5f, 1)); for (auto& s : e->urteil.staerkste) { const float x = x0 + (float) (s.sek * 1000 / k.ms) * (float) w, y = f.getY() + f.getHeight() * (float) (-s.db / tief); g.setColour (C::text); g.fillEllipse (Rechteck (5, 5).withCentre ({ x, y })); if (++nr <= 5) g.drawText (zeit (s.sek) + u ("  ") + zahl (s.db, 1), Rechteck (juce::jlimit (x0, f.getRight() - 70, x - 35), juce::jmin (y + 2, f.getBottom() - 12), 70, 13), Justification::centred); orte.push_back ({ Rechteck (14, 14).withCentre ({ x, y }), 9, nr, u ("Einer der zehn stärksten Eingriffe: ") + zahl (s.db, 1) + " dB bei " + zeit (s.sek) }); } }
    if (const float x = x0 + (float) (p.sekunde.load() * 1000 / k.ms) * (float) w; x <= f.getRight() && x >= x0) { g.setColour (juce::Colours::white); g.drawVerticalLine ((int) x, welle.getY(), f.getBottom()); }
}
void Lernseite::paint (juce::Graphics& g)
{
    orte.clear(); Look::card (g, getLocalBounds().toFloat()); const auto e = p.lern->stand(); const bool karte = e && e->karte && e->karte->ms > 500; const int betriebJetzt = juce::jlimit (0, 3, (int) p.g (gBetrieb));
    // what is known, in one line
    juce::String t; juce::Colour c = C::muted;
    if (! karte) t = p.laeuft.load() ? u ("Hört gerade zu.") : u ("Die Karte ist leer.");
    else
    {
        t << zeit (e->karte->ms * 0.001) << " gelernt, " << juce::roundToInt (e->karte->anteil() * 100) << u (" % gehört. "); if (e->karte->ausLevel) t << u ("Pausen, Atmer und Songteile kommen aus Level. ");
        if (e->versatzMs != 0) t << u ("Versatz von ") << e->versatzMs << u (" ms ausgeglichen. "); if (e->unterschied > 1.5 && betriebJetzt != bGemischt) { t << u ("Diese Spur spielt jedes Mal anders (") << zahl (e->unterschied, 1) << u (" dB). Nimm „Gemischt“ oder rendere sie in Cubase. "); c = C::amber; }
        if (p.laeuft.load() && ! p.karteStimmt.load()) { t << u ("Was gerade ankommt, passt nicht zur Karte. Die Live-Erkennung hat übernommen, nach dem Stopp ist die Stelle neu gelernt."); c = C::amber; } else t << u (betriebSatz[betriebJetzt]);
    }
    if (karte && e->vorschau && e->vorschau->ungefaehr) t << u (" Die Vorschau ist ungefähr, weil das Steuersignal gefiltert oder fremd ist oder Spitzen misst.");
    if (p.lern->arbeitet()) t << u ("  Rechnet ..."); g.setFont (Look::font (13)); g.setColour (c); g.drawFittedText (t, 18, 10, getWidth() - 36, 22, Justification::centredLeft, 1, 0.8f);
    maleSong (g, Rechteck (14, 114, (float) getWidth() - 28, 172));
    // left: the suggestion
    const int links = 528, oben = 332, unten = getHeight() - 58; const auto grau = juce::Colour (0xffc3c7d4);
    {
        juce::Graphics::ScopedSaveState z (g); g.reduceClipRegion (14, oben, links - 20, unten - oben); int y = oben - (int) rolle; g.setFont (Look::font (13)); g.setColour (grau);
        if (! vor) g.drawFittedText (karte ? u ("„Vorschlag machen“ rechnet aus, wie wenig Kompression hier reicht. „Nichts nötig“ ist auch ein Ergebnis.") : u ("Dafür muss der Song erst gelernt sein."), 18, y, links - 30, 40, Justification::topLeft, 2);
        else
        {
            juce::AttributedString s; s.append (u (vor->kopf), Look::font (13), grau); s.setLineSpacing (2); juce::TextLayout l; l.createLayout (s, (float) links - 34); l.draw (g, Rechteck (18, (float) y, (float) links - 34, l.getHeight() + 2)); y += (int) l.getHeight() + 10;
            for (size_t i = 0; i < vor->zeilen.size(); ++i)
            {
                const auto& q = vor->zeilen[i]; const bool ja = i < an.size() && an[i]; juce::AttributedString s2; s2.append (u (q.grund), Look::font (12.5f), C::muted); juce::TextLayout l2; l2.createLayout (s2, (float) links - 66); const auto r = Rechteck (14, (float) y, (float) links - 22, 46 + l2.getHeight()); g.setColour (C::cardHi); g.fillRoundedRectangle (r, 9); g.setColour (ja ? C::value : C::line.brighter (0.3f)); g.drawRoundedRectangle (Rechteck (24, (float) y + 11, 16, 16), 4, 1.5f); if (ja) g.fillRoundedRectangle (Rechteck (28, (float) y + 15, 8, 8), 2); orte.push_back ({ r, 1, (int) i, u ("Klick nimmt diese Stufe heraus oder wieder hinein.") });
                g.setFont (Look::font (13.5f, 1)); g.setColour (C::text); g.drawText (u (q.titel) + ": " + u (festeSkala (1, rVerhalten).wahltext ((int) q.werte.f[rVerhalten])), 50, y + 6, links - 70, 18, Justification::left);
                juce::String w; for (int k : { (int) rThreshold, (int) rRatio, (int) rAttack, (int) rRelease, (int) rHold, (int) rLow, (int) rStaerke, (int) rMakeup }) { const double v = q.werte.f[(size_t) k]; if ((k == rHold || k == rLow) && v <= 0) continue; if (k == rStaerke && v >= 100) continue; w << (w.isEmpty() ? "" : "   ") << (k == rRatio ? "" : juce::String (u (festeSkala (1, k).name)) + " ") << u (festeSkala (1, k).text (v)); } g.setFont (Look::font (12.5f)); g.setColour (C::value); g.drawFittedText (w, 50, y + 24, links - 70, 17, Justification::left, 1, 0.75f); l2.draw (g, Rechteck (50, (float) y + 42, (float) links - 66, l2.getHeight() + 2)); y += (int) r.getHeight() + 8;
            }
        }
    }
    // right: warnings
    const int rx = links + 10, rw = getWidth() - rx - 14; int y = 296; g.setColour (C::text); g.setFont (Look::font (14, 1)); const bool da = karte && e->vorschau != nullptr; std::vector<const Warnung*> w; if (da) for (auto& q : e->urteil.warnungen) if (! p.gewollteWarnungen.contains (q.nr)) w.push_back (&q); const bool regelt = da && e->urteil.summe > 0.05;
    g.drawText (w.empty() ? juce::String ("Warnungen") : juce::String ((int) w.size()) + (w.size() == 1 ? " Warnung" : " Warnungen"), rx + 4, y, 200, 26, Justification::centredLeft); if (! p.gewollteWarnungen.empty()) { const auto r = Rechteck ((float) (rx + rw - 210), (float) y, 206, 26); g.setFont (Look::font (12)); g.setColour (C::muted); g.drawText (juce::String ((int) p.gewollteWarnungen.size()) + u (" als gewollt markiert, zurückholen"), r, Justification::centredRight); orte.push_back ({ r, 4, 0, u ("Zeigt alle Warnungen wieder.") }); } y += 32;
    if (w.empty()) { g.setFont (Look::font (13)); g.setColour (C::muted); g.drawFittedText (! da ? u ("Sie erscheinen, sobald der Song gelernt ist und ein Modul regelt.") : regelt ? u ("Nichts Auffälliges.") : u ("Kein Modul greift ein, also gibt es nichts zu bemängeln."), rx + 4, y, rw - 8, 40, Justification::topLeft, 2); }
    for (size_t i = 0; i < w.size(); ++i)
    {
        const auto& q = *w[i]; const auto r = Rechteck ((float) rx, (float) y, (float) rw, 46); if (r.getBottom() > (float) unten + 2) { g.setFont (Look::font (12)); g.setColour (C::muted); g.drawText ("und " + juce::String ((int) (w.size() - i)) + " weitere", rx + 4, y, 200, 18, Justification::left); break; }
        g.setColour (C::cardHi); g.fillRoundedRectangle (r, 9); g.setColour (C::amber); g.fillRoundedRectangle (r.withWidth (3).reduced (0, 9), 1.5f); g.setColour (grau); g.setFont (Look::font (12.5f)); const bool knopf = q.wert >= 0 && ! q.knopf.empty(); g.drawFittedText (u (q.text) + (q.sek >= 0 ? " (" + zeit (q.sek) + ")" : juce::String()), r.withTrimmedLeft (14).withTrimmedRight (knopf ? 226.0f : 76.0f).toNearestInt(), Justification::centredLeft, 2, 0.8f);
        const auto taste = [&] (Rechteck k, const juce::String& text, juce::Colour f, int was, const juce::String& hilfe) { g.setColour (C::control); g.fillRoundedRectangle (k, 7); g.setColour (f); g.setFont (Look::font (12, 1)); g.drawFittedText (text, k.reduced (5, 0).toNearestInt(), Justification::centred, 1, 0.7f); orte.push_back ({ k, was, (int) (w[i] - e->urteil.warnungen.data()), hilfe }); };
        if (knopf) taste (Rechteck (r.getRight() - 220, r.getY() + 9, 146, 28), u (q.knopf), C::value, 2, u ("Stellt genau diesen Wert ein. Rückgängig geht oben.")); taste (Rechteck (r.getRight() - 70, r.getY() + 9, 62, 28), "Gewollt", C::muted, 3, u ("Das soll so sein. Diese Warnung kommt in dieser Spur nicht mehr.")); y += 52;
    }
    // values before and after
    if (karte)
    {
        const auto& v = e->urteil; struct W { const char* n; double a, b; const char* e; const char* h; }; const auto vorher = da ? v.vor : messe (*e->karte, *e->analyse, nullptr, nullptr); const auto nachher = da ? v.nach : vorher;
        const W l[] { { "Schwankung", e->analyse->schwankung, da ? v.schwankungNach : e->analyse->schwankung, "dB", "Unterschied zwischen lauten und leisen Stellen, 10 gegen 90 %." }, { "Punch", vorher.punch, nachher.punch, "dB", "Spitze eines Anschlags gegen den Pegel 50 bis 150 ms danach." }, { "Crest", vorher.crest, nachher.crest, "dB", "Höchste Spitze gegen den Durchschnitt." }, { "PSR", vorher.psr, nachher.psr, "dB", "Höchste Spitze gegen die lautesten drei Sekunden. Unter 8 klingt es meist zerdrückt." }, { "LRA", vorher.lra, nachher.lra, "LU", "Lautheitsumfang des ganzen Songs." }, { "Lautheit", vorher.laut, nachher.laut, "LUFS", "Vorher und nachher sollten hier fast gleich sein." } };
        const float bw = ((float) getWidth() - 28) / 6; float x = 14; g.setColour (C::line); g.fillRect (14, getHeight() - 54, getWidth() - 28, 1);
        for (auto& q : l) { const auto r = Rechteck (x, (float) getHeight() - 50, bw, 42); g.setFont (Look::font (12)); g.setColour (C::muted); g.drawText (u (q.n), r.withHeight (17).translated (4, 0), Justification::left); const bool gut = q.a > -150 && (juce::String (q.n) != "Punch" || q.a > 0.01); g.setFont (Look::font (14, 1)); g.setColour (C::text); g.drawText (gut ? (std::abs (q.a - q.b) < 0.05 ? zahl (q.b, 1) : zahl (q.a, 1) + u (" → ") + zahl (q.b, 1)) + " " + q.e : u ("–"), r.withTrimmedTop (17).translated (4, 0), Justification::left); orte.push_back ({ r, 9, 0, u (q.h) }); x += bw; }
    }
}
void Lernseite::mouseDown (const juce::MouseEvent& m)
{
    for (auto i = orte.rbegin(); i != orte.rend(); ++i)
    {
        if (! i->r.contains (m.position)) continue; const auto o = *i;
        if (o.was == 1) { if ((size_t) o.nr < an.size()) an[(size_t) o.nr] = ! an[(size_t) o.nr]; }
        else if (o.was == 2 || o.was == 3) { const auto e = p.lern->stand(); if (! e || (size_t) o.nr >= e->urteil.warnungen.size()) return; const auto q = e->urteil.warnungen[(size_t) o.nr]; if (o.was == 3) p.gewollteWarnungen.insert (q.nr); else { p.merkeStand(); if (q.nr == 7) { int da = -1; for (int m : p.reihe()) if (p.art (m) == artStimme) da = m; if (da >= 0) { p.setzeRegler (modulRegler (da, sAtmer), 1); p.setzeRegler (modulRegler (da, rAn), 1); } else if (const int n = p.neuesModul (artStimme); n >= 0) p.verschiebe (n, 0); } else if (q.modul < 0) return; else if (q.wert >= 1000) p.setzeZ (q.modul, q.wert - 1000, q.vorschlag); else p.setzeRegler (modulRegler (q.modul, q.wert), q.vorschlag); p.merkeStand(); } }
        else if (o.was == 4) p.gewollteWarnungen.clear(); else return; repaint(); return;
    }
}
void Lernseite::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) { if (e.x < 528 && e.y > 330) { rolle = juce::jlimit (0.0f, 260.0f, rolle - w.deltaY * 200); repaint(); } }
juce::String Lernseite::getTooltip() { const auto m = getMouseXYRelative().toFloat(); for (auto i = orte.rbegin(); i != orte.rend(); ++i) if (i->r.contains (m)) return i->hilfe; return {}; }
}
