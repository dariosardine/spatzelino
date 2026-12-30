#include "Vorlagen.h"
using namespace Dyn;
namespace Dynamik::Vorlagen
{
namespace
{
struct Stufe { int verhalten; double schwelle, ratio, knee, attack, release, mix = 100; std::vector<std::pair<int, double>> mehr {}; int art = artKompressor; };    // mehr: >= 0 extra value, < 0 fixed value -(n+1)
struct Fertig { const char *name, *gruppe, *worte, *satz; bool spitze; std::vector<Stufe> stufen; };
constexpr int F (int fest) { return -(fest + 1); }
// First guesses from common practice, not yet judged on many tracks. "spitze": the threshold counts from the peaks of the hits.
Stufe opto (double ratio) { return { vEigen, -4, ratio, 1, 20, 300, 100, { { F (rErkennung), 2 }, { F (rHoerpunkt), 100 }, { zFenster, 1 }, { zKneeForm, 1 }, { zTempoGr, 100 }, { zGedaechtnis, 56 }, { zStufen, 1 }, { zNeigung, 0.2 } } }; }
Stufe fet (double ratio, double schwelle, double attack, double release) { return { vEigen, schwelle, ratio, 3, attack, release, 100, { { F (rErkennung), 1 }, { F (rHoerpunkt), 100 }, { zGedaechtnis, 30 }, { zStufen, 1 } } }; }
Stufe roehre (double drive) { return { 0, 0, 1, 0, 0, 0, 100, { { F (fDrive), drive }, { zFarbe, 0 } }, artFaerbung }; }
Stufe rauh (double drive, double folgt) { return { 0, 0, 1, 0, 0, 0, 100, { { F (fDrive), drive }, { F (fRegelung), folgt }, { zFarbe, 1 } }, artFaerbung }; }
const std::vector<Fertig>& liste()
{
    static const std::vector<Fertig> l {
        { "Lead Vocal, Pop", "Gesang", "stimme vocal nah dicht", "Erst die Spitzen, dann die Dichte. Zwei sanfte Stufen statt einer harten.", false, { { vStimme, 4, 4, 6, 1, 60 }, { vOpto, -4, 2.5, 12, 12, 150 } } },
        { "Lead Vocal, Intim", "Gesang", "stimme leise ballade", "Eine weiche Stufe, die mitatmet.", false, { { vRoehrenOpto, -4, 2, 18, 15, 200 } } },
        { "Lead Vocal, Druck", "Gesang", "stimme rock laut", "Schnell und fest, danach Gleichmaß.", false, { { vKlassisch, 0, 6, 4, 0.8, 50 }, { vOpto, -6, 3, 10, 10, 140 } } },
        { "Rap", "Gesang", "stimme hiphop dicht", "Jede Silbe steht vorn.", false, { { vStimme, -2, 5, 6, 0.6, 45 }, { vVielseitig, -6, 2, 12, 8, 90 } } },
        { "Backing Vocals", "Gesang", "chor stimme background", "Hält alle Stimmen in einem engen Band hinter der Hauptstimme.", false, { { vGeschmeidig, -6, 4, 12, 8, 120 } } },
        { "Stimme parallel", "Gesang", "stimme parallel new york", "Starke Kompression auf einem Parallelweg. Die Stimme bleibt lebendig, das Leise kommt nach vorn.", false, { { vKlassisch, -14, 8, 6, 1, 80, 100, { { zWeg, 1 } } } } },
        { "Kick, mehr Anschlag", "Drums", "bassdrum punch kick in", "Lässt den Klick durch und senkt den Rest.", true, { { vDruckvoll, -10, 4, 3, 20, 80 } } },
        { "Kick, gleichmäßig", "Drums", "bassdrum", "Gleicht laute und leise Schläge an.", true, { { vSauber, -8, 3, 6, 3, 120 } } },
        { "Snare, knackig", "Drums", "snare top punch", "Attack lang genug für den Knall, Release vor dem nächsten Schlag.", true, { { vDruckvoll, -10, 4, 4, 12, 90 } } },
        { "Snare, dick", "Drums", "snare bottom körper", "Holt Kessel und Teppich hoch.", true, { { vKlassisch, -14, 5, 4, 2, 60 } } },
        { "Toms", "Drums", "tom floor", "Hält die Toms gleich groß.", true, { { vDruckvoll, -10, 3, 6, 15, 150 } } },
        { "Overheads", "Drums", "becken oh", "Nur ein Hauch. Hört nicht auf die Kick.", true, { { vGeschmeidig, -18, 1.8, 12, 20, 200, 100, { { F (rLow), 200 } } } } },
        { "Raum, laut", "Drums", "room ambience explosion", "Zieht den Raum zwischen den Schlägen hoch.", true, { { vKlassisch, -20, 10, 3, 2, 70, 60 } } },
        { "Drum-Bus, Kleber", "Drums", "bus glue", "Verbindet das Set zu einer Bewegung.", true, { { vBus, -17, 2, 6, 25, 120, 100, { { F (rLow), 90 } } } } },
        { "Drums parallel", "Drums", "parallel new york zerquetscht", "Zerdrückte Kopie auf einem Parallelweg.", true, { { vKlassisch, -24, 10, 2, 5, 90, 100, { { zWeg, 1 } } } } },
        { "Percussion", "Drums", "shaker conga bongo", "Zähmt einzelne laute Schläge.", true, { { vVielseitig, -6, 3, 6, 2, 60 } } },
        { "E-Bass, fest", "Bass", "bassgitarre finger", "Steht wie eine Wand. Hold hält den tiefsten Ton sauber.", false, { { vStimme, 2, 4, 6, 4, 80, 100, { { F (rHold), 12 } } }, { vOpto, -3, 3, 12, 20, 200 } } },
        { "Slap-Bass", "Bass", "bassgitarre slap", "Fängt die Slaps, lässt den Ton.", false, { { vKlassisch, 4, 6, 4, 0.8, 60 }, { vVielseitig, -4, 2.5, 8, 15, 120 } } },
        { "Synth-Bass", "Bass", "808 sub", "Wenig, nur gegen Ausreißer.", false, { { vSauber, 0, 2, 12, 20, 150, 100, { { F (rHold), 15 } } } } },
        { "Akustikgitarre", "Gitarre", "western strumming picking", "Beruhigt laute Schläge, der Anschlag bleibt.", false, { { vVielseitig, 0, 2.5, 10, 12, 110 } } },
        { "E-Gitarre, clean", "Gitarre", "funk chords", "Mehr Ton nach dem Anschlag.", false, { { vDruckvoll, -4, 3, 8, 15, 100 } } },
        { "E-Gitarre, verzerrt", "Gitarre", "rock chords", "Verzerrte Gitarren sind schon dicht. Hier wird nur der Bass vom Abdämpfen gehalten.", false, { { vGeschmeidig, 2, 1.5, 18, 20, 150 } } },
        { "Klavier", "Tasten", "piano flügel", "Sanft, ohne Pumpen.", false, { { vGeschmeidig, 0, 2, 18, 20, 220 } } },
        { "Flächen und Streicher", "Tasten", "pad strings orgel", "Hält das Niveau, der Ausdruck bleibt.", false, { { vRoehre, 0, 1.5, 24, 40, 400 } } },
        { "Bläser", "Tasten", "saxophon trompete brass", "Rundet laute Töne ab.", false, { { vRoehrenOpto, 0, 2.5, 12, 8, 160 } } },
        { "Musik-Bus", "Busse", "glue instrumente", "Etwa 1 bis 2 dB, damit alles zusammen atmet.", false, { { vBus, 0, 1.5, 10, 30, 150, 100, { { F (rLow), 100 } } } } },
        { "Summe, unauffällig", "Busse", "master mastering", "So wenig Bewegung wie möglich.", false, { { vMastering, -1, 1.5, 12, 30, 200, 100, { { F (rLow), 80 } } } } },
        { "Summe, Mitte und Seite", "Busse", "master ms breit", "Die Mitte wird ruhiger, die Seiten bleiben offen.", false, { { vMastering, -1, 1.6, 12, 30, 200, 100, { { F (rWirk), 1 }, { F (rLow), 80 } } } } },
        { "Pumpen im Viertel", "Effekt", "sidechain edm ducking", "Duckt auf jede Viertel, ganz ohne Kick. Raster in der Ansicht „Labor“.", false, { { vPumpen, -999, 4, 0, 1, 250, 100, { { zQuelle, qRaster }, { zRaster, 10 }, { zImpuls, 30 }, { F (rReichweite), 8 } } } } },
        { "Weicht dem Sidechain", "Effekt", "ducking kick bass", "Wird leiser, wenn am Sidechain-Eingang etwas spielt. Den Eingang in Cubase einschalten.", false, { { vSauber, -12, 3, 6, 3, 120, 100, { { zQuelle, qSidechain1 }, { F (rReichweite), 6 } } } } },
        // Fitted to free recordings of a real LA-2A (SignalTrain LA2A 1.1, Colburn and Hawley, CC BY 4.0), see docs/DYNAMIK.md
        { "Opto Röhre, Compress", "Vorbilder", "la2a la-2a opto gesang bass leveling", "Bewegt sich wie ein gemessener LA-2A in Stellung Compress. „Threshold“ ist sein Regler Peak Reduction.", false, { opto (3.33), roehre (1) } },
        { "Opto Röhre, Limit", "Vorbilder", "la2a la-2a opto limit", "Bewegt sich wie ein gemessener LA-2A in Stellung Limit.", false, { opto (4.76), roehre (1) } },
        { "FET Schwarz, 4:1", "Vorbilder", "1176 fet gesang drums bass", "Zeiten und Ratio aus dem Handbuch des 1176, nicht an einem Gerät gemessen. Attack 0,02 bis 0,8 ms, Release 50 bis 1100 ms.", false, { fet (4, 2, 0.4, 250), rauh (3, 0) } },
        { "FET Schwarz, 20:1", "Vorbilder", "1176 fet limit", "Die harte Stellung. Zeiten aus dem Handbuch, nicht an einem Gerät gemessen.", false, { fet (20, 5, 0.2, 200), rauh (3, 25) } },
        { "FET Schwarz, alle Tasten", "Vorbilder", "1176 all buttons raum drums parallel", "Übertrieben und rau, gut leise dazugemischt. Nach Beschreibungen gebaut, nicht an einem Gerät gemessen.", false, { fet (14, 0, 0.8, 60), rauh (8, 60) } },
        { "Nur Extreme", "Effekt", "leiser umgekehrt negativ", "Negative Ratio: Lautes wird leiser als Leises.", false, { { vKlassisch, -6, -3, 4, 5, 120 } } } };
    return l;
}
juce::File favoritenDatei() { return ordner().getChildFile ("Favoriten.txt"); }
}
juce::File ordner() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Spatzelino/Dynamik/Presets"); }
std::vector<Eintrag> alle()
{
    std::vector<Eintrag> e; int nr = 0; for (auto& f : liste()) e.push_back ({ u (f.name), u (f.gruppe), u (f.worte), u (f.satz), false, {}, nr++ });
    auto d = ordner().findChildFiles (juce::File::findFiles, false, "*.xml"); d.sort();
    for (auto& x : d) if (const auto q = juce::parseXML (x); q != nullptr && q->hasTagName ("SpatzelinoPreset")) e.push_back ({ q->getStringAttribute ("name"), "Eigene", q->getStringAttribute ("stichworte"), q->getStringAttribute ("stichworte"), true, x, -1 });
    return e;
}
void lade (Prozessor& p, const Eintrag& e)
{
    p.merkeStand(); bool level = false; const double pegel = p.arbeitspegel (level);
    if (e.eigene)
    {
        const auto q = juce::parseXML (e.datei); Prozessor::Stand s; if (q == nullptr || ! Prozessor::ausText (q->getAllSubText(), s)) return;
        const double weiter = pegel - q->getDoubleAttribute ("arbeitspegel", pegel); const auto& sk = festeSkala (artKompressor, rThreshold);
        for (int m = 0; m < module; ++m) { if ((int) festeSkala (artKompressor, rArt).wert (s.n[(size_t) modulRegler (m, rArt)]) != artKompressor) continue; auto& n = s.n[(size_t) modulRegler (m, rThreshold)]; if (sk.wert (n) < 0) n = (float) sk.norm (juce::jlimit (-80.0, 0.0, sk.wert (n) + weiter)); }
        p.lade (s, false); p.merkeStand(); return;
    }
    if (! juce::isPositiveAndBelow (e.nr, (int) liste().size())) return;
    const auto& f = liste()[(size_t) e.nr]; auto s = Prozessor::start(); int m = 0;
    for (auto& t : f.stufen)
    {
        const auto setze = [&] (int k, double v) { s.n[(size_t) modulRegler (m, k)] = (float) festeSkala (t.art, k).norm (v); };
        if (t.art != artKompressor) { const ModulWerte w (t.art); for (int k = 0; k < festeJeModul; ++k) if (festBenutzt (t.art, k)) setze (k, w.f[(size_t) k]); setze (rArt, t.art); setze (rMix, t.mix); for (auto& [w1, v] : t.mehr) if (w1 >= 0) s.z[(size_t) m][(size_t) w1] = v; else setze (-w1 - 1, v); ++m; continue; }
        const double bezug = level ? pegel : f.spitze ? -10 : -18;
        setze (rArt, artKompressor); setze (rVerhalten, t.verhalten); setze (rThreshold, t.schwelle < -900 ? -12 : juce::jlimit (-80.0, 0.0, bezug + t.schwelle)); setze (rRatio, 1 - 1 / t.ratio); setze (rKnee, t.knee); setze (rAttack, t.attack); setze (rRelease, t.release); setze (rMix, t.mix);
        for (auto& [w, v] : t.mehr) if (w >= 0) s.z[(size_t) m][(size_t) w] = v; else setze (-w - 1, v);
        ++m;
    }
    p.lade (s, false); p.merkeStand();
}
bool speichere (Prozessor& p, const juce::String& name, const juce::String& worte)
{
    if (name.trim().isEmpty()) return false; bool level = false; juce::XmlElement x ("SpatzelinoPreset"); x.setAttribute ("name", name.trim()); x.setAttribute ("stichworte", worte.trim()); x.setAttribute ("arbeitspegel", p.arbeitspegel (level));
    x.addTextElement (Prozessor::alsText (p.jetzt())); ordner().createDirectory(); return x.writeTo (ordner().getChildFile (juce::File::createLegalFileName (name.trim()) + ".xml"));
}
void loesche (const Eintrag& e) { if (e.eigene && e.datei.isAChildOf (ordner())) e.datei.moveToTrash(); }
bool favorit (const juce::String& n) { juce::StringArray z; z.addLines (favoritenDatei().loadFileAsString()); return z.contains (n); }
void setzeFavorit (const juce::String& n, bool an) { juce::StringArray z; z.addLines (favoritenDatei().loadFileAsString()); z.removeEmptyStrings(); z.removeString (n); if (an) z.add (n); ordner().createDirectory(); favoritenDatei().replaceWithText (z.joinIntoString ("\n")); }
}
