// Tests of Spatzelino Level. Call: LevelTests [path of the .vst3] [folder for pictures]
#include "LevelProzessor.h"
#include "LevelBedienfeld.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstring>
#include <random>
#include <chrono>
using namespace Pegel;

static int fehler = 0, geprueft = 0;
static void pruefe (bool ok, const juce::String& was)
{
    ++geprueft; if (! ok) ++fehler;
    if (! ok || ! was.startsWith ("~")) std::cout << (ok ? "  ok      " : "  FEHLER  ") << was << std::endl;
}
static const double raten[] = { 44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000, 705600, 768000 };

struct Abspieler : juce::AudioPlayHead
{
    std::int64_t pos = 0; bool spielt = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setTimeInSamples (pos); i.setIsPlaying (spielt); return i; }
};
using Klang = std::function<double (double t, int kanal)>;

template <typename T> static void spiele (juce::AudioProcessor& p, Abspieler& a, double rate, double sekunden, const Klang& k, int block = 512, juce::AudioBuffer<T>* aus = nullptr, double ab = 0)
{
    juce::MidiBuffer m; const int kan = p.getMainBusNumInputChannels();
    const auto n = (std::int64_t) (sekunden * rate); const auto start = (std::int64_t) (ab * rate);
    if (aus != nullptr) aus->setSize (kan, (int) n);
    juce::AudioBuffer<T> b (kan, block);
    for (std::int64_t i = 0; i < n; i += block)
    {
        const int l = (int) std::min<std::int64_t> (block, n - i);
        b.setSize (kan, l, false, false, true);
        for (int c = 0; c < kan; ++c) for (int j = 0; j < l; ++j) b.setSample (c, j, (T) k ((double) (start + i + j) / rate, c));
        a.pos = start + i;
        p.processBlock (b, m);
        if (auto* lp = dynamic_cast<LevelProzessor*> (&p)) if (i / block % 50 == 0) lp->lerner.pflegeSpeicher();
        if (aus != nullptr) for (int c = 0; c < kan; ++c) aus->copyFrom (c, (int) i, b, c, 0, l);
    }
}
static void setze (LevelProzessor& p, const char* id, float w) { auto* q = p.werte.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (w)); }
static Klang sinus (double db, double hz = 1000) { return [=] (double t, int) { return inFaktor (db) * std::sin (juce::MathConstants<double>::twoPi * hz * t); }; }

static Ergebnis lerne (LevelProzessor& p, const Klang& k, double sekunden = 12, double rate = 48000, int block = 512, double ab = 0)
{
    static Abspieler a; p.setPlayHead (&a); a.pos = (std::int64_t) (ab * rate);
    p.setProcessingPrecision (juce::AudioProcessor::doublePrecision); p.setRateAndBufferSizeDetails (rate, block); p.prepareToPlay (rate, block);
    p.lerneNeu(); spiele<double> (p, a, rate, sekunden, k, block, nullptr, ab); p.beendeLernen();
    return p.ergebnis();
}

template <typename T> static void bitgenau (const char* name)
{
    for (double rate : raten)
    {
        LevelProzessor p; Abspieler a; p.setPlayHead (&a);
        p.setProcessingPrecision (sizeof (T) == 8 ? juce::AudioProcessor::doublePrecision : juce::AudioProcessor::singlePrecision);
        p.prepareToPlay (rate, 512);
        std::mt19937_64 z (5); std::uniform_real_distribution<double> u (-1, 1);
        juce::AudioBuffer<T> e (2, 512), b; juce::MidiBuffer m;
        auto lauf = [&] (double faktor, bool gleich) { bool ok = true;
            for (int r = 0; r < 40; ++r)
            {
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) e.setSample (c, i, (T) (u (z) * std::pow (10.0, -(double) (z() % 12))));
                e.setSample (0, 1, std::numeric_limits<T>::denorm_min()); e.setSample (1, 2, (T) -0.0);
                b.makeCopyOf (e); p.processBlock (b, m); a.pos += 512;
                if (r < 39 && ! gleich && r * 512 < rate * 0.03) continue;          // ramp after the change
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { const T soll = (T) ((double) e.getSample (c, i) * faktor); const T ist = b.getSample (c, i); ok = ok && std::memcmp (&soll, &ist, sizeof (T)) == 0; }
            } return ok; };
        const auto n = juce::String (name) + ", " + juce::String (rate / 1000, 1) + " kHz: ";
        pruefe (lauf (1, true), "~" + n + "frisch eingefuegt bit-perfekt");
        p.lerneNeu(); pruefe (lauf (1, true), "~" + n + "beim Lernen bit-perfekt"); p.beendeLernen();
        p.fensterOffen = true; pruefe (lauf (1, true), "~" + n + "mit offenem Fenster bit-perfekt"); p.fensterOffen = false;
        setze (p, "gain", -7.35f); p.reset(); pruefe (lauf (faktor ((double) p.werte.getRawParameterValue ("gain")->load(), false), true), "~" + n + "genau eine Rundung");
        setze (p, "bypass", 1); p.reset(); pruefe (lauf (1, true), "~" + n + "Bypass bit-perfekt"); setze (p, "bypass", 0);
        setze (p, "raster", 1); setze (p, "gain", 12.04f); p.reset(); pruefe (lauf (4, true), "~" + n + "Raster ist exakt Faktor 4");
        setze (p, "gain", 0); setze (p, "raster", 0); p.reset(); pruefe (lauf (1, true), "~" + n + "zurueck auf 0 dB bit-perfekt");
    }
    std::cout << "  (" << name << ": 10 Abtastraten geprueft)" << std::endl;
}

static void messung()
{
    for (double rate : raten)
    {
        const auto n = juce::String (rate / 1000, 1) + " kHz: ";
        LevelProzessor p; auto e = lerne (p, sinus (-24), 4, rate, 1024);
        pruefe (std::abs (e.gemessen - -27.01) < 0.02, "~" + n + "RMS eines Sinus " + juce::String (e.gemessen, 3));
        setze (p, "messwert", 1); e = p.ergebnis(); pruefe (std::abs (e.gemessen - -24) < 0.1, "~" + n + "VU eines Sinus " + juce::String (e.gemessen, 3));
        setze (p, "messwert", 2); e = p.ergebnis(); pruefe (std::abs (e.gemessen - -24) < 0.05, "~" + n + "Peak " + juce::String (e.gemessen, 3));
        // BS.1770: 997 Hz stereo, both channels -24 dBFS = -24.0 LUFS
        LevelProzessor q; e = lerne (q, sinus (-24, 997), 6, rate, 777); setze (q, "messwert", 5); e = q.ergebnis();
        pruefe (std::abs (e.gemessen - -24) < 0.05, "~" + n + "LUFS " + juce::String (e.gemessen, 3));
        p.wendeAn(); setze (p, "messwert", 0); p.wendeAn();
        juce::AudioBuffer<double> aus; Abspieler a; p.setPlayHead (&a); p.reset(); spiele<double> (p, a, rate, 1, sinus (-24), 512, &aus);
        pruefe (std::abs (inDb (aus.getRMSLevel (0, 0, aus.getNumSamples())) - -18) < 0.02, "~" + n + "Ziel getroffen " + juce::String (inDb (aus.getRMSLevel (0, 0, aus.getNumSamples())), 3));
    }
    std::cout << "  (RMS, VU, Peak, LUFS und Zieltreffer bei 10 Abtastraten geprueft)" << std::endl;
    // the block size does not matter
    LevelProzessor a, b; const Klang k = [] (double t, int c) { return 0.2 * std::sin (900 * t + c) * (std::fmod (t, 3) < 2 ? 1 : 0.02); };
    pruefe (juce::exactlyEqual (lerne (a, k, 9, 44100, 64).gemessen, lerne (b, k, 9, 44100, 2048).gemessen), "Blockgroesse aendert die Messung nicht");
}

static double rauschen (double t, int c) { return std::fmod (std::abs (std::sin (t * 91.17 + c * 3.1) * 43758.5453), 1.0) * 2 - 1; }

static void musik()
{
    {   // quiet verse, loud chorus: the chorus counts
        LevelProzessor p; const auto e = lerne (p, [] (double t, int) { return std::sin (2000 * t) * inFaktor (t < 60 ? -36 : -20); }, 80);
        pruefe (std::abs (e.gemessen - -23.01) < 0.1, "Leise Strophe zieht den Wert nicht herunter: " + juce::String (e.gemessen, 2));
        pruefe (std::abs ((e.laut - e.leise) - 16) < 0.5, "Dynamik richtig angezeigt: " + juce::String (e.laut - e.leise, 1) + " dB");
    }
    {   // piano only in the outro, 4 s of 200 s
        LevelProzessor p; const auto e = lerne (p, [] (double t, int) { return t < 196 ? 0.0 : std::sin (2000 * t) * inFaktor (-30); }, 200);
        pruefe (e.genug && std::abs (e.gemessen - -33.01) < 0.1, "Klavier nur im Outro: " + juce::String (e.gemessen, 2));
        pruefe (e.aktivSekunden < 4.5, "Stille zaehlt nicht mit: " + juce::String (e.aktivSekunden, 1) + " s aktiv");
    }
    {   LevelProzessor p; const auto e = lerne (p, [] (double, int) { return 0.0; }, 10);
        pruefe (! e.genug && ! p.wendeAn() && p.wert ("gain") == 0, "Stille: kein Vorschlag, nichts wird geraten"); }
    {   LevelProzessor p; const auto e = lerne (p, [] (double t, int) { return t > 5 && t < 5.4 ? std::sin (2000 * t) * 0.3 : 0.0; }, 10);
        pruefe (! e.genug, "Nur 0,4 s Ton: nicht genug gehoert"); }
    {   // drum hits: 40 strong ones, one much louder, ghost notes and bleed in between
        const Klang k = [] (double t, int) { const int nr = (int) (t / 0.25); const double s = t - nr * 0.25; const double a = nr == 20 ? -6 : nr % 2 == 0 ? -16 + (nr % 6) * 0.3 : -34; return inFaktor (a) * std::cos (400 * s) * std::exp (-s * 40) + 0.0005 * rauschen (t, 0); };
        LevelProzessor p; setze (p, "messart", 1); setze (p, "ziel", -10); setze (p, "spitzenAn", 0); const auto e = lerne (p, k, 20);
        pruefe (std::abs (e.gemessen - -15.4) < 0.4, "Anschlag: typischer kraeftiger Schlag, nicht der eine lauteste: " + juce::String (e.gemessen, 2));
        pruefe (std::abs (e.gain - 5.4) < 0.4, "Anschlag: Gain " + juce::String (e.gain, 2));
        setze (p, "spitzenAn", 1); const auto f = p.ergebnis();
        pruefe (f.spitzeBremst && f.hoechsteSpitze + f.gain <= -6 + 1e-6 && f.hoechsteSpitze + f.gain > -6.02, "Spitzen-Schutz: hoechste Spitze landet genau auf der Grenze: " + juce::String (f.hoechsteSpitze + f.gain, 3));
        setze (p, "raster", 1); const auto h = p.ergebnis(); pruefe (h.hoechsteSpitze + h.gain <= -6 + 1e-6, "Spitzen-Schutz gilt auch im Raster");
    }
    {   // looping the same part four times changes nothing
        const Klang k = [] (double t, int) { return std::sin (2000 * t) * inFaktor (t < 4 ? -20 : -30); };
        LevelProzessor p, q; const auto eins = lerne (p, k, 10);
        Abspieler a; q.setPlayHead (&a); q.setProcessingPrecision (juce::AudioProcessor::doublePrecision); q.prepareToPlay (48000, 512); q.lerneNeu();
        spiele<double> (q, a, 48000, 10, k); for (int i = 0; i < 4; ++i) spiele<double> (q, a, 48000, 2, k, 512, nullptr, 6); q.beendeLernen();
        pruefe (std::abs (q.ergebnis().leise - eins.leise) < 0.05 && std::abs (q.ergebnis().aktivSekunden - eins.aktivSekunden) < 0.02, "Loop zaehlt nicht doppelt");
    }
    {   // left louder than right
        const Klang k = [] (double t, int c) { return std::sin (2000 * t) * inFaktor (c == 0 ? -20 : -26); };
        LevelProzessor p; pruefe (std::abs (lerne (p, k).gemessen - -23.01) < 0.05, "Stereo: lauterer Kanal"); setze (p, "stereo", 1);
        pruefe (std::abs (p.ergebnis().gemessen - 10 * std::log10 ((std::pow (10, -2.301) + std::pow (10, -2.901)) / 2)) < 0.05, "Stereo: Durchschnitt");
    }
    {   // measuring filters do not touch the sound and do their job
        const Klang k = [] (double t, int) { return 0.3 * std::sin (juce::MathConstants<double>::twoPi * 25 * t) + 0.05 * std::sin (juce::MathConstants<double>::twoPi * 1000 * t); };
        LevelProzessor p; setze (p, "lowcutAn", 1); setze (p, "lowcut", 200); const auto e = lerne (p, k);
        pruefe (std::abs (e.gemessen - inDb (0.05 / std::sqrt (2.0))) < 0.5, "Mess-Low-Cut blendet Rumpeln aus: " + juce::String (e.gemessen, 2));
        setze (p, "lowcut", 100); pruefe (p.filterGeaendert(), "Geaenderter Filter wird gemeldet");
        LevelProzessor s; setze (s, "slaute", 100); const auto z = lerne (s, [] (double t, int) { return 0.05 * std::sin (6000 * t) + (std::fmod (t, 1) > 0.7 ? 0.4 * std::sin (2 * 3.14159265 * 9000 * t) : 0.0); });
        LevelProzessor o; const auto y = lerne (o, [] (double t, int) { return 0.05 * std::sin (6000 * t) + (std::fmod (t, 1) > 0.7 ? 0.4 * std::sin (2 * 3.14159265 * 9000 * t) : 0.0); });
        pruefe (z.gemessen < y.gemessen - 6, "S-Laute ignorieren wirkt: " + juce::String (y.gemessen, 1) + " zu " + juce::String (z.gemessen, 1));
    }
    {   LevelProzessor p; setze (p, "toleranz", 1); setze (p, "gain", 6.5f); const auto e = lerne (p, sinus (-21)); pruefe (e.inToleranz && std::abs (e.gain - 6.5) < 1e-5, "Toleranz laesst den Gain stehen"); }
}

static void check()
{
    const Klang gesang = [] (double t, int) { return std::fmod (t, 4) < 2.5 ? 0.3 * std::sin (1300 * t) * (0.6 + 0.4 * std::sin (3 * t)) : 0.0; };
    { LevelProzessor p; const auto e = lerne (p, [&] (double t, int c) { return gesang (t, c) + 0.00005 * rauschen (t, c); }, 20); pruefe (! e.uebersteuert && ! e.gleichspannung && ! e.rauscht && ! e.zuLeise, "Saubere Spur: keine Meldung, Rauschen " + juce::String (e.grundrauschen, 1)); }
    { LevelProzessor p; const auto e = lerne (p, [&] (double t, int c) { return juce::jlimit (-0.9, 0.9, 4 * gesang (t, c)); }, 20); pruefe (e.uebersteuert, "Uebersteuerung erkannt: " + juce::String (e.uebersteuertStellen)); }
    { LevelProzessor p; const auto e = lerne (p, [&] (double t, int c) { return gesang (t, c) + 0.01; }, 20); pruefe (e.gleichspannung && std::abs (e.gleichspannungDb - -40) < 1, "Gleichspannung erkannt: " + juce::String (e.gleichspannungDb, 1)); }
    { LevelProzessor p; const auto e = lerne (p, [&] (double t, int c) { return gesang (t, c) + 0.008 * rauschen (t, c); }, 20); pruefe (e.rauscht, "Rauschen erkannt: " + juce::String (e.grundrauschen, 1)); }
    { LevelProzessor p; const auto e = lerne (p, [&] (double t, int c) { return 0.03 * gesang (t, c); }, 20); pruefe (e.zuLeise, "Zu leise Aufnahme erkannt"); }
}

static void bedienung()
{
    pruefe (std::abs (LevelBedienfeld::zufallChance (9, 10) - 11.0 / 1024) < 1e-9 && std::abs (LevelBedienfeld::zufallChance (0, 10) - 1) < 1e-9, "Blindtest: Zufallschance stimmt");
    LevelProzessor p; lerne (p, sinus (-24)); p.merkeStand();
    pruefe (p.wert ("gain") == 0, "Lernen allein aendert nichts");
    const bool an = p.wendeAn(); pruefe (an && std::abs (p.wert ("gain") - 9.01) < 0.02, "Anwenden stellt den Gain ein: " + juce::String (p.wert ("gain"), 2));
    const float g = (float) p.wert ("gain");
    p.zurueck(); pruefe (p.wert ("gain") == 0, "Rueckgaengig"); p.vor(); pruefe (juce::exactlyEqual ((float) p.wert ("gain"), g), "Wiederholen");
    p.setzeSperre (true); setze (p, "ziel", -12); pruefe (! p.wendeAn() && juce::exactlyEqual ((float) p.wert ("gain"), g), "Gesperrt: Anwenden tut nichts"); p.setzeSperre (false); setze (p, "ziel", -18);
    // state
    juce::MemoryBlock m; p.setzeSperre (true); p.getStateInformation (m);
    LevelProzessor q; q.setStateInformation (m.getData(), (int) m.getSize());
    pruefe (juce::exactlyEqual ((float) q.wert ("gain"), g) && q.gesperrt(), "Speichern und Laden: Regler gleich");
    pruefe (std::abs (q.ergebnis().gemessen - p.ergebnis().gemessen) < 0.01 && std::abs (q.ergebnis().hoechsteSpitze - p.ergebnis().hoechsteSpitze) < 0.01, "Speichern und Laden: Gelerntes gleich");
    juce::MemoryBlock m2; q.getStateInformation (m2); LevelProzessor r; r.setStateInformation (m2.getData(), (int) m2.getSize());
    pruefe (juce::exactlyEqual (r.ergebnis().gemessen, q.ergebnis().gemessen), "Mehrfaches Speichern verfaelscht nichts");
    q.setStateInformation ("Unsinn", 6); pruefe (juce::exactlyEqual ((float) q.wert ("gain"), g), "Kaputte Daten aendern nichts");
    for (size_t i = 60; i < m2.getSize() - 8; i += 97) { auto k = m2; ((char*) k.getData())[i] = 'X'; LevelProzessor s; s.setStateInformation (k.getData(), (int) k.getSize()); s.ergebnis(); }
    pruefe (true, "Beschaedigte Projektdaten: kein Absturz");
    // pre-gain mode
    LevelProzessor v; setze (v, "pregain", 1); auto e = lerne (v, sinus (-24)); pruefe (std::abs (e.gain - 9.01) < 0.02, "Pre-Gain-Modus zeigt den Wert"); v.wendeAn();
    pruefe (v.wert ("gain") == 0 && std::abs (v.ergebnis().gain) < 0.011 && std::abs (v.preGain() - 9.01) < 0.02, "Pre-Gain eingerechnet, Gain im Plugin bleibt 0");
    v.zurueck(); pruefe (v.preGain() == 0, "Pre-Gain rueckgaengig");
    { LevelProzessor x; setze (x, "gain", 3.01f); setze (x, "raster", 1); x.rasteEin(); pruefe (x.wert ("gain") == 0, "Raster: Regler zeigt den wirksamen Wert"); setze (x, "gain", 5); x.rasteEin(); pruefe (std::abs (x.wert ("gain") - 6.02) < 0.006 && faktor (x.wert ("gain"), true) == 2, "Raster: 6,02 dB ist Faktor 2"); }
    // broken input
    juce::AudioBuffer<double> b (2, 64); juce::MidiBuffer mm; b.clear(); b.setSample (0, 7, std::numeric_limits<double>::quiet_NaN()); b.setSample (1, 3, 0.5); v.processBlock (b, mm);
    pruefe (b.getMagnitude (0, 64) == 0 && v.garantie() == LevelProzessor::Garantie::stumm, "Ungueltige Werte: sichtbar stumm");
    // no click while turning
    LevelProzessor k; Abspieler a; k.setPlayHead (&a); k.setProcessingPrecision (juce::AudioProcessor::doublePrecision); k.prepareToPlay (48000, 480);
    juce::AudioBuffer<double> t (2, 480); double vor = 1, sprung = 0;
    for (int i = 0; i < 40; ++i) { if (i == 10) setze (k, "gain", 24); if (i == 25) setze (k, "gain", -40); for (int c = 0; c < 2; ++c) for (int j = 0; j < 480; ++j) t.setSample (c, j, 1.0); k.processBlock (t, mm); for (int j = 0; j < 480; ++j) { sprung = juce::jmax (sprung, std::abs (t.getSample (0, j) - vor)); vor = t.getSample (0, j); } }
    pruefe (sprung < 0.02, "Gain-Wechsel ohne Knacken, groesster Schritt " + juce::String (sprung, 4));
    // two exports
    juce::AudioBuffer<float> x1, x2; LevelProzessor w; w.setPlayHead (&a); setze (w, "gain", 5.17f); w.setNonRealtime (true);
    w.prepareToPlay (48000, 512); spiele<float> (w, a, 48000, 5, [] (double z, int c) { return 0.4 * rauschen (z, c); }, 512, &x1); w.prepareToPlay (48000, 333); spiele<float> (w, a, 48000, 5, [] (double z, int c) { return 0.4 * rauschen (z, c); }, 333, &x2);
    pruefe (std::memcmp (x1.getReadPointer (0), x2.getReadPointer (0), sizeof (float) * (size_t) x1.getNumSamples()) == 0, "Zwei Exporte sind identisch, auch mit anderer Blockgroesse");
}

#include "LevelKurve.inc"
#include "LevelVerbund.inc"
#include "LevelExtras.inc"
#include <thread>
#include "LevelDruck.inc"
#include "LevelFenster.inc"

static void leistung()
{
    LevelProzessor p; Abspieler a; p.setPlayHead (&a); p.setProcessingPrecision (juce::AudioProcessor::doublePrecision); p.prepareToPlay (48000, 512);
    juce::AudioBuffer<double> b (2, 512); juce::MidiBuffer m; for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, 0.1 * rauschen (i / 48000.0, c));
    auto zeit = [&] (bool lern) { const auto t = std::chrono::steady_clock::now(); juce::AudioBuffer<double> k; for (int i = 0; i < 5000; ++i) { k.makeCopyOf (b, true); a.pos += 512; if (lern && i % 100 == 0) p.lerner.pflegeSpeicher(); p.processBlock (k, m); } return std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() / (5000 * 512 / 48000.0) * 100; };
    setze (p, "gain", 3.3f); const double g = zeit (false); p.lerneNeu(); const double l = zeit (true); p.beendeLernen();
    std::cout << "  Last eines Kerns bei 43 Stereospuren, 48 kHz: Abspielen " << juce::String (g * 43, 2) << " %, alle lernen " << juce::String (l * 43, 2) << " %" << std::endl;
    pruefe (g * 43 < 5, "Rechenzeit beim Abspielen nicht spuerbar");
    LevelProzessor q; lerne (q, [] (double t, int c) { return 0.2 * std::sin (900 * t + c) * (0.6 + 0.4 * std::sin (t)) + 0.05 * rauschen (t, c); }, 240, 48000, 4096); juce::MemoryBlock s; q.getStateInformation (s);
    const auto t = std::chrono::steady_clock::now(); q.ergebnis(); const double ms = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() * 1000;
    std::cout << "  4-Minuten-Spur: " << s.getSize() / 1024 << " KB im Projekt, Auswertung " << juce::String (ms, 1) << " ms" << std::endl;
}

static void nimm (juce::AudioProcessorEditor& e, const juce::File& o, const char* name)
{
    for (int i = 0; i < 8; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
    juce::FileOutputStream s (o.getChildFile (juce::String (name) + ".png")); s.setPosition (0); s.truncate(); juce::PNGImageFormat png; png.writeImageToStream (e.createComponentSnapshot (e.getLocalBounds(), true, 1.3f), s);
}
static void spurname (LevelProzessor& p, const char* n, int nr, juce::uint32 farbe) { if (p.platzNummer() < 0) return; auto& q = Verzeichnis::kopf().plaetze[p.platzNummer()]; q.kanalName.schreibe (n); q.kanalIndex.store (nr); q.kanalHash.store ((std::uint64_t) nr + 1000); q.farbe.store (farbe); }
static void bilder (const juce::File& o)
{
    o.createDirectory();
    { LevelProzessor p; p.prepareToPlay (48000, 512); spurname (p, "Lead Vocal Intim", 1, 0xffc86dd7); std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); nimm (*e, o, "1_start"); }
    LevelProzessor p; spurname (p, "Lead Vocal Klimax", 1, 0xffc86dd7); lerne (p, gesangTest, 28);
    std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); auto* b = dynamic_cast<LevelBedienfeld*> (e.get());
    p.ladeVorlage ("leadvocal", "indie"); setze (p, "spanne", 4); setze (p, "atmer", -12); p.setzeSchloss ("dynamik", true); nimm (*e, o, "2_gelernt");
    p.bearbeite ([] (auto& x) { x.teile = { { 0, 2, 0 }, { 8, 4, 1 }, { 18.5, 2, 0 } }; x.hand.push_back ({ 11.7, 13.1, 2.5, false }); }); p.wendeAn(); nimm (*e, o, "3_ride");
    b->zeigeReiter (1); nimm (*e, o, "4_pausen"); b->zeigeReiter (2); nimm (*e, o, "5_messung"); b->zeigeReiter (3); nimm (*e, o, "6_vergleich"); b->zeigeReiter (4); nimm (*e, o, "8_extras");
    std::vector<std::unique_ptr<LevelProzessor>> l; int nr = 2;
    for (auto* n : { "Backing Vocal", "E-Bass", "Kick In", "Snare Top", "OH L", "OH R", "Akustikgitarre", "Klavier" })
    { l.push_back (std::make_unique<LevelProzessor>()); auto& q = *l.back(); spurname (q, n, nr++, 0xff4cc9f0u + (unsigned) nr * 0x2030u); if (auto* i = Vorlagen::erkenne (juce::String::fromUTF8 (n))) q.ladeVorlage (i->id, "indie"); if (nr % 5 != 0) lerne (q, sinus (-20 - nr), 4); if (nr % 3 == 0) q.wendeAn(); }
    Verbund::koppele ({ l[4].get(), l[5].get() }, 1); b->zeigeAlleSpuren (true); nimm (*e, o, "7_alle"); std::cout << Verbund::bericht() << std::endl;
}

static void echt (const juce::String& pfad)
{
    juce::VST3PluginFormat f; juce::OwnedArray<juce::PluginDescription> d; f.findAllTypesForFile (d, pfad);
    pruefe (d.size() == 1, "VST3 wird gefunden"); if (d.isEmpty()) return;
    juce::String g; auto i = f.createInstanceFromDescription (*d[0], 96000, 256, g); pruefe (i != nullptr, "VST3 laesst sich laden " + g); if (i == nullptr) return;
    i->setProcessingPrecision (juce::AudioProcessor::doublePrecision); i->prepareToPlay (96000, 256);
    juce::AudioBuffer<double> b (2, 256), e; juce::MidiBuffer m; for (int c = 0; c < 2; ++c) for (int j = 0; j < 256; ++j) b.setSample (c, j, rauschen (j, c)); e.makeCopyOf (b);
    for (int n = 0; n < 10; ++n) i->processBlock (b, m);
    pruefe (std::memcmp (b.getReadPointer (1), e.getReadPointer (1), 256 * 8) == 0, "Durch die VST3-Huelle bit-perfekt"); pruefe (i->getLatencySamples() == 0, "Keine Latenz");
}

int main (int n, char** v)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (n == 3 && juce::String (v[1]) == "druck") { druck (juce::String (v[2]).getIntValue()); return fehler; }
    bitgenau<float> ("32 Bit"); bitgenau<double> ("64 Bit"); messung(); musik(); check(); bedienung(); kurve(); bassUndTon(); vorlagen(); preGain(); verbund(); extras(); druck (4); kaputt(); fenster(); klangversionEins(); leistung();
    if (n > 1) echt (juce::String::fromUTF8 (v[1]));
    if (n > 2) bilder (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (v[2])));
    std::cout << geprueft << " Pruefungen, " << fehler << " Fehler" << std::endl;
    return fehler == 0 ? 0 : 1;
}
