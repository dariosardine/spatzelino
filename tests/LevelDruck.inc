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
