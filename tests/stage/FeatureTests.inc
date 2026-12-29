// Tests for the features of the big update (included from DspTests.cpp):
// buses, room editor, convolution, paths, LFO, Doppler, recording data, groups, scenes,
// mute/solo, MIDI, OSC, undo, directivity, source size, analysis, phase guard, overlap,
// cross-process sync and a stress test.

struct StageViewTestAccess
{
    static void collect (StageView& v) { v.collect(); }
    static void select (StageView& v, int slot) { v.selected.clear(); v.selected.insert (slot); }
    static void nudge (StageView& v, float dPan, float dDist)
    {
        if (dPan != 0.0f)  v.stepAxis (StageView::Axis::pan, dPan);
        if (dDist != 0.0f) v.stepAxis (StageView::Axis::distance, dDist);
    }
    static void stepHeight (StageView& v, float d) { v.stepAxis (StageView::Axis::height, d); }
    static bool key (StageView& v, const juce::KeyPress& k) { return v.keyPressed (k); }
    static void clearSelection (StageView& v) { v.selected.clear(); }
    static int movers (StageView& v, int slot) { return (int) v.collectMovers ({ slot }, slot).size(); }
    static juce::Point<float> screen (StageView& v, float pan, float dist) { return v.toScreen (pan, dist); }
    static juce::Point<float> listener (StageView& v) { return v.listenerPosition(); }
    static juce::Colour colourOf (StageView& v, int slot) { const auto* s = v.find (slot); return s != nullptr ? s->colour : juce::Colour(); }
    // a stereo source with a given measured image: is a point at pan p (same distance) inside its body?
    static bool insideBody (StageView& v, float lo, float hi, float dist, float p)
    {
        StageView::Src s;
        s.slot = 0; s.effPan = 0.5f * (lo + hi); s.effDist = dist; s.pan = s.effPan; s.dist = dist;
        s.imgOut.valid = true; s.imgOut.lo = lo; s.imgOut.hi = hi; s.imgOut.centre = s.effPan;
        return v.imageBody (s).contains (v.toScreen (p, dist));
    }
    static int selectedCount (StageView& v) { return (int) v.selected.size(); }
    static void select (StageView& v, std::initializer_list<int> slots) { v.selected.clear(); for (int s : slots) v.selected.insert (s); }
};

static void fillNoise (juce::AudioBuffer<float>& b, juce::Random& rng, float gain = 0.25f, bool mono = false)
{
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float l = (rng.nextFloat() * 2 - 1) * gain;
        const float r = mono ? l : (rng.nextFloat() * 2 - 1) * gain;
        b.setSample (0, i, l);
        b.setSample (1, i, r);
    }
}

static double energy (const juce::AudioBuffer<float>& b, int ch)
{
    double e = 0;
    for (int i = 0; i < b.getNumSamples(); ++i) e += (double) b.getSample (ch, i) * b.getSample (ch, i);
    return e;
}

static float param (SpatzelinoStageProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }

// Track(s) -> Room on a given bus; returns room output energy over the second half
static double feedEnergy (int roomBus, std::initializer_list<std::pair<const char*, float>> trackSettings)
{
    SpatzelinoStageProcessor track, room;
    track.prepareToPlay (48000, 512);
    setP (room, "mode", 1.0f); setP (room, "bus", (float) roomBus);
    room.prepareToPlay (48000, 512);
    setP (track, "erOn", 0.0f);
    for (auto& s : trackSettings) setP (track, s.first, s.second);
    juce::AudioBuffer<float> tb (2, 512), rb (2, 512); juce::MidiBuffer midi;
    juce::Random rng (3); double e = 0;
    for (int b = 0; b < 200; ++b)
    {
        fillNoise (tb, rng);
        track.processBlock (tb, midi);
        rb.clear(); room.processBlock (rb, midi);
        if (b > 100) e += energy (rb, 0) + energy (rb, 1);
    }
    return e;
}

static void busTests()
{
    const double onA = feedEnergy (0, {});
    check (onA > 1.0e-3, "#1 Busse: Spur sendet per Standard an Hall A", onA);
    const double bWhenOff = feedEnergy (1, {});
    check (bWhenOff < 1.0e-9, "#1 Busse: Hall B bekommt nichts, wenn Send B aus", bWhenOff);
    const double bOn = feedEnergy (1, { { "sendA", -60.0f }, { "sendB", 0.0f } });
    check (bOn > 1.0e-3, "#1 Busse: Send B 0 dB -> Hall B bekommt Signal", bOn);
    const double aOff = feedEnergy (0, { { "sendA", -60.0f }, { "sendB", 0.0f } });
    check (aOff < 1.0e-9, "#1 Busse: Send A aus -> Hall A still", aOff);
    const double bMinus6 = feedEnergy (1, { { "sendA", -60.0f }, { "sendB", -6.0f } });
    const double db = 10.0 * std::log10 (bMinus6 / bOn);
    check (std::abs (db + 6.0) < 0.3, "#1 Busse: Send B -6 dB wirkt exakt (dB)", db);
    const double dOn = feedEnergy (3, { { "sendD", 0.0f } });
    check (dOn > 1.0e-3, "#1 Busse: Hall D erreichbar", dOn);
    const double offAll = feedEnergy (0, { { "reverbOff", 1.0f } });
    check (offAll < 1.0e-9, "#1 Busse: 'Kein Hall' schickt an keinen Bus", offAll);

    // two returns on the same bus: the second one reports itself as secondary
    SpatzelinoStageProcessor r1, r2;
    for (auto* r : { &r1, &r2 }) { setP (*r, "mode", 1.0f); r->prepareToPlay (48000, 512); }
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
    for (int k = 0; k < 10; ++k) { b.clear(); r1.processBlock (b, midi); b.clear(); r2.processBlock (b, midi); }
    check (r2.roomIsSecondary.load() && ! r1.roomIsSecondary.load(), "#1 Busse: zweiter Return auf gleichem Bus wird erkannt", r2.roomIsSecondary.load());
}

static void roomTests()
{
    using namespace RoomModel;
    // Eyring by hand for the club preset (air 4m from ISO 9613-1 at 1 kHz)
    const auto club = preset (1);
    const auto a = absorption (club.material);
    const double V = club.w * club.d * club.h, S = 2.0 * (club.w * club.d + club.w * club.h + club.d * club.h);
    const double eyring = 0.161 * V / (-S * std::log (1.0 - a.mid) + Dsp::isoAirFourM (1000.0) * V);
    const auto rt = reverbTime (club);
    check (std::abs (rt.mid - eyring) < 0.01 * eyring, "#2 Raum: Nachhallzeit = Eyring mit Luft 0,161V/(-S ln(1-a)+4mV) (s)", rt.mid);
    check (rt.high < rt.mid, "#2 Raum: Hoehen klingen durch Luftabsorption schneller ab", rt.high / rt.mid);
    const auto churchRt = reverbTime (preset (3));
    check (churchRt.mid > 6.0f && churchRt.mid < 16.0f, "#2 Raum: Kirche aus Stein 6-16 s (s)", churchRt.mid);
    check (reverbTime (preset (0)).mid < 0.6f, "#2 Raum: Studio mit Vorhang < 0,6 s (s)", reverbTime (preset (0)).mid);
    Room st = club; st.material = RoomModel::stone;
    Room cu = club; cu.material = RoomModel::curtain;
    check (reverbTime (st).mid > reverbTime (club).mid && reverbTime (cu).mid < reverbTime (club).mid, "#2 Raum: Stein hallt laenger, Vorhang kuerzer", reverbTime (st).mid);
    Room big = club; big.w *= 2; big.d *= 2; big.h *= 2;
    check (reverbTime (big).mid > 1.6f * rt.mid && reverbTime (big).mid < 2.0f * rt.mid, "#2 Raum: doppelte Masse -> fast doppelte RT60 (Luft bremst)", reverbTime (big).mid / rt.mid);

    // reflections: calibrated to 0 dB in the reference room, delays physically plausible
    const auto pr = reflections (club, 0.0f, 5.0f, 0.0f, 0.0f);
    check (std::abs (pr.levelDb) < 0.01f, "#2 Raum: Kalibrierung Club 5 m = 0 dB", pr.levelDb);
    check (reflections (st, 0.0f, 5.0f, 0, 0).levelDb > 0.5f && reflections (cu, 0.0f, 5.0f, 0, 0).levelDb < -0.5f,
           "#2 Raum: Stein mehr, Vorhang weniger Reflexionsenergie (dB)", reflections (st, 0.0f, 5.0f, 0, 0).levelDb);
    double eSum = 0; float minDelay = 1.0e9f;
    for (int i = 0; i < pr.count; ++i) { eSum += pr.refl[(size_t) i].gain * pr.refl[(size_t) i].gain; minDelay = juce::jmin (minDelay, (float) pr.refl[(size_t) i].delayMs); }
    check (std::abs (eSum - 1.0) < 1.0e-4, "#2 Raum: Reflexionen energie-normiert", eSum);
    check (minDelay > 0.0f && minDelay < 40.0f, "#2 Raum: erste Reflexion nach dem Direktschall, < 40 ms (ms)", minDelay);
    bool allFolded = true;
    for (int i = 0; i < pr.count; ++i) allFolded = allFolded && std::abs (pr.refl[(size_t) i].pan) <= 1.0f;
    check (allFolded, "#2 Raum: alle Reflexionen im Stereo-Panorama (hinten nach vorne gespiegelt)", 1);

    // processor: room type -> dimensions, custom dimensions -> type 'custom'
    SpatzelinoStageProcessor room;
    setP (room, "mode", 1.0f); room.prepareToPlay (48000, 512);
    setP (room, "roomType", 3.0f); pump (150);
    const auto church = preset (3);
    check (std::abs (param (room, "roomW") - church.w) < 0.1f && std::abs (param (room, "roomH") - church.h) < 0.1f
           && (int) param (room, "roomMaterial") == church.material, "#2 Raum: Raumtyp Kirche setzt Masse und Material", param (room, "roomW"));
    setP (room, "roomW", 20.0f); pump (150);
    check ((int) param (room, "roomType") == 4, "#2 Raum: eigene Masse -> 'Eigener Raum'", param (room, "roomType"));
    // track reflections use the room of its bus
    SpatzelinoStageProcessor t1;
    for (auto* t : { &t1 }) { t->prepareToPlay (48000, 512); setP (*t, "distance", 60.0f); }
    juce::AudioBuffer<float> rb (2, 512), b1 (2, 512); juce::MidiBuffer midi;
    juce::Random rng (8);
    double diff = 0;
    for (int k = 0; k < 60; ++k)
    {
        rb.clear(); room.processBlock (rb, midi);
        fillNoise (b1, rng);
        if (k == 30) { setP (room, "roomType", 0.0f); pump (100); }
        t1.processBlock (b1, midi);
        if (k > 40) for (int i = 0; i < 512; ++i) diff += std::abs (b1.getSample (0, i));
    }
    check (diff > 0, "#2 Raum: Spur-Reflexionen laufen mit Raum-Infos des Busses", diff);
}

static juce::AudioBuffer<float> roomImpulseResponseOnBus (SpatzelinoStageProcessor& room, int lengthBlocks, int bus)
{
    SpatzelinoStageProcessor track;
    track.prepareToPlay (48000, 512);
    setP (track, "erOn", 0.0f);
    if (bus == 1) { setP (track, "sendA", -60.0f); setP (track, "sendB", 0.0f); }
    juce::AudioBuffer<float> tb (2, 512), rb (2, 512), out (2, lengthBlocks * 512); juce::MidiBuffer midi;
    // the new IR is handed to the AUDIO thread and built by JUCE in the background: let it arrive
    for (int w = 0; w < 25; ++w) { rb.clear(); room.processBlock (rb, midi); juce::Thread::sleep (20); }
    for (int b = 0; b < lengthBlocks; ++b)
    {
        tb.clear();
        if (b == 20) { tb.setSample (0, 0, 1.0f); tb.setSample (1, 0, 1.0f); }   // after the 80 ms IR warm-up
        track.processBlock (tb, midi);
        rb.clear(); room.processBlock (rb, midi);
        for (int ch = 0; ch < 2; ++ch) out.copyFrom (ch, b * 512, rb, ch, 0, 512);
    }
    return out;
}

static juce::AudioBuffer<float> roomImpulseResponse (SpatzelinoStageProcessor& room, int lengthBlocks) { return roomImpulseResponseOnBus (room, lengthBlocks, 0); }

static void convolutionTests()
{
    // computed IR
    {
        SpatzelinoStageProcessor room;
        setP (room, "mode", 1.0f); room.prepareToPlay (48000, 512);
        setP (room, "preDelayNear", 0.0f); setP (room, "preDelayFar", 0.0f);
        setP (room, "roomType", 1.0f);
        setP (room, "reverbEngine", 1.0f);
        for (int k = 0; k < 40 && room.getRt60Mid() <= 0.0f; ++k) pump (50);
        pump (300);
        const auto ir = roomImpulseResponse (room, 270);
        double early = 0, late = 0;
        for (int i = 0; i < ir.getNumSamples(); ++i)
        {
            const double v = (double) ir.getSample (0, i) * ir.getSample (0, i);
            if (i < 20 * 512 + 48000) early += v; else late += v;
        }
        const float rtExpected = RoomModel::reverbTime (RoomModel::preset (1)).mid;
        check (std::abs (room.getRt60Mid() - rtExpected) < 0.01f, "#4 Faltung berechnet: RT60 = Raummodell (s)", room.getRt60Mid());
        check (early > 1.0e-4, "#4 Faltung berechnet: Hall-Ausgang hat Energie", early);
        check (late < early, "#4 Faltung berechnet: Hall klingt ab", late / juce::jmax (1.0e-12, early));
        bool finite = true;
        for (int i = 0; i < ir.getNumSamples(); ++i) finite = finite && std::isfinite (ir.getSample (0, i));
        check (finite, "#4 Faltung berechnet: keine NaN/Inf", finite);
        check (room.getImpulseName().isNotEmpty(), "#4 Faltung berechnet: Name angezeigt", 1);
    }
    // IR file: a single impulse at 100 ms must appear 100 ms after the dry impulse
    {
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("spz_test_ir.wav");
        f.deleteFile();
        {
            juce::AudioBuffer<float> irb (2, 9600);
            irb.clear(); irb.setSample (0, 4800, 1.0f); irb.setSample (1, 4800, 1.0f);
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
            auto writer = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (48000.0).withNumChannels (2).withBitsPerSample (24));
            if (writer != nullptr) writer->writeFromAudioSampleBuffer (irb, 0, irb.getNumSamples());
        }
        SpatzelinoStageProcessor room;
        setP (room, "mode", 1.0f); room.prepareToPlay (48000, 512);
        setP (room, "preDelayNear", 0.0f); setP (room, "preDelayFar", 0.0f);
        check (room.loadImpulseFile (f), "#4 IR-Datei: geladen", 1);
        for (int k = 0; k < 40 && room.getImpulseName().isEmpty(); ++k) pump (50);
        pump (300);
        check ((int) param (room, "reverbEngine") == 2, "#4 IR-Datei: Engine auf 'IR-Datei'", param (room, "reverbEngine"));
        auto peakOf = [] (const juce::AudioBuffer<float>& o, float& pv)
        {
            int pk = 0; pv = 0;
            for (int i = 0; i < o.getNumSamples(); ++i) if (std::abs (o.getSample (0, i)) > pv) { pv = std::abs (o.getSample (0, i)); pk = i; }
            return pk;
        };
        // reference: same chain with the external engine (dry feed) -> arrival of the direct feed
        // (one return per bus: the reference return is closed before the IR return runs)
        float pvDry = 0, pvIr = 0;
        int pDry = 0;
        {
            SpatzelinoStageProcessor dryRoom;
            setP (dryRoom, "mode", 1.0f); setP (dryRoom, "bus", 1.0f); dryRoom.prepareToPlay (48000, 512);
            setP (dryRoom, "preDelayNear", 0.0f); setP (dryRoom, "preDelayFar", 0.0f);
            setP (room, "bus", 1.0f);
            pDry = peakOf (roomImpulseResponseOnBus (dryRoom, 80, 1), pvDry);
        }
        pump (700);
        const auto out = roomImpulseResponseOnBus (room, 80, 1);
        const int pIr = peakOf (out, pvIr);
        check (pIr - pDry == 4800, "#4 IR-Datei: Echo exakt 100 ms nach dem Direkt-Feed (Samples)", pIr - pDry);
        double leak = 0;
        for (int i = juce::jmax (0, pDry - 50); i < pDry + 50; ++i) leak += std::abs (out.getSample (0, i));
        check (leak < 1.0e-6 * pvIr, "#4 Faltung: kein trockenes Signal im 100-%-Wet-Return", leak);
        // state restore keeps the IR path
        juce::MemoryBlock mb; room.getStateInformation (mb);
        SpatzelinoStageProcessor room2; room2.setStateInformation (mb.getData(), (int) mb.getSize());
        setP (room2, "mode", 1.0f); room2.prepareToPlay (48000, 512);
        for (int k = 0; k < 40 && room2.getImpulseName().isEmpty(); ++k) pump (50);
        check (room2.getImpulseName().isNotEmpty(), "#4 IR-Datei: bleibt nach Projekt-Laden erhalten", 1);
    }
}

static void motionTests()
{
    // pure functions
    {
        std::vector<Motion::PathPoint> pts { { 0.0f, -1.0f, 0.0f }, { 0.5f, 1.0f, 1.0f }, { 1.0f, -1.0f, 0.0f } };
        float pn = 0, d = 0;
        Motion::evalPath (pts, 0.25f, pn, d);
        check (std::abs (pn) < 1.0e-6f && std::abs (d - 0.5f) < 1.0e-6f, "#5 Pfad: lineare Interpolation", pn);
        check (std::abs (Motion::pathPhase (6.0, 4.0, Motion::loop) - 0.5f) < 1.0e-6f, "#5 Pfad: Schleife", Motion::pathPhase (6.0, 4.0, Motion::loop));
        check (std::abs (Motion::pathPhase (6.0, 4.0, Motion::pingPong) - 0.5f) < 1.0e-6f
               && std::abs (Motion::pathPhase (7.0, 4.0, Motion::pingPong) - 0.25f) < 1.0e-6f, "#5 Pfad: Hin und her", Motion::pathPhase (7.0, 4.0, Motion::pingPong));
        check (Motion::pathPhase (100.0, 4.0, Motion::once) == 1.0f, "#5 Pfad: Einmal bleibt am Ende", 1);
        for (int shape = 0; shape < 5; ++shape)
        {
            float mx = 0, my = 0;
            for (int i = 0; i < 1000; ++i) { float x, y; Motion::lfo (shape, i / 1000.0, x, y, 1); mx = juce::jmax (mx, std::abs (x)); my = juce::jmax (my, std::abs (y)); }
            check (mx <= 1.0001f && mx > 0.5f && my <= 1.0001f, "#6 LFO-Form " + juce::String (shape) + ": Bereich -1..1", mx);
        }
        float x0, y0; Motion::lfo (4, 0.0, x0, y0, 1); float x1, y1; Motion::lfo (4, 0.25, x1, y1, 1);
        check (std::abs (x0 * x0 + y0 * y0 - 1.0f) < 1.0e-4f && std::abs (x1 * x1 + y1 * y1 - 1.0f) < 1.0e-4f, "#6 LFO Kreis: Radius 1", x0 * x0 + y0 * y0);
    }
    // path in the processor, synced to the song position
    {
        SpatzelinoStageProcessor p; FakeHead head; head.withBeats = true;
        p.setPlayHead (&head); p.prepareToPlay (48000, 512);
        p.setPath ({ { 0.0f, -1.0f, 0.0f }, { 0.5f, 1.0f, 0.8f }, { 1.0f, -1.0f, 0.0f } });
        setP (p, "pathOn", 1.0f); setP (p, "pathLength", 0.0f); setP (p, "pathMode", 0.0f);   // 1 bar = 4 beats = 2 s at 120 BPM
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rng (2);
        pump (50);
        auto at = [&] (double seconds) { head.time = (juce::int64) (seconds * 48000); fillNoise (b, rng); p.processBlock (b, midi); return p.effectivePan.load(); };
        const float a0 = at (0.0), a1 = at (1.0), a2 = at (0.5);
        check (std::abs (a0 + 1.0f) < 0.02f && std::abs (a1 - 1.0f) < 0.02f && std::abs (a2) < 0.02f, "#5 Pfad im Plugin: folgt Songposition (Pan bei 1 s)", a1);
        check (std::abs (p.effectiveDistance.load() - 0.4f) < 0.02f, "#5 Pfad im Plugin: Distanz interpoliert", p.effectiveDistance.load());
        juce::MemoryBlock mb; p.getStateInformation (mb);
        SpatzelinoStageProcessor q; q.setPlayHead (&head); q.prepareToPlay (48000, 512); q.setStateInformation (mb.getData(), (int) mb.getSize());
        pump (50);
        head.time = 48000; fillNoise (b, rng); q.processBlock (b, midi);
        check (std::abs (q.effectivePan.load() - 1.0f) < 0.02f, "#5/#8 Pfad wird im Projekt gespeichert", q.effectivePan.load());
        // hard pan at the path end stays exact
        head.time = 48000; double eL = 0;
        for (int k = 0; k < 4; ++k) { fillNoise (b, rng); p.processBlock (b, midi); }
        setP (p, "pathOn", 0.0f); setP (p, "pan", 100.0f); setP (p, "erOn", 0.0f);
        for (int k = 0; k < 40; ++k) { fillNoise (b, rng); p.processBlock (b, midi); if (k > 20) eL += energy (b, 0); }
        check (eL < 1.0e-12, "#5 Nach Pfad: Pan +100 % wieder exakt", eL);
    }
    // LFO
    {
        SpatzelinoStageProcessor p; FakeHead head; head.withBeats = true;
        p.setPlayHead (&head); p.prepareToPlay (48000, 512);
        setP (p, "lfoOn", 1.0f); setP (p, "lfoShape", 0.0f); setP (p, "lfoRate", 2.0f); setP (p, "lfoPanDepth", 50.0f);  // 1 beat = 0.5 s
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rng (2);
        float mn = 1, mx = -1;
        for (int k = 0; k < 200; ++k) { head.time = (juce::int64) k * 512; fillNoise (b, rng); p.processBlock (b, midi); mn = juce::jmin (mn, p.effectivePan.load()); mx = juce::jmax (mx, p.effectivePan.load()); }
        check (std::abs (mx - 0.5f) < 0.03f && std::abs (mn + 0.5f) < 0.03f, "#6 LFO: Pan pendelt +-50 %", mx);
        head.time = (juce::int64) (0.125 * 48000); fillNoise (b, rng); p.processBlock (b, midi);
        check (std::abs (p.effectivePan.load() - 0.5f) < 0.03f, "#6 LFO: tempo-synchron (Viertel bei 120 BPM)", p.effectivePan.load());
        setP (p, "lfoPhase", 180.0f); head.time = (juce::int64) (0.125 * 48000); fillNoise (b, rng); p.processBlock (b, midi);
        check (std::abs (p.effectivePan.load() + 0.5f) < 0.03f, "#6 LFO: Phase 180 deg = Gegenrichtung", p.effectivePan.load());
        // stopped transport: still moving (free running)
        head.playing = false; head.withBeats = false; float a = p.effectivePan.load(); bool moved = false;
        for (int k = 0; k < 30; ++k) { fillNoise (b, rng); p.processBlock (b, midi); moved = moved || std::abs (p.effectivePan.load() - a) > 0.05f; }
        check (moved, "#6 LFO: laeuft bei gestopptem Transport frei", moved);
    }
}

static void dopplerTests()
{
    // static source: Doppler adds exactly the reported latency, nothing else (mono-safe, no pitch)
    SpatzelinoStageProcessor p; p.prepareToPlay (48000, 512);
    setP (p, "dopplerOn", 1.0f); p.prepareToPlay (48000, 512);
    for (auto* id : { "erOn", "airOn", "proximityOn", "presenceOn", "transientOn", "narrowOn" }) setP (p, id, 0.0f);
    const int lat = p.getLatencySamples();
    check (std::abs (lat - 2400) <= 1, "#7 Doppler: meldet 50 ms Latenz (Samples)", lat);
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
    std::vector<float> outL;
    for (int k = 0; k < 20; ++k)
    {
        b.clear(); if (k == 1) { b.setSample (0, 100, 1.0f); b.setSample (1, 100, 1.0f); }
        p.processBlock (b, midi);
        for (int i = 0; i < 512; ++i) outL.push_back (b.getSample (0, i));
    }
    int peak = 0; float pv = 0;
    for (size_t i = 0; i < outL.size(); ++i) if (std::abs (outL[i]) > pv) { pv = std::abs (outL[i]); peak = (int) i; }
    check (peak - (512 + 100) == lat, "#7 Doppler ruhend: Impuls exakt um Latenz verschoben", peak - (512 + 100));
    check (std::abs (pv - 1.0f) < 1.0e-4f, "#7 Doppler ruhend: Pegel unveraendert", pv);

    // moving source: pitch changes, hard pan still exact, mono sum keeps level
    SpatzelinoStageProcessor m; m.prepareToPlay (48000, 512);
    setP (m, "dopplerOn", 1.0f); setP (m, "dopplerAmount", 100.0f); m.prepareToPlay (48000, 512);
    setP (m, "pan", 100.0f); setP (m, "erOn", 0.0f);
    juce::Random rng (4); double eL = 0, eR = 0;
    for (int k = 0; k < 300; ++k)
    {
        setP (m, "distance", 50.0f + 50.0f * std::sin ((float) k * 0.15f));
        fillNoise (b, rng); m.processBlock (b, midi);
        if (k > 50) { eL += energy (b, 0); eR += energy (b, 1); }
    }
    check (eL < 1.0e-12 && eR > 1.0, "#7 Doppler bewegt: Pan +100 % bleibt exakt", eL);
    // pitch shift: sine, distance ramps away quickly -> frequency goes down
    SpatzelinoStageProcessor s; s.prepareToPlay (48000, 512);
    setP (s, "dopplerOn", 1.0f); setP (s, "dopplerAmount", 100.0f); s.prepareToPlay (48000, 512);
    for (auto* id : { "erOn", "airOn", "proximityOn", "presenceOn", "transientOn", "narrowOn" }) setP (s, id, 0.0f);
    setP (s, "keepLoudness", 1.0f);
    int crossStatic = 0, crossMoving = 0; float last = 0; double ph = 0;
    for (int k = 0; k < 120; ++k)
    {
        if (k >= 60) setP (s, "distance", juce::jmin (100.0f, (float) (k - 60) * 4.0f));
        for (int i = 0; i < 512; ++i) { const float v = (float) std::sin (ph); ph += juce::MathConstants<double>::twoPi * 1000.0 / 48000.0; b.setSample (0, i, v); b.setSample (1, i, v); }
        s.processBlock (b, midi);
        for (int i = 0; i < 512; ++i)
        {
            const float v = b.getSample (0, i);
            if (last < 0 && v >= 0) { if (k >= 20 && k < 50) ++crossStatic; if (k >= 68 && k < 84) ++crossMoving; }
            last = v;
        }
    }
    const double fStatic = crossStatic / (30.0 * 512 / 48000.0), fMoving = crossMoving / (16.0 * 512 / 48000.0);
    check (std::abs (fStatic - 1000.0) < 10.0, "#7 Doppler: ruhend 1000 Hz bleibt 1000 Hz (Hz)", fStatic);
    check (fMoving < fStatic - 3.0, "#7 Doppler: entfernt sich -> tiefer (Hz)", fMoving);
}

static void muteSoloTests()
{
    SpatzelinoStageProcessor a, b;
    for (auto* p : { &a, &b }) p->prepareToPlay (48000, 512);
    pump (100);
    juce::AudioBuffer<float> ba (2, 512), bb (2, 512); juce::MidiBuffer midi; juce::Random rng (6);
    auto runBoth = [&] (int blocks, double& ea, double& eb)
    {
        ea = eb = 0;
        for (int k = 0; k < blocks; ++k)
        {
            fillNoise (ba, rng); fillNoise (bb, rng);
            a.processBlock (ba, midi); b.processBlock (bb, midi);
            if (k > blocks / 2) { ea += energy (ba, 0) + energy (ba, 1); eb += energy (bb, 0) + energy (bb, 1); }
        }
    };
    double ea, eb;
    setP (a, "mute", 1.0f); runBoth (60, ea, eb);
    check (ea == 0.0 && eb > 1.0, "#11 Mute: Spur exakt stumm, andere spielt", ea);
    setP (a, "mute", 0.0f); setP (b, "solo", 1.0f); pump (60); runBoth (60, ea, eb);
    check (ea == 0.0 && eb > 1.0, "#11 Solo: andere Spur stumm, Solo-Spur spielt", ea);
    setP (a, "solo", 1.0f); pump (60); runBoth (60, ea, eb);
    check (ea > 1.0 && eb > 1.0, "#11 Solo auf zwei Spuren: beide spielen", ea);
    setP (a, "solo", 0.0f); setP (b, "solo", 0.0f); pump (60); runBoth (60, ea, eb);
    check (ea > 1.0 && eb > 1.0, "#11 Solo aus: alle spielen wieder", ea);
    // muted track also sends nothing to the reverb
    const double fed = feedEnergy (0, { { "mute", 1.0f } });
    check (fed < 1.0e-9, "#11 Mute: auch kein Hall-Feed", fed);
    // fades: no click (max sample step limited) when muting
    setP (a, "mute", 0.0f);
    for (int k = 0; k < 10; ++k) { for (int i = 0; i < 512; ++i) { ba.setSample (0, i, 0.5f); ba.setSample (1, i, 0.5f); } a.processBlock (ba, midi); }
    setP (a, "mute", 1.0f);
    for (int i = 0; i < 512; ++i) { ba.setSample (0, i, 0.5f); ba.setSample (1, i, 0.5f); }
    a.processBlock (ba, midi);
    float maxStep = 0; for (int i = 1; i < 512; ++i) maxStep = juce::jmax (maxStep, std::abs (ba.getSample (0, i) - ba.getSample (0, i - 1)));
    check (maxStep < 0.05f, "#11 Mute: weiche Blende ohne Knacksen (max. Sprung)", maxStep);
}

static void midiOscUndoTests()
{
    // MIDI learn
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
        p.startMidiLearn ("pan");
        midi.addEvent (juce::MidiMessage::controllerEvent (1, 21, 64), 0);
        b.clear(); p.processBlock (b, midi); pump (120);
        check (p.getMidiCcFor ("pan") == 21 && p.getMidiLearnParam().isEmpty(), "#12 MIDI lernen: CC 21 -> Pan", p.getMidiCcFor ("pan"));
        midi.clear(); midi.addEvent (juce::MidiMessage::controllerEvent (1, 21, 127), 0);
        b.clear(); p.processBlock (b, midi); pump (120);
        check (std::abs (param (p, "pan") - 100.0f) < 0.5f, "#12 MIDI: CC 127 -> Pan +100 %", param (p, "pan"));
        midi.clear(); midi.addEvent (juce::MidiMessage::controllerEvent (1, 21, 0), 0);
        b.clear(); p.processBlock (b, midi); pump (120);
        check (std::abs (param (p, "pan") + 100.0f) < 0.5f, "#12 MIDI: CC 0 -> Pan -100 %", param (p, "pan"));
        juce::MemoryBlock mb; p.getStateInformation (mb);
        SpatzelinoStageProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (q.getMidiCcFor ("pan") == 21, "#12 MIDI-Zuordnung im Projekt gespeichert", q.getMidiCcFor ("pan"));
        p.clearMidiFor ("pan");
        check (p.getMidiCcFor ("pan") < 0, "#12 MIDI-Zuordnung loeschen", p.getMidiCcFor ("pan"));
        // audio unaffected by MIDI (bit-perfect still)
        midi.clear(); midi.addEvent (juce::MidiMessage::controllerEvent (1, 50, 99), 3);
        SpatzelinoStageProcessor n; n.prepareToPlay (48000, 512);
        juce::Random rng (1); juce::AudioBuffer<float> ref (2, 512); bool exact = true;
        for (int k = 0; k < 20; ++k) { fillNoise (b, rng); ref.makeCopyOf (b); n.processBlock (b, midi); if (k > 2) for (int ch = 0; ch < 2; ++ch) exact = exact && std::memcmp (b.getReadPointer (ch), ref.getReadPointer (ch), 512 * sizeof (float)) == 0; }
        check (exact, "#12 MIDI-Eingang veraendert bit-perfekte Neutralstellung nicht", exact);
    }
    // OSC
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (48000, 512);
        p.updateTrackProperties ({ juce::String ("Osc Test"), {} });
        const int port = 9387;
        SharedStage::get().setOsc (true, port);
        pump (200);
        check (SharedStage::get().oscEnabled(), "#12 OSC: Empfang an (" + SharedStage::get().oscStatus() + ")", port);
        juce::OSCSender sender;
        const bool conn = sender.connect ("127.0.0.1", port);
        sender.send ("/spatzelino/Osc_Test/pan", -42.0f);
        sender.send ("/spatzelino/osc_test/distance", 33.0f);
        sender.send ("/spatzelino/Osc_Test/width", 150.0f);
        sender.send ("/spatzelino/Osc_Test/mute", 1);
        pump (400);
        check (conn && std::abs (param (p, "pan") + 42.0f) < 0.5f, "#12 OSC: Pan per Spurname", param (p, "pan"));
        check (std::abs (param (p, "distance") - 33.0f) < 0.5f, "#12 OSC: Distanz (Name ohne Gross/Klein)", param (p, "distance"));
        check (std::abs (param (p, "width") - 150.0f) < 0.5f, "#12 OSC: Breite", param (p, "width"));
        check (param (p, "mute") > 0.5f, "#12 OSC: Mute", param (p, "mute"));
        sender.send ("/spatzelino/listener", 0.3f, 0.2f);
        pump (200);
        check (std::abs (Shm::region().listenerX.load() - 0.3f) < 1.0e-4f, "#12 OSC: Hoererposition", Shm::region().listenerX.load());
        Shm::region().listenerX.store (0.0f); Shm::region().listenerY.store (0.0f);
        SharedStage::get().setOsc (false, port);
        pump (50);
    }
    // Undo / redo for all parameters
    {
        SpatzelinoStageProcessor a, b; a.prepareToPlay (48000, 512); b.prepareToPlay (48000, 512);
        pump (600);
        SharedStage::get().commitUndoPoint();
        setP (a, "width", 170.0f); setP (b, "size", 60.0f); setP (a, "lfoOn", 1.0f); setP (b, "sendC", -10.0f);
        pump (700);   // automatic snapshot after 350 ms of rest
        check (SharedStage::get().undo(), "#13 Undo vorhanden nach Reglerbewegung", 1);
        check (std::abs (param (a, "width") - 100.0f) < 0.5f && std::abs (param (b, "size")) < 0.5f && param (a, "lfoOn") < 0.5f
               && param (b, "sendC") < -59.0f, "#13 Undo: alle Parameter beider Spuren zurueck", param (a, "width"));
        check (SharedStage::get().redo(), "#13 Redo vorhanden", 1);
        check (std::abs (param (a, "width") - 170.0f) < 0.5f && std::abs (param (b, "sendC") + 10.0f) < 0.5f, "#13 Redo: Werte wieder da", param (a, "width"));
        // gesture: no snapshot mid-drag
        const auto before = SharedStage::get().undoStack.size();
        ++SharedStage::get().gestureDepth;
        setP (a, "pan", 10.0f); pump (450); setP (a, "pan", 20.0f); pump (450);
        const auto during = SharedStage::get().undoStack.size();
        SharedStage::get().gestureDepth = 0;
        pump (600);
        check (during == before && SharedStage::get().undoStack.size() == before + 1, "#13 Undo: eine Geste = ein Schritt", (double) (SharedStage::get().undoStack.size() - before));
        SharedStage::get().undo();
        check (std::abs (param (a, "pan")) < 0.5f, "#13 Undo nach Geste: Ausgangswert", param (a, "pan"));
        SharedStage::get().undoStack.clear(); SharedStage::get().redoStack.clear();
    }
}

static void groupSceneTests()
{
    // groups via the stage view (parallel + mirrored + locked)
    {
        SpatzelinoStageProcessor a, b, c, d;
        for (auto* p : { &a, &b, &c, &d }) p->prepareToPlay (48000, 512);
        a.setGroup (1); b.setGroup (1); b.setGroupMirror (true); c.setGroup (1); c.setLocked (true);
        setP (a, "pan", -20.0f); setP (b, "pan", 20.0f); setP (c, "pan", 0.0f); setP (d, "pan", 0.0f);
        pump (150);
        StageView v (a);
        StageViewTestAccess::collect (v);
        StageViewTestAccess::select (v, a.getSlotIndex());
        StageViewTestAccess::nudge (v, -10.0f, 5.0f);
        check (std::abs (param (a, "pan") + 30.0f) < 0.5f && std::abs (param (a, "distance") - 5.0f) < 0.5f, "#9 Gruppe: gewaehlte Spur bewegt", param (a, "pan"));
        check (std::abs (param (b, "pan") - 30.0f) < 0.5f && std::abs (param (b, "distance") - 5.0f) < 0.5f, "#9 Gruppe gespiegelt: Pan entgegengesetzt, Distanz gleich", param (b, "pan"));
        check (std::abs (param (c, "pan")) < 0.5f, "#9 Gruppe: gesperrte Spur bleibt", param (c, "pan"));
        check (std::abs (param (d, "pan")) < 0.5f, "#9 Spur ohne Gruppe bleibt", param (d, "pan"));
        juce::MemoryBlock mb; b.getStateInformation (mb);
        SpatzelinoStageProcessor e; e.setStateInformation (mb.getData(), (int) mb.getSize());
        check (e.getGroup() == 1 && e.getGroupMirror(), "#9 Gruppe im Projekt gespeichert", e.getGroup());
    }
    // scenes: save, recall instantly, morph, automation parameter
    {
        SpatzelinoStageProcessor a, b;
        for (auto* p : { &a, &b }) p->prepareToPlay (48000, 512);
        pump (100);
        setP (a, "pan", 40.0f); setP (a, "distance", 20.0f); setP (b, "width", 50.0f); setP (b, "size", 30.0f);
        SharedStage::get().saveScene (3); pump (150);
        check (SharedStage::get().sceneHasData (3), "#10 Szene 3 gespeichert", 1);
        setP (a, "pan", -60.0f); setP (a, "distance", 80.0f); setP (b, "width", 180.0f); setP (b, "size", 0.0f);
        Shm::region().sceneMorphMs.store (0.0f);
        SharedStage::get().recallScene (3); pump (200);
        check (std::abs (param (a, "pan") - 40.0f) < 0.5f && std::abs (param (a, "distance") - 20.0f) < 0.5f
               && std::abs (param (b, "width") - 50.0f) < 0.5f && std::abs (param (b, "size") - 30.0f) < 0.5f, "#10 Szene sofort abrufen: alle Spuren", param (a, "pan"));
        setP (a, "pan", -60.0f);
        Shm::region().sceneMorphMs.store (1000.0f);
        SharedStage::get().recallScene (3);
        pump (500);
        const float mid = param (a, "pan");
        pump (900);
        check (mid > -55.0f && mid < 35.0f, "#10 Szene mit Ueberblendung: Zwischenwert nach 0,5 s", mid);
        check (std::abs (param (a, "pan") - 40.0f) < 0.5f, "#10 Szene mit Ueberblendung: Ziel erreicht", param (a, "pan"));
        // automation: parameter 'scene' recalls
        setP (a, "pan", -60.0f); Shm::region().sceneMorphMs.store (0.0f);
        setP (b, "scene", 3.0f); pump (250);
        check (std::abs (param (a, "pan") - 40.0f) < 0.5f, "#10 Szenen-Automation (Parameter 'Scene')", param (a, "pan"));
        juce::MemoryBlock mb; a.getStateInformation (mb);
        SpatzelinoStageProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        float vals[SpatzelinoStageProcessor::sceneValues];
        check (q.getSceneValues (3, vals) && std::abs (vals[0] - 40.0f) < 0.5f, "#10 Szenen im Projekt gespeichert", vals[0]);
        setP (b, "scene", 0.0f);
    }
}

static void directivitySizeTests()
{
    auto awayDb = [] (int radiation)
    {
        SpatzelinoStageProcessor f, r;
        for (auto* p : { &f, &r }) { p->prepareToPlay (48000, 512); setP (*p, "erOn", 0.0f); setP (*p, "radiation", (float) radiation); }
        setP (r, "direction", 180.0f);
        auto rf = run (f, 120, 512), rr = run (r, 120, 512);
        return 10.0 * std::log10 (rr.eMono / rf.eMono);
    };
    const double sphere = awayDb (1), wide = awayDb (2), cardio = awayDb (3), directed = awayDb (4), strong = awayDb (5);
    check (std::abs (sphere) < 1.5, "#14 Abstrahlung Kugel: abgewandt fast gleich, nur etwas dumpfer (dB)", sphere);
    check (wide < sphere && cardio < wide && directed < cardio && strong < directed, "#14 Abstrahlung: Breit > Niere > Gerichtet > Stark gerichtet", strong);
    {
        SpatzelinoStageProcessor v, t;
        v.updateTrackProperties ({ juce::String ("Trompete"), {} });
        t.updateTrackProperties ({ juce::String ("Pauke"), {} });
        for (auto* p : { &v, &t }) { p->prepareToPlay (48000, 512); setP (*p, "erOn", 0.0f); setP (*p, "direction", 180.0f); }
        SpatzelinoStageProcessor vf, tf;
        vf.updateTrackProperties ({ juce::String ("Trompete"), {} });
        tf.updateTrackProperties ({ juce::String ("Pauke"), {} });
        for (auto* p : { &vf, &tf }) { p->prepareToPlay (48000, 512); setP (*p, "erOn", 0.0f); }
        pump (150);   // instrument recognition runs on the message thread
        check (v.getIconCategory() == 7 && t.getIconCategory() == 9, "#14 Instrument erkannt (Trompete=Blaeser, Pauke=Percussion)", v.getIconCategory());
        const double tr = 10.0 * std::log10 (run (v, 120, 512).eMono / run (vf, 120, 512).eMono);
        const double pk = 10.0 * std::log10 (run (t, 120, 512).eMono / run (tf, 120, 512).eMono);
        check (tr < pk, "#14 Automatisch: Trompete gerichteter als Pauke (dB)", tr - pk);
    }
    // size: wider image, mono sum unchanged
    {
        SpatzelinoStageProcessor a, b;
        for (auto* p : { &a, &b }) { p->prepareToPlay (48000, 512); setP (*p, "erOn", 0.0f); }
        setP (b, "size", 100.0f);
        auto ra = run (a, 200, 512), rb = run (b, 200, 512);
        const double monoDb = 10.0 * std::log10 (rb.eMono / ra.eMono);
        const double sideA = ra.eL + ra.eR - 2 * ra.eMono, sideB = rb.eL + rb.eR - 2 * rb.eMono;
        check (std::abs (monoDb) < 0.01, "#15 Quellgroesse: Mono-Summe unveraendert (dB)", monoDb);
        check (sideB > 1.5 * sideA, "#15 Quellgroesse: breiteres Bild (Seite x)", sideB / sideA);
        SpatzelinoStageProcessor m; m.prepareToPlay (48000, 512); setP (m, "erOn", 0.0f); setP (m, "size", 100.0f);
        auto rm = run (m, 200, 512, true);
        check (rm.eL + rm.eR - 2 * rm.eMono > 0.01 * rm.eMono, "#15 Quellgroesse: auch Mono-Quelle wird ausgedehnt", (rm.eL + rm.eR - 2 * rm.eMono) / rm.eMono);
        SpatzelinoStageProcessor h; h.prepareToPlay (48000, 512); setP (h, "size", 100.0f); setP (h, "pan", -100.0f);
        auto rh = run (h, 200, 512);
        check (rh.eR < 1.0e-12, "#15 Quellgroesse 100 %, Pan -100 %: rechts still", rh.eR);
    }
}

static void analysisTests()
{
    SpatzelinoStageProcessor wide, mono, anti;
    for (auto* p : { &wide, &mono, &anti }) { p->prepareToPlay (48000, 512); setP (*p, "erOn", 0.0f); }
    wide.updateTrackProperties ({ juce::String ("Breit"), {} });
    anti.updateTrackProperties ({ juce::String ("Verpolt"), {} });
    setP (mono, "distance", 3.0f);
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rng (12);
    for (int k = 0; k < 150; ++k)
    {
        fillNoise (b, rng); wide.processBlock (b, midi);
        fillNoise (b, rng, 0.25f, true); mono.processBlock (b, midi);
        fillNoise (b, rng, 0.25f, true); for (int i = 0; i < 512; ++i) b.setSample (1, i, -b.getSample (0, i)); anti.processBlock (b, midi);
    }
    pump (100);
    auto& h = Shm::region();
    const auto& sw = h.slots[wide.getSlotIndex()];
    double specSum = 0; for (int k = 0; k < Shm::numSpecBands; ++k) specSum += sw.spectrum[k].load();
    check (specSum > 0, "#17 Analyse: Spektrum (10 Baender) im gemeinsamen Speicher", specSum);
    check (std::abs (h.slots[mono.getSlotIndex()].corr.load() - 1.0f) < 0.01f, "#17 Analyse: Mono-Quelle Korrelation +1", h.slots[mono.getSlotIndex()].corr.load());
    check (h.slots[anti.getSlotIndex()].corr.load() < -0.9f, "#17 Analyse: verpolte Quelle Korrelation -1", h.slots[anti.getSlotIndex()].corr.load());
    check (sw.bandSide[0].load() > 0 && sw.bandMid[2].load() > 0, "#17 Analyse: Mitte/Seite pro Band", sw.bandSide[0].load());
    std::vector<float> L (SpatzelinoStageProcessor::specBins), R (SpatzelinoStageProcessor::specBins);
    check (wide.copySpectrum (L.data(), R.data()), "#18 Spektrum/Panorama-Daten verfuegbar", 1);
    double sL = 0; for (float v : L) sL += v;
    check (sL > 0 && std::isfinite (sL), "#18 Spektrum: Werte gueltig", sL);
    StageView v (wide);
    StageViewTestAccess::collect (v);
    const auto stats = v.computeMixStats();
    bool warned = false;
    for (auto& w : stats.warnings) warned = warned || w.contains ("Verpolt");
    check (stats.tracks >= 3, "#17 Mix-Analyse: alle Spuren erfasst", stats.tracks);
    check (warned, "#17 Mix-Analyse: warnt vor gegenphasiger Spur", warned);
    // snapshot rendering of the analysis + spectrum views must not crash
    v.setSize (900, 500);
    for (auto view : { StageView::View::stage, StageView::View::analysis, StageView::View::spectrum })
    {
        v.setView (view);
        juce::Image img (juce::Image::ARGB, 900, 500, true);
        juce::Graphics g (img);
        v.paint (g);
    }
    check (true, "#17/#18 Ansichten Bühne/Analyse/Spektrum zeichnen", 1);
}

static void phaseGuardTests()
{
    auto monoLoss = [] (bool guard, bool lowOnly)
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (48000, 512);
        setP (p, "erOn", 0.0f);
        if (guard) setP (p, "phaseGuardOn", 1.0f);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rng (21);
        double eIn = 0, eMono = 0; float lp = 0;
        for (int k = 0; k < 300; ++k)
        {
            for (int i = 0; i < 512; ++i)
            {
                float x = rng.nextFloat() * 2 - 1;
                lp += 0.02f * (x - lp);           // low band content
                const float hi = x - lp;
                const float l = lowOnly ? lp + hi : x;
                const float r = lowOnly ? -lp + hi : -x;   // inverted low band (or fully inverted)
                b.setSample (0, i, 0.25f * l); b.setSample (1, i, 0.25f * r);
                if (k > 150) eIn += std::pow (0.25f * 0.5f * (std::abs (l) + std::abs (r)), 2);
            }
            p.processBlock (b, midi);
            if (k > 150) for (int i = 0; i < 512; ++i) eMono += std::pow (0.5f * (b.getSample (0, i) + b.getSample (1, i)), 2);
        }
        return std::make_pair (10.0 * std::log10 (juce::jmax (1.0e-20, eMono) / eIn), p.phaseBandFlipped[0].load());
    };
    const auto off = monoLoss (false, false), on = monoLoss (true, false);
    check (off.first < -40.0, "#19 Ohne Phasen-Schutz: verpolte Spur verschwindet in Mono (dB)", off.first);
    check (on.first > -6.0, "#19 Phasen-Schutz: verpolte Spur bleibt in Mono hoerbar (dB)", on.first);
    const auto lowOn = monoLoss (true, true);
    check (lowOn.second, "#19 Phasen-Schutz: verpoltes Tiefband erkannt", lowOn.second);
    // normal stereo is left alone
    SpatzelinoStageProcessor a, b;
    for (auto* p : { &a, &b }) { p->prepareToPlay (48000, 512); setP (*p, "erOn", 0.0f); }
    setP (b, "phaseGuardOn", 1.0f);
    auto ra = run (a, 200, 512), rb = run (b, 200, 512);
    check (std::abs (10.0 * std::log10 (rb.eMono / ra.eMono)) < 0.1 && ! b.phaseBandFlipped[0].load() && ! b.phaseBandFlipped[1].load() && ! b.phaseBandFlipped[2].load(),
           "#19 Phasen-Schutz: normales Stereo unveraendert (dB)", 10.0 * std::log10 (rb.eMono / ra.eMono));
    SpatzelinoStageProcessor h; h.prepareToPlay (48000, 512); setP (h, "phaseGuardOn", 1.0f); setP (h, "pan", 100.0f);
    auto rh = run (h, 200, 512);
    check (rh.eL < 1.0e-12, "#19 Phasen-Schutz an, Pan +100 %: links still", rh.eL);
}

static void overlapTests()
{
    SpatzelinoStageProcessor a, b, c;
    for (auto* p : { &a, &b, &c }) { p->prepareToPlay (48000, 512); setP (*p, "erOn", 0.0f); }
    setP (a, "pan", 10.0f); setP (b, "pan", 14.0f); setP (c, "pan", -90.0f); setP (c, "distance", 80.0f);
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; juce::Random rng (31);
    for (int k = 0; k < 120; ++k) for (auto* p : { &a, &b, &c }) { fillNoise (buf, rng); p->processBlock (buf, midi); }
    pump (100);
    StageView v (a);
    StageViewTestAccess::collect (v);
    const auto ov = v.computeOverlaps();
    bool ab = false, withC = false;
    for (auto& o : ov)
    {
        const bool isAB = (o.slotA == a.getSlotIndex() && o.slotB == b.getSlotIndex()) || (o.slotA == b.getSlotIndex() && o.slotB == a.getSlotIndex());
        ab = ab || isAB;
        withC = withC || o.slotA == c.getSlotIndex() || o.slotB == c.getSlotIndex();
    }
    check (ab, "#20 Ueberdeckung: gleiche Klangfarbe am gleichen Ort erkannt", (double) ov.size());
    check (! withC, "#20 Ueberdeckung: weit entfernte Spur keine Warnung", withC);
    setP (b, "mute", 1.0f);
    for (int k = 0; k < 60; ++k) for (auto* p : { &a, &b, &c }) { fillNoise (buf, rng); p->processBlock (buf, midi); }
    pump (100);
    StageViewTestAccess::collect (v);
    check (v.computeOverlaps().empty(), "#20 Ueberdeckung: stumme Spur zaehlt nicht", (double) v.computeOverlaps().size());
}

//==============================================================================
// #24 Cross-process: a second OS process runs a track; this process runs the reverb return
static int childMain()
{
    juce::ScopedJuceInitialiser_GUI init;
    SpatzelinoStageProcessor track;
    track.updateTrackProperties ({ juce::String ("Kindprozess"), {} });
    track.prepareToPlay (48000, 512);
    setP (track, "erOn", 0.0f); setP (track, "pan", -37.0f);
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rng (77);
    const auto start = juce::Time::getMillisecondCounterHiRes();
    double next = start;
    while (juce::Time::getMillisecondCounterHiRes() - start < 4000.0)
    {
        fillNoise (b, rng);
        track.processBlock (b, midi);
        next += 512.0 / 48.0;
        while (juce::Time::getMillisecondCounterHiRes() < next) pump (1);
    }
    std::printf ("child listenerX=%.3f shared=%d\n", Shm::region().listenerX.load(), Shm::isTrulyShared() ? 1 : 0);
    std::fflush (stdout);
    return 0;
}

static void crossProcessTests (const char* self)
{
    check (Shm::isTrulyShared(), "#24 Gemeinsamer Speicher des Betriebssystems aktiv", Shm::isTrulyShared());
    Shm::region().listenerX.store (0.25f);
    SpatzelinoStageProcessor room;
    setP (room, "mode", 1.0f); room.prepareToPlay (48000, 512);
    juce::ChildProcess child;
    const bool started = child.start (juce::StringArray { self, "--shm-child" });
    check (started, "#24 Zweiter Prozess gestartet", started);
    juce::AudioBuffer<float> rb (2, 512); juce::MidiBuffer midi;
    double e = 0; bool seen = false; float seenPan = 0;
    const auto t0 = juce::Time::getMillisecondCounterHiRes(); double next = t0;
    while (juce::Time::getMillisecondCounterHiRes() - t0 < 3500.0)
    {
        rb.clear(); room.processBlock (rb, midi);
        if (juce::Time::getMillisecondCounterHiRes() - t0 > 1500.0) e += energy (rb, 0) + energy (rb, 1);
        for (int s = 0; s < Shm::maxSlots; ++s)
        {
            auto& sl = Shm::region().slots[s];
            if (Shm::isAlive (sl) && Shm::readName (sl) == "Kindprozess") { seen = true; seenPan = sl.pan.load(); }
        }
        next += 512.0 / 48.0;
        while (juce::Time::getMillisecondCounterHiRes() < next) pump (1);
    }
    const auto out = child.readAllProcessOutput();
    child.waitForProcessToFinish (5000);
    check (seen, "#24 Spur aus anderem Prozess auf der Buehne sichtbar", seen);
    check (std::abs (seenPan + 37.0f) < 0.5f && seen, "#24 Position aus anderem Prozess korrekt", seenPan);
    check (e > 1.0e-2, "#24 Hall-Feed ueber Prozessgrenze kommt an", e);
    check (out.contains ("listenerX=0.250") && out.contains ("shared=1"), "#24 Kindprozess sieht Hoererposition des Hauptprozesses", out.contains ("listenerX=0.250"));
    check (room.roomConnectedTracks.load() >= 0, "#24 Hall-Return Status: " + juce::String (room.roomConnectedTracks.load()) + " Spur(en)", room.roomConnectedTracks.load());
    Shm::region().listenerX.store (0.0f);
    pump (2500);
    // dead process: slot is no longer alive after its heartbeat stops
    bool stillAlive = false;
    for (int s = 0; s < Shm::maxSlots; ++s)
    {
        auto& sl = Shm::region().slots[s];
        if (Shm::isAlive (sl) && Shm::readName (sl) == "Kindprozess") stillAlive = true;
    }
    check (! stillAlive, "#24 Beendeter Prozess verschwindet von der Buehne", stillAlive);
}

//==============================================================================
// #27 Stress: 64 tracks + 4 returns on parallel threads, automation from another thread,
// message thread services (identity, undo, scenes) running at the same time.
static void stressTest (int numTracks, double seconds)
{
    std::vector<std::unique_ptr<SpatzelinoStageProcessor>> procs;
    for (int i = 0; i < 4; ++i)
    {
        auto r = std::make_unique<SpatzelinoStageProcessor>();
        setP (*r, "mode", 1.0f); setP (*r, "bus", (float) i);
        if (i == 0) setP (*r, "reverbEngine", 1.0f);
        r->prepareToPlay (48000, 256);
        procs.push_back (std::move (r));
    }
    for (int i = 0; i < numTracks; ++i)
    {
        auto t = std::make_unique<SpatzelinoStageProcessor>();
        t->updateTrackProperties ({ juce::String ("Spur ") + juce::String (i), {} });
        t->prepareToPlay (48000, 256);
        setP (*t, "pan", (float) ((i * 37) % 201 - 100)); setP (*t, "distance", (float) ((i * 13) % 100));
        setP (*t, "sendB", i % 2 == 0 ? -6.0f : -60.0f);
        if (i % 3 == 0) setP (*t, "lfoOn", 1.0f);
        if (i % 5 == 0) setP (*t, "size", 50.0f);
        if (i % 7 == 0) setP (*t, "phaseGuardOn", 1.0f);
        if (i % 11 == 0) { setP (*t, "dopplerOn", 1.0f); t->prepareToPlay (48000, 256); }
        setP (*t, "height", (float) ((i * 17) % 91 - 45));
        if (i % 4 == 0) setP (*t, "lfoHeightDepth", 60.0f);
        procs.push_back (std::move (t));
    }
    std::atomic<bool> stop { false };
    std::atomic<int> bad { 0 };
    std::atomic<long> blocksDone { 0 };
    std::vector<std::thread> threads;
    const int numThreads = 8;
    for (int th = 0; th < numThreads; ++th)
        threads.emplace_back ([&, th]
        {
            juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer midi; juce::Random rng (th + 100);
            while (! stop.load())
                for (size_t i = (size_t) th; i < procs.size(); i += numThreads)
                {
                    auto& p = *procs[i];
                    if (p.isRoomMode()) b.clear(); else fillNoise (b, rng, 0.3f);
                    p.processBlock (b, midi);
                    for (int ch = 0; ch < 2; ++ch)
                        for (int s = 0; s < 256; ++s)
                            if (! std::isfinite (b.getSample (ch, s)) || std::abs (b.getSample (ch, s)) > 64.0f) { ++bad; break; }
                    ++blocksDone;
                }
        });
    std::thread automation ([&]
    {
        juce::Random rng (5);
        while (! stop.load())
        {
            auto& p = *procs[(size_t) (4 + rng.nextInt (numTracks))];
            setP (p, "pan", rng.nextFloat() * 200 - 100);
            setP (p, "distance", rng.nextFloat() * 100);
            setP (p, "width", rng.nextFloat() * 200);
            setP (p, "height", rng.nextFloat() * 90 - 45);
            setP (p, "mute", rng.nextFloat() < 0.05f ? 1.0f : 0.0f);
            std::this_thread::sleep_for (std::chrono::microseconds (300));
        }
    });
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    int scenes = 0;
    while (juce::Time::getMillisecondCounterHiRes() - t0 < seconds * 1000.0)
    {
        pump (100);
        if (++scenes % 5 == 0) SharedStage::get().saveScene (8);
        if (scenes % 7 == 0) SharedStage::get().recallScene (8);
    }
    stop = true;
    for (auto& t : threads) t.join();
    automation.join();
    check (bad.load() == 0, "#27 Stresstest " + juce::String (numTracks) + " Spuren + 4 Returns, 8 Threads: keine NaN/Uebersteuerung", bad.load());
    check (blocksDone.load() > (long) (numTracks + 4) * 20, "#27 Stresstest: Bloecke verarbeitet", (double) blocksDone.load());
    int alive = 0;
    for (int s = 0; s < Shm::maxSlots; ++s) if (Shm::isAlive (Shm::region().slots[s])) ++alive;
    check (alive >= numTracks + 4, "#27 Stresstest: alle Instanzen im gemeinsamen Speicher", alive);
    procs.clear();
    pump (200);
    int left = 0;
    for (int s = 0; s < Shm::maxSlots; ++s) if (Shm::region().slots[s].ownerId.load() != 0 && Shm::isAlive (Shm::region().slots[s])) ++left;
    check (left == 0, "#27 Stresstest: alle Slots nach dem Schliessen frei", left);
    SharedStage::get().undoStack.clear(); SharedStage::get().redoStack.clear();
}

// CPU: real-time factor (percent of one core) per instance
static void cpuMeasure()
{
    for (double sr : { 48000.0, 384000.0 })
    {
        const int bs = sr > 100000 ? 2048 : 256;
        auto measure = [&] (std::function<void (SpatzelinoStageProcessor&)> setup, bool room) -> double
        {
            SpatzelinoStageProcessor p, feeder;
            setup (p);
            if (room) setP (feeder, "sendA", 0.0f);     // the reverb really gets signal (a silent one sleeps)
            p.prepareToPlay (sr, bs); feeder.prepareToPlay (sr, bs);
            if (room) for (int k = 0; k < 40 && p.getRt60Mid() <= 0.0f; ++k) pump (50);
            juce::AudioBuffer<float> b (2, bs), fb (2, bs); juce::MidiBuffer midi; juce::Random rng (1);
            pump (100);
            if (room) for (int k = 0; k < 200 && ! p.irActive_(); ++k) { pump (50); b.clear(); p.processBlock (b, midi); }   // the response is there
            const int blocks = (int) (sr * 3.0 / bs);
            double t = 0;
            for (int k = 0; k < blocks; ++k)
            {
                if (room) { fillNoise (fb, rng); feeder.processBlock (fb, midi); b.clear(); }
                else fillNoise (b, rng);
                const auto a = juce::Time::getMillisecondCounterHiRes();
                p.processBlock (b, midi);
                t += juce::Time::getMillisecondCounterHiRes() - a;
            }
            return t / 3000.0 * 100.0;
        };
        const juce::String at = " @ " + juce::String (sr / 1000.0, 0) + " kHz";
        const double neutral = measure ([] (SpatzelinoStageProcessor&) {}, false);
        const double typical = measure ([] (SpatzelinoStageProcessor& p) { setP (p, "pan", 30.0f); setP (p, "distance", 50.0f); }, false);
        const double full = measure ([] (SpatzelinoStageProcessor& p)
        {
            setP (p, "pan", 30.0f); setP (p, "distance", 50.0f); setP (p, "size", 60.0f); setP (p, "bandWidthOn", 1.0f); setP (p, "widthHigh", 150.0f);
            setP (p, "monoBassOn", 1.0f); setP (p, "phaseGuardOn", 1.0f); setP (p, "lfoOn", 1.0f); setP (p, "dopplerOn", 1.0f);
        }, false);
        const double roomConv = measure ([] (SpatzelinoStageProcessor& p) { setP (p, "mode", 1.0f); setP (p, "reverbEngine", 1.0f); setP (p, "roomType", 3.0f); }, true);
        check (true, "CPU Spur neutral (% eines Kerns)" + at, neutral);
        check (true, "CPU Spur typisch (Pan+Distanz+Reflexionen) (%)" + at, typical);
        check (true, "CPU Spur alles an (%)" + at, full);
        check (true, "CPU Hall-Return mit Faltung Kirche (%)" + at, roomConv);
    }
}

//==============================================================================
// Height (elevation)
static void heightTests()
{
    using namespace HeightModel;
    // 1. filter maths: identity at 0 deg, notch moves up with height, stable at all rates
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0, 384000.0 })
    {
        const juce::String at = " @ " + juce::String (sr / 1000.0, 1) + " kHz";
        Coeffs c[numStages];
        makeStages (design (0.0f, 1.0f, 1.0f), sr, c);
        double maxDev = 0;
        for (double f = 20; f < juce::jmin (20000.0, 0.45 * sr); f *= 1.02) maxDev = juce::jmax (maxDev, std::abs (magnitudeDb (c, sr, f)));
        check (maxDev < 1.0e-6, "Hoehe 0 deg: Filter exakt neutral (max. dB)" + at, maxDev);
        // the local minimum around the designed N1 frequency (+-15 %) must sit at the design value
        auto notchAt = [&] (float e, float amt = 1.0f, float ear = 1.0f)
        {
            const auto dz = design (e, amt, ear);
            Coeffs cc[numStages];
            makeStages (dz, sr, cc);
            double fMin = 0, vMin = 1e9;
            for (double f = dz.notchHz * 0.85; f < dz.notchHz * 1.15; f *= 1.001) { const double v = magnitudeDb (cc, sr, f); if (v < vMin) { vMin = v; fMin = f; } }
            return std::make_pair (fMin, vMin);
        };
        const auto lo = notchAt (-45.0f), mid = notchAt (-20.0f), hi = notchAt (45.0f);
        check (std::abs (lo.first - 6400.0) < 0.03 * 6400.0, "Hoehe -45 deg: Kerbe bei ~6,4 kHz (Hz)" + at, lo.first);
        check (std::abs (hi.first - 10000.0) < 0.03 * 10000.0, "Hoehe +45 deg: Kerbe bei ~10 kHz (Hz)" + at, hi.first);
        check (lo.first < mid.first && mid.first < hi.first, "Hoehe: Kerbe wandert mit der Hoehe nach oben" + at, mid.first);
        check (lo.second < hi.second, "Hoehe: Kerbe unten tiefer als oben (dB)" + at, lo.second - hi.second);
        if (sr == 48000.0)
        {
            const auto a1 = notchAt (30.0f, 1.0f), a2 = notchAt (30.0f, 2.0f), e15 = notchAt (30.0f, 1.0f, 1.15f);
            auto range = [&] (float amt)
            {
                Coeffs cc[numStages]; makeStages (design (30.0f, amt, 1.0f), sr, cc);
                double mx = -1e9, mn = 1e9;
                for (double f = 3000; f < 16000; f *= 1.002) { const double v = magnitudeDb (cc, sr, f); mx = juce::jmax (mx, v); mn = juce::jmin (mn, v); }
                return mx - mn;
            };
            check (range (2.0f) > 1.8 * range (1.0f), "Hoehen-Staerke 200 %: doppelt so deutlich (Spitze-Kerbe dB)", range (2.0f) / range (1.0f));
            check (std::abs (e15.first / a1.first - 1.0 / 1.15) < 0.02, "Ohr-Anpassung 115 %: Kerben um Faktor 1/1,15 tiefer", e15.first / a1.first);
        }
        bool stable = true;
        for (float e = -45.0f; e <= 45.0f; e += 2.5f)
            for (float amt : { 0.0f, 1.0f, 2.0f })
                for (float ear : { 0.85f, 1.0f, 1.15f })
                {
                    Coeffs cc[numStages];
                    makeStages (design (e, amt, ear), sr, cc);
                    for (auto& k : cc) stable = stable && std::abs (k.a2) < 1.0 && std::abs (k.a1) < 1.0 + k.a2;
                }
        check (stable, "Hoehe: alle Filter stabil (Pole im Einheitskreis)" + at, stable);
    }
    {
        Coeffs c0[numStages];
        makeStages (design (30.0f, 0.0f, 1.0f), 48000, c0);
        bool identity = true;
        for (auto& k : c0) identity = identity && k.b0 == 1.0 && k.b1 == 0.0 && k.b2 == 0.0 && k.a1 == 0.0 && k.a2 == 0.0;
        check (identity, "Hoehen-Staerke 0 %: Filter exakt neutral", identity);
    }

    auto noiseRun = [] (SpatzelinoStageProcessor& p, int blocks, juce::AudioBuffer<float>& out, bool mono = false, int seed = 7)
    {
        juce::Random rng (seed);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
        out.setSize (2, blocks * 512);
        for (int k = 0; k < blocks; ++k)
        {
            fillNoise (b, rng, 0.25f, mono);
            p.processBlock (b, midi);
            for (int ch = 0; ch < 2; ++ch) out.copyFrom (ch, k * 512, b, ch, 0, 512);
        }
    };

    // 2. bit-perfect at 0 deg, also with other strength / ear settings
    for (double sr : { 44100.0, 384000.0 })
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (sr, 512);
        setP (p, "heightAmount", 170.0f); setP (p, "earScale", 90.0f); setP (p, "lfoHeightDepth", 40.0f);
        juce::Random rng (3); juce::AudioBuffer<float> b (2, 512), ref (2, 512); juce::MidiBuffer midi;
        bool exact = true;
        for (int k = 0; k < 40; ++k)
        {
            fillNoise (b, rng); ref.makeCopyOf (b); p.processBlock (b, midi);
            if (k > 2) for (int ch = 0; ch < 2; ++ch) exact = exact && std::memcmp (b.getReadPointer (ch), ref.getReadPointer (ch), 512 * sizeof (float)) == 0;
        }
        check (exact && p.isNeutral.load(), "Hoehe 0 deg (Staerke/Ohr geaendert): bit-perfekt @ " + juce::String (sr / 1000.0, 1) + " kHz", exact);
        // back to 0 after moving: bit-perfect again
        setP (p, "height", 30.0f);
        for (int k = 0; k < 20; ++k) { fillNoise (b, rng); p.processBlock (b, midi); }
        setP (p, "height", 0.0f);
        for (int k = 0; k < 20; ++k) { fillNoise (b, rng); p.processBlock (b, midi); }
        exact = true;
        for (int k = 0; k < 10; ++k)
        {
            fillNoise (b, rng); ref.makeCopyOf (b); p.processBlock (b, midi);
            for (int ch = 0; ch < 2; ++ch) exact = exact && std::memcmp (b.getReadPointer (ch), ref.getReadPointer (ch), 512 * sizeof (float)) == 0;
        }
        check (exact, "Hoehe zurueck auf 0 deg: wieder bit-perfekt @ " + juce::String (sr / 1000.0, 1) + " kHz", exact);
    }

    // 3. exactly the same filter on L and R, direct sound only: output = H(output at 0 deg)
    for (float e : { -45.0f, -20.0f, 15.0f, 45.0f })
    {
        SpatzelinoStageProcessor a, b0;
        for (auto* p : { &a, &b0 }) { p->prepareToPlay (48000, 512); setP (*p, "pan", 35.0f); setP (*p, "width", 140.0f); }
        setP (a, "height", e);
        juce::AudioBuffer<float> oa, ob;
        noiseRun (a, 60, oa); noiseRun (b0, 60, ob);
        Filter f; f.prepare (48000); f.setTarget (e, 1.0f, 1.0f); f.snap();
        juce::AudioBuffer<double> obD; obD.makeCopyOf (ob); f.process (obD.getWritePointer (0), obD.getWritePointer (1), ob.getNumSamples(), true); ob.makeCopyOf (obD);
        double maxErr = 0, peak = 0;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < oa.getNumSamples(); ++i) { maxErr = juce::jmax (maxErr, (double) std::abs (oa.getSample (ch, i) - ob.getSample (ch, i))); peak = juce::jmax (peak, (double) std::abs (oa.getSample (ch, i))); }
        check (maxErr < 1.0e-5 * juce::jmax (1.0, peak), "Hoehe " + juce::String (e, 0) + " deg: identischer Filter auf L und R (max. Fehler)", maxErr);
    }

    // 4. hard pan stays exact, mono sum keeps its relation, no cancellation
    for (float e : { -45.0f, 45.0f })
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (48000, 512);
        setP (p, "pan", e < 0 ? -100.0f : 100.0f); setP (p, "height", e); setP (p, "distance", 40.0f); setP (p, "width", 200.0f);
        auto r = run (p, 120, 512);
        check ((e < 0 ? r.eR : r.eL) < 1.0e-12, "Hoehe " + juce::String (e, 0) + " deg, Pan +-100 %: Gegenseite still", e < 0 ? r.eR : r.eL);
    }
    for (float e : { -45.0f, 45.0f })
    {
        SpatzelinoStageProcessor a, b0;
        for (auto* p : { &a, &b0 }) { p->prepareToPlay (48000, 512); setP (*p, "pan", 20.0f); setP (*p, "erOn", 0.0f); }
        setP (a, "height", e);
        auto ra = run (a, 200, 512, true), rb = run (b0, 200, 512, true);
        const double ratioA = 10.0 * std::log10 (ra.eMono / (0.5 * (ra.eL + ra.eR))), ratioB = 10.0 * std::log10 (rb.eMono / (0.5 * (rb.eL + rb.eR)));
        check (std::abs (ratioA - ratioB) < 0.01, "Hoehe " + juce::String (e, 0) + " deg: Mono/Stereo-Verhaeltnis unveraendert (dB)", ratioA - ratioB);
    }

    // level: pink noise (equal energy per octave) -> height changes the timbre, not the loudness
    for (float e : { -45.0f, -20.0f, 20.0f, 45.0f })
    {
        auto pinkEnergy = [] (float height)
        {
            SpatzelinoStageProcessor p; p.prepareToPlay (48000, 512);
            setP (p, "height", height); setP (p, "pan", 1.0f);  // pan 1 % -> not the bit-perfect path for both
            juce::Random rng (11); juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
            double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0, e = 0;
            // loudness meter: ITU-R BS.1770 K-weighting (pre-filter shelf + RLB high-pass)
            juce::dsp::IIR::Filter<double> kShelf[2], kHp[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                kShelf[ch].coefficients = juce::dsp::IIR::Coefficients<double>::makeHighShelf (48000.0, 1681.0, 0.7071, juce::Decibels::decibelsToGain (4.0));
                kHp[ch].coefficients = juce::dsp::IIR::Coefficients<double>::makeHighPass (48000.0, 38.0, 0.5);
            }
            for (int k = 0; k < 400; ++k)
            {
                for (int i = 0; i < 512; ++i)
                {
                    const double w = rng.nextFloat() * 2 - 1;   // Paul Kellet pink noise
                    b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759; b2 = 0.96900 * b2 + w * 0.1538520;
                    b3 = 0.86650 * b3 + w * 0.3104856; b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
                    const float v = (float) (0.05 * (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362)); b6 = w * 0.115926;
                    b.setSample (0, i, v); b.setSample (1, i, v);
                }
                p.processBlock (b, midi);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 512; ++i)
                    {
                        const double y = kHp[ch].processSample (kShelf[ch].processSample ((double) b.getSample (ch, i)));
                        if (k > 50) e += y * y;
                    }
            }
            return e;
        };
        const double db = 10.0 * std::log10 (pinkEnergy (e) / pinkEnergy (0.0f));
        check (std::abs (db) < 0.5, "Hoehe " + juce::String (e, 0) + " deg: Lautheit (K-gewichtet, Rosa Rauschen) gleich (dB)", db);
    }

    // 5. no zipper noise when the height jumps
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; double ph = 0; float maxStep = 0, last = 0;
        for (int k = 0; k < 60; ++k)
        {
            if (k == 20) setP (p, "height", 45.0f);
            if (k == 40) setP (p, "height", -45.0f);
            for (int i = 0; i < 512; ++i) { const float v = 0.5f * (float) std::sin (ph); ph += juce::MathConstants<double>::twoPi * 1000.0 / 48000.0; b.setSample (0, i, v); b.setSample (1, i, v); }
            p.processBlock (b, midi);
            for (int i = 0; i < 512; ++i) { if (k > 2) maxStep = juce::jmax (maxStep, std::abs (b.getSample (0, i) - last)); last = b.getSample (0, i); }
        }
        check (maxStep < 0.075f, "Hoehe springt -45/+45 deg: kein Knacksen (max. Sprung, Sinus-Max. 0,065)", maxStep);
    }

    // 6. room: reflections change with height, at 0 deg identical to before
    {
        const auto room = RoomModel::preset (1);
        const auto r0 = RoomModel::reflections (room, 0.2f, 6.0f, 0, 0), r0b = RoomModel::reflections (room, 0.2f, 6.0f, 0, 0, 0.0f);
        bool same = r0.count == r0b.count;
        for (int i = 0; i < r0.count && same; ++i) same = r0.refl[(size_t) i].delayMs == r0b.refl[(size_t) i].delayMs && r0.refl[(size_t) i].gain == r0b.refl[(size_t) i].gain;
        check (same, "Raum: Hoehe 0 deg = bisherige Reflexionen (bit-gleich)", same);
        const auto rUp = RoomModel::reflections (room, 0.2f, 6.0f, 0, 0, 40.0f);
        double diff = 0;
        for (int i = 0; i < juce::jmin (r0.count, rUp.count); ++i) diff += std::abs (r0.refl[(size_t) i].delayMs - rUp.refl[(size_t) i].delayMs);
        check (diff > 1.0, "Raum: erhoehte Quelle -> andere Boden/Decken-Reflexionen (ms)", diff);
    }

    // 7. motion: first-person path (pan + height), LFO height
    {
        SpatzelinoStageProcessor p; FakeHead head; head.withBeats = true;
        p.setPlayHead (&head); p.prepareToPlay (48000, 512);
        setP (p, "distance", 30.0f);
        p.setPath ({ { 0.0f, -0.5f, 0.9f, -40.0f }, { 0.5f, 0.5f, 0.9f, 40.0f }, { 1.0f, -0.5f, 0.9f, -40.0f } }, Motion::axesFirstPerson);
        setP (p, "pathOn", 1.0f); setP (p, "pathLength", 0.0f);
        pump (50);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rng (2);
        head.time = 48000; fillNoise (b, rng); p.processBlock (b, midi);
        check (std::abs (p.effectiveHeight.load() - 40.0f) < 1.0f && std::abs (p.effectivePan.load() - 0.5f) < 0.02f, "Pfad Ich-Perspektive: Hoehe folgt dem Pfad (letzter 2,7-ms-Block)", p.effectiveHeight.load());
        check (std::abs (p.effectiveDistance.load() - 0.3f) < 0.01f, "Pfad Ich-Perspektive: Distanz bleibt beim Regler", p.effectiveDistance.load());
        juce::MemoryBlock mb; p.getStateInformation (mb);
        SpatzelinoStageProcessor q; q.setPlayHead (&head); q.prepareToPlay (48000, 512); q.setStateInformation (mb.getData(), (int) mb.getSize());
        pump (50);
        fillNoise (b, rng); q.processBlock (b, midi);
        check (q.getPathAxes() == Motion::axesFirstPerson && std::abs (q.effectiveHeight.load() - 40.0f) < 1.0f, "Pfad mit Hoehe wird gespeichert", q.effectiveHeight.load());
    }
    {
        SpatzelinoStageProcessor p; FakeHead head; head.withBeats = true;
        p.setPlayHead (&head); p.prepareToPlay (48000, 512);
        setP (p, "lfoOn", 1.0f); setP (p, "lfoShape", 4.0f); setP (p, "lfoRate", 2.0f); setP (p, "lfoPanDepth", 0.0f); setP (p, "lfoHeightDepth", 50.0f);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rng (2);
        float mn = 99, mx = -99;
        for (int k = 0; k < 100; ++k) { head.time = (juce::int64) k * 512; fillNoise (b, rng); p.processBlock (b, midi); mn = juce::jmin (mn, p.effectiveHeight.load()); mx = juce::jmax (mx, p.effectiveHeight.load()); }
        check (std::abs (mx - 22.5f) < 1.0f && std::abs (mn + 22.5f) < 1.0f, "LFO Hoehe 50 %: pendelt +-22,5 deg", mx);
    }

    // 8. scenes, remote, state, compatibility
    {
        SpatzelinoStageProcessor a; a.prepareToPlay (48000, 512);
        a.updateTrackProperties ({ juce::String ("Hoehe Test"), {} });
        pump (100);
        setP (a, "height", 25.0f);
        SharedStage::get().saveScene (5); pump (150);
        setP (a, "height", -10.0f);
        Shm::region().sceneMorphMs.store (0.0f);
        SharedStage::get().recallScene (5); pump (200);
        check (std::abs (param (a, "height") - 25.0f) < 0.2f, "Szene speichert Hoehe", param (a, "height"));
        auto& sl = Shm::region().slots[a.getSlotIndex()];
        check (std::abs (sl.height.load() - 25.0f) < 0.2f, "Hoehe im gemeinsamen Speicher", sl.height.load());
        sl.cmdHeight.store (-30.0f); sl.cmdMask.fetch_or (128); sl.cmdSeq.fetch_add (1); pump (150);
        check (std::abs (param (a, "height") + 30.0f) < 0.2f, "Hoehe per Fernbefehl (andere Prozesse)", param (a, "height"));
        a.setLocked (true);
        sl.cmdHeight.store (10.0f); sl.cmdMask.fetch_or (128); sl.cmdSeq.fetch_add (1); pump (150);
        check (std::abs (param (a, "height") + 30.0f) < 0.2f, "Gesperrte Spur: Hoehe bleibt", param (a, "height"));
        a.setLocked (false);
        // OSC
        SharedStage::get().setOsc (true, 9389); pump (200);
        juce::OSCSender sender; sender.connect ("127.0.0.1", 9389);
        sender.send ("/spatzelino/Hoehe_Test/height", 12.0f);
        pump (400);
        check (std::abs (param (a, "height") - 12.0f) < 0.2f, "OSC: /spatzelino/<Spur>/height", param (a, "height"));
        SharedStage::get().setOsc (false, 9389); pump (50);
        // undo
        SharedStage::get().commitUndoPoint();
        setP (a, "height", 40.0f); pump (700);
        SharedStage::get().undo();
        check (std::abs (param (a, "height") - 12.0f) < 0.2f, "Undo: Hoehe", param (a, "height"));
        SharedStage::get().undoStack.clear(); SharedStage::get().redoStack.clear();
        // old project without the height parameter -> 0 deg
        juce::MemoryBlock mb; a.getStateInformation (mb);
        auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        if (xml != nullptr)
            for (auto* c : xml->getChildIterator())
                if (c->getStringAttribute ("id") == "height") { xml->removeChildElement (c, true); break; }
        juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old);
        SpatzelinoStageProcessor o; o.setStateInformation (old.getData(), (int) old.getSize());
        check (std::abs (param (o, "height")) < 1.0e-6f, "Altes Projekt ohne Hoehe: 0 deg", param (o, "height"));
        // old scene with 5 values
        auto tree = o.apvts.state.getOrCreateChildWithName ("Scenes", nullptr);
        tree.setProperty ("s2", "10;20;100;0;0", nullptr);
        float v[SpatzelinoStageProcessor::sceneValues];
        check (o.getSceneValues (2, v) && v[5] == 0.0f && std::abs (v[0] - 10.0f) < 1.0e-4f, "Alte Szene (5 Werte): Hoehe 0", v[5]);
    }
    // templates and stage files carry the height
    {
        SpatzelinoStageProcessor oh, kick;
        oh.updateTrackProperties ({ juce::String ("Overheads"), {} });
        kick.updateTrackProperties ({ juce::String ("Kick In"), {} });
        StageTemplates::apply (0);
        check (std::abs (param (oh, "height") - 20.0f) < 0.1f && std::abs (param (kick, "height") + 6.0f) < 0.1f, "Vorlage Band: Overheads +20 deg, Kick -6 deg", param (oh, "height"));
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("hoehe.spzstage");
        StageTemplates::save (f);
        setP (oh, "height", 0.0f);
        StageTemplates::load (f);
        check (std::abs (param (oh, "height") - 20.0f) < 0.1f, "Buehne speichern/laden mit Hoehe", param (oh, "height"));
        SharedStage::get().undoStack.clear(); SharedStage::get().redoStack.clear();
    }

    // 9. HF share for the "little height" warning
    {
        SpatzelinoStageProcessor bright, dull;
        for (auto* p : { &bright, &dull }) p->prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rng (4); float lp = 0;
        for (int k = 0; k < 120; ++k)
        {
            fillNoise (b, rng); bright.processBlock (b, midi);
            for (int i = 0; i < 512; ++i) { lp += 0.01f * (rng.nextFloat() - 0.5f - lp); b.setSample (0, i, lp); b.setSample (1, i, lp); }
            dull.processBlock (b, midi);
        }
        pump (100);
        const float hb = Shm::region().slots[bright.getSlotIndex()].hfShare.load(), hd = Shm::region().slots[dull.getSlotIndex()].hfShare.load();
        check (hb > 0.3f && hd < 0.02f, "Hoehen-Hinweis: Hochton-Anteil hell vs. dumpf", hd);
    }
}

//==============================================================================
// First-person view: projection, mapping and mouse editing
static juce::MouseEvent fakeMouse (juce::Component& c, juce::Point<float> pos, juce::Point<float> downPos, juce::ModifierKeys mods = {}, int clicks = 1)
{
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    const auto now = juce::Time::getCurrentTime();
    return juce::MouseEvent (src, pos, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, downPos, now, clicks, pos != downPos);
}

static void perspectiveTests()
{
    SpatzelinoStageProcessor a, b, c;
    for (auto* p : { &a, &b, &c }) p->prepareToPlay (48000, 512);
    a.updateTrackProperties ({ juce::String ("FP A"), {} });
    b.updateTrackProperties ({ juce::String ("FP B"), {} });
    c.updateTrackProperties ({ juce::String ("FP C"), {} });
    setP (a, "pan", -20.0f); setP (a, "height", 0.0f); setP (a, "distance", 30.0f);
    setP (b, "pan", 20.0f); setP (b, "distance", 30.0f);
    setP (c, "pan", 60.0f); setP (c, "distance", 60.0f);
    a.setGroup (2); b.setGroup (2); b.setGroupMirror (true);
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; juce::Random rng (1);
    for (int k = 0; k < 10; ++k) for (auto* p : { &a, &b, &c }) { fillNoise (buf, rng); p->processBlock (buf, midi); }
    pump (150);
    StageView bird (a);
    PerspectiveView fp (a, bird);
    fp.setSize (900, 520);
    StageViewTestAccess::collect (bird);

    // projection round trip and mapping: pan +-100 % = +-90 deg, height = elevation
    double maxErr = 0;
    for (float az = -90.0f; az <= 90.0f; az += 7.5f)
        for (float el = -45.0f; el <= 45.0f; el += 7.5f)
        {
            const auto back = fp.toAngles (fp.toScreen (az, el));
            maxErr = juce::jmax (maxErr, (double) std::abs (back.x - az), (double) std::abs (back.y - el));
        }
    check (maxErr < 1.0e-3, "Ich-Perspektive: Winkel -> Pixel -> Winkel exakt (max. Grad)", maxErr);
    const auto area = fp.viewArea();
    check (std::abs (fp.toScreen (-90, 0).x - area.getX()) < 0.01f && std::abs (fp.toScreen (90, 0).x - area.getRight()) < 0.01f,
           "Ich-Perspektive: 180 deg = volle Breite (Pan -100/+100 % am Rand)", fp.toScreen (90, 0).x - area.getRight());
    check (fp.visibleElevation() >= 45.0f, "Ich-Perspektive: ganzer Hoehenbereich +-45 deg sichtbar", fp.visibleElevation());
    const auto sv = fp.see (0.5f, 0.3f, 20.0f, 0.0f);
    check (std::abs (sv.az - 45.0f) < 1.0e-4f && std::abs (sv.el - 20.0f) < 1.0e-4f, "Ich-Perspektive: Pan 50 % = 45 deg, Hoehe = Elevation", sv.az);
    check (fp.see (0.0f, 0.8f, 0.0f, 0.0f).radius < fp.see (0.0f, 0.1f, 0.0f, 0.0f).radius, "Ich-Perspektive: weiter weg = kleiner", 1);
    check (fp.see (0.0f, 0.8f, 0.0f, 0.0f).floorEl > fp.see (0.0f, 0.1f, 0.0f, 0.0f).floorEl, "Ich-Perspektive: weiter weg = Bodenpunkt naeher am Horizont", 1);

    // mouse: drag A up and right -> pan and height change; mirrored group partner B moves opposite in pan
    const auto start = fp.see (-0.2f, 0.3f, 0.0f, 0.0f).centre;
    const auto target = fp.toScreen (-0.2f * 90.0f + 9.0f, 20.0f);   // +10 % pan, +20 deg
    fp.mouseDown (fakeMouse (fp, start, start));
    fp.mouseDrag (fakeMouse (fp, target, start));
    fp.mouseUp (fakeMouse (fp, target, start));
    check (std::abs (param (a, "pan") + 10.0f) < 0.3f && std::abs (param (a, "height") - 20.0f) < 0.3f, "Ich-Perspektive ziehen: Pan + Hoehe gesetzt", param (a, "height"));
    check (std::abs (param (a, "distance") - 30.0f) < 0.01f, "Ich-Perspektive ziehen: Distanz bleibt", param (a, "distance"));
    check (std::abs (param (b, "pan") - 10.0f) < 0.3f && std::abs (param (b, "height") - 20.0f) < 0.3f, "Ich-Perspektive: gespiegelte Gruppe (Pan gegenlaeufig, Hoehe gleich)", param (b, "pan"));
    check (std::abs (param (c, "pan") - 60.0f) < 0.01f && std::abs (param (c, "height")) < 0.01f, "Ich-Perspektive: andere Spur unveraendert", param (c, "pan"));
    // undo of the whole gesture
    pump (500);
    SharedStage::get().undo();
    check (std::abs (param (a, "height")) < 0.3f && std::abs (param (b, "height")) < 0.3f, "Ich-Perspektive: Undo der Geste", param (a, "height"));
    // locked source does not move
    c.setLocked (true);
    pump (100);
    StageViewTestAccess::collect (bird);
    const auto cStart = fp.see (0.6f, 0.6f, 0.0f, 0.0f).centre;
    fp.mouseDown (fakeMouse (fp, cStart, cStart));
    fp.mouseDrag (fakeMouse (fp, cStart.translated (40.0f, -60.0f), cStart));
    fp.mouseUp (fakeMouse (fp, cStart.translated (40.0f, -60.0f), cStart));
    check (std::abs (param (c, "pan") - 60.0f) < 0.01f && std::abs (param (c, "height")) < 0.01f, "Ich-Perspektive: gesperrte Spur bleibt", param (c, "height"));
    c.setLocked (false);
    // snap: 5 deg steps
    SharedStage::get().snapToGrid.store (true);
    StageViewTestAccess::collect (bird);
    const auto s2 = fp.see (-0.2f, 0.3f, 0.0f, 0.0f).centre;
    const auto t2 = fp.toScreen (-0.2f * 90.0f, 13.3f);
    fp.mouseDown (fakeMouse (fp, s2, s2));
    fp.mouseDrag (fakeMouse (fp, t2, s2));
    fp.mouseUp (fakeMouse (fp, t2, s2));
    check (std::abs (param (a, "height") - 15.0f) < 0.01f, "Ich-Perspektive Raster: Hoehe rastet auf 5 deg", param (a, "height"));
    SharedStage::get().snapToGrid.store (false);
    // one operating model in both views (Phase 9)
    {
        // Alt + drag = turn (1 px = 1 degree), the mirrored partner turns the other way
        StageViewTestAccess::collect (bird);
        const auto s5 = fp.see (-0.2f, 0.3f, 15.0f, 0.0f).centre;
        fp.mouseDown (fakeMouse (fp, s5, s5, juce::ModifierKeys::altModifier));
        fp.mouseDrag (fakeMouse (fp, s5.translated (30.0f, 0.0f), s5, juce::ModifierKeys::altModifier));
        fp.mouseUp (fakeMouse (fp, s5.translated (30.0f, 0.0f), s5, juce::ModifierKeys::altModifier));
        check (std::abs (param (a, "direction") - 30.0f) < 0.6f && std::abs (param (a, "height") - 15.0f) < 0.01f,
               "Ich-Perspektive Alt+Ziehen: drehen wie von oben (Grad)", param (a, "direction"));
        check (std::abs (param (b, "direction") + 30.0f) < 0.6f, "Ich-Perspektive Alt+Ziehen: gespiegelte Gruppe dreht gegenlaeufig", param (b, "direction"));
        // locked: does not turn
        c.setLocked (true); pump (60); StageViewTestAccess::collect (bird);
        const auto cs = fp.see (0.6f, 0.6f, 0.0f, 0.0f).centre;
        fp.mouseDown (fakeMouse (fp, cs, cs, juce::ModifierKeys::altModifier));
        fp.mouseDrag (fakeMouse (fp, cs.translated (40.0f, 0.0f), cs, juce::ModifierKeys::altModifier));
        fp.mouseUp (fakeMouse (fp, cs.translated (40.0f, 0.0f), cs, juce::ModifierKeys::altModifier));
        check (std::abs (param (c, "direction")) < 0.01f, "Gesperrte Spur dreht sich nicht", param (c, "direction"));
        c.setLocked (false);
        setP (a, "direction", 0.0f); setP (b, "direction", 0.0f); setP (a, "height", 0.0f); setP (b, "height", 0.0f);
        pump (60);
    }
    // mouse wheel: distance
    StageViewTestAccess::collect (bird);
    const auto s4 = fp.see (-0.2f, 0.3f, 0.0f, 0.0f).centre;
    juce::MouseWheelDetails w; w.deltaX = 0; w.deltaY = 0.25f; w.isReversed = false; w.isSmooth = false; w.isInertial = false;
    fp.mouseWheelMove (fakeMouse (fp, s4, s4), w);
    check (param (a, "distance") > 30.5f, "Ich-Perspektive Mausrad: Distanz fein", param (a, "distance"));
    // keyboard: up = height
    StageViewTestAccess::select (bird, c.getSlotIndex());
    fp.keyPressed (juce::KeyPress (juce::KeyPress::upKey, juce::ModifierKeys::shiftModifier, 0));
    check (std::abs (param (c, "height") - 5.0f) < 0.01f, "Ich-Perspektive Pfeil hoch (Shift): +5 deg", param (c, "height"));
    // draw a path in the first-person view: pan + height
    fp.setDrawPath (true);
    const auto p0 = fp.toScreen (-45.0f, -20.0f), p1 = fp.toScreen (0.0f, 30.0f), p2 = fp.toScreen (45.0f, -20.0f);
    fp.mouseDown (fakeMouse (fp, p0, p0));
    fp.mouseDrag (fakeMouse (fp, p1, p0));
    fp.mouseDrag (fakeMouse (fp, p2, p0));
    fp.mouseUp (fakeMouse (fp, p2, p0));
    const auto path = a.getPath();
    check (a.getPathAxes() == Motion::axesFirstPerson && path.size() >= 3 && std::abs (path[1].height - 30.0f) < 0.5f && std::abs (path[1].pan) < 0.01f,
           "Ich-Perspektive: Pfad zeichnen (Pan + Hoehe)", path.size() >= 2 ? path[1].height : 0.0f);
    // rendering does not crash at several sizes
    for (auto sz : { juce::Point<int> (400, 260), juce::Point<int> (900, 520), juce::Point<int> (1600, 700) })
    {
        fp.setSize (sz.x, sz.y);
        juce::Image img (juce::Image::ARGB, sz.x, sz.y, true);
        juce::Graphics g (img);
        fp.paint (g);
    }
    check (true, "Ich-Perspektive zeichnet bei 400x260, 900x520, 1600x700", 1);
    SharedStage::get().undoStack.clear(); SharedStage::get().redoStack.clear();
}

//==============================================================================
// Reverb buses: 8 buses, bus types, distance curves, routing, level, names, matrix, templates
static void keepAlive (std::initializer_list<SpatzelinoStageProcessor*> rooms, int blocks = 3)
{
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
    for (int k = 0; k < blocks; ++k) for (auto* r : rooms) { b.clear(); r->processBlock (b, midi); }
}

// impulse from a track (timeline-synced) -> arrival in the return output relative to the impulse
static juce::int64 arrival (float trackDistance, float distPrePct, float preNear, float preFar)
{
    SpatzelinoStageProcessor track, room;
    FakeHead headT, headR;
    track.setPlayHead (&headT); room.setPlayHead (&headR);
    setP (room, "mode", 1.0f); room.prepareToPlay (48000, 512);
    track.prepareToPlay (48000, 512);
    setP (room, "preDelayNear", preNear); setP (room, "preDelayFar", preFar); setP (room, "distPre", distPrePct);
    setP (track, "erOn", 0.0f); setP (track, "distance", trackDistance);
    const juce::int64 start = 2000000, imp = start + 24000 + 11;
    juce::AudioBuffer<float> tb (2, 512), rb (2, 512); juce::MidiBuffer midi;
    juce::int64 peakPos = -1; float peak = 0;
    for (juce::int64 t = start; t < start + 72000; t += 512)
    {
        headT.time = t; tb.clear();
        if (imp >= t && imp < t + 512) { tb.setSample (0, (int) (imp - t), 1.0f); tb.setSample (1, (int) (imp - t), 1.0f); }
        track.processBlock (tb, midi);
        headR.time = t; rb.clear(); room.processBlock (rb, midi);
        for (int i = 0; i < 512; ++i) if (std::abs (rb.getSample (0, i)) > peak) { peak = std::abs (rb.getSample (0, i)); peakPos = t + i; }
    }
    return peakPos - imp - room.getLatencySamples();
}

static void busTests2()
{
    // 1. buses E-H
    {
        const double fOn = feedEnergy (5, { { "sendA", -60.0f }, { "sendF", 0.0f } });
        check (fOn > 1.0e-3, "8 Busse: Send F erreicht Hall-Return F", fOn);
        const double eOff = feedEnergy (4, { { "sendA", -60.0f }, { "sendF", 0.0f } });
        check (eOff < 1.0e-9, "8 Busse: Bus E still, wenn Send E aus", eOff);
        const double h6 = feedEnergy (7, { { "sendA", -60.0f }, { "sendH", -6.0f } }), h0 = feedEnergy (7, { { "sendA", -60.0f }, { "sendH", 0.0f } });
        check (std::abs (10.0 * std::log10 (h6 / h0) + 6.0) < 0.05, "8 Busse: Send H -6 dB exakt (dB)", 10.0 * std::log10 (h6 / h0));
    }
    // 2. distance -> pre-delay: room curve vs plate (fixed)
    {
        const auto nearRoom = arrival (0.0f, 100.0f, 30.0f, 0.0f), farRoom = arrival (100.0f, 100.0f, 30.0f, 0.0f);
        check (std::abs ((double) (nearRoom - farRoom) - 1440.0) <= 2.0, "Bus Raum: Pre-Delay nah 30 ms -> fern 0 ms (Samples Differenz)", (double) (nearRoom - farRoom));
        const auto nearPlate = arrival (0.0f, 0.0f, 30.0f, 0.0f), farPlate = arrival (100.0f, 0.0f, 30.0f, 0.0f);
        check (std::abs ((double) (nearPlate - farPlate)) <= 2.0 && std::abs ((double) nearPlate - 1440.0) <= 2.0,
               "Bus Plate (Abstand->Pre-Delay 0 %): immer 30 ms", (double) farPlate);
        const auto half = arrival (100.0f, 50.0f, 30.0f, 0.0f);
        check (std::abs ((double) half - 720.0) <= 2.0, "Abstand->Pre-Delay 50 %: fern 15 ms", (double) half);
    }
    // 3. distance -> send
    {
        auto roomEnergy = [] (float distSend, float trackDist)
        {
            SpatzelinoStageProcessor track, room;
            setP (room, "mode", 1.0f); room.prepareToPlay (48000, 512); setP (room, "distSend", distSend);
            track.prepareToPlay (48000, 512); setP (track, "erOn", 0.0f); setP (track, "distance", trackDist);
            juce::AudioBuffer<float> tb (2, 512), rb (2, 512); juce::MidiBuffer midi; juce::Random rng (4); double e = 0;
            for (int b = 0; b < 200; ++b) { fillNoise (tb, rng); track.processBlock (tb, midi); rb.clear(); room.processBlock (rb, midi); if (b > 100) e += energy (rb, 0) + energy (rb, 1); }
            return e;
        };
        const double far0 = roomEnergy (0.0f, 100.0f), far6 = roomEnergy (6.0f, 100.0f), near0 = roomEnergy (0.0f, 0.0f), near6 = roomEnergy (6.0f, 0.0f);
        check (std::abs (10.0 * std::log10 (far6 / far0) - 6.0) < 0.05, "Abstand->Send +6 dB: Instrument hinten +6 dB im Hall", 10.0 * std::log10 (far6 / far0));
        check (std::abs (10.0 * std::log10 (near6 / near0)) < 0.01, "Abstand->Send: Instrument vorne unveraendert", 10.0 * std::log10 (near6 / near0));
    }
    // 4. bus type defaults, name, label, primary room
    {
        SpatzelinoStageProcessor ret; ret.updateTrackProperties ({ juce::String ("Vocal Plate"), {} });
        setP (ret, "mode", 1.0f); setP (ret, "bus", 2.0f); ret.prepareToPlay (48000, 512);
        keepAlive ({ &ret }); pump (120);
        setP (ret, "busType", (float) Shm::busPlate); pump (150);
        check (param (ret, "distPre") < 0.01f, "Bus-Typ Plate: Abstand->Pre-Delay automatisch 0 %", param (ret, "distPre"));
        setP (ret, "busType", (float) Shm::busHall); pump (150);
        check (std::abs (param (ret, "distPre") - 100.0f) < 0.01f, "Bus-Typ Hall: Abstand->Pre-Delay automatisch 100 %", param (ret, "distPre"));
        setP (ret, "busType", (float) Shm::busPlate); pump (150);
        keepAlive ({ &ret }); pump (60); keepAlive ({ &ret });
        check (Shm::busLabel (2) == juce::String::fromUTF8 ("C · Vocal Plate"), "Bus-Name aus dem FX-Kanal: " + Shm::busLabel (2), 1);
        // track sends more to the plate (C) than to a room (B): reflections must come from the room
        SpatzelinoStageProcessor roomRet; setP (roomRet, "mode", 1.0f); setP (roomRet, "bus", 1.0f); roomRet.prepareToPlay (48000, 512);
        SpatzelinoStageProcessor tr; tr.prepareToPlay (48000, 512);
        setP (tr, "sendA", -60.0f); setP (tr, "sendB", -12.0f); setP (tr, "sendC", 0.0f);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rng (2);
        for (int k = 0; k < 5; ++k) { keepAlive ({ &ret, &roomRet }, 1); fillNoise (b, rng); tr.processBlock (b, midi); }
        check (tr.primaryBusNow.load() == 1, "Reflexionen aus dem Raum-Bus, nicht aus der Plate", tr.primaryBusNow.load());
    }
    // 5. track level (Spatzelino fader)
    {
        SpatzelinoStageProcessor a0, a6;
        for (auto* p : { &a0, &a6 }) { p->prepareToPlay (48000, 512); setP (*p, "pan", 30.0f); setP (*p, "distance", 40.0f); }
        setP (a6, "level", -6.0f);
        auto r0 = run (a0, 120, 512), r6 = run (a6, 120, 512);
        check (std::abs (10.0 * std::log10 ((r6.eL + r6.eR) / (r0.eL + r0.eR)) + 6.0) < 0.01, "Spur-Pegel -6 dB: Direktsignal exakt -6 dB", 10.0 * std::log10 ((r6.eL + r6.eR) / (r0.eL + r0.eR)));
        const double f0 = feedEnergy (0, {}), f6 = feedEnergy (0, { { "level", -6.0f } });
        check (std::abs (10.0 * std::log10 (f6 / f0) + 6.0) < 0.05, "Spur-Pegel -6 dB: Hall-Feed geht mit (-6 dB)", 10.0 * std::log10 (f6 / f0));
        const double fOff = feedEnergy (0, { { "level", -80.0f } });
        check (fOff < 1.0e-12, "Spur-Pegel aus: auch kein Hall", fOff);
        SpatzelinoStageProcessor off; off.prepareToPlay (48000, 512); setP (off, "level", -80.0f);
        auto ro = run (off, 60, 512);
        check (ro.eL + ro.eR == 0.0, "Spur-Pegel aus: exakt still", ro.eL + ro.eR);
        // no click when the level jumps
        SpatzelinoStageProcessor j; j.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
        for (int k = 0; k < 5; ++k) { for (int i = 0; i < 512; ++i) { b.setSample (0, i, 0.5f); b.setSample (1, i, 0.5f); } j.processBlock (b, midi); }
        setP (j, "level", -40.0f);
        for (int i = 0; i < 512; ++i) { b.setSample (0, i, 0.5f); b.setSample (1, i, 0.5f); }
        j.processBlock (b, midi);
        float maxStep = 0; for (int i = 1; i < 512; ++i) maxStep = juce::jmax (maxStep, std::abs (b.getSample (0, i) - b.getSample (0, i - 1)));
        check (maxStep < 0.01f, "Spur-Pegel springt: weiche Rampe ohne Knacksen (max. Sprung)", maxStep);
    }
    // 6. Cubase-send routing: nothing through the shared memory, the return passes its input
    {
        const double viaSpz = feedEnergy (0, { { "reverbRouting", 1.0f } });
        check (viaSpz < 1.0e-12, "Hall-Weg Cubase-Sends: Spatzelino schickt nichts (kein doppelter Hall)", viaSpz);
        SpatzelinoStageProcessor room; setP (room, "mode", 1.0f); room.prepareToPlay (48000, 512);
        auto passTest = [&] (float preMs)
        {
            setP (room, "inputPreDelay", preMs);
            juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
            std::vector<float> out;
            for (int k = 0; k < 20; ++k)
            {
                b.clear(); if (k == 2) { b.setSample (0, 7, 1.0f); b.setSample (1, 7, -0.5f); }
                room.processBlock (b, midi);
                for (int i = 0; i < 512; ++i) out.push_back (b.getSample (0, i));
            }
            int pk = 0; for (size_t i = 0; i < out.size(); ++i) if (std::abs (out[i]) > std::abs (out[(size_t) pk])) pk = (int) i;
            return std::make_pair (pk - (2 * 512 + 7) - room.getLatencySamples(), out[(size_t) pk]);
        };
        const auto p0 = passTest (0.0f), p10 = passTest (10.0f);
        check (p0.first == 0 && p0.second == 1.0f, "Return-Eingang ohne Pre-Delay: nur Latenz, Signal bit-gleich", p0.first);
        check (p10.first == 480 && p10.second == 1.0f, "Pre-Delay Sends 10 ms: exakt 480 Samples, Signal bit-gleich", p10.first);
    }
    // 7. send matrix: remote command and the matrix view
    {
        SpatzelinoStageProcessor t; t.prepareToPlay (48000, 512); pump (100);
        auto& sl = Shm::region().slots[t.getSlotIndex()];
        sl.cmdSend[6].store (-9.5f); sl.cmdSendMask.fetch_or (1 << 6); sl.cmdSeq.fetch_add (1); pump (150);
        check (std::abs (param (t, "sendG") + 9.5f) < 0.05f, "Hall-Matrix: Send aus anderem Prozess gesetzt", param (t, "sendG"));
        check (std::abs (sl.sendDb[6].load() + 9.5f) < 0.05f, "Hall-Matrix: Send-Werte im gemeinsamen Speicher", sl.sendDb[6].load());
        StageView v (t); v.setSize (900, 500);
        StageViewTestAccess::collect (v);
        v.setView (StageView::View::matrix);
        juce::Image img (juce::Image::ARGB, 900, 500, true); juce::Graphics g (img); v.paint (g);
        check (true, "Hall-Matrix zeichnet", 1);
    }
    // 8. bus templates by bus type
    {
        SpatzelinoStageProcessor rA, rC, voc, bass;
        setP (rA, "mode", 1.0f); setP (rA, "bus", 0.0f); setP (rA, "busType", (float) Shm::busRoom);
        setP (rC, "mode", 1.0f); setP (rC, "bus", 2.0f); setP (rC, "busType", (float) Shm::busPlate);
        for (auto* p : { &rA, &rC, &voc, &bass }) p->prepareToPlay (48000, 512);
        voc.updateTrackProperties ({ juce::String ("Lead Vocal"), {} });
        bass.updateTrackProperties ({ juce::String ("Bass"), {} });
        pump (200); keepAlive ({ &rA, &rC });
        const auto res = StageTemplates::applyBusTemplate (0);
        check (std::abs (param (voc, "sendC") + 6.0f) < 0.05f && std::abs (param (voc, "sendA") + 14.0f) < 0.05f && param (voc, "sendB") <= -60.0f,
               "Hall-Vorlage Pop: Vocal -> Plate -6 dB, Raum -14 dB, Rest aus", param (voc, "sendC"));
        check (param (bass, "sendA") <= -60.0f && param (bass, "sendC") <= -60.0f, "Hall-Vorlage Pop: Bass trocken", param (bass, "sendA"));
        check (res.missingTypes.contains ("Hall") && res.missingTypes.contains ("Effekt") && ! res.missingTypes.contains ("Plate"),
               "Hall-Vorlage meldet fehlende Bus-Typen: " + res.missingTypes.joinIntoString (", "), res.missingTypes.size());
        SharedStage::get().undoStack.clear(); SharedStage::get().redoStack.clear();
    }
}
