// Phase 11: automation (all three stages)
struct GestureCounter : juce::AudioProcessorListener
{
    std::map<int, int> begins;
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int index) override { ++begins[index]; }
};

static int paramIndex (SpatzelinoStageProcessor& p, const char* id)
{
    auto* prm = p.apvts.getParameter (id);
    return prm != nullptr ? prm->getParameterIndex() : -1;
}

static void blocks (std::initializer_list<SpatzelinoStageProcessor*> ps, int count, float gain = 0.25f, int bs = 512)
{
    juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer midi; juce::Random rng (7);
    for (int k = 0; k < count; ++k)
        for (auto* p : ps) { fillNoise (b, rng, gain); p->processBlock (b, midi); }
}

static void automationTests()
{
    auto& h = Shm::region();
    // ---- 1. automation is recognised (audio thread) and shown --------------------------------
    {
        SpatzelinoStageProcessor a; a.prepareToPlay (48000, 512);
        setP (a, "pan", 10.0f);   // GUI / message thread: not automation
        check (! a.isAutomatedNow() && (a.motionBits() & Shm::motionAutomation) == 0, "Automation: Regler im Plugin zaehlt nicht als Cubase-Automation", 0);
        std::thread host ([&a] { auto* prm = a.apvts.getParameter ("pan"); prm->setValueNotifyingHost (prm->convertTo0to1 (30.0f)); });
        host.join();
        check (a.isAutomatedNow() && (a.motionBits() & Shm::motionAutomation) != 0, "Automation: Aenderung aus dem Audio-Thread = Cubase-Automation (Anzeige 'A')", 1);
        setP (a, "lfoOn", 1.0f);
        check ((a.motionBits() & Shm::motionLfo) != 0, "Automation: LFO-Anzeige", 1);
    }

    // ---- 2. group fader / send / mute as parameters (mirrored to every member) ---------------
    {
        SpatzelinoStageProcessor a, b; a.prepareToPlay (48000, 512); b.prepareToPlay (48000, 512);
        const int g = 7;
        Shm::writeGroupName (g, "AutoTest");
        auto& gi = h.group[g];
        gi.levelDb.store (0.0f); gi.sendDb.store (0.0f); gi.mute.store (0);
        a.setGroup (g); b.setGroup (g);
        blocks ({ &a, &b }, 3);
        pump (100);
        // "host automation" on A (audio thread delivery), processed -> shared value
        std::thread host ([&a] { auto* prm = a.apvts.getParameter ("grpLevel"); prm->setValueNotifyingHost (prm->convertTo0to1 (-6.0f)); });
        host.join();
        blocks ({ &a }, 1);
        check (std::abs (gi.levelDb.load() + 6.0f) < 0.05f, "Gruppen-Automation: Pegel einer Spur schreibt den Gruppen-Pegel (Audio-Thread, exakt im Export)", gi.levelDb.load());
        pump (150);
        check (std::abs (param (b, "grpLevel") + 6.0f) < 0.05f, "Gruppen-Automation: andere Mitglieder zeigen denselben Wert", param (b, "grpLevel"));
        blocks ({ &a, &b }, 3);
        check (std::abs (gi.levelDb.load() + 6.0f) < 0.05f, "Gruppen-Automation: gespiegelter Wert wird nicht zurueckgeschrieben", gi.levelDb.load());
        setP (b, "grpMute", 1.0f);
        blocks ({ &b }, 1);
        check (gi.mute.load() == 1, "Gruppen-Automation: Gruppen-Mute als Parameter", (float) gi.mute.load());
        setP (b, "grpMute", 0.0f); blocks ({ &b }, 1);
        // a new member does not push its own (default) value into the group
        SpatzelinoStageProcessor c; c.prepareToPlay (48000, 512);
        blocks ({ &c }, 1);
        c.setGroup (g);
        blocks ({ &c }, 2);
        pump (150);
        check (std::abs (gi.levelDb.load() + 6.0f) < 0.05f && std::abs (param (c, "grpLevel") + 6.0f) < 0.05f,
               "Gruppen-Automation: neues Mitglied uebernimmt den Gruppen-Pegel", param (c, "grpLevel"));
        for (auto* p : { &a, &b, &c }) p->setGroup (0);
        gi.levelDb.store (0.0f); Shm::writeGroupName (g, {});
    }

    // ---- 3. listener position as parameters ---------------------------------------------------
    {
        SpatzelinoStageProcessor a, b; a.prepareToPlay (48000, 512); b.prepareToPlay (48000, 512);
        blocks ({ &a, &b }, 2);
        setP (a, "listenerPosX", 0.4f);
        blocks ({ &a }, 1);
        check (std::abs (h.listenerX.load() - 0.4f) < 1.0e-3f, "Hoerer-Automation: Parameter bewegt den Hoerer", h.listenerX.load());
        pump (150);
        check (std::abs (param (b, "listenerPosX") - 0.4f) < 2.0e-3f, "Hoerer-Automation: alle Instanzen zeigen denselben Hoerer", param (b, "listenerPosX"));
        setP (a, "listenerPosX", 0.0f); blocks ({ &a }, 1); pump (150);
        h.listenerX.store (0.0f);
    }

    // ---- 4. scenes: scope + tempo synced morph + curves ---------------------------------------
    {
        SpatzelinoStageProcessor a; a.prepareToPlay (48000, 512);
        blocks ({ &a }, 2); pump (100);
        setP (a, "pan", -30.0f); setP (a, "width", 60.0f); setP (a, "sendB", -12.0f);
        auto& st = SharedStage::get();
        h.sceneMorphMs.store (0.0f); h.sceneMorphBars.store (0.0f);
        st.saveScene (5, Shm::scenePosition);
        st.saveScene (6, Shm::sceneAll);
        setP (a, "pan", 40.0f); setP (a, "width", 150.0f); setP (a, "sendB", -40.0f);
        st.recallScene (5); pump (120);
        check (std::abs (param (a, "pan") + 30.0f) < 0.5f && std::abs (param (a, "width") - 150.0f) < 0.5f && std::abs (param (a, "sendB") + 40.0f) < 0.5f,
               "Szene 'nur Position': Pan zurueck, Breite und Send bleiben", param (a, "width"));
        st.recallScene (6); pump (120);
        check (std::abs (param (a, "sendB") + 12.0f) < 0.5f && std::abs (param (a, "width") - 60.0f) < 0.5f, "Szene 'alles': auch Hall-Send und Breite", param (a, "sendB"));
        // morph over 1/2 bar at 120 bpm (4/4) = 1000 ms, linear
        setP (a, "pan", 40.0f); st.saveScene (7, Shm::scenePosition); setP (a, "pan", -40.0f);
        h.sceneMorphBars.store (0.5f); h.sceneMorphCurve.store (1);
        st.recallScene (7);
        pump (500);
        const float mid = param (a, "pan");
        pump (900);
        check (mid > -30.0f && mid < 30.0f && std::abs (param (a, "pan") - 40.0f) < 0.5f, "Szenen-Ueberblendung im Songtempo (1/2 Takt) mit linearem Verlauf", mid);
        h.sceneMorphBars.store (0.0f); h.sceneMorphCurve.store (0); h.sceneMorphMs.store (1000.0f); h.activeScene.store (0); h.sceneSaveScope.store (Shm::scenePositionShape);
        st.undoStack.clear(); st.redoStack.clear();
    }

    // ---- 5. throw: sends up while held ------------------------------------------------------
    {
        SpatzelinoStageProcessor hall, t; setP (hall, "mode", 1.0f); hall.prepareToPlay (48000, 512); t.prepareToPlay (48000, 512);
        const int bus = (int) param (hall, "bus");
        setP (t, Shm::sendParamIds[bus], -20.0f);
        for (int k = 0; k < 20; ++k) { blocks ({ &hall, &t }, 1); pump (20); }
        auto* sl = &h.slots[t.getSlotIndex()];
        const float before = sl->busGain[bus].load();
        setP (t, "throwOn", 1.0f);
        blocks ({ &t }, 1);
        const float during = sl->busGain[bus].load();
        check (before > 0.0f && std::abs (juce::Decibels::gainToDecibels (during / before) - 12.0f) < 0.1f, "Throw: Hall-Send +12 dB solange gehalten", juce::Decibels::gainToDecibels (during / juce::jmax (1.0e-9f, before)));
        setP (t, "throwOn", 0.0f); blocks ({ &t }, 1);
        check (std::abs (sl->busGain[bus].load() - before) < 1.0e-6f, "Throw: danach exakt wie vorher", sl->busGain[bus].load());
        setP (t, Shm::sendParamIds[bus], -60.0f); setP (t, "throwOn", 1.0f); blocks ({ &t }, 1);
        check (sl->busGain[bus].load() > 0.5f, "Throw: auch auf einer trockenen Spur hoerbar (erster Hall-Return)", sl->busGain[bus].load());
        setP (t, "throwOn", 0.0f);
    }

    // ---- 6. path templates and grid -----------------------------------------------------------
    {
        bool ok = true;
        for (int i = 0; i < Motion::numTemplates; ++i)
        {
            const auto pts = Motion::makeTemplate (i, 0.0f, 0.4f);
            ok = ok && pts.size() >= 2;
            for (auto& p : pts) ok = ok && p.pan >= -1.0f && p.pan <= 1.0f && p.dist >= 0.0f && p.dist <= 1.0f && p.t >= 0.0f && p.t <= 1.0f;
        }
        check (ok && Motion::templateNames().size() == Motion::numTemplates, "Pfad-Vorlagen: alle gueltig (Bereich, Zeit 0..1)", 1);
        const auto fly = Motion::makeTemplate (Motion::tplFlyBy, 0.0f, 0.5f);
        check (fly.front().pan < -0.9f && fly.back().pan > 0.9f && Motion::templatePlaysOnce (Motion::tplFlyBy), "Pfad-Vorlage Vorbeiflug: links nach rechts, einmal", fly.back().pan);
        const auto q = Motion::quantisePath (Motion::makeTemplate (Motion::tplCircle, 0, 0.5f), 4, false);
        bool onGrid = q.size() == 5;
        for (size_t k = 0; k < q.size(); ++k) onGrid = onGrid && std::abs (q[k].t - (float) k / 4.0f) < 1.0e-6f;
        check (onGrid, "Pfad-Raster: Eckpunkte genau auf 1/4 (gleitend)", (float) q.size());
        const auto st = Motion::quantisePath (Motion::makeTemplate (Motion::tplCircle, 0, 0.5f), 4, true);
        float pn, dn; Motion::evalPath (st, 0.2f, pn, dn);
        float p0, d0; Motion::evalPath (st, 0.01f, p0, d0);
        check (st.size() == 9 && std::abs (pn - p0) < 1.0e-5f, "Pfad-Raster: Stufen halten bis zum naechsten Rasterpunkt", pn - p0);
    }

    // ---- 7. moving a group writes automation on every member (one gesture each) ----------------
    {
        SpatzelinoStageProcessor a, b; a.prepareToPlay (48000, 512); b.prepareToPlay (48000, 512);
        a.updateTrackProperties ({ juce::String ("Grp A"), {} }); b.updateTrackProperties ({ juce::String ("Grp B"), {} });
        setP (a, "pan", -20.0f); setP (a, "distance", 30.0f); setP (b, "pan", 20.0f); setP (b, "distance", 30.0f);
        a.setGroup (9); b.setGroup (9);
        blocks ({ &a, &b }, 4); pump (150);
        GestureCounter ga, gb; a.addListener (&ga); b.addListener (&gb);
        StageView v (a); v.setSize (700, 500); StageViewTestAccess::collect (v); StageViewTestAccess::clearSelection (v);
        const auto start = StageViewTestAccess::screen (v, -0.2f, 0.3f), target = start + juce::Point<float> (30.0f, -20.0f);
        v.mouseDown (fakeMouse (v, start, start));
        v.mouseDrag (fakeMouse (v, target, start));
        v.mouseUp (fakeMouse (v, target, start));
        check (ga.begins[paramIndex (a, "pan")] == 1 && gb.begins[paramIndex (b, "pan")] == 1 && std::abs (param (b, "pan") - 20.0f) > 0.5f,
               "Gruppe ziehen: jedes Mitglied schreibt eine Automations-Geste (Touch/Write)", (float) gb.begins[paramIndex (b, "pan")]);
        a.removeListener (&ga); b.removeListener (&gb);
        a.setGroup (0); b.setGroup (0);
        SharedStage::get().undoStack.clear(); SharedStage::get().redoStack.clear();
    }

    // ---- 8. morph A -> B ---------------------------------------------------------------------
    {
        SpatzelinoStageProcessor a; a.prepareToPlay (48000, 512);
        setP (a, "pan", -50.0f); setP (a, "distance", 10.0f); setP (a, "direction", -170.0f); a.setMorphPoint (false);
        setP (a, "pan", 50.0f); setP (a, "distance", 70.0f); setP (a, "direction", 170.0f); a.setMorphPoint (true);
        setP (a, "pan", 0.0f); setP (a, "distance", 0.0f); setP (a, "direction", 0.0f);
        setP (a, "morphOn", 1.0f); setP (a, "morph", 25.0f);
        blocks ({ &a }, 2);
        check (std::abs (a.effectivePan.load() + 0.25f) < 0.01f && std::abs (a.effectiveDistance.load() - 0.25f) < 0.01f, "Morph: 25 % = ein Viertel von A nach B", a.effectivePan.load());
        setP (a, "morph", 100.0f); blocks ({ &a }, 2);
        check (std::abs (a.effectivePan.load() - 0.5f) < 0.01f && a.positionFromMorph() && (a.motionBits() & Shm::motionMorph) != 0, "Morph: 100 % = Position B", a.effectivePan.load());
        SpatzelinoStageProcessor r; r.prepareToPlay (48000, 512);
        juce::MemoryBlock mb; a.getStateInformation (mb); r.setStateInformation (mb.getData(), (int) mb.getSize());
        float pb[SpatzelinoStageProcessor::morphValues];
        check (r.getMorphPoint (true, pb) && std::abs (pb[0] - 50.0f) < 0.01f, "Morph: A und B werden im Projekt gespeichert", pb[0]);
        setP (a, "morphOn", 0.0f); a.recallMorphPoint (false);
        check (std::abs (param (a, "pan") + 50.0f) < 0.5f, "Morph: 'A laden' setzt die Regler", param (a, "pan"));
    }

    // ---- 9. envelope follower -----------------------------------------------------------------
    {
        SpatzelinoStageProcessor a, src; a.prepareToPlay (48000, 512); src.prepareToPlay (48000, 512);
        src.updateTrackProperties ({ juce::String ("Follow Kick"), {} });
        setP (a, "distance", 60.0f); setP (a, "followOn", 1.0f); setP (a, "followAmount", -40.0f);
        blocks ({ &a }, 20, 0.0005f);   // quiet (-66 dB < threshold): stays
        check (std::abs (a.effectiveDistance.load() - 0.6f) < 0.01f, "Huellkurve: leise = bleibt am Platz", a.effectiveDistance.load());
        blocks ({ &a }, 20, 0.9f);       // loud: comes closer
        check (a.effectiveDistance.load() < 0.45f && a.followValue.load() > 0.5f, "Huellkurve: laut = kommt naeher", a.effectiveDistance.load());
        // other track as the source
        blocks ({ &src }, 2); pump (100);
        a.setFollowSourceName ("Follow Kick"); setP (a, "followSource", 1.0f);
        pump (100);
        blocks ({ &src, &a }, 20, 0.0005f);
        const float quiet = a.effectiveDistance.load();
        { juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rng (3);
          for (int k = 0; k < 20; ++k) { fillNoise (b, rng, 0.9f); src.processBlock (b, midi); fillNoise (b, rng, 0.0005f); a.processBlock (b, midi); } }
        check (std::abs (quiet - 0.6f) < 0.02f && a.effectiveDistance.load() < 0.45f, "Huellkurve: andere Spur (z. B. Kick) bewegt diese Spur", a.effectiveDistance.load());
        setP (a, "followOn", 0.0f); blocks ({ &a }, 1);
        check (std::abs (a.effectiveDistance.load() - 0.6f) < 1.0e-4f, "Huellkurve aus: exakt die eingestellte Position", a.effectiveDistance.load());
    }

    // ---- 10. room automation: smooth (no NaN, the newest room is loaded) ------------------------
    {
        SpatzelinoStageProcessor hall; setP (hall, "mode", 1.0f); setP (hall, "reverbEngine", 1.0f); setP (hall, "roomType", 4.0f);
        hall.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
        bool finite = true;
        for (int k = 0; k < 120; ++k)
        {
            if (k % 4 == 0) setP (hall, "roomW", 10.0f + (float) k * 0.25f);   // automation ramp 10 -> 40 m
            b.clear(); hall.processBlock (b, midi);
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 512; ++i) finite = finite && std::isfinite (b.getSample (ch, i));
            pump (10);
        }
        pump (900);
        const float rtA = hall.getRt60Mid();
        setP (hall, "roomW", 10.0f); pump (900);
        check (finite && rtA > hall.getRt60Mid(), "Raum-Automation: laeuft ohne Aussetzer, der zuletzt eingestellte Raum wird geladen", rtA);
    }

    // ---- 11. LFO extras: fixed random seed, fade-in, start at playback ---------------------------
    {
        SpatzelinoStageProcessor a, b; a.prepareToPlay (48000, 512); b.prepareToPlay (48000, 512);
        for (auto* p : { &a, &b }) { setP (*p, "lfoOn", 1.0f); setP (*p, "lfoShape", 3.0f); setP (*p, "lfoSeed", 42.0f); setP (*p, "lfoPanDepth", 80.0f); }
        blocks ({ &a, &b }, 3);
        check (std::abs (a.effectivePan.load() - b.effectivePan.load()) < 1.0e-5f, "LFO Zufall mit fester Nr.: gleicher Verlauf auf verschiedenen Spuren", a.effectivePan.load() - b.effectivePan.load());
        setP (b, "lfoSeed", 0.0f); blocks ({ &b }, 1);
        SpatzelinoStageProcessor f; f.prepareToPlay (48000, 512);
        setP (f, "lfoOn", 1.0f); setP (f, "lfoShape", 0.0f); setP (f, "lfoPanDepth", 100.0f); setP (f, "lfoPhase", 90.0f); setP (f, "lfoFade", 2.0f);
        blocks ({ &f }, 1, 0.25f, 64);
        const float early = std::abs (f.effectivePan.load());
        check (early < 0.05f, "LFO einblenden: am Anfang (fast) keine Bewegung", early);
    }
}
