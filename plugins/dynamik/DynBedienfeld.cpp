#include "DynBedienfeld.h"
using namespace Dyn;
using juce::Justification;
namespace Dynamik
{
namespace C = Look::C;
static juce::String zahl (double v, int stellen) { const auto t = juce::String (std::abs (v), stellen); return (v < 0 && t.getDoubleValue() > 0 ? u ("−") : juce::String()) + t.replaceCharacter ('.', ','); }
static juce::String mitZeichen (double v, int stellen) { return (v < 0 ? u ("−") : juce::String ("+")) + zahl (std::abs (v), stellen); }
static const Skala wegSkala[wege] { { "Weg A", Skala::linear, -60, 12, -6, 1, "dB", nullptr, "Pegel des Parallelwegs. −60 dB ist aus." }, { "Weg B", Skala::linear, -60, 12, -6, 1, "dB", nullptr, "Pegel des Parallelwegs. −60 dB ist aus." }, { "Weg C", Skala::linear, -60, 12, -6, 1, "dB", nullptr, "Pegel des Parallelwegs. −60 dB ist aus." }, { "Weg D", Skala::linear, -60, 12, -6, 1, "dB", nullptr, "Pegel des Parallelwegs. −60 dB ist aus." }, { "Weg E", Skala::linear, -60, 12, -6, 1, "dB", nullptr, "Pegel des Parallelwegs. −60 dB ist aus." } };

Bedienfeld::Bedienfeld (Prozessor& pr) : AudioProcessorEditor (pr), p (pr), inhalt (*this), bild (pr), kurve (pr), reihe (pr), liste (pr), lernseite (pr)
{
    p.oeffneBild(); if (! p.pool) p.pool = std::make_unique<juce::ThreadPool> (juce::ThreadPoolOptions().withNumberOfThreads (1)); setLookAndFeel (&Look::shared()); addAndMakeVisible (inhalt); for (auto* c : std::initializer_list<juce::Component*> { &bild, &kurve, &reihe }) inhalt.addAndMakeVisible (c); inhalt.addChildComponent (liste); inhalt.addChildComponent (lernseite);     // no keyboard focus: the keys belong to Cubase
    static const char* rn[] = { "Aufgabe", "Module", "Labor", "Lernen" }; static const char* rh[] = { "Fertige Zusammenstellungen nach Instrument und Ziel.", "Die Kette mit den Hauptreglern.", "Jeder Einzelwert eines Moduls.", "Was das Plugin über deinen Song weiß: Regelung vorab, Vorschlag und Warnungen." };
    for (int i = 0; i < 4; ++i) { knopf (reiter[i], rn[i], rh[i], [this, i] { zeige (i); }); reiterLeiste.addAndMakeVisible (reiter[i]); reiter[i].setRadioGroupId (77, juce::dontSendNotification); }
    inhalt.addAndMakeVisible (reiterLeiste);
    static const char* sn[] = { "Auslöser", "Steuer-EQ", "Kennlinie", "Zeiten", "Stereo", "Ausgang", "Musik" }; for (int i = 0; i < 7; ++i) { knopf (seiten[i], sn[i], "", [this, i] { zeigeLabor (i); }); seiten[i].setRadioGroupId (77, juce::dontSendNotification); }
    knopf (zurueck, "↶", "Rückgängig", [this] { p.zurueck(); }); knopf (vor, "↷", "Wiederholen", [this] { p.vor(); });
    knopf (ab, "A", "Zwei Speicherplätze. Klick wechselt zwischen A und B. Beim ersten Wechsel startet B als Kopie von A.", [this] { p.wechsleAB(); }); knopf (abKopie, "A→B", "Kopiert das, was du gerade hörst, auf den anderen Platz.", [this] { p.kopiereAB(); });
    knopf (mehr, "Mehr", "Fenstergröße, Kompaktansicht, Zurücksetzen", [this] { mehrMenue(); });
    knopf (oeffnen, "Im Labor öffnen", "Übernimmt die Einzelwerte dieses Verhaltens, damit du jeden davon ändern kannst.", [this] { p.oeffneVerhalten (modul); p.merkeStand(); zeige (labor); });
    knopf (makeup, "Makeup messen", "Misst beim Abspielen, wie viel leiser das Modul macht, und stellt das Makeup so, dass es vorher und nachher gleich laut ist. Klick beendet und übernimmt.", [this] { if (p.makeupModul() == modul) { p.beendeMakeup (true); p.merkeStand(); } else { p.beendeMakeup (false); p.starteMakeup (modul); } });
    knopf (bassHilfe, "", "Stellt Hold auf eine halbe Periode des tiefsten Tons. Dann bewegt sich die Regelung nicht mehr innerhalb einer Schwingung.", [this] { p.setzeRegler (modulRegler (modul, rHold), probe.hold); p.merkeStand(); });
    knopf (einsingen, "Einsingen: ohne Latenz", "Schaltet Vorausschau und Oversampling ab, solange er an ist. Die Einstellungen bleiben gespeichert.", [this] { p.einsingen = einsingen.getToggleState(); p.pruefeBau(); }); einsingen.setClickingTogglesState (true);
    knopf (polL, "Polarität links drehen", "", [this] { p.polLinks = polL.getToggleState(); p.geaendert(); p.merkeStand(); }); knopf (polR, "Polarität rechts drehen", "", [this] { p.polRechts = polR.getToggleState(); p.geaendert(); p.merkeStand(); }); polL.setClickingTogglesState (true); polR.setClickingTogglesState (true);
    knopf (songKnopf, "Ganzer Song", "Zeigt die Regelung vom Anfang bis zum Ende und die fünf stärksten Stellen.", [this] { bild.ganzerSong = ! bild.ganzerSong; bild.repaint(); }); knopf (haltKnopf, "Anhalten", "Friert das Bild ein.", [this] { bild.steht = ! bild.steht; });
    hoere (diff, "Differenz", "Du hörst nur, was die ganze Kette verändert. Klick schaltet um, Halten hört kurz hinein. Nie im Export.", Kette::differenz);
    hoere (vergleich, "Vergleich", "Du hörst das Original, genau so laut wie das Ergebnis. Klick schaltet um, Halten hört kurz hinein. Nie im Export.", Kette::original);
    hoere (stSignal, "Steuersignal hören", "Darauf hört dieses Modul.", Kette::steuersignal); hoere (ausloeser, "Auslöser hören", "Nur die Stellen, an denen dieses Modul eingreift.", Kette::ausloeser);
    hoere (ausserhalb, "Außerhalb hören", "Das, worauf dieses Modul nicht hört.", Kette::ausserhalb); hoere (modulDiff, "Differenz Modul", "Nur das, was dieses Modul wegnimmt.", Kette::modulDifferenz);
    knopf (lupe, "Lupe", "Halten verdoppelt die Regelung aller Module. So hörst du, was Attack und Release machen, und stellst sie danach fein ein.", {}); lupe.an = [this] { return p.kette.lupe.load(); }; lupe.halten = [this] (bool an) { p.kette.lupe = an; };
    kurve.bandGewaehlt = [this] { if (kurve.eq) baueFelder(); }; reihe.waehle = [this] (int m) { oeffne (m); }; lernseite.offenesModul = [this] { return modul; }; lernseite.uebernommen = [this] { const auto r = p.reihe(); modul = r.empty() ? -1 : r.front(); reihe.offen = modul; baueFelder(); }; liste.geladen = [this] { const auto r = p.reihe(); modul = r.empty() ? -1 : r.front(); reihe.offen = modul; baueFelder(); };
    tipps.setLookAndFeel (&Look::shared()); p.merkeStand(); p.fensterOffen = true; const auto r = p.reihe(); modul = r.empty() ? -1 : r.front(); reihe.offen = modul;
    setResizable (true, true); if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) breite / hoeheJetzt());
    float m = p.fensterMass.load(); if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) m = juce::jmax (0.5f, juce::jmin (m, 0.9f * (float) d->userArea.getHeight() / (float) hoeheJetzt(), 0.96f * (float) d->userArea.getWidth() / (float) breite));
    setResizeLimits (breite / 2, hoeheJetzt() / 2, breite * 3, hoeheJetzt() * 3); setSize (juce::roundToInt (breite * m), juce::roundToInt ((float) hoeheJetzt() * m));
    zeige (juce::jlimit (0, 3, p.ansicht.load() == 0 ? (int) moduleSeite : p.ansicht.load() - 1)); startTimerHz (30);
}
Bedienfeld::~Bedienfeld() { stopTimer(); ++*probeNr; delete dialog.getComponent(); p.fensterOffen = false; p.kette.setzeHoeren (Kette::normal, 0); p.kette.lupe = false; tipps.setLookAndFeel (nullptr); setLookAndFeel (nullptr); }
int Bedienfeld::hoeheJetzt() const { return p.kompakt.load() ? hoehe - bildHoehe - 10 : hoehe; }
void Bedienfeld::knopf (juce::TextButton& b, const char* t, const char* h, std::function<void()> f) { inhalt.addAndMakeVisible (b); b.setButtonText (u (t)); b.setTooltip (u (h)); b.setWantsKeyboardFocus (false); b.setMouseClickGrabsKeyboardFocus (false); if (f) b.onClick = std::move (f); }
void Bedienfeld::hoere (Knopf& b, const char* t, const char* h, int art)
{
    knopf (b, t, h, {}); b.an = [&b] { return b.getToggleState(); };
    b.halten = [this, art] (bool an) { p.kette.setzeHoeren (an ? (Kette::Hoeren) art : Kette::normal, juce::jmax (0, modul)); };
}
void Bedienfeld::resized()
{
    const float m = (float) getWidth() / (float) breite; inhalt.setSize (breite, hoeheJetzt()); inhalt.setTransform (juce::AffineTransform::scale (m)); if (std::abs (m - p.fensterMass.load()) > 0.012f) p.fensterMass = m; ordne();
}
void Bedienfeld::paint (juce::Graphics& g) { g.fillAll (C::window); }
void Bedienfeld::zeige (int a) { p.ansicht = a + 1; if ((a == aufgabe || a == lernen) && p.kette.hoeren() >= Kette::modulDifferenz) p.kette.setzeHoeren (Kette::normal, 0); if (a == labor && modul < 0) { const auto r = p.reihe(); if (! r.empty()) { modul = r.front(); reihe.offen = modul; } } baueFelder(); }
void Bedienfeld::zeigeLabor (int s) { laborSeite = s; baueFelder(); }
void Bedienfeld::oeffne (int m) { modul = m; reihe.offen = m; if (const int h = p.kette.hoeren(); h >= Kette::modulDifferenz) p.kette.setzeHoeren (m < 0 ? Kette::normal : (Kette::Hoeren) h, juce::jmax (0, m)); baueFelder(); }     // a listening aid follows the open module
Feld& Bedienfeld::feld (int i) { while (felder.size() <= i) { auto* f = felder.add (new Feld (p)); inhalt.addAndMakeVisible (f); } return *felder[i]; }

void Bedienfeld::baueFelder()
{
    const int a = p.ansicht.load() - 1; benutzt = 0; titel.clear(); const bool ganz = modul < 0; kurve.modul = juce::jmax (0, modul); kurve.eq = a == labor && ! ganz && laborSeite == 1;
    const int oben = p.kompakt.load() ? 374 - bildHoehe - 10 : 374; const auto fest = [&] (int k, int x, int y, int w = 96, int h = 76) -> Feld& { auto& f = feld (benutzt++); f.bindeFest (modul, k); f.setBounds (x, oben + y, w, h); return f; };
    const auto extra = [&] (int z, int x, int y, int w = 96, int h = 76) -> Feld&
    {
        auto& f = feld (benutzt++); f.bindeZusatz (modul, z); f.setBounds (x, oben + y, w, h);
        if (gehoertZumVerhalten (z) && (int) p.f (modul, rVerhalten) != vEigen) { auto* q = &p; const int m = modul; f.b.lies = [q, m, z] { auto w1 = q->modulWerte (m); verhaltenEinsetzen ((int) w1.f[rVerhalten], w1); return w1.z[(size_t) z]; }; f.fremdbestimmt = true; f.setTooltip (u (zusatzSkala (z).hilfe) + u ("\nGrau: kommt vom Verhalten. Wer hier dreht, macht daraus ein eigenes.")); }
        return f;
    };
    const auto zeiten = [&] (Feld& att, Feld& rel)
    {
        auto* q = &p; const int m = modul; const auto text = [q, m] (int k, std::atomic<float> Anzeige::* w) { const double soll = q->f (m, k), ist = (q->kette.modulKern[m].anzeige.*w).load(); return ist > 0 && std::abs (ist - soll) > 0.05 * soll + 0.01 ? u ("jetzt ") + u (festeSkala (artKompressor, k).text (ist)) : juce::String(); };
        att.live = [text] { return text (rAttack, &Anzeige::attack); }; rel.live = [text] { return text (rRelease, &Anzeige::release); };
    };
    if (a != aufgabe && a != lernen && ! ganz && p.art (modul) == artStimme)
    {
        fest (sSilben, 300, 40, 120, 90); fest (sBewegung, 430, 40, 120, 90); fest (sPlosive, 620, 40, 120, 90); extra (zPlosivHz, 750, 40, 120, 90); fest (sAtmer, 910, 54, 160, 70); fest (rStaerke, 300, 190, 120, 90); fest (rMakeup, 430, 190, 120, 90);
        titel.push_back ({ "Silben und Töne", Rechteck (306, (float) oben + 16, 240, 18) }); titel.back().first = u ("Silben und Töne"); titel.push_back ({ "Plosive (P und B)", Rechteck (626, (float) oben + 16, 240, 18) }); titel.push_back ({ "Atmer", Rechteck (916, (float) oben + 16, 150, 18) });
    }
    else if (a != aufgabe && a != lernen && ! ganz && p.art (modul) == artFaerbung)
    {
        extra (zFarbe, 300, 30, 170, 60); fest (fDrive, 300, 96, 130, 100); fest (fGerade, 440, 106, 110, 86); fest (fUngerade, 560, 106, 110, 86); fest (fRegelung, 680, 106, 110, 86);
        fest (fEisen, 300, 226, 110, 86); fest (fBass, 420, 226, 110, 86); fest (fHoehen, 540, 226, 110, 86); fest (fSauber, 660, 226, 110, 86); fest (fRauschen, 780, 226, 110, 86);
        extra (zHoerbar, 850, 30, 220, 60); fest (fPunkt, 830, 106, 110, 86); fest (rMix, 950, 106, 110, 86); fest (rMakeup, 950, 226, 110, 86); fest (rWirk, 490, 30, 170, 60);
    }
    else if (a != aufgabe && a != lernen && ganz)
    {
        const auto glob = [&] (int k, int x, int y) -> Feld& { auto& f = feld (benutzt++); f.bindeGlobal (k); f.setBounds (x, oben + y, 100, 80); return f; };
        auto& e = glob (gEin, 270, 20); auto& s = glob (gAus, 380, 20); e.gegenlaeufig = &s; s.gegenlaeufig = &e; e.setTooltip (e.getTooltip() + u ("\nAlt und ziehen: Der Ausgang läuft gegen.")); glob (gStaerke, 490, 20); glob (gMix, 600, 20); glob (gBalance, 710, 20); glob (gVorausschau, 820, 20); glob (gOversampling, 270, 115).setSize (150, 76);
        auto& ex = feld (benutzt++); auto* q = &p; ex.binde ({ &globalSkala (gOversampling), [q] { return (double) q->exportQualitaet.load(); }, [q] (double v) { q->exportQualitaet = (int) v; }, -1, -1, -1, "im Export" }); ex.setTooltip (u ("Eigene Stufe für den Export. „Automatisch“ richtet sich nach der Einstellung links.")); ex.setBounds (430, oben + 115, 150, 76);
        for (int i = 0; i < wege; ++i) { auto& f = feld (benutzt++); f.binde ({ &wegSkala[i], [q, i] { return q->wegPegel (i); }, [q, i] (double v) { q->setzeWegPegel (i, v); }, -1, -1, -1, u (wegSkala[i].name) }); f.setBounds (270 + i * 110, oben + 225, 100, 80); }
        titel.push_back ({ "Parallelwege", Rechteck (276, (float) oben + 203, 300, 18) });
    }
    else if (a == moduleSeite)
    {
        auto& v = fest (rVerhalten, 30, 12, 226, 60); v.b.name = "Verhalten";
        const int x0 = 502, dx = 118; auto& t = fest (rThreshold, x0, 14); fest (rRatio, x0 + dx, 14); fest (rKnee, x0 + 2 * dx, 14); auto& mk = fest (rMakeup, x0 + 3 * dx, 14); fest (rMix, x0 + 4 * dx, 14); t.gegenlaeufig = &mk; t.setTooltip (t.getTooltip() + u ("\nAlt und ziehen: Das Makeup läuft gegen."));
        auto& at = fest (rAttack, x0, 92); auto& re = fest (rRelease, x0 + dx, 92); zeiten (at, re); fest (rHold, x0 + 2 * dx, 92); fest (rStaerke, x0 + 3 * dx, 92); fest (rReichweite, x0 + 4 * dx, 92);
        fest (rLow, x0, 170); fest (rHigh, x0 + dx, 170); fest (rKopplung, x0 + 2 * dx, 170); fest (rHoerpunkt, x0 + 3 * dx, 170); extra (zNeigung, x0 + 4 * dx, 170);
        fest (rErkennung, x0 - 6, 252, 142, 70); fest (rWirk, x0 + 144, 252, 142, 70); extra (zQuelle, x0 + 294, 252, 142, 70); extra (zReleaseNote, x0 + 444, 252, 126, 70);
    }
    else if (a == labor)
    {
        auto& v = fest (rVerhalten, 30, 12, 226, 60); v.b.name = "Verhalten"; const int x0 = 500, dx = 118, y0 = 50, dy = 88; int n = 0;
        const auto ort = [&] (Feld& f) -> Feld& { f.setBounds (x0 + (n % 5) * dx - 5, oben + y0 + (n / 5) * dy, 112, 80); ++n; return f; };
        if (laborSeite == 0) { ort (extra (zQuelle, 0, 0)); ort (extra (zQuelleMix, 0, 0)); ort (extra (zMidiNote, 0, 0)); ort (extra (zRaster, 0, 0)); ort (extra (zImpuls, 0, 0)); ort (fest (rErkennung, 0, 0)); ort (extra (zFenster, 0, 0)); ort (extra (zSpitzenanteil, 0, 0)); ort (fest (rHoerpunkt, 0, 0)); ort (extra (zRauschen, 0, 0)); ort (extra (zZweiWege, 0, 0)); ort (extra (zGewicht, 0, 0)); ort (extra (zRelease2, 0, 0)); }
        else if (laborSeite == 2) { ort (fest (rThreshold, 0, 0)); ort (fest (rRatio, 0, 0)); ort (extra (zRatioEnde, 0, 0)); ort (fest (rKnee, 0, 0)); ort (extra (zKneeForm, 0, 0)); ort (fest (rReichweite, 0, 0)); ort (extra (zAnhebung, 0, 0)); ort (fest (rStaerke, 0, 0)); }
        else if (laborSeite == 3) { auto& at = ort (fest (rAttack, 0, 0)); auto& re = ort (fest (rRelease, 0, 0)); zeiten (at, re); ort (fest (rHold, 0, 0)); ort (extra (zAttackForm, 0, 0)); ort (extra (zReleaseForm, 0, 0)); ort (extra (zReleaseNote, 0, 0)); ort (extra (zTempoGr, 0, 0)); ort (extra (zGlaettung, 0, 0)); ort (extra (zGedaechtnis, 0, 0)); ort (extra (zStufen, 0, 0)); ort (extra (zMaterial, 0, 0)); ort (extra (zAttackMin, 0, 0)); ort (extra (zAttackMax, 0, 0)); ort (extra (zReleaseMin, 0, 0)); ort (extra (zReleaseMax, 0, 0)); }
        else if (laborSeite == 6) { ort (extra (zPause, 0, 0)); ort (extra (zVerzug, 0, 0)); ort (extra (zGleich, 0, 0)); ort (extra (zGleichZeit, 0, 0)); ort (extra (zTonFenster, 0, 0)); ort (extra (zVibrato, 0, 0)); }
        else if (laborSeite == 4) { ort (fest (rWirk, 0, 0)); ort (fest (rKopplung, 0, 0)); ort (extra (zKopplungArt, 0, 0)); ort (extra (zKopplungAnschlag, 0, 0)); ort (extra (zKreuz, 0, 0)); ort (extra (zKopplungLow, 0, 0)); ort (extra (zKopplungHigh, 0, 0)); ort (extra (zMakeupSeite, 0, 0)); }
        else if (laborSeite == 5) { ort (fest (rMakeup, 0, 0)); ort (fest (rMix, 0, 0)); ort (extra (zMischart, 0, 0)); ort (extra (zTrocken, 0, 0)); ort (extra (zWeg, 0, 0)); ort (extra (zTrockenLow, 0, 0)); ort (extra (zTrockenHigh, 0, 0)); }
        else
        {
            const int z = zEq + kurve.band * 6; int x = 268; for (int t : { (int) eTyp, (int) eHz, (int) eDb, (int) eQ, (int) eFlanke, (int) eKanal }) { const bool w = zusatzSkala (z + t).form == Skala::wahl; auto& f = extra (z + t, x, 244, w ? 104 : 80); x += w ? 104 : 80; if (t == eTyp) f.b.name = "Band " + juce::String (kurve.band + 1); }
            for (auto [zz, w] : { std::pair<int, int> { zNeigung, 80 }, { zKurve, 110 }, { zEqAn, 70 } }) { extra (zz, x, 244, w); x += w; }
        }
    }
    for (int i = 0; i < felder.size(); ++i) { felder[i]->setVisible (i < benutzt); if (i < benutzt) felder[i]->pruefe(); }
    ordne(); inhalt.repaint();
}
void Bedienfeld::ordne()
{
    const int a0 = p.ansicht.load() - 1, a = a0 == lernen ? (int) aufgabe : a0; const bool k = p.kompakt.load(), ganz = modul < 0; const int oben = k ? 374 - bildHoehe - 10 : 374;
    reiterLeiste.setBounds (282, 14, 312, 34); for (int i = 0; i < 4; ++i) { reiter[i].setBounds (i * 78, 0, 76, 34); reiter[i].setToggleState (i == a0, juce::dontSendNotification); }
    zurueck.setBounds (606, 15, 34, 32); vor.setBounds (644, 15, 34, 32); ab.setBounds (690, 15, 34, 32); abKopie.setBounds (728, 15, 54, 32); diff.setBounds (806, 15, 92, 32); vergleich.setBounds (904, 15, 98, 32); mehr.setBounds (1018, 15, 82, 32);
    bild.setVisible (a != aufgabe && ! k); bild.setBounds (20, 60, 1080, bildHoehe); songKnopf.setBounds (864, 68, 94, 24); haltKnopf.setBounds (962, 68, 74, 24); songKnopf.setVisible (bild.isVisible()); haltKnopf.setVisible (bild.isVisible()); songKnopf.toFront (false); haltKnopf.toFront (false);
    liste.setVisible (a0 == aufgabe); liste.setBounds (20, 60, 1080, hoeheJetzt() - 60 - 106); lernseite.setVisible (a0 == lernen); lernseite.setBounds (liste.getBounds()); reihe.setBounds (20, a == aufgabe ? hoeheJetzt() - 98 : oben - 68, 1080, 58);
    const bool m = a != aufgabe && ! ganz && p.art (modul) == artKompressor, l = a == labor && m; kurve.setVisible (m); if (kurve.eq) kurve.setBounds (270, oben + 44, 818, 192); else kurve.setBounds (270, oben + (l ? 50 : 16), 214, 214);
    for (int i = 0; i < 7; ++i) { seiten[i].setVisible (l); seiten[i].setBounds (270 + i * 100, oben + 10, 98, 28); seiten[i].setToggleState (i == laborSeite, juce::dontSendNotification); }
    int y = oben + 176; for (auto* b : { static_cast<juce::TextButton*> (&stSignal), static_cast<juce::TextButton*> (&ausloeser), static_cast<juce::TextButton*> (&modulDiff), static_cast<juce::TextButton*> (&ausserhalb) }) b->setVisible (m);
    stSignal.setBounds (36, y, 108, 28); ausserhalb.setBounds (148, y, 108, 28); y += 34; ausloeser.setBounds (36, y, 108, 28); modulDiff.setBounds (148, y, 108, 28); y += 34; lupe.setBounds (36, y, 108, 28); makeup.setBounds (148, y, 108, 28); y += 34; oeffnen.setBounds (36, y, 220, 28); lupe.setVisible (m); makeup.setVisible (m);
    oeffnen.setVisible (m && ! l); bassHilfe.setBounds (270, oben + (l ? 288 : 290), 214, 26);
    einsingen.setVisible (a != aufgabe && ganz); einsingen.setBounds (600, oben + 126, 190, 30); polL.setVisible (a != aufgabe && ganz); polR.setVisible (a != aufgabe && ganz); polL.setBounds (800, oben + 126, 142, 30); polR.setBounds (948, oben + 126, 142, 30);
}
void Bedienfeld::male (juce::Graphics& g)
{
    const int a = p.ansicht.load() - 1; const bool ganz = modul < 0; const int oben = p.kompakt.load() ? 374 - bildHoehe - 10 : 374; const float o = (float) oben;
    g.setFont (Look::font (20, 2)); g.setColour (C::text); g.drawText ("Dynamik", 22, 12, 110, 38, Justification::centredLeft); g.setFont (Look::font (13.5f)); g.setColour (C::muted); g.drawFittedText (p.spurname(), 118, 13, 170, 38, Justification::centredLeft, 1, 0.8f);
    if (a == aufgabe || a == lernen) return;
    Look::card (g, Rechteck (20, o, 1080, 330)); g.setFont (Look::font (12.5f)); for (auto& [t, r] : titel) { g.setColour (C::muted); g.drawText (t, r, Justification::left); }
    if (ganz)
    {
        g.setColour (C::text); g.setFont (Look::font (16, 1)); g.drawText ("Gesamt", 36, oben + 16, 200, 22, Justification::left); g.setFont (Look::font (12.5f)); g.setColour (juce::Colour (0xffc3c7d4)); juce::String t;
        t << "Latenz: " << p.latenzPlay() << " Samples, " << zahl (p.latenzPlay() * 1000 / juce::jmax (1.0, p.rate()), 2) << " ms\nOversampling: " << p.feinText() << "\n\nRechenzeit eines Kerns:\n"; double s = 0; for (int m : p.reihe()) { const double q = p.kette.kosten[m].load(); s += q; t << modulName (p, m) << ": " << zahl (q, 2) << " %\n"; } t << "Zusammen: " << zahl (s, 2) << " %\n\nFenster: alle " << zahl (takt, 0) << u (" ms, Zeichnen ") << zahl (malZeit, 1) << " ms";
        g.drawFittedText (t, 36, oben + 46, 220, 270, Justification::topLeft, 18, 1); return;
    }
    if (p.art (modul) == artStimme)
    {
        g.setColour (C::text); g.setFont (Look::font (16, 1)); g.drawText ("Silben, Plosive, Atmer", 36, oben + 16, 230, 22, Justification::left); g.setFont (Look::font (12.5f)); g.setColour (juce::Colour (0xffc3c7d4)); const auto& k = p.kette.stimmKern[modul];
        g.drawFittedText (u ("Bewegt nur Silben, Töne und einzelne Stöße. Wort, Zeile und Songteil fährt Level."), 36, oben + 46, 226, 50, Justification::topLeft, 3); g.setColour (C::value); g.drawFittedText (u ("Silbe jetzt: ") + mitZeichen (k.gr.load(), 1) + u (" dB\nPlosiv jetzt: ") + zahl (k.plosiv.load(), 1) + " dB", 36, oben + 104, 226, 40, Justification::topLeft, 2); if (satz.isNotEmpty()) g.drawFittedText (satz, 36, oben + 150, 226, 60, Justification::topLeft, 4);
        const auto e = p.lern->stand(); const bool atmer = e && e->karte && ! e->karte->atmer.empty(); g.setColour (C::muted); g.drawFittedText (atmer ? juce::String ((int) e->karte->atmer.size()) + u (" Atmer aus Level bekannt.") : u ("Noch keine Atmer bekannt. Dafür muss Level auf dieser Spur gelernt haben und danach Dynamik."), 916, oben + 130, 164, 80, Justification::topLeft, 5); return;
    }
    if (p.art (modul) == artFaerbung)
    {
        g.setColour (C::text); g.setFont (Look::font (16, 1)); g.drawText (u ("Färbung"), 36, oben + 16, 230, 22, Justification::left); g.setFont (Look::font (12.5f)); g.setColour (C::value); const bool an = klirr.gesamt >= 0.0005;
        g.drawFittedText (an ? u ("Obertöne bei 0 VU: ") + zahl (klirr.gesamt, klirr.gesamt < 1 ? 2 : 1) + " %" : u ("Bei 0 VU keine Obertöne. „Drive“ macht die Farbe an."), 36, oben + 44, 226, 34, Justification::topLeft, 2);
        const float y0 = (float) oben + 240, hoch = 130; for (int h = 2; h < 10; ++h) { const float x = 40 + (float) (h - 2) * 28, t = juce::jlimit (0.0f, 1.0f, (float) (inDb (klirr.h[h] * 0.01) + 80) / 80); g.setColour (C::line); g.fillRoundedRectangle (x, y0 - hoch, 16, hoch, 3); g.setColour (h % 2 == 0 ? juce::Colour (0xffe0a040) : modulFarbe (modul)); if (t > 0) g.fillRoundedRectangle (x, y0 - hoch * t, 16, hoch * t, 3); g.setColour (C::muted); g.setFont (Look::font (11)); g.drawText (juce::String (h), (int) x - 6, (int) y0 + 3, 28, 14, Justification::centred); }
        g.setFont (Look::font (11.5f)); g.drawFittedText (u ("Obertöne 2 bis 9, unten 0,01 %. Gemessen mit 220 Hz, 0 VU ist ein Sinus mit −18 dBFS Spitze."), 36, oben + 264, 232, 44, Justification::topLeft, 3); return;
    }
    g.setFont (Look::font (12.5f)); g.setColour (juce::Colour (0xffc3c7d4)); g.drawFittedText (u (verhaltenSatz ((int) p.f (modul, rVerhalten))), 36, oben + 62, 220, 50, Justification::topLeft, 3, 0.95f); g.setColour (C::value); g.drawFittedText (satz, 36, oben + 116, 220, 50, Justification::topLeft, 3, 0.95f);
    // what the settings really do, calculated by trying them out
    if (! kurve.eq)
    {
        const int y = oben + (a == labor ? 268 : 236), yb = y + (a == labor ? 0 : 0); juce::String t; g.setFont (Look::font (11.5f)); const bool an = p.f (modul, rRatio) > 0;
        if (an && probe.da) { t << "Wirksam: Attack " << u (festeSkala (artKompressor, rAttack).text (probe.attack)) << ", Release " << u (festeSkala (artKompressor, rRelease).text (probe.release)); g.setColour (C::muted); g.drawFittedText (t, 270, yb, 214, 16, Justification::left, 1, 0.8f); }
        if (an && probe.da && a != labor) { g.setColour (probe.klirr > 1 ? C::amber : C::muted); g.drawFittedText ("Bassverzerrung bei " + zahl (probe.hz, 0) + " Hz: " + zahl (probe.klirr, 1) + " %\n(" + probe.woher + ")", 270, y + 17, 214, 32, Justification::topLeft, 2, 0.85f); }
        if (! an) { g.setColour (C::muted); g.drawFittedText (u ("Ratio 1:1: Das Modul lässt jedes Bit durch. Punkt im Bild ziehen: rechts und links Threshold, hoch und runter Ratio."), 270, y, 214, 60, Justification::topLeft, 4, 0.9f); }
    }
    juce::String f; bool level = false; const double ap = p.arbeitspegel (level); f << "Arbeitspegel " << zahl (ap, 1) << (level ? u (" dBFS (aus Level). ") : u (" dBFS (Annahme, Level hat hier noch nicht gelernt). ")) << u ("Threshold liegt ") << zahl (std::abs (p.f (modul, rThreshold) - ap), 1) << (p.f (modul, rThreshold) >= ap ? u (" dB darüber.") : u (" dB darunter."));
    if (! p.quelleErreichbar (modul)) { f = u ("Dieses Modul hört auf ein Modul, das erst danach kommt. Bis du die Reihenfolge änderst, hört es auf sich selbst."); g.setColour (C::amber); g.setFont (Look::font (12)); g.drawText (f, 24, hoeheJetzt() - 30, 1070, 22, Justification::centredLeft); return; }
    if (p.ungueltig.load()) { f = u ("Am Eingang kamen ungültige Zahlen an. Das Plugin hat kurz stumm geschaltet, die Ursache liegt davor."); g.setColour (C::warn); } else g.setColour (C::muted); if (p.lerntController() >= 0) { f = u ("Drehe jetzt am Controller, der diesen Regler steuern soll."); g.setColour (C::accent); }
    g.setFont (Look::font (12)); g.drawText (f, 24, hoeheJetzt() - 30, 1070, 22, Justification::centredLeft);
}
void Bedienfeld::rechneProbe (bool sofort)
{
    if (modul < 0 || p.art (modul) != artKompressor || p.f (modul, rRatio) <= 0) return; juce::String woher; const double hz = p.tonFuerBass (woher), tempo = p.tempo.load(); auto w = p.modulWerte (modul); const double gr = juce::jlimit (4.0, 24.0, 12.0);
    const auto rechne = [w, hz, tempo, gr, woher] { Probe q; q.da = true; q.hz = hz; q.woher = woher; const auto a = probiere (w, hz, gr, tempo); q.klirr = a.klirr; q.attack = a.attack; q.release = a.release; q.hold = std::ceil (5000 / hz) / 10; if (q.klirr > 1 && w.f[rHold] < q.hold) { auto v = w; v.f[rHold] = q.hold; q.klirrHold = probiere (v, hz, gr, tempo).klirr; } else q.hold = 0; return q; };
    if (sofort) { probe = rechne(); inhalt.repaint(); return; }
    const int nr = ++*probeNr; auto z = probeNr; p.pool->addJob ([rechne, nr, z, s = juce::Component::SafePointer<Bedienfeld> (this)]
    { if (z->load() != nr) return; const auto q = rechne(); juce::MessageManager::callAsync ([q, nr, z, s] { if (s != nullptr && z->load() == nr) { s->probe = q; s->inhalt.repaint(); } }); });
}
void Bedienfeld::timerCallback()
{
    ++uhr;
    const double jetzt = juce::Time::getMillisecondCounterHiRes(); if (letzterTakt > 0) takt += 0.05 * (jetzt - letzterTakt - takt); letzterTakt = jetzt;
    // draws only what has changed: a queue full of repaints keeps Cubase from reacting
    if (bild.isVisible() && (bild.ganzerSong ? uhr % 15 == 0 : uhr % 2 == 0 && bild.neues())) bild.repaint();
    if (uhr % 3 == 0) { float s = p.kette.grGesamt.load(); for (int m : p.reihe()) s += (float) (m + 2) * (p.kette.modulKern[m].anzeige.gr.load() + p.kette.stimmKern[m].gr.load() + p.kette.farbKern[m].gr.load()) + (float) p.f (m, rAn) + (float) p.f (m, rVerhalten) * 3; if (std::abs (s - reiheStand) > 0.02f) { reiheStand = s; reihe.repaint(); } }
    if (kurve.isVisible() && uhr % 2 == 0) { const auto& q = p.kette.modulKern[juce::jmax (0, modul)].anzeige; const float s = kurve.eq ? 0 : q.pegel.load() + 7 * q.gr.load(); if (std::abs (s - kurvePunkt) > 0.1f) { kurvePunkt = s; kurve.repaint(); } }
    for (int i = 0; i < benutzt; ++i) felder[i]->pruefe();
    if (uhr % 3 != 0) return;
    if (lernseite.isVisible()) lernseite.takt(); { int m1 = 0; double t1 = 0; if (p.lern->holeSchwelle (m1, t1) && p.art (m1) != artLeer) { p.setzeRegler (modulRegler (m1, rThreshold), t1); p.merkeStand(); } }
    if (modul >= 0 && p.art (modul) == artLeer) { const auto r = p.reihe(); oeffne (r.empty() ? -1 : r.front()); }
    const int v = modul >= 0 ? (p.art (modul) == artStimme ? 90 : p.art (modul) == artFaerbung ? 91 : (int) p.f (modul, rVerhalten)) + 100 * modul : -1; if (modul >= 0 && p.art (modul) == artFaerbung) if (const auto w = p.modulWerte (modul); ! (w == klirrWerte)) { klirrWerte = w; klirr = klirrBei (w, 220, 0); inhalt.repaint (30, 370, 250, hoeheJetzt() - 380); } if (modul >= 0 && p.art (modul) == artStimme && uhr % 6 == 0) { const float q = p.kette.stimmKern[modul].gr.load() + 9 * p.kette.stimmKern[modul].plosiv.load(); if (std::abs (q - stimmeGemalt) > 0.05f) { stimmeGemalt = q; inhalt.repaint (30, 100, 240, hoeheJetzt() - 160); } } if (v != module0) { module0 = v; baueFelder(); }       // other values are grey now
    // which listening aid is on
    const auto hoert = [&] (Knopf& b, int art) { const bool an = p.kette.hoertGerade (art, juce::jmax (0, modul)); if (b.getToggleState() != an) b.setToggleState (an, juce::dontSendNotification); }; hoert (diff, Kette::differenz); hoert (vergleich, Kette::original); hoert (stSignal, Kette::steuersignal); hoert (ausloeser, Kette::ausloeser); hoert (ausserhalb, Kette::ausserhalb); hoert (modulDiff, Kette::modulDifferenz); lupe.setToggleState (p.kette.lupe.load(), juce::dontSendNotification);
    zurueck.setEnabled (p.kannZurueck()); vor.setEnabled (p.kannVor()); ab.setButtonText (p.abPlatz() ? "B" : "A"); abKopie.setButtonText (p.abPlatz() ? u ("B→A") : u ("A→B")); einsingen.setToggleState (p.einsingen.load(), juce::dontSendNotification); polL.setToggleState (p.polLinks.load(), juce::dontSendNotification); polR.setToggleState (p.polRechts.load(), juce::dontSendNotification); songKnopf.setToggleState (bild.ganzerSong, juce::dontSendNotification); haltKnopf.setToggleState (bild.steht, juce::dontSendNotification);
    if (p.makeupModul() == modul && modul >= 0) makeup.setButtonText (p.laeuft.load() ? "Fertig: " + mitZeichen (p.makeupBisher(), 1) : juce::String ("Song abspielen")); else makeup.setButtonText ("Makeup messen");
    bassHilfe.setVisible (modul >= 0 && p.art (modul) == artKompressor && p.ansicht.load() - 1 == moduleSeite && probe.da && probe.hold > 0 && p.f (modul, rRatio) > 0); if (bassHilfe.isVisible()) bassHilfe.setButtonText (u ("Hold ") + zahl (probe.hold, 1) + " ms: " + zahl (probe.klirrHold, 1) + " %");
    {   // any value moved, by hand or by automation
        juce::String s; if (modul >= 0) { const auto w = p.modulWerte (modul); double q = 0; int i = 1; for (double v1 : w.f) q += v1 * i++; for (double v1 : w.z) q += v1 * i++; s << q; } if (s != kurveFuer) { kurveFuer = s; kurve.repaint(); }
    }
    if (uhr % 15 != 0) return;
    if (modul >= 0) { satz = p.art (modul) == artKompressor && p.f (modul, rRatio) > 0 ? bild.zusammenfassung (modul) : juce::String(); if (const auto e = p.lern->stand(); e && e->vorschau && ! e->urteil.satz[modul].empty() && (p.art (modul) == artStimme || p.f (modul, rRatio) > 0) && gleicheRegelung (e->vorschau->werte, p.kettenWerte())) satz = u ("Im Song: ") + u (e->urteil.satz[modul]); const auto w = p.modulWerte (modul); juce::String s; for (double q : w.f) s << q << "|"; for (double q : w.z) s << q << "|"; s << (int) p.tempo.load() << "|" << p.tiefsterTon.load(); if (s != probeFuer && ! juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown()) { probeFuer = s; rechneProbe(); } }
    if (! juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown() && ! p.laeuft.load()) p.merkeStand();
    bool level = false; juce::String t = satz; t << p.spurname() << p.arbeitspegel (level) << (int) level << (int) p.ungueltig.load() << p.lerntController() << kurveFuer; if (modul < 0) t << p.latenzPlay() << p.feinText() << uhr / 30;
    if (t != gemalt) { gemalt = t; inhalt.repaint(); }
}
void Bedienfeld::mehrMenue()
{
    juce::PopupMenu m, g; m.setLookAndFeel (&Look::shared()); const int s[] = { 75, 100, 125, 150, 175, 200 }; for (int i = 0; i < 6; ++i) g.addItem (10 + i, juce::String (s[i]) + " %", true, std::abs (p.fensterMass.load() * 100 - (float) s[i]) < 3); g.addItem (20, u ("So groß wie der Bildschirm"));
    m.addSubMenu (u ("Fenstergröße"), g); m.addItem (1, "Kompaktansicht ohne Verlauf", true, p.kompakt.load()); m.addSeparator(); m.addItem (2, u ("Tiefsten Ton eintippen (für die Bassverzerrung)")); m.addItem (4, u ("Warnung zu ungültigen Zahlen ausblenden"), p.ungueltig.load()); m.addSeparator(); m.addItem (3, u ("Alles zurücksetzen"));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&mehr), [this, s1 = juce::Component::SafePointer<Bedienfeld> (this)] (int r)
    {
        if (! s1 || r == 0) return; const int gr[] = { 75, 100, 125, 150, 175, 200 };
        const auto groesse = [this] (float f) { setSize (juce::roundToInt (breite * f), juce::roundToInt ((float) hoeheJetzt() * f)); };
        if (r >= 10 && r < 16) groesse ((float) gr[r - 10] / 100); else if (r == 20) { if (auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds())) groesse (juce::jmin ((float) d->userArea.getWidth() * 0.98f / breite, (float) d->userArea.getHeight() * 0.92f / (float) hoeheJetzt())); }
        else if (r == 1) { const float f = p.fensterMass.load(); p.kompakt = ! p.kompakt.load(); if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) breite / hoeheJetzt()); setResizeLimits (breite / 2, hoeheJetzt() / 2, breite * 3, hoeheJetzt() * 3); groesse (f); baueFelder(); }
        else if (r == 2) { auto* w = new juce::AlertWindow ("Tiefster Ton", u ("In Hz oder als Note, zum Beispiel 41 oder E1. Leer: automatisch."), juce::MessageBoxIconType::NoIcon); dialog = w; w->setLookAndFeel (&Look::shared()); w->addTextEditor ("t", {}); w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Abbrechen", 0, juce::KeyPress (juce::KeyPress::escapeKey)); w->enterModalState (true, juce::ModalCallbackFunction::create ([w, s2 = s1] (int k) { if (k == 1 && s2) { double v = 0; const auto t = w->getTextEditorContents ("t").trim(); s2->p.tiefsterTon = t.isNotEmpty() && zusatzSkala (zGlockeHz).lies (t.toStdString(), v) ? v : 0.0; } }), true); }
        else if (r == 4) p.ungueltig = false; else if (r == 3) { p.merkeStand(); p.lade (Prozessor::start()); p.merkeStand(); }
    });
}
}
