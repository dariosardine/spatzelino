// Measured stereo image: position and width exactly in the pan scale of the plugin
static void stereoImageTests()
{
    // hosts and these tests create processors on the stack (Windows: 1 MB per thread)
    std::printf ("      sizeof (SpatzelinoStageProcessor) = %d Bytes\n", (int) sizeof (SpatzelinoStageProcessor));
    check (sizeof (SpatzelinoStageProcessor) < 96 * 1024, "Prozessor-Objekt klein genug fuer den Stack (< 96 kB)", (float) sizeof (SpatzelinoStageProcessor));
    auto panned = [] (float p, double lawGain, int frames, juce::Random& rng, StereoImage::Meter& m)
    {
        const double t = (p + 1.0) * juce::MathConstants<double>::pi * 0.25;
        std::vector<float> l (2048), r (2048);
        for (int f = 0; f < frames; ++f)
        {
            for (int i = 0; i < 2048; ++i)
            {
                const double x = (rng.nextDouble() * 2.0 - 1.0) * 0.3;
                l[(size_t) i] = (float) (x * lawGain * std::cos (t));
                r[(size_t) i] = (float) (x * lawGain * std::sin (t));
            }
            m.push (l.data(), r.data(), 2048);
        }
    };
    juce::Random rng (11);
    double maxErr = 0.0;
    for (float p : { -1.0f, -0.6f, -0.137f, 0.0f, 0.42f, 0.999f, 1.0f })
        for (double law : { juce::MathConstants<double>::sqrt2, 1.0 })   // Spatzelino law and Cubase "Equal Power -3 dB"
        {
            StereoImage::Meter m; m.prepare (48000.0);
            panned (p, law, 6, rng, m);
            const auto res = m.read();
            maxErr = juce::jmax (maxErr, (double) std::abs (res.centre - p), (double) std::abs (res.lo - p), (double) std::abs (res.hi - p));
        }
    check (maxErr < 2.0e-4, "Stereobild: gepannte Mono-Quelle exakt erkannt (Position und beide Kanten, max. Fehler in %)", maxErr * 100.0);

    {
        StereoImage::Meter m; m.prepare (48000.0);
        std::vector<float> l (2048), r (2048);
        for (int f = 0; f < 30; ++f)
        {
            for (int i = 0; i < 2048; ++i) { l[(size_t) i] = rng.nextFloat() * 0.4f - 0.2f; r[(size_t) i] = rng.nextFloat() * 0.4f - 0.2f; }
            m.push (l.data(), r.data(), 2048);
        }
        const auto res = m.read();
        check (std::abs (res.centre) < 0.03f && res.lo < -0.4f && res.hi > 0.4f && std::abs (res.lo + res.hi) < 0.08f && std::abs (res.corr) < 0.05f,
               "Stereobild: breites Stereo (unkorreliert) = Mitte, breit, symmetrisch", res.hi - res.lo);
        // anti-phase
        StereoImage::Meter a; a.prepare (48000.0);
        for (int f = 0; f < 6; ++f)
        {
            for (int i = 0; i < 2048; ++i) { l[(size_t) i] = rng.nextFloat() * 0.4f - 0.2f; r[(size_t) i] = -l[(size_t) i]; }
            a.push (l.data(), r.data(), 2048);
        }
        const auto ra = a.read();
        check (ra.anti > 0.99f && ra.corr < -0.99f && std::abs (ra.centre) < 1.0e-4f, "Stereobild: gegenphasig erkannt", ra.anti);
        // silence holds the last picture
        std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f);
        a.push (l.data(), r.data(), 2048); a.push (l.data(), r.data(), 2048);
        check (a.read().valid && a.read().anti > 0.99f, "Stereobild: Stille haelt das letzte Bild", a.read().anti);
    }

    // in the plugin: input (recording) and output measured, compensation exact
    {
        auto makeInput = [] (float p, juce::AudioBuffer<float>& b, juce::Random& rng)
        {
            const double t = (p + 1.0) * juce::MathConstants<double>::pi * 0.25;
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double x = (rng.nextDouble() * 2.0 - 1.0) * 0.25;
                b.setSample (0, i, (float) (x * std::cos (t))); b.setSample (1, i, (float) (x * std::sin (t)));
            }
        };
        SpatzelinoStageProcessor a; a.prepareToPlay (48000, 512);
        setP (a, "erOn", 0.0f);
        juce::AudioBuffer<float> b (2, 512), in (2, 512); juce::MidiBuffer midi; juce::Random r2 (5);
        double bitDiff = 0.0;
        for (int k = 0; k < 60; ++k)
        {
            makeInput (-0.6f, b, r2); in.makeCopyOf (b);
            a.processBlock (b, midi);
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 512; ++i) bitDiff = juce::jmax (bitDiff, (double) std::abs (b.getSample (ch, i) - in.getSample (ch, i)));
        }
        const auto ii = a.inputImage(), oo = a.outputImage();
        check (std::abs (ii.centre + 0.6f) < 2.0e-4f && std::abs (oo.centre + 0.6f) < 2.0e-4f && bitDiff == 0.0,
               "Stereobild im Plugin: vorgepannte Aufnahme (L 60 %) vorher und nachher exakt, Neutralstellung bit-perfekt", ii.centre);
        // compensation + pan to the same place: the sound stays the same, Pan is now the true position
        setP (a, "inputBalance", -60.0f); setP (a, "pan", -60.0f);
        double diff = 0.0, ref = 0.0;
        // (the loudness compensation for stereo sources follows the side share with 0.4 s: settle)
        for (int k = 0; k < 360; ++k)
        {
            makeInput (-0.6f, b, r2); in.makeCopyOf (b);
            a.processBlock (b, midi);
            if (k > 300)
                for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 512; ++i)
                { diff = juce::jmax (diff, (double) std::abs (b.getSample (ch, i) - in.getSample (ch, i))); ref = juce::jmax (ref, (double) std::abs (in.getSample (ch, i))); }
        }
        check (diff < 1.0e-3 * ref, "Aufnahme einmessen: ausgeglichen + Pan an derselben Stelle = gleicher Klang (Abweichung < -60 dB)", diff / ref);
        setP (a, "pan", 0.0f);
        for (int k = 0; k < 300; ++k) { makeInput (-0.6f, b, r2); a.processBlock (b, midi); }
        check (std::abs (a.outputImage().centre) < 2.0e-3f, "Aufnahme ausgeglichen: Pan 0 = wirklich in der Mitte", a.outputImage().centre);
        setP (a, "pan", 35.0f);
        for (int k = 0; k < 300; ++k) { makeInput (-0.6f, b, r2); a.processBlock (b, midi); }
        check (std::abs (a.outputImage().centre - 0.35f) < 2.0e-3f, "Aufnahme ausgeglichen: Pan 35 % = gemessen genau R 35 %", a.outputImage().centre);
        // published for every view
        pump (120);
        check (std::abs (Shm::region().slots[a.getSlotIndex()].imgOut.centre.load() - a.outputImage().centre) < 1.0e-6f
               && Shm::region().slots[a.getSlotIndex()].imgIn.valid.load() == 1, "Stereobild: an alle Ansichten/Programme verteilt", 1);
    }

    // the image shows the INSTRUMENT (direct sound), not the room: reflections on, far away
    {
        SpatzelinoStageProcessor a; a.prepareToPlay (48000, 512);
        setP (a, "pan", -60.0f); setP (a, "distance", 60.0f); setP (a, "erAmount", 100.0f);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random r3 (9);
        for (int k = 0; k < 200; ++k)
        {
            for (int i = 0; i < 512; ++i) { const float x = r3.nextFloat() * 0.5f - 0.25f; b.setSample (0, i, x); b.setSample (1, i, x); }
            a.processBlock (b, midi);
        }
        const auto im = a.outputImage();
        check (std::abs (im.centre + 0.6f) < 0.01f && std::abs (im.lo + 0.6f) < 0.01f && std::abs (im.hi + 0.6f) < 0.01f,
               "Stereobild: Oval = Breite des Instruments (ohne Raum-Reflexionen)", im.hi - im.lo);
    }
    // groups: one colour for every member, kept in the project
    {
        SpatzelinoStageProcessor a, b2; a.prepareToPlay (48000, 512); b2.prepareToPlay (48000, 512);
        a.setGroup (11); b2.setGroup (11);
        Shm::region().group[11].colour.store (0xff4cc38au);
        pump (120);
        StageView v (a); v.setSize (700, 500); StageViewTestAccess::collect (v);
        check (StageViewTestAccess::colourOf (v, a.getSlotIndex()) == juce::Colour (0xff4cc38au)
               && StageViewTestAccess::colourOf (v, b2.getSlotIndex()) == juce::Colour (0xff4cc38au), "Gruppe: alle Mitglieder in der Gruppenfarbe", 1);
        juce::MemoryBlock mb; a.getStateInformation (mb);
        check ((juce::int64) a.apvts.state.getProperty ("groupColour", 0) == (juce::int64) 0xff4cc38au, "Gruppe: Farbe wird im Projekt gespeichert", 1);
        a.setGroup (0); b2.setGroup (0); Shm::region().group[11].colour.store (0);
    }

    // drawing: the angle on the floor plan is exactly the pan (also where the walls cut the circle)
    {
        SpatzelinoStageProcessor a; a.prepareToPlay (48000, 512);
        StageView v (a); v.setSize (700, 500);
        StageViewTestAccess::collect (v);
        double worst = 0.0;
        const auto lp = StageViewTestAccess::listener (v);
        for (float d : { 0.2f, 0.6f, 1.0f })
            for (float p = -1.0f; p <= 1.0001f; p += 0.05f)
            {
                const auto q = StageViewTestAccess::screen (v, p, d) - lp;
                const double az = std::atan2 ((double) q.x, (double) -q.y) / juce::MathConstants<double>::halfPi;   // screen y points down
                worst = juce::jmax (worst, std::abs (az - (double) p));
            }
        check (worst < 2.0e-3, "Vogelperspektive: Winkel = Pan exakt (auch an den Waenden; max. Fehler in %)", worst * 100.0);
        // the stereo oval ends exactly at the measured edges (0.5 % = about 1-2 pixels inside / outside)
        bool edgesOk = true;
        for (auto [lo, hi, d] : { std::tuple { -0.6f, 0.2f, 0.5f }, std::tuple { -1.0f, 1.0f, 0.3f }, std::tuple { 0.1f, 0.9f, 0.9f } })
        {
            const float e = 0.006f;
            edgesOk = edgesOk && StageViewTestAccess::insideBody (v, lo, hi, d, lo + e) && StageViewTestAccess::insideBody (v, lo, hi, d, hi - e)
                    && StageViewTestAccess::insideBody (v, lo, hi, d, 0.5f * (lo + hi));
            if (lo > -1.0f) edgesOk = edgesOk && ! StageViewTestAccess::insideBody (v, lo, hi, d, lo - e);
            if (hi < 1.0f)  edgesOk = edgesOk && ! StageViewTestAccess::insideBody (v, lo, hi, d, hi + e);
        }
        check (edgesOk, "Vogelperspektive: Stereo-Oval endet genau an den gemessenen Kanten (+-0,6 %)", 1);
    }
}
