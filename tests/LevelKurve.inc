// Phase 2: ride, silence in pauses, breaths, protection. Included by LevelTests.cpp
struct Wort { double von, bis, db; };
static const std::vector<Wort> woerter { { 2, 3.2, -20 }, { 3.5, 4.6, -30 }, { 4.9, 6, -21 }, { 9, 10.2, -12 }, { 10.5, 11.5, -20 }, { 11.8, 13, -31 }, { 13.3, 14.4, -20 }, { 20, 21.5, -20 }, { 21.8, 23, -19 }, { 23.3, 24.5, -33 }, { 24.8, 26, -20 } };
// voice: harmonics with an attack, a breath before the entry at 9 and at 20 s, noise floor at -75 dBFS
static double gesangTest (double t, int)
{
    double x = 0.00018 * rauschen (t, 0);
    for (auto& w : woerter)
        if (t >= w.von && t < w.bis)
        {
            const double s = t - w.von, h = std::min ({ 1.0, s / 0.008, (w.bis - t) / 0.03 }) * (1 + 0.8 * std::exp (-s * 40));
            double y = 0; for (int k = 1; k < 12; ++k) y += std::sin (2 * 3.14159265358979 * 180 * k * t) / k;
            x += inFaktor (w.db) * 0.7 * h * y;
        }
    for (double a : { 8.4, 19.4 }) if (t >= a && t < a + 0.4) x += 0.012 * rauschen (std::floor (t * 9000) / 9000, 0) * std::sin (3.14159265 * (t - a) / 0.4);
    return x;
}
template <typename T> static juce::AudioBuffer<T> spieleAb (LevelProzessor& p, const Klang& k, double sekunden, int block = 512, double rate = 48000, double ab = 0, bool nimmtAuf = false, bool bereite = true)
{
    struct A : Abspieler { bool nimmt = false; juce::Optional<PositionInfo> getPosition() const override { auto i = *Abspieler::getPosition(); i.setIsRecording (nimmt); return i; } };
    static A a; a.nimmt = nimmtAuf; p.setPlayHead (&a);
    p.setProcessingPrecision (sizeof (T) == 8 ? juce::AudioProcessor::doublePrecision : juce::AudioProcessor::singlePrecision);
    if (bereite) { p.setRateAndBufferSizeDetails (rate, block); p.prepareToPlay (rate, block); }
    { a.spielt = false; juce::AudioBuffer<T> b (p.getMainBusNumInputChannels(), 32); b.clear(); juce::MidiBuffer m; p.processBlock (b, m); a.spielt = true; }     // the song stood still before
    juce::AudioBuffer<T> aus; spiele<T> (p, a, rate, sekunden, k, block, &aus, ab); return aus;
}
static double rmsDb (const juce::AudioBuffer<double>& b, double von, double bis, double rate = 48000) { return inDb (b.getRMSLevel (0, (int) (von * rate), (int) ((bis - von) * rate))); }
template <typename T> static bool gleich (const juce::AudioBuffer<T>& a, const juce::AudioBuffer<T>& b, int von = 0, int bis = -1)
{
    if (bis < 0) bis = a.getNumSamples();
    for (int c = 0; c < a.getNumChannels(); ++c) if (std::memcmp (a.getReadPointer (c, von), b.getReadPointer (c, von), sizeof (T) * (size_t) (bis - von)) != 0) return false;
    return true;
}

static void kurve()
{
    const double L = 28;
    LevelProzessor p; lerne (p, gesangTest, L);
    juce::AudioBuffer<double> ein (2, (int) (L * 48000)); for (int c = 0; c < 2; ++c) for (int i = 0; i < ein.getNumSamples(); ++i) ein.setSample (c, i, gesangTest (i / 48000.0, c));
    pruefe (gleich (spieleAb<double> (p, gesangTest, L), ein), "Gelernt, aber nicht angewendet: Ausgang gleich Eingang, Bit fuer Bit");
    p.wendeAn(); const double g = faktor (p.wert ("gain"), false);
    pruefe (p.fahrt() != nullptr && p.fahrt()->stumm.size() >= 4, "Pausen gefunden: " + juce::String (p.fahrt()->stumm.size()));

    // silence only: outside the pauses exactly one factor
    auto aus = spieleAb<double> (p, gesangTest, L);
    bool genau = true, still = true; double groesste = 0;
    for (auto& w : woerter) for (int i = (int) (w.von * 48000); i < (int) (w.bis * 48000); ++i) genau = genau && juce::exactlyEqual (aus.getSample (0, i), ein.getSample (0, i) * g);
    for (double t : { 0.5, 7.4, 17.0, 27.0 }) for (int i = 0; i < 4800; ++i) still = still && juce::exactlyEqual (aus.getSample (0, (int) (t * 48000) + i), 0.0);
    pruefe (genau, "Stille in Pausen: jedes Wort bleibt vom ersten bis zum letzten Sample exakt Eingang mal Gain");
    pruefe (still, "Pausen sind echte digitale Stille");
    pruefe (juce::exactlyEqual (aus.getSample (0, (int) (8.6 * 48000)), ein.getSample (0, (int) (8.6 * 48000)) * g), "Atmer vor dem Einsatz bleibt");
    setze (p, "stille", 0); aus = spieleAb<double> (p, gesangTest, L);
    { bool ok = true; for (int i = 0; i < aus.getNumSamples(); ++i) ok = ok && juce::exactlyEqual (aus.getSample (0, i), ein.getSample (0, i) * g); pruefe (ok, "Ride und Stille aus: Ausgang ist exakt Eingang mal ein fester Faktor"); }

    // ride
    setze (p, "ride", 1); setze (p, "spanne", 4); setze (p, "weich", 0); setze (p, "hoch", 12); setze (p, "runter", 12); setze (p, "zeitebene", 0.6f); setze (p, "schutz", -60); p.rechneJetzt();
    aus = spieleAb<double> (p, gesangTest, L);
    double vMin = 99, vMax = -99, nMin = 99, nMax = -99;
    for (auto& w : woerter) { const double v = rmsDb (ein, w.von + 0.1, w.bis - 0.1), n = rmsDb (aus, w.von + 0.1, w.bis - 0.1); vMin = std::min (vMin, v); vMax = std::max (vMax, v); nMin = std::min (nMin, n); nMax = std::max (nMax, n); }
    pruefe (vMax - vMin > 20 && nMax - nMin < 13, "Ride verkleinert Unterschiede: " + juce::String (vMax - vMin, 1) + " auf " + juce::String (nMax - nMin, 1) + " dB");
    { const auto e = p.nachher (*p.fahrt(), p.wert ("gain")), v = p.ergebnis(); pruefe (std::abs (e.gemessen - (v.gemessen + p.wert ("gain"))) < 0.35, "Mit Ride liegt die Spur genauso auf dem Ziel: " + juce::String (e.gemessen, 2) + " statt " + juce::String (v.gemessen + p.wert ("gain"), 2) + ", Ausgleich " + juce::String (p.fahrt()->ausgleich, 1) + " dB"); pruefe (e.hoechsteSpitze <= v.hoechsteSpitze + p.wert ("gain") + 0.02, "Der Ride hebt die hoechste Spitze nicht an"); }
    double form = 0, hebung = -99;
    for (auto& w : woerter)                       // inside a word the gain does not move
    {
        double lo = 99, hi = -99;
        for (int i = (int) ((w.von + 0.001) * 48000); i < (int) ((w.bis - 0.04) * 48000); ++i) if (std::abs (ein.getSample (0, i)) > 1e-3) { const double q = aus.getSample (0, i) / ein.getSample (0, i); lo = std::min (lo, q); hi = std::max (hi, q); }
        form = std::max (form, inDb (hi / lo));
    }
    pruefe (form < 0.01, "Anschlaege behalten ihre Form: Gain im Wort aendert sich um " + juce::String (form, 4) + " dB");
    for (double t : { 0.5, 7.0, 7.9, 8.45, 8.6, 16.0, 18.5, 19.5, 26.8 }) hebung = std::max (hebung, inDb (std::abs (aus.getSample (0, (int) (t * 48000)) / ein.getSample (0, (int) (t * 48000)) / g)));
    pruefe (hebung < 0.01, "Pausen und Atmer werden nie angehoben: " + juce::String (hebung, 3) + " dB");
    { double s = 0; double alt = 1; for (int i = 1; i < aus.getNumSamples(); ++i) if (std::abs (ein.getSample (0, i)) > 1e-5) { const double q = aus.getSample (0, i) / ein.getSample (0, i) / g; if (i > 1) s = std::max (s, std::abs (inDb (q / alt))); alt = q; } pruefe (s < 0.35, "Gain-Kurve ohne Sprung: groesster Schritt " + juce::String (s, 4) + " dB pro Sample"); }

    // the same with every block size, in the export, after a jump and after loading
    setze (p, "stille", 1); setze (p, "atmer", -12); p.rechneJetzt();
    const auto x1 = spieleAb<float> (p, gesangTest, L, 512), x2 = spieleAb<float> (p, gesangTest, L, 77);
    p.setNonRealtime (true); const auto x3 = spieleAb<float> (p, gesangTest, L, 1024); p.setNonRealtime (false);
    pruefe (gleich (x1, x2) && gleich (x1, x3), "Abspielen, andere Blockgroesse und Export sind Bit fuer Bit gleich");
    { const auto y = spieleAb<float> (p, gesangTest, 6, 512, 48000, 9.6); bool ok = true; for (int i = 0; i < y.getNumSamples(); ++i) ok = ok && juce::exactlyEqual (y.getSample (0, i), x1.getSample (0, i + (int) (9.6 * 48000))); pruefe (ok, "Start mitten im Song: sofort derselbe Klang"); }
    {   // loop while playing
        Abspieler a; juce::AudioBuffer<float> t1, t2; p.setPlayHead (&a); spiele<float> (p, a, 48000, 4, gesangTest, 512, &t1, 9); spiele<float> (p, a, 48000, 4, gesangTest, 512, &t2, 9.5);
        bool ok = true; for (int i = 300; i < t2.getNumSamples(); ++i) ok = ok && juce::exactlyEqual (t2.getSample (0, i), x1.getSample (0, i + (int) (9.5 * 48000)));
        pruefe (ok, "Loop und Sprung: nach 6 ms exakt derselbe Klang"); }
    juce::MemoryBlock m; p.getStateInformation (m);
    { LevelProzessor q; q.setStateInformation (m.getData(), (int) m.getSize()); pruefe (gleich (x1, spieleAb<float> (q, gesangTest, L)), "Nach dem Laden Bit fuer Bit derselbe Klang"); pruefe (! q.neuesNichtAngewendet(), "Nach dem Laden gilt das Gelernte als angewendet");
      std::cout << "          (Projektdaten: " << m.getSize() / 1024 << " KB fuer 28 s)" << std::endl; }

    for (double r : { 44100.0, 88200.0, 96000.0, 192000.0 })      // the same result at every sample rate
    {
        LevelProzessor q; lerne (q, gesangTest, L, r, 480); q.wendeAn(); LevelProzessor o; lerne (o, gesangTest, L, 48000, 512); o.wendeAn(); const auto y = spieleAb<float> (q, gesangTest, L, 333, r), y0 = spieleAb<float> (o, gesangTest, L, 512, 48000); double d = 0;
        for (double t = 1; t < L - 1; t += 0.5) { const double a1 = y.getRMSLevel (0, (int) (t * r), (int) (0.4 * r)), a0 = y0.getRMSLevel (0, (int) (t * 48000), (int) (0.4 * 48000)); if (a0 > 0.003) d = std::max (d, std::abs (inDb (a1 / a0))); }
        pruefe (std::abs (q.wert ("gain") - o.wert ("gain")) < 0.1 && d < 0.35, juce::String (r / 1000, 1) + " kHz: gleiches Ergebnis wie bei 48 kHz, groesster Unterschied " + juce::String (d, 2) + " dB");
    }
    // new learning does not change the sound before "Anwenden"
    p.lerneNeu(); spieleAb<float> (p, [] (double t, int c) { return 0.5 * gesangTest (t, c); }, L); p.beendeLernen();
    pruefe (p.neuesNichtAngewendet() && gleich (x1, spieleAb<float> (p, gesangTest, L)), "Neu gelernt, nicht angewendet: Klang bleibt");
    { juce::MemoryBlock m2; p.getStateInformation (m2); LevelProzessor q; q.setStateInformation (m2.getData(), (int) m2.getSize()); pruefe (q.neuesNichtAngewendet() && gleich (x1, spieleAb<float> (q, gesangTest, L)), "Beides wird gespeichert: angewendete Kurve und neu Gelerntes"); }
    p.wendeAn(); pruefe (! gleich (x1, spieleAb<float> (p, gesangTest, L)), "Erst Anwenden aendert den Klang"); p.zurueck(); pruefe (gleich (x1, spieleAb<float> (p, gesangTest, L)), "Rueckgaengig holt Kurve und Gain zurueck");

    // difference plus output = input
    { p.fensterOffen = true; p.hoeren = LevelProzessor::differenz; const auto d = spieleAb<double> (p, gesangTest, L); p.hoeren = LevelProzessor::normal; const auto o = spieleAb<double> (p, gesangTest, L); p.fensterOffen = false;
      double f = 0; for (int i = 0; i < d.getNumSamples(); ++i) f = std::max (f, std::abs (d.getSample (0, i) + o.getSample (0, i) - ein.getSample (0, i))); pruefe (f < 1e-14, "Differenz plus Ausgang ergibt den Eingang, Abweichung " + juce::String (f, 18)); }
    { p.fensterOffen = true; const double u = p.lautheitsUnterschied(); p.fensterOffen = false; setze (p, "atmer", 0); const auto o = spieleAb<double> (p, gesangTest, L);
      pruefe (std::abs (u - (inDb (o.getRMSLevel (0, 0, o.getNumSamples())) - inDb (ein.getRMSLevel (0, 0, ein.getNumSamples())))) < 0.5, "Vergleich gleich laut: Unterschied stimmt, " + juce::String (u, 2) + " dB"); setze (p, "atmer", -12); p.rechneJetzt(); }

    // recording on a learned track
    { const Klang neu = [] (double t, int c) { return 0.3 * std::sin (1500 * t) + 0.001 * rauschen (t, c); };
      const auto o = spieleAb<double> (p, neu, 20, 512, 48000, 0, true); bool ok = true; for (int i = 0; i < o.getNumSamples(); ++i) ok = ok && juce::exactlyEqual (o.getSample (0, i), neu (i / 48000.0, 0) * g); pruefe (ok, "Aufnahme auf gelernter Spur: nur der feste Gain, nichts wird stumm");
      const auto q = spieleAb<double> (p, neu, 20); int stumm = 0; for (int i = 0; i < q.getNumSamples(); ++i) stumm += juce::exactlyEqual (q.getSample (0, i), 0.0) ? 1 : 0;
      pruefe (stumm < 600, "Mithoeren ohne Aufnahme: neuer Gesang in gelernter Pause oeffnet sofort, stumm waren " + juce::String (stumm / 48.0, 1) + " ms"); }
    // moved clip
    { const auto o = spieleAb<double> (p, [] (double t, int c) { return gesangTest (t - 1.3, c); }, L); int falsch = 0; for (int i = 4 * 48000; i < o.getNumSamples(); ++i) { const double e = gesangTest (i / 48000.0 - 1.3, 0) * g; if (std::abs (e) > 0.02 && std::abs (o.getSample (0, i) / e - 1) > 0.02) ++falsch; }
      pruefe (p.passtNichtBei.load() >= 0 && falsch < 48000 * 0.8, "Verschobener Clip erkannt bei " + juce::String (p.passtNichtBei.load()) + " s, falsch geregelt noch " + juce::String (falsch / 48000.0, 2) + " s"); }
    { p.rechneJetzt(); spieleAb<double> (p, gesangTest, L); pruefe (p.passtNichtBei.load() < 0 && p.lage.load() == LevelProzessor::kurveWirkt, "Unveraenderter Clip: keine Falschmeldung"); }
    // no position
    { struct Ohne : juce::AudioPlayHead { juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (true); return i; } } o; p.setPlayHead (&o); juce::AudioBuffer<double> b (2, 512); juce::MidiBuffer mm; bool ok = true;
      for (int r = 0; r < 50; ++r) { for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, 0.5); p.processBlock (b, mm); if (r > 3) ok = ok && juce::exactlyEqual (b.getSample (0, 5), 0.5 * g); } pruefe (ok && p.lage.load() == LevelProzessor::keinePosition, "Ohne Songposition wirkt nur der feste Gain"); }

    // a section is learned again
    { LevelProzessor q; q.setStateInformation (m.getData(), (int) m.getSize()); const auto vor = q.fahrt()->einheiten; Abspieler a; q.setPlayHead (&a); q.setProcessingPrecision (juce::AudioProcessor::doublePrecision); q.prepareToPlay (48000, 512); a.pos = 9 * 48000;
      q.lerneNeu (true); spiele<double> (q, a, 48000, 6, [] (double t, int c) { return gesangTest (t, c) * (t > 10.4 && t < 11.7 ? 0.5 : 1.0); }, 512, nullptr, 9); q.beendeLernen(); q.wendeAn(); const auto nach = q.fahrt()->einheiten;
      bool ok = vor.size() == nach.size(); float d = 0; for (size_t i = 0; ok && i < vor.size(); ++i) { if (vor[i].von > 10.4 && vor[i].von < 11.7) d = nach[i].pegel - vor[i].pegel; else ok = std::abs (vor[i].pegel - nach[i].pegel) < 0.03f; }
      pruefe (ok && std::abs (d + 6.02f) < 0.1f, "Abschnitt neu gelernt: nur dieses Wort ist neu (" + juce::String (d, 2) + " dB)"); }

    // corrections by hand, song parts, keeping a pause open
    { p.bearbeite ([] (auto& b) { b.hand.push_back ({ 10.4, 11.6, 3, false }); }); const auto e = *std::find_if (p.fahrt()->einheiten.begin(), p.fahrt()->einheiten.end(), [] (auto& x) { return x.von > 10.4 && x.von < 11.6; }); pruefe (std::abs (e.hand - 3) < 0.01, "Korrektur von Hand"); p.zurueck(); pruefe (p.bearbeitung()->hand.empty(), "Korrektur rueckgaengig"); }
    { p.bearbeite ([] (auto& b) { b.teile = { { 0, Pegel::teilStrophe, 0 }, { 19, Pegel::teilRefrain, 2 } }; }); bool ok = true; for (auto& e : p.fahrt()->einheiten) ok = ok && std::abs (e.hand - (e.von > 19 ? 2 : 0)) < 0.01; pruefe (ok, "Ziel pro Songteil"); p.zurueck(); }
    { const auto vor = p.fahrt()->stumm.size(); p.bearbeite ([] (auto& b) { b.offen.push_back (17); }); pruefe (p.fahrt()->stumm.size() + 1 == vor, "Einzelne Pause bleibt offen"); p.zurueck(); }
    // A/B
    { p.kopiereAB(); setze (p, "gain", 1); p.wechsleAB(); pruefe (std::abs (p.wert ("gain") - inDb (g)) < 0.006, "A/B: anderer Platz hat die alten Werte"); p.wechsleAB(); pruefe (std::abs (p.wert ("gain") - 1) < 0.006, "A/B: zurueck"); }
}

static void bassUndTon()
{
    // legato 41 Hz tone, two notes 10 dB apart without a gap, instant speed: how dirty is the change?
    const Klang k = [] (double t, int) { const double a = t < 4 ? -14 : -26; return t > 0.5 && t < 8 ? inFaktor (a) * std::sin (2 * 3.14159265358979 * 41.2 * t) : 0.0; };
    LevelProzessor p; setze (p, "ride", 1); setze (p, "spanne", 0); setze (p, "weich", 0); setze (p, "tempoHoch", 0); setze (p, "zeitebene", 1); setze (p, "toene", 0); lerne (p, k, 9); p.wendeAn();
    pruefe (p.fahrt()->instantMs > 20 && p.fahrt()->instantMs < 28, "Instant wird durch den tiefsten Ton begrenzt: " + juce::String (p.fahrt()->instantMs, 1) + " ms");
    // a decaying note is not pulled up
    const Klang aus = [] (double t, int) { double x = 0; for (double s : { 1.0, 9.0 }) if (t > s && t < s + 7.5) x += 0.4 * std::exp (-(t - s) * 0.7) * std::sin (2 * 3.14159265358979 * 220 * t) * std::min (1.0, (t - s) / 0.004) * std::min (1.0, (s + 7.5 - t) / 0.05); return x + 0.00005 * rauschen (t, 0); };
    LevelProzessor q; setze (q, "ride", 1); setze (q, "spanne", 2); setze (q, "zeitebene", 1); setze (q, "hoch", 12); setze (q, "schutz", -80); lerne (q, aus, 17); q.wendeAn();
    Pegel::Leser l; double hub = 0, w0 = l (q.fahrt()->ride, 1.5, 0); for (double t = 1.5; t < 8; t += 0.05) hub = std::max (hub, l (q.fahrt()->ride, t, 0) - w0);
    pruefe (hub < 0.05, "Ausklingende Toene werden nicht hochgezogen: " + juce::String (hub, 3) + " dB");
    // different sample rates give the same curve
    double anders = 0; std::vector<Einheit> erste;
    for (double r : { 44100.0, 48000.0, 96000.0, 192000.0, 384000.0 }) { LevelProzessor x; setze (x, "ride", 1); lerne (x, gesangTest, 15, r, 1024); x.wendeAn(); const auto e = x.fahrt()->einheiten; if (erste.empty()) erste = e; if (e.size() != erste.size()) anders = 99; else for (size_t i = 0; i < e.size(); ++i) anders = std::max (anders, (double) std::abs (e[i].ride - erste[i].ride)); }
    pruefe (anders < 0.3, "Ride bei 44,1 bis 384 kHz gleich, groesster Unterschied " + juce::String (anders, 3) + " dB");
}
