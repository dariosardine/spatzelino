// Editor: Einfach/Profi, setup check with fixes, assistant, shared operating model (Phase 9)

struct EditorTestAccess
{
    static int pages (SpatzelinoStageEditor& e) { return (int) e.pages.size(); }
    static juce::StringArray hidden (SpatzelinoStageEditor& e) { return e.hiddenChangedSettings(); }
    static void refresh (SpatzelinoStageEditor& e) { e.updateVisibility(); }
};

static juce::TextButton* findButton (juce::Component& root, const juce::String& startsWith)
{
    for (auto* c : root.getChildren())
    {
        if (auto* b = dynamic_cast<juce::TextButton*> (c))
            if (b->isVisible() && b->getButtonText().startsWith (startsWith)) return b;
        if (auto* b = findButton (*c, startsWith)) return b;
    }
    return nullptr;
}

static bool hasIssue (const std::vector<SetupCheck::Issue>& v, const juce::String& part, SetupCheck::Issue* out = nullptr)
{
    for (auto& i : v) if (i.title.contains (part)) { if (out) *out = i; return true; }
    return false;
}

// every tab must be reachable with the mouse: nothing may lie on top of it, and a click must switch
static void tabTests()
{
    const bool vorher = SharedStage::get().profiMode();
    for (bool profi : { true, false })
        for (float modus : { 0.0f, 1.0f })
        {
            SpatzelinoStageProcessor p; p.prepareToPlay (48000, 512); setP (p, "mode", modus); pump (50);
            SpatzelinoStageEditor::setProfiMode (profi);
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); ed->setVisible (true); pump (80);
            juce::Array<juce::TextButton*> tabs;
            for (auto* c : ed->getChildren()) if (auto* b = dynamic_cast<juce::TextButton*> (c)) if (b->getRadioGroupId() == 77) tabs.add (b);
            juce::String verdeckt;
            for (auto* b : tabs)
            {
                auto* oben = ed->getComponentAt (b->getBounds().getCentre());
                if (oben != b) verdeckt << b->getButtonText() << " (" << (oben != nullptr ? juce::String (typeid (*oben).name()) + " " + oben->getName() + " " + oben->getBounds().toString() : juce::String ("nichts")) << ") ";
            }
            check (verdeckt.isEmpty() && tabs.size() > 1, juce::String ("Reiter mit der Maus erreichbar") + (profi ? ", Profi" : ", Einfach") + (modus > 0 ? ", Hall-Return" : ", Spur") + (verdeckt.isEmpty() ? juce::String() : ": " + verdeckt), tabs.size());
            // a real click: the button triggers, the list of tabs may not be rebuilt under it
            if (tabs.size() > 1)
            {
                juce::Component::SafePointer<juce::TextButton> letzter (tabs.getLast()); const auto name = letzter->getButtonText();
                letzter->triggerClick(); pump (120);
                bool an = false; for (auto* c : ed->getChildren()) if (auto* b = dynamic_cast<juce::TextButton*> (c)) if (b->getRadioGroupId() == 77 && b->getButtonText() == name) an = b->getToggleState();
                check (an, "Reiter-Klick schaltet um: " + name, an);
            }
        }
    SpatzelinoStageEditor::setProfiMode (vorher);
}

static void findeBoxen (juce::Component& c, juce::Array<juce::ComboBox*>& l)
{
    for (auto* k : c.getChildren()) { if (auto* b = dynamic_cast<juce::ComboBox*> (k)) if (b->isShowing()) l.add (b); findeBoxen (*k, l); }
}

// every choice box must open on a click and stay open (found in Cubase on 29.12.2026: no box opened)
static void auswahlTests()
{
    SpatzelinoStageProcessor p; p.prepareToPlay (48000, 512); pump (50);
    const bool vorher = SharedStage::get().profiMode(); SpatzelinoStageEditor::setProfiMode (true);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->addToDesktop (0); ed->setVisible (true); ed->toFront (true); pump (400); juce::Component::unfocusAllComponents(); pump (50);
    juce::Array<juce::ComboBox*> l; findeBoxen (*ed, l);
    check (l.size() > 0, "Auswahlfelder gefunden", l.size());
    for (auto* b : l)
    {
        auto* oben = ed->getComponentAt (ed->getLocalPoint (b, b->getLocalBounds().getCentre()));
        check (oben != nullptr && (oben == b || b->isParentOf (oben)), "Auswahlfeld liegt frei: " + b->getTitle() + " " + b->getBounds().toString() + (oben != nullptr ? juce::String (" oben: ") + typeid (*oben).name() + oben->getName() + oben->getBounds().toString() : juce::String()), 0);
        const auto mitte = b->getLocalBounds().getCentre().toFloat();
        auto src = juce::Desktop::getInstance().getMainMouseSource();
        const auto jetzt = juce::Time::getCurrentTime();
        juce::MouseEvent e (src, mitte, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, b, b, jetzt, mitte, jetzt, 1, false);
        b->mouseDown (e); pump (20);
        const bool offen1 = b->isPopupActive();
        b->mouseUp (e); pump (600);
        const bool offen2 = b->isPopupActive();
        // a build server has no window in front: there JUCE closes every menu on purpose
        check (offen1 && (offen2 || ! juce::Process::isForegroundProcess()), "Auswahlfeld geht auf und bleibt offen: " + b->getTitle(), offen1 + 2 * offen2);
        juce::PopupMenu::dismissAllActiveMenus(); pump (100);
    }
    ed = nullptr; SpatzelinoStageEditor::setProfiMode (vorher);
}

static void uiTests()
{
    auswahlTests();
    tabTests();
    const bool profiBefore = SharedStage::get().profiMode();
    // 1. Einfach / Profi pages and the hint for hidden active settings
    {
        SpatzelinoStageProcessor t; t.prepareToPlay (48000, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (t.createEditor());
        auto& e = *dynamic_cast<SpatzelinoStageEditor*> (ed.get());
        SpatzelinoStageEditor::setProfiMode (true);  EditorTestAccess::refresh (e);
        const int profiPages = EditorTestAccess::pages (e);
        SpatzelinoStageEditor::setProfiMode (false); EditorTestAccess::refresh (e);
        const int simplePages = EditorTestAccess::pages (e);
        check (profiPages == 11 && simplePages == 3, "Spur: Profi 11 Seiten in 5 Gruppen, Einfach 3 Seiten", simplePages);
        check (EditorTestAccess::hidden (e).isEmpty(), "Einfach: keine versteckten Einstellungen aktiv (Standard)", EditorTestAccess::hidden (e).size());
        setP (t, "dopplerOn", 1.0f); setP (t, "monoBassOn", 1.0f);
        const auto h = EditorTestAccess::hidden (e);
        check (h.contains ("Doppler") && h.contains ("Mono-Bass"), "Einfach: aktive Profi-Einstellungen werden genannt (Doppler, Mono-Bass)", h.size());
        SpatzelinoStageProcessor r; setP (r, "mode", 1.0f); r.prepareToPlay (48000, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed2 (r.createEditor());
        auto& e2 = *dynamic_cast<SpatzelinoStageEditor*> (ed2.get());
        EditorTestAccess::refresh (e2);
        const int simpleRoom = EditorTestAccess::pages (e2);
        SpatzelinoStageEditor::setProfiMode (true); EditorTestAccess::refresh (e2);
        check (simpleRoom == 2 && EditorTestAccess::pages (e2) == 5, "Hall-Return: Einfach 2, Profi 5 Seiten", EditorTestAccess::pages (e2));
    }
    // 2. setup check: mono on -> problem, fix turns it off
    {
        SpatzelinoStageProcessor t; t.prepareToPlay (48000, 512);
        t.updateTrackProperties ({ juce::String ("Pruefspur"), {} });
        setP (t, "monoCheck", 1.0f); setP (t, "compare", 1.0f);
        pump (150);
        auto issues = SetupCheck::run (t, {});
        SetupCheck::Issue mono, ab;
        const bool found = hasIssue (issues, juce::String::fromUTF8 ("Mono-Abhören ist an: Pruefspur"), &mono) && hasIssue (issues, "A/B-Original aktiv: Pruefspur", &ab);
        check (found && mono.level == SetupCheck::problem && mono.fix != nullptr, "Pruefen: Mono-Abhoeren erkannt (Problem, mit Beheben)", (double) issues.size());
        if (mono.fix) mono.fix();
        if (ab.fix) ab.fix();
        pump (150);
        check (param (t, "monoCheck") < 0.5f && param (t, "compare") < 0.5f, "Pruefen: Beheben schaltet Mono und A/B aus", param (t, "monoCheck"));
        check (! hasIssue (SetupCheck::run (t, {}), "Pruefspur"), "Pruefen: danach kein Hinweis mehr zu dieser Spur", 1);
    }
    // 3. two returns on one bus -> fix moves the second one to a free bus
    {
        SpatzelinoStageProcessor r1, r2, t;
        for (auto* p : { &r1, &r2 }) { setP (*p, "mode", 1.0f); p->prepareToPlay (48000, 512); }
        t.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
        auto run = [&] (int blocks) { for (int k = 0; k < blocks; ++k) for (auto* p : { &r1, &r2, &t }) { b.clear(); p->processBlock (b, midi); } };
        run (10); pump (150); run (5);
        SetupCheck::Issue dup;
        const bool found = hasIssue (SetupCheck::run (t, {}), "Zwei Hall-Returns auf Bus A", &dup);
        check (found && dup.fix != nullptr && dup.level == SetupCheck::problem, "Pruefen: zwei Hall-Returns auf Bus A erkannt", found);
        if (dup.fix) dup.fix();
        run (5); pump (150); run (10); pump (150);
        const bool moved = (int) param (r1, "bus") != (int) param (r2, "bus");
        check (moved && ! hasIssue (SetupCheck::run (t, {}), "Zwei Hall-Returns"), "Pruefen: Beheben legt den zweiten Return auf einen freien Bus", param (r2, "bus"));

        // 4. send to a bus without a return -> warning, fix: send off
        setP (t, "sendH", -10.0f);
        run (5); pump (150);
        SetupCheck::Issue dead;
        const bool deadFound = hasIssue (SetupCheck::run (t, {}), "Send an Bus H", &dead);
        if (dead.fix) dead.fix();
        pump (100);
        check (deadFound && param (t, "sendH") <= -60.0f, "Pruefen: Send ins Leere (Bus H) erkannt und ausgeschaltet", param (t, "sendH"));
    }
    // 5. assistant on a Hall-Return: type -> bus -> engine -> connect all tracks
    {
        SpatzelinoStageProcessor r, t; setP (r, "mode", 1.0f);
        r.prepareToPlay (48000, 512); t.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
        for (int k = 0; k < 10; ++k) for (auto* p : { &r, &t }) { b.clear(); p->processBlock (b, midi); }
        pump (150);
        AssistantPanel ap (r, {}, {});
        ap.setSize (760, 420);
        auto click = [&] (const char* text)
        {
            auto* btn = findButton (ap, juce::String::fromUTF8 (text));
            if (btn != nullptr) { btn->triggerClick(); pump (80); }
            return btn != nullptr;
        };
        bool ok = click ("Plate");
        ok = click ("Bus C") && ok;
        ok = click ("Externes Hall-Plugin") && ok;
        for (int k = 0; k < 10; ++k) for (auto* p : { &r, &t }) { b.clear(); p->processBlock (b, midi); }
        pump (100);
        ok = click ("Alle Spuren") && ok;
        pump (150);
        check (ok && (int) param (r, "busType") == 2 && (int) param (r, "bus") == 2 && (int) param (r, "reverbEngine") == 0,
               "Assistent: Typ Plate, Bus C, externer Hall gesetzt", param (r, "bus"));
        check (std::abs (param (t, "sendC") + 12.0f) < 0.01f, "Assistent: alle Spuren senden -12 dB an Bus C", param (t, "sendC"));
    }
    // 6. operating model in the bird's-eye view
    {
        SpatzelinoStageProcessor a, c2; a.prepareToPlay (48000, 512); c2.prepareToPlay (48000, 512);
        setP (a, "pan", -40.0f); setP (a, "distance", 40.0f); setP (c2, "pan", 40.0f); setP (c2, "distance", 60.0f);
        pump (80);
        StageView v (a); v.setSize (700, 500);
        StageViewTestAccess::collect (v);
        const auto pa = StageViewTestAccess::screen (v, -0.4f, 0.4f);
        // wheel over a source = height (third axis), horizontal wheel = nothing
        juce::MouseWheelDetails w {}; w.deltaY = 0.25f;
        v.mouseWheelMove (fakeMouse (v, pa, pa), w);
        const float h1 = param (a, "height");
        juce::MouseWheelDetails wx {}; wx.deltaX = 0.5f; wx.deltaY = 0.0f;
        v.mouseWheelMove (fakeMouse (v, pa, pa), wx);
        check (h1 > 1.0f && param (a, "height") == h1, "Von oben: Mausrad = Hoehe, waagrecht = nichts", h1);
        // click on a selected source of a multi-selection keeps only this one
        StageViewTestAccess::select (v, { a.getSlotIndex(), c2.getSlotIndex() });
        v.mouseDown (fakeMouse (v, pa, pa)); v.mouseUp (fakeMouse (v, pa, pa));
        check (StageViewTestAccess::selectedCount (v) == 1, "Klick auf ausgewaehlte Spur: nur sie bleibt ausgewaehlt", StageViewTestAccess::selectedCount (v));
        // L locks the selection, a locked source does not move with the keys
        StageViewTestAccess::select (v, a.getSlotIndex());
        StageViewTestAccess::key (v, juce::KeyPress ('L'));
        pump (50); StageViewTestAccess::collect (v);
        const float panBefore = param (a, "pan");
        StageViewTestAccess::key (v, juce::KeyPress (juce::KeyPress::rightKey));
        check (a.isLocked() && param (a, "pan") == panBefore, "Taste L sperrt, gesperrte Spur bleibt bei Pfeiltasten", param (a, "pan"));
        a.setLocked (false);
        // M with nothing selected in a Hall-Return editor: no crash, nothing happens
        SpatzelinoStageProcessor r; setP (r, "mode", 1.0f); r.prepareToPlay (48000, 512);
        StageView rv (r); rv.setSize (700, 500); StageViewTestAccess::collect (rv); StageViewTestAccess::clearSelection (rv);
        check (StageViewTestAccess::key (rv, juce::KeyPress ('M')) && param (a, "mute") < 0.5f, "Taste M ohne Auswahl im Hall-Return: kein Absturz", 1);
    }
    // 7. a fresh project (factory send A, no return yet) is no warning
    {
        SpatzelinoStageProcessor t; t.prepareToPlay (48000, 512); pump (150);
        const auto issues = SetupCheck::run (t, {});
        check (SetupCheck::countAtLeast (issues, SetupCheck::warning) == 0, "Pruefen: frisches Projekt ohne Fehlalarm (Warnungen)", SetupCheck::countAtLeast (issues, SetupCheck::warning));
    }
    // 8. bird's eye: Alt-drag turns the whole (mirrored) group by the accumulated angle
    {
        SpatzelinoStageProcessor a, b; a.prepareToPlay (48000, 512); b.prepareToPlay (48000, 512);
        setP (a, "pan", -40.0f); setP (a, "distance", 40.0f); setP (b, "pan", 40.0f); setP (b, "distance", 40.0f);
        a.setGroup (3); b.setGroup (3); b.setGroupMirror (true);
        pump (80);
        StageView v (a); v.setSize (700, 500); StageViewTestAccess::collect (v);
        const auto c = StageViewTestAccess::screen (v, -0.4f, 0.4f);
        const auto alt = juce::ModifierKeys::altModifier;
        v.mouseDown (fakeMouse (v, c, c, alt));
        // several drag events towards 90 degrees (to the right of the circle)
        for (int k = 1; k <= 6; ++k)
        {
            const float ang = juce::degreesToRadians (15.0f * (float) k);
            const auto pt = c + juce::Point<float> (std::sin (ang), std::cos (ang)) * 60.0f;
            v.mouseDrag (fakeMouse (v, pt, c, alt));
            StageViewTestAccess::collect (v);
        }
        v.mouseUp (fakeMouse (v, c, c, alt));
        check (std::abs (param (a, "direction") - 90.0f) < 1.0f && std::abs (param (b, "direction") + 90.0f) < 1.0f,
               "Von oben Alt+Ziehen: Gruppe dreht um den ganzen Winkel (gespiegelt)", param (b, "direction"));
    }
    // 9. an open panel takes the keys (no edits on the stage below it)
    {
        SpatzelinoStageProcessor t; t.prepareToPlay (48000, 512); pump (60);
        std::unique_ptr<juce::AudioProcessorEditor> ed (t.createEditor());
        auto& e = *dynamic_cast<SpatzelinoStageEditor*> (ed.get());
        e.openCheck();
        const float pan0 = param (t, "pan");
        e.keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
        check (param (t, "pan") == pan0, "Offenes Pruefen-Fenster: Pfeiltasten bewegen nichts darunter", param (t, "pan"));
    }
    // 10. named groups: fader, mute, solo for all members; the name survives a project reload
    {
        SpatzelinoStageProcessor a, b, c;
        for (auto* p : { &a, &b, &c }) { p->prepareToPlay (48000, 512); for (auto* id : { "erOn", "airOn", "proximityOn", "presenceOn", "transientOn", "narrowOn" }) setP (*p, id, 0.0f); }
        const int g = Shm::freeGroup();
        a.setGroup (g); b.setGroup (g);
        Shm::writeGroupName (g, "Schlagzeug");
        auto& gi = Shm::region().group[g];
        gi.levelDb.store (-6.0f);
        pump (100);
        const double ga = sineGainDb (a, 48000.0, 1000.0, 0), gc = sineGainDb (c, 48000.0, 1000.0, 0);
        check (std::abs (ga + 6.0) < 0.05 && std::abs (gc) < 0.05, "Gruppen-Pegel -6 dB: Mitglied -6 dB, andere Spur unveraendert", ga);
        gi.levelDb.store (0.0f); gi.mute.store (1);
        const double gm = sineGainDb (b, 48000.0, 1000.0, 0);
        check (gm < -80.0, "Gruppen-Mute: Mitglied stumm", gm);
        gi.mute.store (0); gi.solo.store (1);
        const double gs = sineGainDb (c, 48000.0, 1000.0, 0), gsa = sineGainDb (a, 48000.0, 1000.0, 0);
        check (gs < -80.0 && std::abs (gsa) < 0.05, "Gruppen-Solo: Nicht-Mitglied stumm, Mitglied hoerbar", gs);
        gi.solo.store (0);
        pump (150);
        juce::MemoryBlock mb; a.getStateInformation (mb);
        check (a.apvts.state.getProperty ("groupName").toString() == "Schlagzeug", "Gruppenname im Projekt der Spur gespeichert", 1);
        // after a "reload": the shared table is empty, the member restores it
        Shm::writeGroupName (g, {});
        SpatzelinoStageProcessor a2; a2.setStateInformation (mb.getData(), (int) mb.getSize()); a2.prepareToPlay (48000, 512);
        a.setGroup (0); b.setGroup (0);
        pump (150);
        check (Shm::groupName (a2.getGroup()) == "Schlagzeug", "Gruppenname kommt nach dem Laden zurueck", a2.getGroup());
    }
    SpatzelinoStageEditor::setProfiMode (profiBefore);
}
