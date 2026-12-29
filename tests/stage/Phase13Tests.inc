// Phase 13: room for the voice, throw target, complete undo, meters only when shown, CPU report
static void phase13Tests()
{
    auto& h = Shm::region();
    // ---- room for the voice --------------------------------------------------------------------
    {
        SpatzelinoStageProcessor hall, vox, pad; setP (hall, "mode", 1.0f);
        for (auto* p : { &hall, &vox, &pad }) p->prepareToPlay (48000, 512);
        const int bus = (int) param (hall, "bus");
        setP (pad, Shm::sendParamIds[bus], -10.0f); setP (pad, "voxDuck", 6.0f); setP (vox, "voxLead", 1.0f);
        for (int k = 0; k < 20; ++k) { blocks ({ &hall }, 1); blocks ({ &vox, &pad }, 1, 0.0002f); pump (20); }
        auto* sl = &h.slots[pad.getSlotIndex()];
        const float open = sl->busGain[bus].load();
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rng (4);
        for (int k = 0; k < 60; ++k) { fillNoise (b, rng, 0.5f); vox.processBlock (b, midi); fillNoise (b, rng, 0.2f); pad.processBlock (b, midi); }
        const float ducked = sl->busGain[bus].load();
        check (open > 0.0f && std::abs (juce::Decibels::gainToDecibels (ducked / open) + 6.0f) < 0.3f, "Platz fuer Gesang: Hall-Send der anderen Spur -6 dB, solange die Lead-Stimme klingt", juce::Decibels::gainToDecibels (ducked / juce::jmax (1.0e-9f, open)));
        for (int k = 0; k < 400; ++k) { fillNoise (b, rng, 0.0002f); vox.processBlock (b, midi); fillNoise (b, rng, 0.2f); pad.processBlock (b, midi); }
        check (std::abs (juce::Decibels::gainToDecibels (sl->busGain[bus].load() / open)) < 0.1f, "Platz fuer Gesang: kommt zurueck, wenn die Stimme pausiert", sl->busGain[bus].load());
        setP (vox, "voxDuck", 6.0f);
        blocks ({ &vox }, 2, 0.5f);
        check (vox.duckNow.load() == 0.0f, "Platz fuer Gesang: die Lead-Stimme selbst wird nie zurueckgenommen", vox.duckNow.load());
    }
    // ---- throw target: only the delay return ------------------------------------------------------
    {
        SpatzelinoStageProcessor hall, delay, t; setP (hall, "mode", 1.0f); setP (delay, "mode", 1.0f);
        hall.prepareToPlay (48000, 512); delay.prepareToPlay (48000, 512); t.prepareToPlay (48000, 512);
        setP (delay, "busType", 3.0f); setP (delay, "bus", 1.0f);
        for (int k = 0; k < 20; ++k) { blocks ({ &hall, &delay, &t }, 1); pump (20); }
        const int bh = (int) param (hall, "bus"), bd = (int) param (delay, "bus");
        setP (t, Shm::sendParamIds[bh], -20.0f);
        blocks ({ &t }, 2);
        auto* sl = &h.slots[t.getSlotIndex()];
        const float hallBefore = sl->busGain[bh].load();
        setP (t, "throwTarget", 4.0f); setP (t, "throwOn", 1.0f);
        blocks ({ &t }, 1);
        check (bh != bd && std::abs (sl->busGain[bh].load() - hallBefore) < 1.0e-6f && sl->busGain[bd].load() > 0.5f,
               "Throw-Ziel Effekt/Delay: nur der Delay-Return bekommt den Throw, der Hall bleibt", sl->busGain[bd].load());
        setP (t, "throwOn", 0.0f); blocks ({ &t }, 1);
        check (sl->busGain[bd].load() == 0.0f, "Throw-Ziel: danach wieder aus", sl->busGain[bd].load());
    }
    // ---- undo covers morph points, scenes and the follower source -------------------------------
    {
        auto& st = SharedStage::get();
        SpatzelinoStageProcessor a; a.prepareToPlay (48000, 512);
        blocks ({ &a }, 2); pump (100);
        st.undoStack.clear(); st.redoStack.clear();
        st.commitUndoPoint();
        setP (a, "pan", 30.0f); a.setMorphPoint (false); a.setFollowSourceName ("Kick"); st.saveScene (3, Shm::scenePosition);
        st.commitUndoPoint();
        float v[SpatzelinoStageProcessor::morphValues], sc[SpatzelinoStageProcessor::sceneValues];
        const bool had = a.hasMorphPoint (false) && a.getSceneValues (3, sc);
        st.undo();
        check (had && ! a.hasMorphPoint (false) && a.getFollowSourceName().isEmpty() && ! a.getSceneValues (3, sc),
               "Strg+Z nimmt auch Morph-Punkt, Szene und Huellkurven-Quelle zurueck", (float) a.hasMorphPoint (false));
        st.redo();
        check (a.getMorphPoint (false, v) && std::abs (v[0] - 30.0f) < 0.01f && a.getFollowSourceName() == "Kick" && a.getSceneValues (3, sc),
               "Wiederholen stellt sie wieder her", v[0]);
        st.undoStack.clear(); st.redoStack.clear();
        h.sceneSaveScope.store (Shm::scenePositionShape);
    }
    // ---- displays are computed only while shown; CPU is published ---------------------------------
    {
        SpatzelinoStageProcessor a; a.prepareToPlay (48000, 512);
        h.viewerMs.store (0);
        blocks ({ &a }, 20); pump (5300);
        check (! a.metersWanted.load(), "Ohne offenes Fenster: Anzeige-Messungen aus (spart Rechenlast)", (float) a.metersWanted.load());
        {
            StageView v (a); v.setSize (400, 300); StageViewTestAccess::collect (v);
            pump (120);
            check (a.metersWanted.load(), "Fenster offen: Messungen laufen", (float) a.metersWanted.load());
        }
        blocks ({ &a }, 30);
        check (h.slots[a.getSlotIndex()].cpu.load() > 0.0f && h.slots[a.getSlotIndex()].blockSize.load() == 512, "Diagnose: Rechenlast und Blockgroesse je Instanz", h.slots[a.getSlotIndex()].cpu.load() * 100.0f);
    }
    // ---- first-person view: real 3D geometry -----------------------------------------------------
    {
        SpatzelinoStageProcessor a; a.prepareToPlay (48000, 512);
        StageView bird (a); bird.setSize (700, 500);
        PerspectiveView fp (a, bird); fp.setSize (900, 520);
        bool inside = true; double worstDir = 0.0;
        for (float pan : { -1.0f, -0.5f, 0.0f, 0.7f, 1.0f })
            for (float dist : { 0.0f, 0.3f, 1.0f })
                for (float el : { -45.0f, -20.0f, 0.0f, 30.0f, 45.0f })
                {
                    const auto v = fp.see (pan, dist, el, 0.5f);
                    inside = inside && v.rel.z + 1.2f - v.bodyRadius > -1.0e-3f && v.rel.z + 1.2f + v.bodyRadius < 5.0f + 1.0e-3f;   // club: 5 m high
                    const auto c = fp.projectRel (v.rel.x, v.rel.y, v.rel.z);
                    worstDir = juce::jmax (worstDir, (double) c.getDistanceFrom (fp.toScreen (v.az, v.el)));
                }
        check (inside, "Ich-Perspektive: Koerper liegt nie im Boden oder in der Decke (jede Position)", (float) inside);
        check (worstDir < 0.05, "Ich-Perspektive: gezeichnete Richtung = Pan und Hoehe exakt (max. Abweichung in Pixel)", worstDir);
        const auto nearV = fp.see (0.0f, 0.2f, 0.0f, 0.0f), farV = fp.see (0.0f, 0.8f, 0.0f, 0.0f);
        const double law = std::asin (0.3 / nearV.drawMetres) / std::asin (0.3 / farV.drawMetres);
        check (std::abs (nearV.angularRadius / farV.angularRadius - law) < 1.0e-4 && nearV.truePx > farV.truePx * 2.0f,
               "Ich-Perspektive: Groesse = echter Sehwinkel asin (Radius / Entfernung)", nearV.truePx);
    }
}
