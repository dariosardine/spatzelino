// Stress: audio runs while the window side learns, applies, edits, saves and loads. Run it with the thread sanitizer.
static void druck (int sekunden)
{
    LevelProzessor p, q; Abspieler a, a2; p.setPlayHead (&a); q.setPlayHead (&a2); setze (p, "ride", 1);
    std::atomic<bool> los { true }; std::atomic<int> bloecke { 0 }; std::atomic<bool> gut { true };
    for (auto* x : { &p, &q }) { x->setProcessingPrecision (juce::AudioProcessor::doublePrecision); x->prepareToPlay (48000, 256); }
    std::vector<double> ton (48000 * 28); for (size_t i = 0; i < ton.size(); ++i) ton[i] = gesangTest ((double) i / 48000, 0);
    std::thread t ([&] { juce::AudioBuffer<double> b (2, 256); juce::MidiBuffer m; std::int64_t pos = 0; while (los) { for (auto* x : { &p, &q }) { for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) b.setSample (c, i, ton[(size_t) ((pos + i) % (std::int64_t) ton.size())]); a.pos = a2.pos = pos; x->processBlock (b, m); if (b.getMagnitude (0, 256) > 40) gut = false; } pos = (pos + 256) % (std::int64_t) (ton.size() - 256); ++bloecke; if (bloecke % 40 == 0) std::this_thread::sleep_for (std::chrono::milliseconds (1)); } });
    std::mt19937 z (3); const auto ende = std::chrono::steady_clock::now() + std::chrono::seconds (sekunden); int n = 0;
    std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor());
    while (std::chrono::steady_clock::now() < ende)
    {
        switch (z() % 9)
        {
            case 0: p.lerneNeu(); break; case 1: p.beendeLernen(); p.wendeAn(); break; case 2: setze (p, "spanne", (float) (z() % 12)); break; case 3: p.zurueck(); break;
            case 4: { juce::MemoryBlock m; p.getStateInformation (m); q.setStateInformation (m.getData(), (int) m.getSize()); break; }
            case 5: p.bearbeite ([&] (auto& b) { b.hand = { { 9, 10, (double) (z() % 5), false } }; }); break; case 6: Verbund::wendeAlleAn(); break; case 7: setze (p, "gain", (float) (z() % 20) - 10); break;
            default: p.ladeVorlage (Vorlagen::instrumente()[z() % 50].id, "pop");
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (15); ++n;
    }
    los = false; t.join(); e.reset();
    pruefe (gut && bloecke > 100, "Druck: " + juce::String (n) + " Eingriffe waehrend " + juce::String (bloecke.load()) + " Bloecken");
}

// Broken project data: no crash, no invalid value, no loud surprise
static void kaputt()
{
    LevelProzessor p; setze (p, "ride", 1); p.ladeVorlage ("leadvocal", "pop"); lerne (p, gesangTest, 15); p.bearbeite ([] (auto& b) { b.hand.push_back ({ 9, 10, 2, false }); b.teile = { { 0, 1, 0 }, { 8, 4, 1 } }; b.offen = { 7 }; }); p.wendeAn(); p.kopiereAB();
    juce::MemoryBlock m; p.getStateInformation (m); const auto t = juce::AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize())->toString();
    std::mt19937 z (11); int geladen = 0; bool gut = true;
    for (int r = 0; r < 300; ++r)
    {
        auto s = t.toStdString();
        for (int k = 0; k < 1 + (int) (z() % 6); ++k)
        {
            size_t i = z() % s.size();
            switch (z() % 4)
            {
                case 0: s[i] = (char) ('0' + z() % 75); break; case 1: s.erase (i, z() % 40); break;
                case 2: { const auto q = s.find ("=\"", i); if (q != std::string::npos) { const auto e = s.find ('"', q + 2); if (e != std::string::npos && e - q < 60) { static const char* w[] = { "nan", "inf", "-1e300", "1e300", "", "-1", "999999999999" }; s.replace (q + 2, e - q - 2, w[z() % 7]); } } break; }
                default: s.insert (i, s.substr (z() % s.size(), z() % 60));
            }
        }
        const auto x = juce::parseXML (juce::String (s)); if (x == nullptr) continue;
        juce::MemoryBlock b; juce::AudioProcessor::copyXmlToBinary (*x, b); LevelProzessor q; q.setStateInformation (b.getData(), (int) b.getSize()); ++geladen;
        const auto o = spieleAb<float> (q, gesangTest, 1.5, 512, 48000, 8.5); for (int i = 0; i < o.getNumSamples(); ++i) if (! std::isfinite (o.getSample (0, i)) || std::abs (o.getSample (0, i)) > 300) gut = false;
    }
    pruefe (gut && geladen > 30, "Beschaedigte Projektdaten: " + juce::String (geladen) + " Varianten geladen, kein Absturz, kein ungueltiger Ton");
}
