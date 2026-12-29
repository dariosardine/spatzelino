// Phase 5: live, bass, music, automation. Included by LevelTests.cpp
static void extras()
{
    {   LevelProzessor p; setze (p, "live", 1); setze (p, "spanne", 4); setze (p, "hoch", 12); setze (p, "runter", 12);
        const Klang k = [] (double t, int c) { return t < 6 ? 0.03 * std::sin (1300 * t) : t < 12 ? 0.6 * std::sin (1300 * t) : t < 18 ? 0.0003 * rauschen (t, c) : 0.2 * std::sin (1300 * t); };
        const auto x = spieleAb<double> (p, k, 22, 512), y = spieleAb<double> (p, k, 22, 100);
        double u = 0; for (int i = 0; i < x.getNumSamples(); ++i) u = std::max (u, std::abs (x.getSample (0, i) - y.getSample (0, i)));
        pruefe (u < 1e-12, "Live: unabhaengig von der Blockgroesse");
        const double leise = rmsDb (x, 4, 6), laut = rmsDb (x, 10, 12); pruefe (std::abs (leise - -21.4) < 1.6 && std::abs (laut - -16) < 0.6, "Live: leise " + juce::String (leise, 1) + ", laut " + juce::String (laut, 1) + ", vorher -33,5 und -7,4");
        double hub = 0; for (int i = 14 * 48000; i < 17 * 48000; i += 997) if (std::abs (k (i / 48000.0, 0)) > 1e-6) hub = std::max (hub, x.getSample (0, i) / k (i / 48000.0, 0)); pruefe (hub <= 1.0001, "Live: Pausen werden nicht angehoben"); }
    {   // four times the same note, twice close to the microphone: bass +8 dB
        auto k = [] (bool nah) { return [nah] (double t, int) { const int nr = (int) (t / 2); const double s = t - nr * 2, h = s < 1.5 ? std::min ({ 1.0, s / 0.01, (1.5 - s) / 0.03 }) : 0.0; double y = 0; for (int i = 1; i < 14; ++i) y += std::sin (2 * 3.14159265358979 * 130 * i * t) / i * (i == 1 && nah && nr % 3 == 1 ? 2.5 : 1.0); return 0.12 * h * y + 0.00002 * rauschen (t, 0); }; };
        LevelProzessor p; setze (p, "bass", 100); setze (p, "stille", 0); lerne (p, k (true), 18); p.wendeAn(); const double g = faktor (p.wert ("gain"), false);
        auto tief = [] (const juce::AudioBuffer<double>& b, double von) { double s = 0, c = 0; for (int i = 0; i < 48000; ++i) { const double w = 2 * 3.14159265358979 * 130 * i / 48000.0; s += b.getSample (0, (int) (von * 48000) + i) * std::sin (w); c += b.getSample (0, (int) (von * 48000) + i) * std::cos (w); } return inDb (std::sqrt (s * s + c * c) / 24000); };
        const auto x = spieleAb<double> (p, k (true), 18); const double fern = tief (x, 4.2), nah = tief (x, 2.2);
        pruefe (nah - fern < 5 && nah - fern > -2, "Bass-Ausgleich: naher Ton hatte +8 dB Grundton, jetzt " + juce::String (nah - fern, 1));
        bool ok = true; for (int i = (int) (4.1 * 48000); i < (int) (5.4 * 48000); ++i) ok = ok && juce::exactlyEqual (x.getSample (0, i), k (true) (i / 48000.0, 0) * g); pruefe (ok, "Bass-Ausgleich: normale Toene bleiben ohne Filter, Bit fuer Bit");
        setze (p, "bass", 0); p.rechneJetzt(); pruefe (p.fahrt()->bass.empty(), "Bass-Ausgleich aus: kein Filter im Signalweg"); }
    {   LevelProzessor v, i; name (v, "Lead Vocal", 40); name (i, "E-Gitarre", 41); i.ladeVorlage ("egclean", ""); v.ladeVorlage ("leadvocal", "");
        lerne (i, [] (double t, int) { return (t < 14 ? 0.04 : 0.2) * std::sin (900 * t); }, 28); i.wendeAn(); setze (v, "musik", 50); setze (v, "musikGrenze", 6); lerne (v, gesangTest, 28); v.wendeAn();
        double a = 0, b = 0; for (auto& e : v.fahrt()->einheiten) (e.von < 12 ? a : b) = e.musik; pruefe (b - a > 5.5 && b - a < 8, "Musik-Bezug: Gesang folgt der Gitarre um " + juce::String (b - a, 1) + " dB");
        const auto x = spieleAb<float> (v, gesangTest, 28); juce::MemoryBlock m; v.getStateInformation (m); i.lerner.leere(); LevelProzessor q; q.setStateInformation (m.getData(), (int) m.getSize()); pruefe (gleich (x, spieleAb<float> (q, gesangTest, 28)), "Musik-Bezug: nach dem Laden gleich, auch ohne die andere Spur"); }
    {   LevelProzessor p; setze (p, "ride", 1); lerne (p, gesangTest, 28); p.wendeAn(); setze (p, "autoModus", 2); setze (p, "autoRide", 3); const double g = faktor (p.wert ("gain"), false) * inFaktor ((double) p.werte.getRawParameterValue ("autoRide")->load());
        const auto x = spieleAb<double> (p, gesangTest, 6); bool ok = true; for (int i = (int) (3.5 * 48000); i < (int) (4.5 * 48000); ++i) ok = ok && std::abs (x.getSample (0, i) - gesangTest (i / 48000.0, 0) * g) < 1e-12; pruefe (ok, "Automation lesen: nur die Automation wirkt, nicht doppelt"); }
    {   LevelProzessor p; name (p, "Lead", 50); setze (p, "ride", 1); lerne (p, gesangTest, 28); p.wendeAn(); const auto d = p.spurdaten(); pruefe (Spurdaten::schreibe (d), "Spurdaten schreiben"); Spurdaten::Daten e; bool da = false; for (auto& x : Spurdaten::alle()) if (x.instanzId == d.instanzId) { e = x; da = true; }
        pruefe (da && e.pegel == d.pegel && e.pausen.size() == d.pausen.size() && e.atmer.size() == 2 && e.einsaetze.size() == 11 && e.spurname == "Lead", "Spurdaten fuer das Dynamik-Plugin: " + juce::String ((int) e.pausen.size()) + " Pausen, " + juce::String ((int) e.atmer.size()) + " Atmer, " + juce::String ((int) e.einsaetze.size()) + " Einsaetze");
        const auto dt = Spurdaten::ordner().getChildFile (d.instanzId + ".spur"); juce::MemoryBlock m; dt.loadFileAsData (m); for (size_t k = 8; k < m.getSize(); k += 211) { auto b = m; ((char*) b.getData())[k] = (char) 0xff; const auto t = juce::File::createTempFile (".spur"); t.replaceWithData (b.getData(), b.getSize()); Spurdaten::Daten q; Spurdaten::lies (t, q); t.deleteFile(); if (k > 6000) break; } pruefe (true, "Beschaedigte Spurdaten: kein Absturz"); }
}
