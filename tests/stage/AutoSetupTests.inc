// Automatic panning by track name (AutoSetup + InstrumentDb): ONLY the pan is set
static void feedCentred (std::initializer_list<SpatzelinoStageProcessor*> ps, int blocks, float prePan = 0.0f)
{
    // mono material at prePan (0 = centre): auto pan waits for this measurement of the recording
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rng (21);
    const double t = (prePan + 1.0) * juce::MathConstants<double>::pi * 0.25;
    for (int k = 0; k < blocks; ++k)
        for (auto* p : ps)
        {
            for (int i = 0; i < 512; ++i) { const double x = (rng.nextDouble() - 0.5) * 0.4; b.setSample (0, i, (float) (x * std::cos (t) * 1.41421356)); b.setSample (1, i, (float) (x * std::sin (t) * 1.41421356)); }
            p->processBlock (b, midi);
        }
}

static void autoSetupTests()
{
    const bool was = AutoSetup::enabled();
    AutoSetup::setEnabled (true);
    SharedStage::get().undoStack.clear(); SharedStage::get().redoStack.clear();
    {
        SpatzelinoStageProcessor kick, snare, ohL, ohR, vox, unknown;
        SpatzelinoStageProcessor* all[] = { &kick, &snare, &ohL, &ohR, &vox, &unknown };
        const char* names[] = { "Kick In", "Snare Top", "OH L", "OH R", "Lead Vocal", "Spur 17" };
        setP (vox, "pan", -40.0f);    // panned by hand before: must stay as it is
        setP (snare, "distance", 25.0f);   // other settings by hand: pan is still set, distance kept
        for (int i = 0; i < 6; ++i) { all[i]->updateTrackProperties ({ names[i], {} }); all[i]->prepareToPlay (48000, 512); }
        pump (600);
        check (kick.apvts.state.getProperty ("autoState").toString().isEmpty(), "Auto: ohne Signal noch nicht gepannt (wartet auf die Messung der Aufnahme)", 0);
        feedCentred ({ &kick, &snare, &ohL, &ohR, &vox, &unknown }, 12);
        pump (4200);   // new instances wait up to 3 s for a host state
        check (param (ohL, "pan") < -10.0f && param (ohR, "pan") > 10.0f, "Auto: OH L links, OH R rechts", param (ohR, "pan") - param (ohL, "pan"));
        check (kick.apvts.state.getProperty ("autoState").toString() == "auto" && std::abs (param (kick, "pan")) < 5.0f, "Auto: Kick in der Mitte", param (kick, "pan"));
        bool onlyPan = true;
        for (auto* p : all)
            for (auto* id : { "height", "width", "direction", "size", "radiation", "monoBassOn", "level", "sendB", "sendC" })
                if (auto* prm = p->apvts.getParameter (id); std::abs (prm->getValue() - prm->getDefaultValue()) > 1.0e-4f) onlyPan = false;
        onlyPan = onlyPan && std::abs (param (kick, "distance")) < 1.0e-4f && std::abs (param (snare, "distance") - 25.0f) < 0.1f
                && std::abs (param (kick, "sendA") - 0.0f) < 1.0e-4f;
        for (auto* p : all) onlyPan = onlyPan && p->getGroup() == 0 && ! p->getGroupMirror();
        check (onlyPan, "Auto: nur Pan geaendert (Entfernung, Hoehe, Breite, Sends, Gruppen unberuehrt)", (float) onlyPan);
        check (std::abs (param (snare, "pan")) > 0.5f || snare.apvts.state.getProperty ("autoState").toString() == "auto",
               "Auto: Spur mit anderen Hand-Einstellungen wird trotzdem gepannt", param (snare, "pan"));
        check (std::abs (param (vox, "pan") + 40.0f) < 0.5f && vox.apvts.state.getProperty ("autoState").toString() == "manual",
               "Auto: von Hand gepannte Spur bleibt unangetastet", param (vox, "pan"));
        check (unknown.apvts.state.getProperty ("autoState").toString().isEmpty() && std::abs (param (unknown, "pan")) < 1.0e-4f,
               "Auto: unbekannter Name bleibt neutral (bit-perfekt)", param (unknown, "pan"));
        check (AutoSetup::describe (kick).startsWith (juce::String::fromUTF8 ("Erkannt: ")), "Auto: Anzeige 'Erkannt: ...'", 1);

        // a manual pan edit turns the track manual: later ticks leave it alone
        setP (ohL, "pan", -33.0f);
        pump (1400);
        check (ohL.apvts.state.getProperty ("autoState").toString() == "manual" && std::abs (param (ohL, "pan") + 33.0f) < 0.5f,
               "Auto: Hand-Pan -> Spur wird 'von Hand'", param (ohL, "pan"));

        // undo takes the automatic panning back and it does not come again
        while (SharedStage::get().undo()) {}
        pump (1400);
        check (std::abs (param (ohR, "pan")) < 0.5f, "Auto: Strg+Z nimmt das automatische Pannen zurueck und es kommt nicht wieder", param (ohR, "pan"));

        // "Jetzt alle nach Namen pannen" overrides manual tracks (pan only)
        AutoSetup::arrangeAllNow();
        check (param (ohR, "pan") > 10.0f && std::abs (param (vox, "pan")) < 10.0f && std::abs (param (snare, "distance") - 25.0f) < 0.1f,
               "Auto: 'Jetzt alle pannen' setzt nur Pan, auch bei Hand-Spuren", param (vox, "pan"));
    }
    SharedStage::get().undoStack.clear(); SharedStage::get().redoStack.clear();
    {
        // an already panned recording (drum stem from Superior Drummer's mixer) is not panned twice;
        // the drummer's perspective mirrors the kit (hi-hat left), the audience's puts it right
        SpatzelinoStageProcessor tomPre, hat, kick;
        tomPre.updateTrackProperties ({ "07 Racktom 1", {} }); hat.updateTrackProperties ({ "05 HiHat", {} }); kick.updateTrackProperties ({ "01 Kick In", {} });
        for (auto* p : { &tomPre, &hat, &kick }) p->prepareToPlay (48000, 512);
        const bool wasDrummer = AutoSetup::drummerPerspective();
        AutoSetup::setDrummerPerspective (true);
        feedCentred ({ &tomPre }, 12, -0.25f);
        feedCentred ({ &hat, &kick }, 12);
        pump (4200);
        check (std::abs (param (tomPre, "pan")) < 1.0e-4f && tomPre.apvts.state.getProperty ("autoState").toString() == "prepanned",
               "Auto: schon gepannte Aufnahme (L 25 %) wird nicht nochmal gepannt", param (tomPre, "pan"));
        check (AutoSetup::describe (tomPre).contains ("schon gepannt"), "Auto: Anzeige 'Aufnahme schon gepannt'", 1);
        check (param (hat, "pan") < -5.0f, "Auto: Schlagzeuger-Perspektive (Superior Drummer): Hi-Hat links", param (hat, "pan"));
        AutoSetup::setDrummerPerspective (false);
        AutoSetup::arrangeAllNow();
        check (param (hat, "pan") > 5.0f && std::abs (param (tomPre, "pan")) < 1.0e-4f,
               "Auto: Publikums-Perspektive: Hi-Hat rechts; gepannte Aufnahme bleibt auch bei 'alle pannen'", param (hat, "pan"));
        AutoSetup::setDrummerPerspective (wasDrummer);
    }
    SharedStage::get().undoStack.clear(); SharedStage::get().redoStack.clear();
    {
        // a saved project: the host state arrives after creation -> never re-panned
        SpatzelinoStageProcessor saved;
        saved.updateTrackProperties ({ "Gitarre L", {} });
        saved.prepareToPlay (48000, 512);
        {
            SpatzelinoStageProcessor proto; setP (proto, "distance", 40.0f);
            juce::MemoryBlock mb; proto.getStateInformation (mb);
            pump (300);
            saved.setStateInformation (mb.getData(), (int) mb.getSize());
        }
        pump (4200);
        check (std::abs (param (saved, "pan")) < 1.0e-4f && std::abs (param (saved, "distance") - 40.0f) < 0.5f, "Auto: gespeichertes Projekt wird nicht umgestellt", param (saved, "pan"));
    }
    SharedStage::get().undoStack.clear(); SharedStage::get().redoStack.clear();
    AutoSetup::setEnabled (was);
    pump (100);
}
