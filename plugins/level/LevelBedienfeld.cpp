#include "LevelBedienfeld.h"
#define U8(x) juce::String::fromUTF8 (x)
using namespace Look;

namespace
{
    const juce::Rectangle<int> kLeiste { 16, 60, 1088, 244 }, kPegel { 16, 316, 196, 416 }, kLernen { 224, 316, 372, 416 }, kRechts { 608, 316, 496, 416 };
    const juce::Rectangle<int> kAnzeige { 240, 352, 340, 62 };
    juce::String db (double v, bool vz = false)
    {
        if (v <= -190) return U8 ("–");
        return (v < -0.049 ? U8 ("−") : vz && v > 0.049 ? juce::String ("+") : juce::String()) + juce::String (std::abs (v), 1).replaceCharacter ('.', ',');
    }
    void titel (juce::Graphics& g, juce::Rectangle<int> k, const juce::String& t)
    {
        g.setColour (C::muted); g.setFont (font (12.0f, 1)); g.drawText (t, k.getX() + 16, k.getY() + 12, k.getWidth() - 32, 16, juce::Justification::centredLeft);
    }
}

LevelBedienfeld::LevelBedienfeld (LevelProzessor& pr) : AudioProcessorEditor (pr), p (pr), leiste (pr), spuren (pr)
{
    setLookAndFeel (&Look::shared());
    addAndMakeVisible (inhalt); inhalt.setSize (breite, hoehe);
    inhalt.addAndMakeVisible (leiste); inhalt.addChildComponent (spuren);

    baue (gain, "gain", "Fester Gain", "Hebt oder senkt die ganze Spur um einen festen Wert. Bei 0 dB bleibt jedes Bit unverändert.\nDoppelklick: Startwert, Rechtsklick: Schloss", true);
    baue (ziel, "ziel", "Ziellautstärke", "Auf diesen Wert stellt „Anwenden“ die Spur.\nÜblich: −18 dBFS. Bei Messart „Anschlag“ sind −10 dBFS üblich, weil dort die Spitzen zählen.");
    // ride
    baue (ride, "ride", "Ride", "Gleicht Lautstärkeunterschiede zwischen Wörtern und Phrasen aus, wie eine Hand am Fader. Anschläge und Konsonanten bleiben unverändert.");
    baue (spanne, "spanne", "Erlaubt", "Erlaubter Unterschied: Innerhalb dieser Spanne passiert nichts.");
    baue (staerke, "staerke", "Stärke", "Wie viel vom Unterschied außerhalb der Spanne ausgeglichen wird.");
    baue (weich, "weich", "Weich", "Weicher Übergang: Der Ride setzt an der Grenze der Spanne sanft ein.");
    baue (dynamik, "dynamik", "Songdynamik", "Wie viel vom Unterschied zwischen Strophe und Refrain erhalten bleibt. 100 % heißt: Der Ride gleicht nur innerhalb eines Teils aus.");
    baue (hoch, "hoch", "Anheben max.", "So viel wird eine leise Stelle höchstens angehoben. Dazu kommt der Ausgleich: Er bringt die ganze Spur zurück auf ihr Ziel, weil der Ride die lautesten Stellen senkt.");
    baue (runter, "runter", "Absenken max.", "So viel wird eine laute Stelle höchstens abgesenkt.");
    baue (zeitebene, "zeitebene", "Zeitebene", "Was als Einheit gilt. Um 0,4 s: Wort. Um 1,5 s: Phrase. Um 4 s: Zeile.");
    baue (schutz, "schutz", "Schutz", "Schutz-Schwelle: Was nach dem Gain leiser ist, wird nie angehoben. So bleiben Rauschen und Übersprechen unten.");
    baue (tempoHoch, "tempoHoch", "Tempo hoch", "Wie schnell der Gain steigt. Instant heißt: in der Lücke vor dem nächsten Wort, so schnell wie ohne Verzerrung möglich.");
    baue (tempoRunter, "tempoRunter", "Tempo runter", "Wie schnell der Gain fällt. Gilt nur, wenn die Kopplung aus ist.");
    baue (tempoGleich, "tempoGleich", "Tempo gekoppelt", "Anheben und Absenken gleich schnell.");
    baue (toene, "toene", "Lange Töne halten", "Klingt ein Ton natürlich aus, bleibt der Gain stehen. Ein gehaltener Ton wird nicht zerteilt.");
    baue (kSchwelle, "kSchwelle", "Threshold", "Threshold deines Kompressors nach diesem Plugin. Nur für die Anzeige.");
    baue (kRatio, "kRatio", "Ratio", "Ratio deines Kompressors. Nur für die Anzeige.");
    baue (kKnie, "kKnie", "Knee", "Knee deines Kompressors. Nur für die Anzeige.");
    // pauses
    baue (stille, "stille", "Stille in Pausen", "Spielt oder singt niemand, wird die Spur stumm. Wirkt erst nach „Lernen“ und „Anwenden“. Anfänge und Ausklänge bleiben ganz.");
    baue (stilleDb, "stilleDb", "Absenkung", "Wie weit Pausen leiser werden. Ganz links: echte digitale Stille.");
    baue (pauseSchwelle, "pauseSchwelle", "Schwelle", "Darunter gilt es als Pause. „Gelernt“ richtet sich nach dem Rauschen der Aufnahme.");
    baue (pauseKurz, "pauseKurz", "Kürzeste Pause", "Kürzere Pausen bleiben offen, damit es zwischen Wörtern nicht flattert.");
    baue (abstand, "abstand", "Abstand", "Abstand der Schwellen: verhindert Flattern bei leisen Tönen.");
    baue (schliessen, "schliessen", "Schließen", "Wie lange das Ausblenden in die Pause dauert.");
    baue (oeffnen, "oeffnen", "Öffnen", "Wie lange das Einblenden vor dem nächsten Einsatz dauert.");
    baue (vorlauf, "vorlauf", "Vorlauf", "So früh vor dem ersten Ton ist die Spur ganz offen.");
    baue (nachlauf, "nachlauf", "Nachlauf", "So lange bleibt die Spur nach dem letzten Ton noch offen.");
    baue (atmer, "atmer", "Atmer leiser", "Senkt nur die erkannten Atmer ab. Ganz links: ganz aus. In der Zeitleiste blau markiert.");
    baue (atmerEmpf, "atmerEmpf", "Empfindlichkeit", "Ab wann etwas als Atmer gilt. Höher findet mehr, kann aber leise Laute mitnehmen.");
    // measuring
    baue (messwert, "messwert", "Womit gemessen wird. RMS: mittlere Leistung. VU: träge Nadel wie am Mischpult. LUFS: gehörte Lautstärke nach ITU-R BS.1770.");
    baue (messart, "messart", "Durchschnitt: Gesang, Bass, Flächen.\nAnschlag: Kick, Snare, Toms, Percussion. Hier zählen die Spitzen der kräftigen Schläge.\nGemischt: Klavier, Akustikgitarre, Overheads. Hier gilt der Spitzen-Schutz immer.");
    baue (stereo, "stereo", "Bei Stereospuren: nur den lauteren Kanal messen oder den Durchschnitt beider.");
    baue (spitzen, "spitzen", "Grenze", "Keine Spitze landet nach dem Anwenden über diesem Wert. Dafür wird der Gain kleiner, das Signal wird nie begrenzt.");
    baue (anteil, "anteil", "Laute Stellen", "So viel Prozent der aktiven Zeit zählen, und zwar die lautesten. 10 % heißt: Der Refrain bestimmt den Wert, eine leise Strophe nicht.");
    baue (lowcut, "lowcut", "Low-Cut", "Alles darunter zählt bei der Messung nicht mit. Der Klang bleibt unverändert. Wirkt beim nächsten Lernen.");
    baue (slaute, "slaute", "S-Laute ign.", "Scharfe S-Laute zählen bei der Messung weniger. Der Klang bleibt unverändert. Wirkt beim nächsten Lernen.");
    baue (toleranz, "toleranz", "Toleranz", "Liegt die Spur so nah am Ziel, bleibt der Gain, wie er ist.");
    baue (vunull, "vunull", "0 VU bei", "Eichung der VU-Anzeige. Üblich: Ein Sinuston mit −18 dBFS zeigt 0 VU.");
    baue (spitzenAn, "spitzenAn", "Spitzen-Schutz", "Macht den Gain kleiner, falls sonst eine Spitze über der Grenze landen würde.");
    baue (lowcutAn, "lowcutAn", "Mess-Low-Cut", "Tiefes Rumpeln zählt bei der Messung nicht mit.");
    baue (raster, "raster", "Verlustfrei-Raster", "Gain nur in Schritten von 6,02 dB. Dann entsteht gar keine Rundung und alles ist exakt umkehrbar. Das Ziel wird auf etwa ±3 dB getroffen.");
    baue (pregain, "pregain", "Pre-Gain-Modus", "Zeigt dir den Wert, den du in Cubase im Mixer unter Pre bei Gain einträgst. Der Gain im Plugin bleibt bei 0 dB.");
    // extras
    baue (live, "live", "Live-Modus", "Regelt ohne vorheriges Lernen auf die Ziellautstärke, mit den Werten aus dem Reiter Ride. Reagiert immer etwas zu spät, weil er nicht vorausschauen kann. Ist eine Kurve gelernt, gilt die Kurve.");
    baue (musik, "musik", "Stärke", "Der Gesang folgt der Lautstärke der übrigen Spuren mit Spatzelino Level. Wird bei „Anwenden“ berechnet. Vor einem Kompressor verschiebt das den Arbeitspegel, deshalb am besten in einer Instanz am Ende der Kette.");
    baue (musikGrenze, "musikGrenze", "Grenze", "So viel darf die Musik den Gesang höchstens verändern.");
    baue (bass, "bass", "Stärke", "Nimmt Bass weg, wo du näher am Mikrofon warst. Das ist der einzige Filter im Plugin. An allen anderen Stellen bleibt das Signal ohne Filter.");
    baue (bassHz, "bassHz", "Frequenz", "Unter dieser Frequenz wirkt der Bass-Ausgleich.");
    baue (autoModus, "autoModus", "Schreiben: In Cubase bei der Spur W einschalten und den Song abspielen, dann steht der Ride als Automationsspur „Ride (Automation)“ da. Lesen: Nur noch die Automation regelt, nicht mehr die Kurve.");
    raster.b.onClick = [this] { p.rasteEin(); aktualisiere(); };

    knopf (lernen, "Lernen", "Danach den Song einmal abspielen oder exportieren. Beim Stoppen ist das Lernen fertig. Am Klang ändert sich dabei nichts.", [this] { if (p.lernt()) p.beendeLernen(); else p.lerneNeu(); });
    knopf (abschnitt, "Abschnitt neu", "Lernt nur das neu, was du jetzt abspielst. Alles andere bleibt. Gut nach einer neu eingesungenen Zeile.", [this] { p.lerneNeu (true); });
    knopf (anwenden, "Anwenden", "", [this]
    {
        if (p.gruppe() > 0) Verbund::wendeGruppeAn (p.gruppe(), p); else p.wendeAn();
    });
    knopf (zurueck, U8 ("↶"), "Rückgängig", [this] { p.zurueck(); }); knopf (vor, U8 ("↷"), "Wiederholen", [this] { p.vor(); });
    knopf (sperre, "Sperren", "Schützt alle Regler und den Gain vor versehentlichen Änderungen. Automation aus Cubase wirkt weiter.", [this] { p.setzeSperre (sperre.getToggleState()); }); sperre.setClickingTogglesState (true);
    knopf (mehr, "Mehr", "Zurücksetzen, Rolle, Referenz und Fenstergröße", [this] { mehrMenue(); });
    knopf (ab, "A", "Zwei Speicherplätze zum Vergleichen. Klick wechselt zwischen A und B. Beim ersten Wechsel startet B als Kopie von A.", [this] { p.wechsleAB(); });
    knopf (vorlage, "Kein Preset", "Ein Preset füllt nur die Regler aus, der Gain bleibt. Vor dem ersten „Anwenden“ ändert sich am Klang nichts. Läuft schon eine Kurve, gelten neue Ride- und Pausenwerte sofort.", [this] { vorlagenMenue(); });
    knopf (vorschlag, "", "Am Spurnamen erkannt. Ein Klick lädt das Preset.", [this] { if (auto* i = Vorlagen::erkenne (p.spurname())) { juce::String g; for (auto* q : Verbund::alle()) if (q->genreId().isNotEmpty()) g = q->genreId(); p.ladeVorlage (i->id, g); } });
    knopf (alleSpuren, "Alle Spuren", "Übersicht aller Spuren mit Spatzelino Level: gemeinsam lernen, anwenden, koppeln, Bericht.", [this] { zeigeAlleSpuren (! alle); });
    static const char* rn[] = { "Ride", "Pausen", "Messung", "Vergleich", "Extras" };
    for (int i = 0; i < 5; ++i) knopf (reiter[i], U8 (rn[i]), "", [this, i] { zeigeReiter (i); });
    knopf (hoerDiff, U8 ("Differenz hören"), "Du hörst nur das, was das Plugin verändert. Wird nie gespeichert und nie exportiert.", [this] { p.hoeren = p.hoeren == LevelProzessor::differenz ? LevelProzessor::normal : LevelProzessor::differenz; });
    knopf (hoerVorher, "Vorher, gleich laut", "Du hörst die Spur ohne Ride und Pausen, aber so laut wie das Ergebnis. So täuscht dich die Lautstärke nicht.", [this] { p.vorherFaktor = Pegel::inFaktor (p.lautheitsUnterschied()); p.hoeren = p.hoeren == LevelProzessor::vorherGleichLaut ? LevelProzessor::normal : LevelProzessor::vorherGleichLaut; });
    knopf (blind, "Blindtest", "Zehn Runden: Du hörst zufällig die Spur mit Plugin oder vorher, beides gleich laut. Du sagst, was es war. So merkst du, ob du den Unterschied wirklich hörst.", [this] { blindtest (-1); });
    knopf (blindMit, "Mit Plugin", "", [this] { blindtest (1); }); knopf (blindOhne, "Vorher", "", [this] { blindtest (0); });
    knopf (gewollt, "Alles gewollt", "Für Spuren, deren Schwankungen gespielt und gewollt sind: kein Ride und keine Warnung.", [this] { p.bearbeite ([] (auto& b) { b.gewollt = ! b.gewollt; }); });
    knopf (zoomMinus, U8 ("−"), "Herauszoomen", [this] { leiste.zoom (2); }); knopf (zoomPlus, "+", "Hineinzoomen", [this] { leiste.zoom (0.5); }); knopf (zoomAlles, "Ganz", "Ganzen Song zeigen", [this] { leiste.zeigeAlles(); });

    ordneAn();
    p.merkeStand();
    p.fensterOffen = true;
    setResizable (true, true);
    if (auto* c = getConstrainer()) { c->setFixedAspectRatio ((double) breite / hoehe); c->setMinimumSize (breite * 6 / 10, hoehe * 6 / 10); c->setMaximumSize (breite * 3, hoehe * 3); }
    float m = p.fensterMass.load();
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())        // never larger than the screen
        m = juce::jmax (0.6f, juce::jmin (m, 0.86f * (float) d->userArea.getHeight() / (float) hoehe, 0.95f * (float) d->userArea.getWidth() / (float) breite));
    zeigeReiter (0);
    setSize (juce::roundToInt (breite * m), juce::roundToInt (hoehe * m));
    startTimerHz (20);
}
LevelBedienfeld::~LevelBedienfeld() { stopTimer(); p.fensterOffen = false; p.hoeren = LevelProzessor::normal; setLookAndFeel (nullptr); }

void LevelBedienfeld::resized()
{
    const float m = (float) getWidth() / (float) breite;
    inhalt.setTransform (juce::AffineTransform::scale (m));
    if (std::abs (m - p.fensterMass.load()) > 0.012f) p.fensterMass = m;      // hosts round to screen pixels, without this the window shrinks a little at every opening
}

void LevelBedienfeld::knopf (juce::TextButton& b, const juce::String& t, const char* h, std::function<void()> f)
{
    b.setButtonText (t); b.setTooltip (U8 (h)); b.setMouseClickGrabsKeyboardFocus (false); b.setWantsKeyboardFocus (false);
    b.onClick = [this, f = std::move (f)] { f(); aktualisiere(); inhalt.repaint(); };
    inhalt.addAndMakeVisible (b);
}
void LevelBedienfeld::baue (Regler& r, const char* id, const char* name, const char* h, bool bipolar)
{
    r.id = id; r.name = U8 (name); r.p = &p; r.menue = [this, &r] { schlossMenue (r.id, r); };
    r.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    r.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 96, 20);
    r.setTooltip (U8 (h)); r.setTitle (r.name);
    if (bipolar) r.getProperties().set ("bipolar", true);
    r.a = std::make_unique<APVTS::SliderAttachment> (p.werte, id, r);
    inhalt.addAndMakeVisible (r); regler.push_back (&r);
    r.sendLookAndFeelChange();            // the value box was made before the window look was known
}
void LevelBedienfeld::baue (Auswahl& a, const char* id, const char* h)
{
    a.id = id; a.b.addItemList (p.werte.getParameter (id)->getAllValueStrings(), 1); a.b.setTooltip (U8 (h));
    a.a = std::make_unique<APVTS::ComboBoxAttachment> (p.werte, id, a.b); inhalt.addAndMakeVisible (a.b); auswahlen.push_back (&a);
}
void LevelBedienfeld::baue (Schalter& s, const char* id, const char* text, const char* h)
{
    s.id = id; s.b.setButtonText (U8 (text)); s.b.setClickingTogglesState (true); s.b.setTooltip (U8 (h)); s.b.setMouseClickGrabsKeyboardFocus (false); s.b.setWantsKeyboardFocus (false);
    s.a = std::make_unique<APVTS::ButtonAttachment> (p.werte, id, s.b); inhalt.addAndMakeVisible (s.b); schalter.push_back (&s);
}

void LevelBedienfeld::ordneAn()
{
    leiste.setBounds (kLeiste); spuren.setBounds (16, 60, 1088, 672);
    int x = breite - 16; auto rechts = [&x] (juce::Component& c, int w) { x -= w; c.setBounds (x, 15, w, 32); x -= 6; };
    rechts (alleSpuren, 104); rechts (mehr, 64); rechts (sperre, 90); rechts (vor, 32); rechts (zurueck, 32); rechts (ab, 40);
    vorlage.setBounds (x - 306, 15, 300, 32); vorschlag.setBounds (x - 306 - 206, 15, 200, 32);
    zoomMinus.setBounds (kLeiste.getRight() - 118, kLeiste.getBottom() - 42, 26, 20); zoomPlus.setBounds (kLeiste.getRight() - 90, kLeiste.getBottom() - 42, 26, 20); zoomAlles.setBounds (kLeiste.getRight() - 62, kLeiste.getBottom() - 42, 56, 20);
    gain.setBounds (kPegel.getX() + 28, 366, 140, 150); ziel.setBounds (kPegel.getX() + 48, 556, 100, 106);
    gewollt.setBounds (kPegel.getX() + 16, 692, 164, 28);
    lernen.setBounds (240, 638, 166, 38); abschnitt.setBounds (414, 638, 166, 38); anwenden.setBounds (240, 682, 340, 40);
    int rx = kRechts.getX() + 12; const int rw[] = { 80, 94, 98, 102, 90 };
    for (int i = 0; i < 5; ++i) { reiter[i].setBounds (rx, kRechts.getY() + 10, rw[i], 28); rx += rw[i] + 2; }
    // a grid of five columns
    const int gx = kRechts.getX() + 14, gb = (kRechts.getWidth() - 28) / 5;
    auto setze = [&] (Regler& r, int spalte, int y) { r.setBounds (gx + spalte * gb, y, gb, 68); };
    const int y1 = 414, y2 = 508, y3 = 648;
    ride.b.setBounds (gx + 4, 364, 90, 28); toene.b.setBounds (gx + 102, 364, 140, 28); tempoGleich.b.setBounds (gx + 250, 364, 140, 28);
    setze (spanne, 0, y1); setze (staerke, 1, y1); setze (weich, 2, y1); setze (dynamik, 3, y1); setze (zeitebene, 4, y1);
    setze (hoch, 0, y2); setze (runter, 1, y2); setze (schutz, 2, y2); setze (tempoHoch, 3, y2); setze (tempoRunter, 4, y2);
    setze (kSchwelle, 0, y3); setze (kRatio, 1, y3); setze (kKnie, 2, y3);
    stille.b.setBounds (gx + 4, 364, 170, 28);
    setze (stilleDb, 0, y1); setze (pauseSchwelle, 1, y1); setze (pauseKurz, 2, y1); setze (abstand, 3, y1);
    setze (schliessen, 0, y2); setze (oeffnen, 1, y2); setze (vorlauf, 2, y2); setze (nachlauf, 3, y2);
    setze (atmer, 0, y3); setze (atmerEmpf, 1, y3);
    messwert.b.setBounds (gx + 84, 366, 150, 26); messart.b.setBounds (gx + 84, 398, 150, 26); stereo.b.setBounds (gx + 84, 430, 150, 26);
    spitzenAn.b.setBounds (gx + 254, 366, 210, 26); lowcutAn.b.setBounds (gx + 254, 398, 210, 26); raster.b.setBounds (gx + 254, 430, 210, 26);
    setze (anteil, 0, 492); setze (toleranz, 1, 492); setze (spitzen, 2, 492); setze (lowcut, 3, 492); setze (slaute, 4, 492);
    setze (vunull, 0, 594); pregain.b.setBounds (gx + 254, 616, 210, 26);
    live.b.setBounds (gx + 4, 364, 130, 28); setze (musik, 0, 456); setze (musikGrenze, 1, 456); setze (bass, 0, 578); setze (bassHz, 1, 578); autoModus.b.setBounds (gx + 4, 682, 150, 26);
    hoerVorher.setBounds (gx + 4, 684, 200, 34); hoerDiff.setBounds (gx + 212, 684, 180, 34);
    blind.setBounds (gx + 4, 606, 130, 32); blindMit.setBounds (gx + 142, 606, 120, 32); blindOhne.setBounds (gx + 270, 606, 120, 32);
}
void LevelBedienfeld::zeigeReiter (int t)
{
    tab = t;
    auto zeige = [&] (int wo, std::initializer_list<juce::Component*> l) { for (auto* c : l) c->setVisible (! alle && tab == wo); };
    zeige (0, { &ride.b, &toene.b, &tempoGleich.b, &spanne, &staerke, &weich, &dynamik, &zeitebene, &hoch, &runter, &schutz, &tempoHoch, &tempoRunter, &kSchwelle, &kRatio, &kKnie });
    zeige (1, { &stille.b, &stilleDb, &pauseSchwelle, &pauseKurz, &abstand, &schliessen, &oeffnen, &vorlauf, &nachlauf, &atmer, &atmerEmpf });
    zeige (2, { &messwert.b, &messart.b, &stereo.b, &spitzenAn.b, &lowcutAn.b, &raster.b, &pregain.b, &anteil, &toleranz, &spitzen, &lowcut, &slaute, &vunull });
    zeige (3, { &hoerVorher, &hoerDiff, &blind, &blindMit, &blindOhne }); if (blindRunde > 0) { blindMit.setVisible (! alle); blindOhne.setVisible (! alle); } zeige (4, { &live.b, &musik, &musikGrenze, &bass, &bassHz, &autoModus.b });
    for (auto* c : std::initializer_list<juce::Component*> { &leiste, &gain, &ziel, &lernen, &abschnitt, &anwenden, &gewollt, &zoomMinus, &zoomPlus, &zoomAlles, &reiter[0], &reiter[1], &reiter[2], &reiter[3], &reiter[4] }) c->setVisible (! alle);
    spuren.setVisible (alle);
    aktualisiere(); inhalt.repaint();
}
void LevelBedienfeld::zeigeAlleSpuren (bool a) { alle = a; zeigeReiter (tab); if (a) spuren.aktualisiere(); }

juce::String LevelBedienfeld::einheit() const
{
    if ((int) p.wert ("messart") == 1) return "dBFS Schlagspitze";
    switch ((int) p.wert ("messwert")) { case 0: return "dBFS RMS"; case 1: return "dBFS (VU)"; case 2: return "dBFS Peak"; default: return "LUFS"; }
}

//==============================================================================
void LevelBedienfeld::schlossMenue (const juce::String& id, juce::Component& c)
{
    juce::PopupMenu m; m.setLookAndFeel (&getLookAndFeel());
    m.addItem (1, U8 ("Schloss: bleibt beim Preset-Wechsel stehen"), true, p.hatSchloss (id));
    m.addItem (2, "Wert des Presets zurückholen", p.abweichend (id));
    juce::Component::SafePointer<LevelBedienfeld> ich (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (c), [ich, id] (int r)
    {
        if (ich == nullptr) return;
        auto& q = ich->p;
        if (r == 1) q.setzeSchloss (id, ! q.hatSchloss (id));
        if (r == 2 && ! q.gesperrt()) { auto* x = q.werte.getParameter (id); x->beginChangeGesture(); x->setValueNotifyingHost (x->convertTo0to1 ((float) q.vorlagenWerte().at (id))); x->endChangeGesture(); }
        ich->inhalt.repaint();
    });
}
void LevelBedienfeld::vorlagenMenue()
{
    juce::PopupMenu m; m.setLookAndFeel (&getLookAndFeel());
    const auto fav = Vorlagen::favoriten(); const auto eigene = Vorlagen::eigene(); const auto& inst = Vorlagen::instrumente(); const auto& gen = Vorlagen::genres();
    bool f = false;
    for (size_t i = 0; i < inst.size(); ++i) if (fav.contains (inst[i].id)) { if (! f) m.addSectionHeader ("Favoriten"); f = true; m.addItem (100 + (int) i, U8 (inst[i].name), true, p.instrumentId() == inst[i].id); }
    for (size_t i = 0; i < eigene.size(); ++i) if (eigene[i].favorit) { if (! f) m.addSectionHeader ("Favoriten"); f = true; m.addItem (1000 + (int) i, eigene[i].name); }
    m.addSectionHeader ("Instrument");
    juce::PopupMenu u; juce::String g; bool drin = false;
    for (size_t i = 0; i < inst.size(); ++i)
    {
        if (g != inst[i].gruppe) { if (g.isNotEmpty()) m.addSubMenu (g, u, true, nullptr, drin); u = {}; drin = false; g = inst[i].gruppe; }
        const bool an = p.instrumentId() == inst[i].id; drin = drin || an; u.addItem (100 + (int) i, U8 (inst[i].name), true, an);
    }
    m.addSubMenu (g, u, true, nullptr, drin);
    juce::PopupMenu gm; gm.addItem (499, "Kein Genre", true, p.genreId().isEmpty()); for (size_t i = 0; i < gen.size(); ++i) gm.addItem (500 + (int) i, U8 (gen[i].name), true, p.genreId() == gen[i].id);
    gm.addSeparator(); gm.addItem (5, U8 ("Dieses Genre für alle Spuren"), p.genreId().isNotEmpty());
    m.addSubMenu ("Genre", gm);
    if (! eigene.empty()) { juce::PopupMenu e; for (size_t i = 0; i < eigene.size(); ++i) e.addItem (1000 + (int) i, eigene[i].name); m.addSubMenu ("Eigene Presets", e); }
    m.addSeparator(); m.addItem (1, U8 ("Als eigenes Preset speichern …"));
    const auto favName = p.instrumentId().isNotEmpty() ? p.instrumentId() : juce::String(); m.addItem (2, "Als Favorit markieren", favName.isNotEmpty(), fav.contains (favName));
    m.addItem (3, U8 ("Von einer Referenz-Datei lernen …")); m.addItem (4, U8 ("Zurück auf Manuell, Werte behalten"), p.hatVorlage());
    juce::Component::SafePointer<LevelBedienfeld> ich (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (vorlage).withMinimumWidth (300), [ich, eigene, favName, fav] (int r)
    {
        if (ich == nullptr || r == 0) return;
        auto& q = ich->p;
        if (r == 1) ich->speichereVorlage();
        else if (r == 2) Vorlagen::setzeFavorit (favName, ! fav.contains (favName));
        else if (r == 3) ich->ladeReferenz();
        else if (r == 4) q.vergissVorlage();
        else if (r == 5) { const auto id = q.genreId(); for (auto* o : Verbund::alle()) if (o != &q && o->instrumentId().isNotEmpty()) o->ladeVorlage (o->instrumentId(), id); }
        else if (r >= 1000) { Vorlagen::Werte w; juce::String i, g2; const auto& e = eigene[(size_t) (r - 1000)]; if (Vorlagen::lade (e.datei, w, i, g2)) q.ladeVorlage (i, g2, e.name, &w); }
        else if (r >= 499) q.ladeVorlage (q.instrumentId().isEmpty() ? juce::String ("unbekannt") : q.instrumentId(), r == 499 ? juce::String() : juce::String (Vorlagen::genres()[(size_t) (r - 500)].id));
        else q.ladeVorlage (Vorlagen::instrumente()[(size_t) (r - 100)].id, q.genreId());
        ich->aktualisiere(); ich->inhalt.repaint();
    });
}
void LevelBedienfeld::speichereVorlage()
{
    frage = std::make_unique<juce::AlertWindow> ("Eigenes Preset", "Name des Presets:", juce::MessageBoxIconType::NoIcon, this);
    frage->setLookAndFeel (&getLookAndFeel()); frage->addTextEditor ("n", p.spurname()); frage->addButton ("Speichern", 1, juce::KeyPress (juce::KeyPress::returnKey)); frage->addButton ("Abbrechen", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<LevelBedienfeld> ich (this);
    frage->enterModalState (true, juce::ModalCallbackFunction::create ([ich] (int r)
    {
        if (ich == nullptr) return;
        const auto n = ich->frage->getTextEditorContents ("n"); ich->frage.reset();
        if (r != 1 || n.trim().isEmpty()) return;
        auto& q = ich->p; const auto w = q.jetzigeWerte();
        const bool ok = Vorlagen::speichere (n, w, q.instrumentId(), q.genreId());
        if (ok) q.ladeVorlage (q.instrumentId(), q.genreId(), n, &w);
        ich->meldung = ok ? "Gespeichert: " + n : U8 ("Das Preset ließ sich nicht speichern."); ich->meldungZeit = 100;
    }), false);
}
void LevelBedienfeld::ladeReferenz()
{
    waehler = std::make_unique<juce::FileChooser> (U8 ("Gut klingende Einzelspur wählen"), juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    juce::Component::SafePointer<LevelBedienfeld> ich (this);
    waehler->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [ich] (const juce::FileChooser& w)
    {
        if (ich == nullptr || w.getResult() == juce::File()) return;
        ich->p.lerneReferenz (w.getResult(), ich->meldung); ich->meldungZeit = 200; ich->aktualisiere();
    });
}
double LevelBedienfeld::zufallChance (int richtig, int runden)
{
    double s = 0, k = 1;                        // k = runden over i
    for (int i = 0; i <= runden; ++i) { if (i >= richtig) s += k; k = k * (runden - i) / (i + 1); }
    return s / std::pow (2.0, runden);
}
void LevelBedienfeld::blindtest (int antwort)
{
    auto naechste = [this] { blindJetzt = juce::Random::getSystemRandom().nextInt (2); p.vorherFaktor = Pegel::inFaktor (p.lautheitsUnterschied()); p.hoeren = blindJetzt == 1 ? LevelProzessor::normal : LevelProzessor::vorherGleichLaut; };
    if (antwort < 0)
    {
        if (blindRunde > 0) { blindRunde = 0; blindText = "Abgebrochen."; p.hoeren = LevelProzessor::normal; return; }
        if (p.fahrt() == nullptr) { blindText = U8 ("Erst lernen und anwenden."); return; }
        blindRunde = 1; blindRichtig = 0; blindText = {}; naechste(); return;
    }
    if (blindRunde == 0) return;
    blindRichtig += antwort == blindJetzt ? 1 : 0;
    if (++blindRunde <= blindRunden) { naechste(); return; }
    blindRunde = 0; p.hoeren = LevelProzessor::normal;
    const double z = zufallChance (blindRichtig, blindRunden);
    blindText = juce::String (blindRichtig) + " von " + juce::String (blindRunden) + " richtig. " + (z < 0.06 ? U8 ("Du hörst den Unterschied.") : U8 ("Das schafft auch Raten in ") + juce::String (juce::roundToInt (z * 100)) + U8 (" % der Fälle: kein sicherer Unterschied."));
}

void LevelBedienfeld::mehrMenue()
{
    juce::PopupMenu m; m.setLookAndFeel (&getLookAndFeel());
    m.addItem (1, U8 ("Alle Regler zurücksetzen"), ! p.gesperrt()); m.addItem (2, "Kurve entfernen, nur fester Gain", p.fahrt() != nullptr && ! p.gesperrt()); m.addItem (3, "A nach B kopieren (oder umgekehrt)"); m.addSeparator();
    juce::PopupMenu r;
    r.addItem (10, "Normal: erster Insert", true, p.rolle() == 0); r.addItem (11, "Balance behalten: nimmt den Gain am Ende der Kette zurück", true, p.rolle() == 1); r.addItem (12, "Ketten-Abgleich: gleich laut wie vor der Kette", true, p.rolle() == 2);
    m.addSubMenu ("Rolle dieser Instanz", r);
    juce::PopupMenu g; for (int i : { 75, 100, 125, 150, 200 }) g.addItem (100 + i, juce::String (i) + " %"); m.addSubMenu (U8 ("Fenstergröße"), g);
    juce::Component::SafePointer<LevelBedienfeld> ich (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (mehr), [ich] (int w)
    {
        if (ich == nullptr || w == 0) return;
        auto& q = ich->p;
        if (w == 1) q.setzeAllesZurueck(); else if (w == 2) q.nimmKurveWeg(); else if (w == 3) q.kopiereAB(); else if (w >= 100) ich->setSize (breite * (w - 100) / 100, hoehe * (w - 100) / 100); else q.setzeRolle (w - 10);
        ich->aktualisiere(); ich->inhalt.repaint();
    });
}

//==============================================================================
void LevelBedienfeld::aktualisiere()
{
    erg = p.letztesErgebnis();
    if (alle) { if (takt % 5 == 0) spuren.aktualisiere(); }
    else leiste.aktualisiere (erg);
    const bool frei = ! p.gesperrt(), pre = p.wert ("pregain") > 0.5, l = p.lernt();
    for (auto* r : regler) r->setEnabled (frei);
    for (auto* a : auswahlen) a->b.setEnabled (frei);
    for (auto* s : schalter) s->b.setEnabled (frei);
    zurueck.setEnabled (frei && p.kannZurueck()); vor.setEnabled (frei && p.kannVor()); ab.setEnabled (frei); vorlage.setEnabled (frei); gewollt.setEnabled (frei);
    ab.setButtonText (p.abPlatz() == 0 ? "A" : "B");
    sperre.setToggleState (p.gesperrt(), juce::dontSendNotification); sperre.setButtonText (p.gesperrt() ? "Gesperrt" : "Sperren");
    auto matt = [] (juce::Component& c, bool an) { c.setAlpha (an ? 1.0f : 0.4f); };
    matt (spitzen, p.wert ("spitzenAn") > 0.5 || (int) p.wert ("messart") == 2); matt (lowcut, p.wert ("lowcutAn") > 0.5); matt (vunull, (int) p.wert ("messwert") == 1);
    const bool rideAn = p.wert ("ride") > 0.5, stilleAn = p.wert ("stille") > 0.5;
    for (auto* r : { &spanne, &staerke, &weich, &dynamik, &zeitebene, &hoch, &runter, &schutz, &tempoHoch }) matt (*r, rideAn || p.wert ("live") > 0.5);
    matt (musikGrenze, p.wert ("musik") > 0); matt (bassHz, p.wert ("bass") > 0);
    matt (tempoRunter, rideAn && p.wert ("tempoGleich") < 0.5); matt (atmerEmpf, p.wert ("atmer") < -0.1);
    for (auto* r : { &stilleDb, &pauseSchwelle, &pauseKurz, &abstand, &schliessen, &oeffnen, &vorlauf, &nachlauf }) matt (*r, stilleAn);
    for (int i = 0; i < 5; ++i) reiter[i].setToggleState (tab == i, juce::dontSendNotification);
    alleSpuren.setToggleState (alle, juce::dontSendNotification);
    ride.b.setButtonText (rideAn ? "Ride an" : "Ride aus"); stille.b.setButtonText (stilleAn ? "Stille in Pausen an" : "Stille in Pausen aus");
    matt (atmer, p.atmerSuche() >= 0);
    gewollt.setToggleState (p.bearbeitung()->gewollt, juce::dontSendNotification);
    hoerDiff.setToggleState (p.hoeren == LevelProzessor::differenz, juce::dontSendNotification); hoerVorher.setToggleState (p.hoeren == LevelProzessor::vorherGleichLaut, juce::dontSendNotification);
    hoerDiff.setEnabled (blindRunde == 0); hoerVorher.setEnabled (blindRunde == 0); if (blindRunde > 0) hoerVorher.setToggleState (false, juce::dontSendNotification);
    blind.setButtonText (blindRunde > 0 ? "Abbrechen" : "Blindtest"); blindMit.setEnabled (blindRunde > 0); blindOhne.setEnabled (blindRunde > 0);
    vorlage.setButtonText (p.vorlagenName());
    auto* erkannt = p.hatVorlage() ? nullptr : Vorlagen::erkenne (p.spurname());
    vorschlag.setVisible (erkannt != nullptr && ! alle && frei); if (erkannt != nullptr) vorschlag.setButtonText (U8 ("Vorschlag: ") + U8 (erkannt->name).upToFirstOccurrenceOf (",", false, false));

    lernen.setButtonText (l ? U8 ("Lernen beenden") : p.hatGelernt() ? "Neu lernen" : "Lernen"); lernen.setToggleState (l, juce::dontSendNotification);
    abschnitt.setEnabled (p.hatGelernt() && ! l);
    const double unterschied = pre ? erg.gain : erg.gain - p.wert ("gain");
    const bool neu = erg.genug && (std::abs (unterschied) > Verbund::gleichGenug || (p.neuesNichtAngewendet() && p.rolle() == 0));
    anwenden.setButtonText (pre ? U8 ("In Cubase eingetragen") : l ? U8 ("Vorläufig anwenden") : p.gruppe() > 0 ? "Auf die ganze Gruppe anwenden" : "Anwenden");
    anwenden.setTooltip (pre ? U8 ("Klick hier, nachdem du den Wert in Cubase eingetragen hast. Das Plugin rechnet ihn dann ein, ohne neues Lernen.") : U8 ("Stellt den Gain auf das Ziel und schaltet Ride und Pausen auf das neu Gelernte um. Erst jetzt ändert sich der Klang."));
    anwenden.setEnabled (frei && neu);

    if (const auto j = juce::Time::getMillisecondCounter(); tab == 0 && (echtGelesen == 0 || j - echtGelesen > 3000)) { echtGelesen = juce::jmax (1u, j); Spurdaten::Regelung r; const bool da = p.platzNummer() >= 0 && Spurdaten::liesRegelung (Verzeichnis::kopf().plaetze[p.platzNummer()].kanalUid.lies(), r); if (da != echtDa || std::abs (r.schnitt - echt.schnitt) > 0.04f || std::abs (r.von - echt.von) > 0.04f) { echtDa = da; echt = r; repaint(); } }
    // preview of the compressor and the dynamics after the ride
    const auto* k = leiste.kurve(); std::vector<float> kw { (float) p.wert ("kSchwelle"), (float) p.wert ("kRatio"), (float) p.wert ("kKnie"), (float) erg.gain, (float) p.wert ("gain"), rideAn ? 1.0f : 0.0f, stilleAn ? 1.0f : 0.0f, tab == 3 ? 1.0f : 0.0f };
    if (k != schwankungFuer || kw != schwankungWerte)
    {
        schwankungFuer = k; schwankungWerte = kw; schwankung = {}; vorSpanne = nachSpanne = 0;
        if (k != nullptr && ! k->einheiten.empty())
        {
            const double g = (p.neuesNichtAngewendet() ? erg.gain : p.wert ("gain")) + p.preGain();
            if (tab == 3) ergNach = p.nachher (*k, p.neuesNichtAngewendet() ? erg.gain : p.wert ("raster") > 0.5 ? std::round (p.wert ("gain") / Pegel::rasterDb) * Pegel::rasterDb : p.wert ("gain"));
            schwankung = Pegel::schwankung (*k, { p.wert ("kSchwelle"), p.wert ("kRatio"), p.wert ("kKnie") }, g, rideAn && ! p.bearbeitung()->gewollt);
            std::vector<float> a, b; for (auto& e : k->einheiten) { a.push_back (e.pegel); b.push_back (e.pegel + e.hand + e.musik + (rideAn && ! p.bearbeitung()->gewollt ? e.ride : 0.0f)); }
            std::sort (a.begin(), a.end()); std::sort (b.begin(), b.end()); auto q = [] (const std::vector<float>& v, double x) { return (double) v[(size_t) (x * (double) (v.size() - 1))]; };
            vorSpanne = q (a, 0.95) - q (a, 0.05); nachSpanne = q (b, 0.95) - q (b, 0.05);
        }
    }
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
    if (meldungZeit > 0 && --meldungZeit == 0) meldung = {};
    aktualisiere();
    if (! alle) inhalt.repaint (kAnzeige.expanded (4));
    if (takt % 5 == 0) { if (alle) { inhalt.repaint (0, 0, breite, 58); inhalt.repaint (0, 736, breite, 36); } else for (auto r : { juce::Rectangle<int> (0, 0, breite, 58), kPegel, kLernen, kRechts, juce::Rectangle<int> (0, 736, breite, 36) }) inhalt.repaint (r); }
}

//==============================================================================
void LevelBedienfeld::zeichne (juce::Graphics& g)
{
    g.fillAll (C::window);
    g.setColour (C::text); g.setFont (font (20.0f, 2)); g.drawText ("SPATZELINO", 16, 18, 140, 26, juce::Justification::centredLeft);
    g.setColour (C::accent); g.setFont (font (13.0f, 1)); g.drawText ("LEVEL", 142, 20, 60, 24, juce::Justification::centredLeft);
    g.setColour (C::muted); g.setFont (font (14.0f)); g.drawText (p.spurname(), 200, 19, vorschlag.isVisible() ? vorschlag.getX() - 208 : vorlage.getX() - 208, 24, juce::Justification::centredLeft, true);

    if (! alle)
    {
        for (auto& k : { kPegel, kLernen, kRechts }) card (g, k.toFloat());
        titel (g, kPegel, "PEGEL");
        g.setFont (font (12.5f));
        for (auto* r : regler) if (r->isVisible()) { g.setColour (C::muted.withMultipliedAlpha (juce::jmax (0.55f, r->getAlpha()))); g.drawText (r->name, r->getX() - 10, r->getY() - 16, r->getWidth() + 20, 15, juce::Justification::centred); }
        g.setColour (C::muted);
        const int gx = kRechts.getX() + 14, unten = kPegel.getY() + 354;
        const auto hinweis = juce::Rectangle<int> (kPegel.getX() + 8, unten, kPegel.getWidth() - 16, 16);
        if (std::abs (p.preGain()) > 0.001) { g.setColour (C::amber); g.drawText (U8 ("Pre-Gain ") + db (p.preGain(), true) + " dB eingerechnet", hinweis, juce::Justification::centred); }
        else if (p.wert ("raster") > 0.5) { g.setColour (C::amber); g.drawText (U8 ("Raster: wirksam ") + db (std::round (p.wert ("gain") / Pegel::rasterDb) * Pegel::rasterDb, true) + " dB", hinweis, juce::Justification::centred); }
        else if ((int) p.wert ("messart") == 1 && p.wert ("ziel") < -14) g.drawText (U8 ("Bei Anschlag üblich: −10"), hinweis, juce::Justification::centred);
        if (tab == 0)
        {
            g.setColour (C::line); g.fillRect (gx, 606, kRechts.getWidth() - 28, 1);
            g.setColour (C::muted); g.setFont (font (12.0f, 1)); g.drawText ("KOMPRESSOR-VORSCHAU", gx, 612, 200, 16, juce::Justification::centredLeft);
            const int x = gx + 3 * ((kRechts.getWidth() - 28) / 5) + 8; g.setFont (font (12.5f));
            if (echtDa)              // no estimate any more: Dynamik has told what it takes away
            {
                g.setColour (C::muted); g.drawText (U8 ("Dynamik senkt wirklich um"), x, 640, 190, 16, juce::Justification::centredLeft); g.setFont (font (17.0f, 2)); g.setColour (C::value); g.drawText (db (-echt.schnitt) + " dB", x, 660, 90, 22, juce::Justification::centredLeft);
                g.setFont (font (12.5f)); g.setColour (C::muted); g.drawText ("im Mittel, " + db (-echt.bis) + " bis " + db (-echt.von) + " dB", x, 688, 190, 16, juce::Justification::centredLeft);
            }
            else if (schwankung.vorher > 0.05 || schwankung.nachher > 0.05)
            {
                g.setColour (C::muted); g.drawText (U8 ("Reduktion schwankt um"), x, 640, 180, 16, juce::Justification::centredLeft);
                g.setFont (font (17.0f, 2)); g.setColour (C::text); g.drawText (db (schwankung.vorher) + " dB", x, 660, 80, 22, juce::Justification::centredLeft);
                g.setColour (C::muted); g.drawText (U8 ("→"), x + 72, 660, 22, 22, juce::Justification::centredLeft); g.setColour (C::value); g.drawText (db (schwankung.nachher) + " dB", x + 96, 660, 90, 22, juce::Justification::centredLeft);
                g.setFont (font (12.5f)); g.setColour (C::muted); g.drawText (U8 ("im Mittel ") + db (schwankung.mittel) + " dB Reduktion", x, 688, 180, 16, juce::Justification::centredLeft);
            }
            else { g.setColour (C::muted); g.drawFittedText (leiste.kurve() == nullptr ? U8 ("Zeigt nach dem Lernen, wie stark dein Kompressor schwanken wird.") : U8 ("Der Kompressor würde nichts tun: alles liegt unter dem Threshold."), x, 640, 176, 60, juce::Justification::topLeft, 4); }
            rideAnGrenze (g, x);
            if (const auto* k = leiste.kurve(); k != nullptr && rideAktiv() && std::abs (k->ausgleich) > 0.05) { g.setColour (C::muted); g.setFont (font (12.5f)); g.drawText (U8 ("Ausgleich ") + db (k->ausgleich, true) + " dB", gx, 584, kRechts.getWidth() - 28, 16, juce::Justification::centredRight); }
        }
        if (tab == 1)
        {
            g.setColour (C::line); g.fillRect (gx, 606, kRechts.getWidth() - 28, 1); g.setColour (C::muted); g.setFont (font (12.0f, 1)); g.drawText ("ATMER", gx, 612, 200, 16, juce::Justification::centredLeft);
            g.setFont (font (13.0f)); const auto* k = leiste.kurve();
            if (k != nullptr) { double s = 0; for (auto& r : k->stumm) s += r.sek(); g.drawText (juce::String ((int) k->stumm.size()) + U8 (" Pausen, zusammen ") + Zeitleiste::zeit (s) + " min", gx + 186, 368, 270, 20, juce::Justification::centredLeft); }
            g.drawFittedText (U8 ("Atmer direkt vor einem Einsatz gelten als Gesang: Sie werden nie stumm, nur auf Wunsch leiser."), gx + 200, 642, 256, 60, juce::Justification::centredLeft, 3, 1.0f);
        }
        if (tab == 2) { g.setFont (font (12.5f)); g.drawText ("Messwert", gx + 4, 366, 80, 26, juce::Justification::centredLeft); g.drawText ("Messart", gx + 4, 398, 80, 26, juce::Justification::centredLeft); g.drawText ("Stereo", gx + 4, 430, 80, 26, juce::Justification::centredLeft); }
        if (tab == 3) zeichneVergleich (g);
        if (tab == 4)
        {
            auto teil = [&] (int y, const char* t, const char* text, int x, int ty, int h) { if (y > 0) { g.setColour (C::line); g.fillRect (gx, y - 8, kRechts.getWidth() - 28, 1); } g.setColour (C::muted); g.setFont (font (12.0f, 1)); g.drawText (U8 (t), gx, juce::jmax (y, 0), 260, 16, juce::Justification::centredLeft); g.setFont (font (12.5f)); g.drawFittedText (U8 (text), x, ty, kRechts.getRight() - 16 - x, h, juce::Justification::centredLeft, 5, 1.0f); };
            g.setFont (font (12.5f)); g.drawFittedText (U8 ("Regelt sofort, ohne Lernen. Immer etwas zu spät, deshalb nur eine Notlösung."), gx + 150, 360, 310, 36, juce::Justification::centredLeft, 2, 1.0f);
            teil (418, "MUSIK-BEZUG", "Die Spur wird lauter, wo die anderen Spuren lauter sind. Rechnet mit allen angewendeten Instrumenten.", gx + 206, 452, 70);
            teil (540, "BASS-AUSGLEICH", "Nimmt Bass weg, wo du näher am Mikrofon warst. Der einzige Filter im Plugin, wirkt nur an diesen Stellen.", gx + 206, 574, 70);
            teil (656, "RIDE ALS AUTOMATION", "Schreiben: in Cubase W einschalten und abspielen. Danach auf Lesen stellen.", gx + 170, 676, 40);
        }
        zeichneLernen (g);
        zeichneMarken (g);
    }
    // state of the curve and guarantee
    const auto gar = p.garantie(); const int lage = p.lage.load();
    auto f = gar == LevelProzessor::Garantie::stumm ? C::warn : C::value;
    auto t = gar == LevelProzessor::Garantie::stumm ? U8 ("Ungültiges Signal am Eingang: stummgeschaltet") : gar == LevelProzessor::Garantie::bitPerfekt ? (p.fahrt() != nullptr && ! p.fahrt()->pausen.empty() && p.wert ("stille") > 0.5 ? U8 ("Bit-perfekt außerhalb der Pausen") : U8 ("Bit-perfekt: Ausgang gleich Eingang"))
           : gar == LevelProzessor::Garantie::verlustfrei ? U8 ("Verlustfrei: keine Rundung, exakt umkehrbar") : U8 ("Genau eine Rundung pro Sample");
    if (blindRunde > 0) { f = C::accent; t = "Blindtest, Runde " + juce::String (blindRunde) + " von " + juce::String (blindRunden); }
    else if (p.hoeren != LevelProzessor::normal) { f = C::amber; t = p.hoeren == LevelProzessor::differenz ? U8 ("Du hörst nur die Differenz") : U8 ("Du hörst die Spur vorher, gleich laut"); }
    else if (Verbund::zentral() != 0) { f = C::amber; t = U8 ("Zentral abgeschaltet: siehe Alle Spuren"); }
    else if (lage == LevelProzessor::passtNicht) { f = C::warn; t = U8 ("Der Ton passt hier nicht zum Gelernten: nur der feste Gain wirkt"); }
    else if (lage == LevelProzessor::liveWirkt) t = U8 ("Live-Modus regelt");
    else if (lage == LevelProzessor::nimmtAuf) { f = C::amber; t = U8 ("Aufnahme läuft: nur der feste Gain wirkt"); }
    else if (lage == LevelProzessor::keinePosition) { f = C::amber; t = U8 ("Keine Songposition: nur der feste Gain wirkt"); }
    g.setColour (f); g.fillEllipse (18.0f, 746.0f, 8.0f, 8.0f); g.setFont (font (13.0f)); g.setColour (f == C::value ? C::text : f); g.drawText (t, 34, 740, 560, 20, juce::Justification::centredLeft);
    g.setColour (meldung.isNotEmpty() ? C::value : C::muted);
    g.drawText (meldung.isNotEmpty() ? meldung : juce::String (p.isUsingDoublePrecision() ? "64" : "32") + " Bit, " + juce::String (p.getSampleRate() / 1000, 1).replaceCharacter ('.', ',') + " kHz, keine Latenz", 600, 740, 504, 20, juce::Justification::centredRight, true);
}

void LevelBedienfeld::zeichneMarken (juce::Graphics& g)
{
    for (auto* r : regler)
    {
        if (! r->isVisible()) continue;
        const float x = (float) r->getX() + 4, y = (float) r->getY() - 12;
        if (p.abweichend (r->id)) { g.setColour (C::amber); g.fillEllipse (x, y + 1, 5, 5); }
        if (p.hatSchloss (r->id)) { g.setColour (C::accent); const float lx = (float) r->getRight() - 12; g.fillRoundedRectangle (lx, y + 2, 8, 6, 1.5f); juce::Path b; b.addCentredArc (lx + 4, y + 2, 2.6f, 3.2f, 0, -1.57f, 1.57f, true); g.strokePath (b, juce::PathStrokeType (1.3f)); }
    }
}

void LevelBedienfeld::zeichneLernen (juce::Graphics& g)
{
    titel (g, kLernen, "LERNEN");
    if (p.gruppe() > 0) { g.setColour (Uebersicht::gruppenFarbe (p.gruppe())); g.setFont (font (12.0f, 1)); g.drawText ("Gruppe " + juce::String (p.gruppe()) + ", " + juce::String ((int) Verbund::gruppe (p.gruppe()).size()) + " Spuren", kLernen.getRight() - 196, kLernen.getY() + 12, 180, 16, juce::Justification::centredRight); }
    zeichneAnzeige (g);
    const bool l = p.lernt(), da = p.hatGelernt() && erg.aktivSekunden > 0;
    auto z = juce::Rectangle<int> (240, 426, 340, 28);
    g.setFont (font (21.0f, 2));
    if (erg.genug)
    {
        const bool pre = p.wert ("pregain") > 0.5;
        g.setColour (C::text); g.drawText (db (erg.gemessen) + " " + einheit(), z, juce::Justification::centredLeft); g.setColour (C::value); g.drawText (db (erg.gain, true) + " dB", z, juce::Justification::centredRight);
        g.setFont (font (12.5f)); g.setColour (C::muted); z.translate (0, 25); z.setHeight (18);
        g.drawText (U8 ("gemessen, ") + juce::String (juce::roundToInt (erg.aktivSekunden)) + " s aktiv" + (l ? U8 (", vorläufig") : juce::String()), z, juce::Justification::centredLeft);
        g.drawText (pre ? U8 ("in Cubase bei Pre → Gain ändern") : juce::String ("vorgeschlagener Gain"), z, juce::Justification::centredRight);
    }
    else
    {
        g.setColour (C::muted); g.setFont (font (15.0f, 1));
        const auto t = p.rolle() != 0 && ! l ? (Verbund::vorgaenger (p) == nullptr ? U8 ("Kein erstes Level auf dieser Spur gefunden") : U8 ("Beide Instanzen lernen lassen")) : l ? (p.spielt() ? U8 ("Hört zu …") : U8 ("Wartet auf die Wiedergabe")) : p.hatGelernt() ? (erg.nurRauschen ? U8 ("Fast nur Rauschen, kein Vorschlag") : U8 ("Nicht genug gehört")) : juce::String ("Noch nicht gelernt");
        g.drawText (t, z, juce::Justification::centredLeft);
        if (! l && p.hatGelernt() && p.rolle() == 0) { g.setFont (font (12.5f)); g.drawText (U8 ("Bitte eine Stelle abspielen, an der das Instrument spielt."), z.translated (0, 24), juce::Justification::centredLeft); }
    }
    // one hint, the most important one
    juce::String h; auto f = C::amber;
    const bool gleich = std::abs (p.wert ("pregain") > 0.5 ? erg.gain : erg.gain - p.wert ("gain")) < Verbund::gleichGenug;
    if (l) {}
    else if (p.passtNichtBei.load() >= 0) h = U8 ("Ab ") + Zeitleiste::zeit (p.passtNichtBei.load()) + U8 (" passt der Ton nicht mehr zur Kurve. Bitte diesen Abschnitt neu lernen.");
    else if (Verbund::busWartet (p)) h = U8 ("Bus: erst die Einzelspuren anwenden, dann hier lernen.");
    else if (erg.genug && erg.amAnschlag) h = U8 ("Mehr als 48 dB geht nicht. Bitte die Aufnahme prüfen.");
    else if (erg.genug && erg.einzelneSpitze) h = U8 ("Eine einzelne Spitze bei ") + Zeitleiste::zeit (erg.spitzeBei) + U8 (" bremst. Ohne sie wären ") + db (erg.ohneSpitze, true) + U8 (" dB möglich.");
    else if (erg.genug && erg.spitzeBremst) h = U8 ("Spitzen-Schutz: bleibt ") + db (erg.fehltZumZiel) + U8 (" dB unter dem Ziel, damit keine Spitze zu hoch wird.");
    else if (p.neuesNichtAngewendet() && p.fahrt() != nullptr) h = U8 ("Neu gelernt. Bis zum Anwenden gilt noch die alte Kurve.");
    else if (p.filterGeaendert()) { h = U8 ("Low-Cut oder S-Laute geändert: zählt ab dem nächsten Lernen, meist unter 0,5 dB."); f = C::muted; }
    else if (erg.genug && erg.inToleranz) { h = U8 ("Nah genug am Ziel, der Gain bleibt."); f = C::value; }
    else if (erg.genug && gleich && ! p.neuesNichtAngewendet()) { h = "Angewendet. Die Spur liegt auf dem Ziel."; f = C::value; }
    g.setColour (f); g.setFont (font (12.5f)); g.drawFittedText (h, 240, 472, 340, 34, juce::Justification::centredLeft, 2, 0.9f);

    // recording check
    g.setColour (C::line); g.fillRect (240, 512, 340, 1);
    g.setColour (C::muted); g.setFont (font (12.0f, 1)); g.drawText ("AUFNAHME-CHECK", 240, 518, 200, 16, juce::Justification::centredLeft); g.setFont (font (12.0f)); g.drawText (U8 ("meldet nur"), 380, 518, 200, 16, juce::Justification::centredRight);
    int y = 536;
    auto zeile = [&] (const juce::String& n, bool schlecht, const juce::String& gut, const juce::String& text)
    {
        if (p.bearbeitung()->gewollt) schlecht = false;
        g.setColour (! da ? C::muted.withAlpha (0.5f) : schlecht ? C::amber : C::value); const auto k = juce::Rectangle<float> (242, (float) y + 6, 8, 8); if (da) g.fillEllipse (k); else g.drawEllipse (k.reduced (0.5f), 1.2f);
        g.setColour (C::muted); g.setFont (font (12.5f)); g.drawText (n, 258, y, 110, 20, juce::Justification::centredLeft);
        g.setColour (C::text); g.setFont (font (12.5f, 1)); g.drawText (! da ? U8 ("–") : schlecht ? text : gut, 366, y, 214, 20, juce::Justification::centredLeft, true); y += 22;
    };
    zeile (U8 ("Übersteuerung"), erg.uebersteuert, "keine gefunden", juce::String (erg.uebersteuertStellen) + " Stellen");
    zeile ("Gleichspannung", erg.gleichspannung, U8 ("unauffällig"), db (erg.gleichspannungDb) + U8 (" dBFS, Interface prüfen"));
    zeile ("Grundrauschen", erg.rauscht, erg.grundrauschen > -190 ? db (erg.grundrauschen) + " dBFS" : U8 ("keine Pause gehört"), db (erg.grundrauschen) + " dBFS, eher hoch");
    if ((int) p.wert ("messart") == 1) zeile (U8 ("Schläge"), erg.schlagStreuung > 6, "schwanken um " + db (erg.schlagStreuung) + " dB", "schwanken um " + db (erg.schlagStreuung) + " dB, viel");
    else zeile ("Aufnahmepegel", erg.zuLeise, "in Ordnung", "sehr leise, Spitze " + db (erg.hoechsteSpitze));
}

void LevelBedienfeld::zeichneAnzeige (juce::Graphics& g)
{
    const int links = kAnzeige.getX() + 52, b = kAnzeige.getWidth() - 52 - 44;
    auto xp = [&] (double d) { return (float) links + (float) b * (float) ((juce::jlimit (-60.0, 0.0, d) + 60) / 60); };
    auto balken = [&] (int y, float* w, const char* name, float zahl)
    {
        g.setColour (C::muted); g.setFont (font (12.0f)); g.drawText (name, kAnzeige.getX(), y - 3, 50, 16, juce::Justification::centredLeft);
        for (int c = 0; c < 2; ++c)
        {
            juce::Rectangle<float> r ((float) links, (float) (y + c * 6), (float) b, 4.0f);
            g.setColour (C::control); g.fillRoundedRectangle (r, 2.0f); const float e = xp (w[c]);
            if (e > r.getX() + 1) { g.setGradientFill (juce::ColourGradient (C::value.withAlpha (0.7f), r.getX(), 0, w[c] > -1 ? C::warn : C::value, r.getRight(), 0, false)); g.fillRoundedRectangle (r.withRight (e), 2.0f); }
        }
        g.setColour (C::text); g.setFont (font (12.0f, 1)); g.drawText (zahl <= -99 ? U8 ("–") : db (zahl), links + b + 4, y - 3, 40, 16, juce::Justification::centredRight);
    };
    balken (kAnzeige.getY() + 4, anzeigeEin, "Eingang", juce::jmax (anzeigeEin[0], anzeigeEin[1]));
    if (blindRunde == 0) balken (kAnzeige.getY() + 24, anzeigeAus, "Ausgang", halteAus);
    const float zx = xp (p.wert ("ziel")); g.setColour (C::accent); g.fillRect (zx - 0.75f, (float) kAnzeige.getY(), 1.5f, 38.0f);
    g.setFont (font (10.5f)); g.setColour (C::muted);
    for (int d : { -60, -48, -36, -24, -12, 0 }) g.drawText (d == 0 ? "0" : U8 ("−") + juce::String (-d), (int) xp (d) - 16, kAnzeige.getY() + 40, 32, 12, juce::Justification::centred);
    juce::String t; if ((int) p.wert ("messwert") == 1 && anzeigeRms > -90) t = db (anzeigeRms + 3.01 - p.wert ("vunull"), true) + " VU";
    if (blindRunde == 0 && p.lage.load() == LevelProzessor::kurveWirkt) t = p.jetztOffen.load() < 0.5f ? juce::String ("Pause") : "Ride " + db (p.jetztRide.load(), true) + " dB";
    if (p.gruppe() == 0) { g.setColour (C::text); g.setFont (font (12.0f, 1)); g.drawText (t, kLernen.getRight() - 136, kLernen.getY() + 12, 120, 16, juce::Justification::centredRight); }
}

bool LevelBedienfeld::rideAnGrenze (juce::Graphics& g, int)
{
    // the real shortest time, if "instant" cannot be reached
    const auto* k = leiste.kurve();
    if (k == nullptr || p.wert ("ride") < 0.5 || p.wert ("tempoHoch") >= k->instantMs) return false;
    g.setColour (C::muted); g.setFont (font (12.0f)); g.drawText (U8 ("wirklich ") + juce::String (juce::roundToInt (k->instantMs)) + " ms", tempoHoch.getX() - 6, tempoHoch.getBottom(), tempoHoch.getWidth() + 12, 14, juce::Justification::centred);
    return true;
}

void LevelBedienfeld::zeichneVergleich (juce::Graphics& g)
{
    const int x = kRechts.getX() + 18; int y = 392;
    g.setFont (font (12.0f)); g.setColour (C::muted);
    g.drawText ("Vorher", x + 200, y - 24, 100, 16, juce::Justification::centredRight); g.drawText ("Nachher", x + 330, y - 24, 110, 16, juce::Justification::centredRight);
    const bool da = p.hatGelernt() && erg.aktivSekunden > 0;
    const bool k = leiste.kurve() != nullptr;
    auto zeile = [&] (const juce::String& n, double a, double b, const char* e, bool zeig = true)
    {
        g.setColour (C::muted); g.setFont (font (13.5f)); g.drawText (n, x, y, 210, 22, juce::Justification::centredLeft); g.setColour (C::text); g.setFont (font (13.5f, 1));
        g.drawText (da && zeig ? db (a) + e : U8 ("–"), x + 200, y, 100, 22, juce::Justification::centredRight); g.drawText (da && zeig ? db (b) + e : U8 ("–"), x + 330, y, 110, 22, juce::Justification::centredRight); y += 29;
    };
    zeile ("Laute Stellen (RMS)", erg.laut, ergNach.laut, " dBFS", k); zeile ("Leise Stellen (RMS)", erg.leise, ergNach.leise, " dBFS", k); zeile (U8 ("Höchste Spitze"), erg.hoechsteSpitze, ergNach.hoechsteSpitze, " dBFS", k);
    zeile (U8 ("Unterschied der Phrasen"), vorSpanne, nachSpanne, " dB", k); zeile (U8 ("Schwankung am Kompressor"), schwankung.vorher, schwankung.nachher, " dB", k);
    g.setColour (C::muted); g.setFont (font (12.5f));
    g.drawFittedText (U8 ("„Unterschied der Phrasen“ zeigt, was der Ride verändert. Lautstärke täuscht: Zum Anhören deshalb „Vorher, gleich laut“ benutzen."), x, 540, 440, 34, juce::Justification::topLeft, 2, 1.0f);
    g.setColour (C::text); g.setFont (font (13.0f)); g.drawText (blindRunde > 0 ? "Runde " + juce::String (blindRunde) + U8 (": Was hörst du?") : blindText, x, 582, 440, 20, juce::Justification::centredLeft, true);
    g.setColour (C::muted); g.setFont (font (12.0f, 1)); g.drawText (U8 ("ABHÖREN"), x, 660, 200, 16, juce::Justification::centredLeft);
}
