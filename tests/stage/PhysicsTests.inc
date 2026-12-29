// Physics, precision and robustness checks (Phase 9). Included by DspTests.cpp.

// level in dB of a sine at f after processing (steady state, channel ch)
static double sineGainDb (SpatzelinoStageProcessor& p, double sr, double f, int ch, bool monoIn = true, int blocks = 40, int bs = 512)
{
    juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer midi;
    double eIn = 0, eOut = 0; double ph = 0; const double dph = juce::MathConstants<double>::twoPi * f / sr;
    for (int k = 0; k < blocks; ++k)
    {
        for (int i = 0; i < bs; ++i) { const float v = 0.25f * (float) std::sin (ph); ph += dph; b.setSample (0, i, v); b.setSample (1, i, monoIn ? v : 0.0f); }
        const double e0 = energy (b, 0);
        p.processBlock (b, midi);
        if (k >= blocks / 2) { eIn += e0; eOut += energy (b, ch); }
    }
    return 10.0 * std::log10 (juce::jmax (1.0e-30, eOut) / juce::jmax (1.0e-30, eIn));
}

static void physicsTests()
{
    // 1. ISO 9613-1 air absorption (20 degC, 50 % RH): published table values
    {
        const double a1k = Dsp::isoAirDbPerMetre (1000.0) * 1000.0, a4k = Dsp::isoAirDbPerMetre (4000.0) * 1000.0, a8k = Dsp::isoAirDbPerMetre (8000.0) * 1000.0;
        check (std::abs (a1k - 4.66) < 0.1 && std::abs (a4k - 29.7) < 0.5 && std::abs (a8k - 105.0) < 2.0, "Luft ISO 9613-1: 1 kHz 4,7 / 4 kHz 29,7 / 8 kHz 105 dB/km (8k)", a8k);
        double worst = 0.0;
        for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0, 384000.0 })
            for (double f : { 2000.0, 4000.0, 8000.0, 12000.0, 16000.0 })
            {
                const auto c = Dsp::airAbsorption (fs, 15.0);
                worst = juce::jmax (worst, std::abs (-Dsp::magnitudeDb (c, fs, f) - Dsp::isoAirDbPerMetre (f) * 15.0));
            }
        check (worst < 0.6, "Luftfilter 15 m: Abweichung zu ISO 2-16 kHz bei 44,1-384 kHz (dB)", worst);
        const auto c0 = Dsp::airAbsorption (48000.0, 0.0);
        check (Dsp::isIdentity (c0), "Luftfilter 0 m = exakt neutral", 1);
    }

    // 2. Eyring reverb times of the presets (measured-like values)
    {
        const auto hall = RoomModel::reverbTime (RoomModel::preset (2));
        check (hall.mid > 1.7f && hall.mid < 2.4f, "Saal (Konzertsaal mit Publikum): RT60 1 kHz 1,7-2,4 s", hall.mid);
        check (hall.low / hall.mid > 1.05f && hall.low / hall.mid < 1.45f, "Saal: Bassverhaeltnis 1,05-1,45", hall.low / hall.mid);
        const auto church = RoomModel::reverbTime (RoomModel::preset (3));
        check (church.mid > 5.0f && church.mid < 8.5f, "Kirche (Stein, Baenke): RT60 1 kHz 5-8,5 s", church.mid);
        const auto studio = RoomModel::reverbTime (RoomModel::preset (0));
        check (studio.mid < 0.35f, "Studio: RT60 1 kHz < 0,35 s", studio.mid);
        // Eyring <= Sabine, the difference grows with the absorption
        RoomModel::Room dead { 6.0f, 5.0f, 3.0f, RoomModel::curtain };
        const float V = 90.0f, S = 126.0f;
        const float sabine = 0.161f * V / (S * 0.45f + RoomModel::airFourM (1) * V);
        check (RoomModel::reverbTime (dead).mid < 0.85f * sabine, "Eyring: gedaempfter Raum kuerzer als Sabine (Verhaeltnis)", RoomModel::reverbTime (dead).mid / sabine);
    }

    // 3. reflections: fixed identity, continuous when the source moves, physical pan mapping
    {
        const auto room = RoomModel::preset (1);
        const auto a = RoomModel::reflections (room, 0.10f, 6.00f, 0, 0), b = RoomModel::reflections (room, 0.10f, 6.01f, 0, 0);
        double maxJump = 0;
        bool sameOrder = a.count == b.count && a.count == RoomModel::maxReflections;
        for (int i = 0; i < a.count; ++i)
        {
            maxJump = juce::jmax (maxJump, (double) std::abs (a.refl[(size_t) i].delayMs - b.refl[(size_t) i].delayMs));
            sameOrder = sameOrder && a.refl[(size_t) i].order == b.refl[(size_t) i].order;
        }
        check (sameOrder && maxJump < 0.06, "Reflexionen: feste Zuordnung, 1 cm Bewegung -> max. Verschiebung (ms)", maxJump);
        // centred source: the left side-wall image (nx = -1) comes from the left
        const auto c = RoomModel::reflections (room, 0.0f, 5.0f, 0, 0);
        int left = -1;   // index of (nx=-1, ny=0, nz=0) in the enumeration order
        {
            int t = 0;
            for (int nx = -3; nx <= 3; ++nx) for (int ny = -3; ny <= 3; ++ny) for (int nz = -3; nz <= 3; ++nz)
            {
                const int o = std::abs (nx) + std::abs (ny) + std::abs (nz);
                if (o == 0 || o > 3) continue;
                if (nx == -1 && ny == 0 && nz == 0) left = t;
                ++t;
            }
        }
        check (left >= 0 && c.refl[(size_t) left].pan < -0.5f, "Reflexion linke Seitenwand kommt von links (Pan)", left >= 0 ? c.refl[(size_t) left].pan : 0.0f);
        check (c.lowDbPerReflection > 0.0f && c.highDbPerReflection < 0.0f, "Wand 'Gemischt': Bass reflektiert staerker, Hoehen schwaecher (dB pro Treffer)", c.highDbPerReflection);
    }

    // 4. fractional delays: sinc for the direct sound is flat, Hermite is the honest fallback
    {
        juce::AudioBuffer<double> line (1, 2048); line.clear();
        auto* x = line.getWritePointer (0);
        const double fs = 44100.0;
        auto lossDb = [&] (double f, bool sinc)
        {
            for (int i = 0; i < 2048; ++i) x[i] = std::sin (juce::MathConstants<double>::twoPi * f / fs * i);
            double e = 0, eRef = 0;
            for (int w = 900; w < 1700; ++w)
            {
                double v;
                if (sinc) v = Dsp::readSinc (x, 2047, w, 100.5);
                else { const int i0 = w - 101; v = Dsp::hermite (x[i0 - 1], x[i0], x[i0 + 1], x[i0 + 2], 0.5f); }
                e += (double) v * v; eRef += (double) x[w] * x[w];
            }
            return 10.0 * std::log10 (e / eRef);
        };
        // frequencies with whole periods in the 800-sample window (16537.5 Hz = 3/8 fs)
        const double s16 = lossDb (16537.5, true), s1 = lossDb (1102.5, true), h16 = lossDb (16537.5, false);
        check (std::abs (s16) < 0.2 && std::abs (s1) < 0.01, "Sinc-Interpolation: 16 kHz bei 44,1 kHz, halbes Sample (dB)", s16);
        check (h16 < -4.0 && h16 > -6.0, "Hermite (nur Reflexionen): 16,5 kHz halbes Sample ~ -5 dB (ehrlicher Wert)", h16);
        check (Dsp::readSinc (x, 2047, 1000, 37.0) == x[963] && Dsp::hermite (0.3, 0.7, -0.2, 0.9, 0.0) == 0.7, "Ganze Samples: exakte Kopie", 1);
    }

    // 5. distance: air absorption is physical now (1 m -> 16 m: ~1.7 dB at 8 kHz, lows untouched)
    {
        auto make = [] (SpatzelinoStageProcessor& p, float dist)
        {
            p.prepareToPlay (48000, 512);
            for (auto* id : { "erOn", "proximityOn", "presenceOn", "transientOn", "narrowOn" }) setP (p, id, 0.0f);
            setP (p, "keepLoudness", 1.0f); setP (p, "profile", 2.0f); setP (p, "distance", dist);
        };
        SpatzelinoStageProcessor far, near;
        make (far, 100.0f); make (near, 0.0f);
        const double hf = sineGainDb (far, 48000.0, 8000.0, 0) - sineGainDb (near, 48000.0, 8000.0, 0);
        SpatzelinoStageProcessor far2; make (far2, 100.0f);
        const double lf = sineGainDb (far2, 48000.0, 200.0, 0);
        const double expected = Dsp::isoAirDbPerMetre (8000.0) * (RoomModel::metresAt (RoomModel::preset (1), 1.0f) - 1.0);
        check (std::abs (-hf - expected) < 0.3, "Entfernung 10,2 m (Club): 8 kHz um ISO-Wert leiser (dB)", hf);
        check (std::abs (lf) < 0.05, "Entfernung 10,2 m (Lautheit gehalten): 200 Hz unveraendert (dB)", lf);
    }

    // 6. directivity: turned away, the bass stays, mids/highs drop
    {
        auto make = [] (SpatzelinoStageProcessor& p)
        {
            p.prepareToPlay (48000, 512);
            for (auto* id : { "erOn", "airOn", "proximityOn", "presenceOn", "transientOn", "narrowOn" }) setP (p, id, 0.0f);
            setP (p, "direction", 180.0f); setP (p, "radiation", 3.0f);   // cardioid
        };
        SpatzelinoStageProcessor a, b; make (a); make (b);
        const double low = sineGainDb (a, 48000.0, 80.0, 0), high = sineGainDb (b, 48000.0, 4000.0, 0);
        check (std::abs (low) < 0.3, "Abstrahlung abgewandt: 80 Hz bleibt (Bass rundum) (dB)", low);
        check (high < -2.5, "Abstrahlung abgewandt: 4 kHz leiser (dB)", high);
    }

    // 7. pan law option
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (48000, 512);
        for (auto* id : { "erOn", "airOn", "proximityOn", "presenceOn", "transientOn", "narrowOn" }) setP (p, id, 0.0f);
        setP (p, "panLaw", 1.0f);
        const double g = sineGainDb (p, 48000.0, 1000.0, 0);
        check (std::abs (g + 3.01) < 0.05, "Pan-Gesetz -3 dB: Mitte -3 dB (dB)", g);
        SpatzelinoStageProcessor q; q.prepareToPlay (48000, 512);
        for (auto* id : { "erOn", "airOn", "proximityOn", "presenceOn", "transientOn", "narrowOn" }) setP (q, id, 0.0f);
        setP (q, "panLaw", 1.0f); setP (q, "pan", -100.0f);
        const double gh = sineGainDb (q, 48000.0, 1000.0, 0);
        check (std::abs (gh) < 0.05, "Pan-Gesetz -3 dB: ganz links 0 dB (dB)", gh);
    }

    // 8. Mono Bass is Linkwitz-Riley 4: the side 2 octaves below the frequency is gone
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (48000, 512);
        setP (p, "monoBassOn", 1.0f); setP (p, "monoBassFreq", 120.0f);
        for (auto* id : { "erOn", "airOn", "proximityOn", "presenceOn", "transientOn", "narrowOn" }) setP (p, id, 0.0f);
        // pure side signal (L = -R) at 30 Hz
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; double ph = 0, eIn = 0, eOut = 0;
        for (int k = 0; k < 120; ++k)
        {
            for (int i = 0; i < 512; ++i) { const float v = 0.25f * (float) std::sin (ph); ph += juce::MathConstants<double>::twoPi * 30.0 / 48000.0; b.setSample (0, i, v); b.setSample (1, i, -v); }
            const double e0 = energy (b, 0);
            p.processBlock (b, midi);
            if (k > 80) { eIn += e0; eOut += energy (b, 0); }
        }
        const double db = 10.0 * std::log10 (juce::jmax (1.0e-30, eOut) / eIn);
        check (db < -40.0, "Mono-Bass LR4: Seite 30 Hz bei 120 Hz entfernt (dB, 12 dB/Okt. waeren -24)", db);
    }

    // 9. block-size independence: one 8192 block = sixteen 512 blocks (bit-identical)
    {
        auto runWith = [] (int bs, std::vector<float>& out)
        {
            SpatzelinoStageProcessor p; p.prepareToPlay (48000, bs);
            setP (p, "pan", 30.0f); setP (p, "distance", 45.0f); setP (p, "height", 20.0f); setP (p, "direction", 60.0f);
            juce::Random rng (77); juce::MidiBuffer midi;
            juce::AudioBuffer<float> all (2, 8192 * 4);
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < all.getNumSamples(); ++i) all.setSample (ch, i, 0.2f * (rng.nextFloat() * 2.0f - 1.0f));
            for (int start = 0; start < all.getNumSamples(); start += bs)
            {
                juce::AudioBuffer<float> sub (all.getArrayOfWritePointers(), 2, start, bs);
                p.processBlock (sub, midi);
            }
            out.assign (all.getReadPointer (0), all.getReadPointer (0) + all.getNumSamples());
        };
        std::vector<float> a, b;
        runWith (512, a); runWith (8192, b);
        double maxDiff = 0; bool finite = true;
        for (size_t i = 0; i < a.size(); ++i) { maxDiff = juce::jmax (maxDiff, (double) std::abs (a[i] - b[i])); finite = finite && std::isfinite (b[i]); }
        check (finite && maxDiff == 0.0, "Host-Block 8192 = 16 x 512: bit-identisch (max. Abweichung)", maxDiff);
    }

    // 10. NaN / Inf at the input: silence instead of a dead plugin, then normal again
    {
        SpatzelinoStageProcessor p, ref;
        for (auto* q : { &p, &ref }) { q->prepareToPlay (48000, 512); setP (*q, "distance", 40.0f); }
        juce::AudioBuffer<float> b (2, 512), c (2, 512); juce::MidiBuffer midi; juce::Random rng (3);
        bool finite = true;
        double eP = 0, eR = 0;
        for (int k = 0; k < 60; ++k)
        {
            fillNoise (b, rng); c.makeCopyOf (b);
            if (k == 2) b.setSample (0, 17, std::numeric_limits<float>::quiet_NaN());
            p.processBlock (b, midi); ref.processBlock (c, midi);
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 512; ++i) finite = finite && std::isfinite (b.getSample (ch, i));
            if (k >= 40) { eP += energy (b, 0); eR += energy (c, 0); }
        }
        const double db = 10.0 * std::log10 (juce::jmax (1.0e-30, eP) / juce::jmax (1.0e-30, eR));
        check (finite && p.nanResets.load() >= 1 && std::abs (db) < 0.1, "NaN am Eingang: kurz still, danach wie ohne Fehler (dB Abweichung)", db);
    }

    // 11. host bypass and A/B keep the latency (Doppler 50 ms)
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (48000, 512);
        setP (p, "dopplerOn", 1.0f); p.prepareToPlay (48000, 512);
        const int lat = p.getLatencySamples();
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
        int peak = -1;
        for (int k = 0; k < 10; ++k)
        {
            b.clear(); if (k == 0) { b.setSample (0, 10, 1.0f); b.setSample (1, 10, 1.0f); }
            p.processBlockBypassed (b, midi);
            for (int i = 0; i < 512; ++i) if (b.getSample (0, i) == 1.0f) peak = k * 512 + i;
        }
        check (peak - 10 == lat, "Host-Bypass: trockenes Signal um die Latenz verzoegert (Samples)", peak - 10);
        SpatzelinoStageProcessor q; q.prepareToPlay (48000, 512);
        setP (q, "dopplerOn", 1.0f); setP (q, "compare", 1.0f); setP (q, "compareMatch", 0.0f); q.prepareToPlay (48000, 512);
        peak = -1;
        for (int k = 0; k < 10; ++k)
        {
            b.clear(); if (k == 0) { b.setSample (0, 10, 1.0f); b.setSample (1, 10, 1.0f); }
            q.processBlock (b, midi);
            for (int i = 0; i < 512; ++i) if (b.getSample (0, i) == 1.0f) peak = k * 512 + i;
        }
        check (peak - 10 == q.getLatencySamples(), "A/B Original mit Doppler: zeitgleich zum Effekt (Samples)", peak - 10);
    }

    // 12. Doppler: physical pitch while moving, no glide back after the movement stops
    {
        SpatzelinoStageProcessor p; p.prepareToPlay (48000, 512);
        setP (p, "dopplerOn", 1.0f); setP (p, "dopplerAmount", 50.0f); p.prepareToPlay (48000, 512);
        for (auto* id : { "erOn", "airOn", "proximityOn", "presenceOn", "transientOn", "narrowOn" }) setP (p, id, 0.0f);
        setP (p, "keepLoudness", 1.0f); setP (p, "profile", 2.0f);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; double ph = 0; float last = 0;
        int crossHold = 0, crossMove = 0; int holdSamples = 0, moveSamples = 0;
        for (int k = 0; k < 300; ++k)
        {
            // 0..2.1 s rest, 2.1..3.2 s move away, then rest again
            if (k >= 200 && k < 300) setP (p, "distance", juce::jmin (100.0f, (float) (k - 200) * 1.5f));
            for (int i = 0; i < 512; ++i) { b.setSample (0, i, 0.25f * (float) std::sin (ph)); b.setSample (1, i, b.getSample (0, i)); ph += juce::MathConstants<double>::twoPi * 1000.0 / 48000.0; }
            p.processBlock (b, midi);
            for (int i = 0; i < 512; ++i)
            {
                const float v = b.getSample (0, i);
                const bool cross = (last < 0.0f && v >= 0.0f);
                if (k >= 230 && k < 260) { crossMove += cross ? 1 : 0; ++moveSamples; }
                last = v;
            }
        }
        // after the movement: rest for 2 s
        for (int k = 0; k < 200; ++k)
        {
            for (int i = 0; i < 512; ++i) { b.setSample (0, i, 0.25f * (float) std::sin (ph)); b.setSample (1, i, b.getSample (0, i)); ph += juce::MathConstants<double>::twoPi * 1000.0 / 48000.0; }
            p.processBlock (b, midi);
            for (int i = 0; i < 512; ++i)
            {
                const float v = b.getSample (0, i);
                if (k >= 20) { crossHold += (last < 0.0f && v >= 0.0f) ? 1 : 0; ++holdSamples; }
                last = v;
            }
        }
        const double fMove = crossMove * 48000.0 / moveSamples, fHold = crossHold * 48000.0 / holdSamples;
        // moving away at 1.5 % distance per block: r = 2^(4 d) grows -> lower pitch while moving
        check (fMove < 999.0, "Doppler: entfernt sich -> tiefer (Hz)", fMove);
        check (std::abs (fHold - 1000.0) < 0.7, "Doppler: nach der Bewegung kein Zurueckgleiten (Hz, Drift < 1 Cent)", fHold);
    }

    // 13. time signature: a 1-bar path in 3/4 lasts 3 quarter notes
    {
        SpatzelinoStageProcessor p; FakeHead head; head.withBeats = true; head.sigNum = 3; head.sigDen = 4;
        p.setPlayHead (&head); p.prepareToPlay (48000, 512);
        p.setPath ({ { 0.0f, -1.0f, 0.0f }, { 1.0f, 1.0f, 0.0f } }, Motion::axesBird);
        setP (p, "pathOn", 1.0f); setP (p, "pathLength", 0.0f);
        pump (50);
        juce::AudioBuffer<float> b (2, 64); juce::MidiBuffer midi; b.clear();
        // 1.5 quarter notes = half of a 3/4 bar -> pan in the middle of the path
        head.time = (juce::int64) (1.5 * 60.0 / 120.0 * 48000.0);
        p.processBlock (b, midi);
        check (std::abs (p.effectivePan.load()) < 0.03f, "Taktart 3/4: Pfad '1 Takt' = 3 Viertel (Pan zur Halbzeit)", p.effectivePan.load());
    }

    // 14. keyword matching without substring collisions
    {
        auto icon = [] (const char* name)
        {
            SpatzelinoStageProcessor p;
            p.updateTrackProperties ({ juce::String::fromUTF8 (name), {} });
            return p.getIconCategory();
        };
        const std::pair<const char*, int> cases[] = { { "Bassoon 1", 7 }, { "Chorus Gtr", 2 }, { "Subgruppe Drums", 4 }, { "Akustikgitarre", 2 },
            { "Bassgitarre", 3 }, { "Kontrabass", 3 }, { "LeadVox", 1 }, { "Flügelhorn", 7 }, { "Organic Pad", 8 }, { "Alt Sax", 7 },
            { "Harp", 6 }, { "Arp Synth", 8 }, { "Floortom", 4 }, { "Altsax", 7 }, { "Tenorsax", 7 }, { "Subkick", 4 },
            { "Bassklarinette", 7 }, { "Waldhorn", 7 } };
        juce::String wrong;
        for (auto& c : cases)
            if (icon (c.first) != c.second) wrong << juce::String::fromUTF8 (c.first) << "=" << icon (c.first) << " ";
        if (wrong.isNotEmpty()) std::printf ("      falsch: %s\n", wrong.toRawUTF8());
        check (wrong.isEmpty(), "Symbole: Bassoon, Chorus, Subgruppe, Kontrabass, LeadVox, Fluegelhorn ... richtig", (float) wrong.length());
        const Keywords::Name n ("Gitarre L");
        check (Keywords::matches (n, "gitarre l") && ! Keywords::matches (Keywords::Name ("Gitarre Lead"), "gitarre l"), "Stichwort-Phrase 'gitarre l' nur als ganze Woerter", 1);
    }

    // 15. tail length reported to the host (render / freeze must not cut the reverb)
    {
        SpatzelinoStageProcessor t; t.prepareToPlay (48000, 512); pump (60);
        check (t.getTailLengthSeconds() >= 0.2 && t.getTailLengthSeconds() < 0.5, "Tail Spur: Reflexionen (s)", t.getTailLengthSeconds());
    }

    // 16. Return pre-delay: whole samples at rest -> the feed arrives unsmeared (one sample)
    {
        SpatzelinoStageProcessor room; setP (room, "mode", 1.0f); room.prepareToPlay (48000, 512);
        setP (room, "preDelayNear", 12.37f); setP (room, "preDelayFar", 12.37f);
        const auto ir = roomImpulseResponse (room, 40);
        double eMax = 0, eAll = 0;
        for (int i = 0; i < ir.getNumSamples(); ++i) { const double v = (double) ir.getSample (0, i) * ir.getSample (0, i); eMax = juce::jmax (eMax, v); eAll += v; }
        check (eAll > 0 && eMax / eAll > 0.999, "Return Pre-Delay 12,37 ms: Impuls bleibt ein Sample (keine Interpolation)", eMax / juce::jmax (1.0e-30, eAll));
    }

    // 17. Hall-Return with big host blocks and a late feed (Cubase ASIO-Guard): a clean sine
    //     must arrive clean (no repeated pieces = no buzz), playing and stopped
    for (int playing = 1; playing >= 0; --playing)
        for (int bs : { 512, 2048 })
        {
            SpatzelinoStageProcessor track, room; FakeHead head; head.playing = playing == 1;
            track.setPlayHead (&head); room.setPlayHead (&head);
            setP (room, "mode", 1.0f);
            track.prepareToPlay (48000, bs); room.prepareToPlay (48000, bs);
            setP (track, "erOn", 0.0f);
            setP (room, "preDelayNear", 0.0f); setP (room, "preDelayFar", 0.0f);
            pump (80);
            juce::AudioBuffer<float> tb (2, bs), rb (2, bs); juce::MidiBuffer midi;
            double ph = 0; float last = 0; double maxJump = 0, e = 0;
            for (int k = 0; k < 120; ++k)
            {
                for (int i = 0; i < bs; ++i) { const float v = 0.3f * (float) std::sin (ph); ph += juce::MathConstants<double>::twoPi * 220.0 / 48000.0; tb.setSample (0, i, v); tb.setSample (1, i, v); }
                rb.clear();
                room.processBlock (rb, midi);      // the Return first: the feed of this block is late
                track.processBlock (tb, midi);
                head.time += bs;
                if (k > 40)
                    for (int i = 0; i < bs; ++i)
                    {
                        const float v = rb.getSample (0, i);
                        maxJump = juce::jmax (maxJump, (double) std::abs (v - last));
                        last = v; e += (double) v * v;
                    }
                else last = rb.getSample (0, bs - 1);
            }
            // a clean 220 Hz sine moves at most 2 pi 220 / 48000 x amplitude per sample
            const double amp = std::sqrt (2.0 * e / ((120 - 41) * (double) bs));
            const double allowed = juce::MathConstants<double>::twoPi * 220.0 / 48000.0 * amp * 1.3 + 1.0e-6;
            check (e > 1.0 && maxJump < allowed, juce::String ("Hall-Return, Feed verspätet, Block ") + juce::String (bs) + (playing ? " laeuft" : " gestoppt") + ": sauberer Sinus (max. Sprung / erlaubt)",
                   maxJump / allowed);
        }

    // 18. like Cubase: varying block sizes, both processing orders, playing
    for (int order = 0; order < 2; ++order)
    {
        SpatzelinoStageProcessor track, room; FakeHead head; head.playing = true;
        track.setPlayHead (&head); room.setPlayHead (&head);
        setP (room, "mode", 1.0f);
        track.prepareToPlay (48000, 2048); room.prepareToPlay (48000, 2048);
        setP (track, "erOn", 0.0f);
        setP (room, "preDelayNear", 0.0f); setP (room, "preDelayFar", 0.0f);
        pump (80);
        juce::AudioBuffer<float> tb (2, 2048), rb (2, 2048); juce::MidiBuffer midi; juce::Random rng (5);
        double ph = 0; float last = 0; double maxJump = 0, e = 0; juce::int64 total = 0;
        for (int k = 0; k < 400; ++k)
        {
            const int bs = 1 + rng.nextInt (2048);
            tb.setSize (2, bs, false, false, true); rb.setSize (2, bs, false, false, true);
            for (int i = 0; i < bs; ++i) { const float v = 0.3f * (float) std::sin (ph); ph += juce::MathConstants<double>::twoPi * 220.0 / 48000.0; tb.setSample (0, i, v); tb.setSample (1, i, v); }
            rb.clear();
            if (order == 0) { room.processBlock (rb, midi); track.processBlock (tb, midi); }
            else            { track.processBlock (tb, midi); room.processBlock (rb, midi); }
            head.time += bs;
            for (int i = 0; i < bs; ++i)
            {
                const float v = rb.getSample (0, i);
                if (k > 100) { maxJump = juce::jmax (maxJump, (double) std::abs (v - last)); e += (double) v * v; ++total; }
                last = v;
            }
        }
        const double amp = std::sqrt (2.0 * e / juce::jmax ((juce::int64) 1, total));
        const double allowed = juce::MathConstants<double>::twoPi * 220.0 / 48000.0 * amp * 1.3 + 1.0e-6;
        check (e > 1.0 && maxJump < allowed, juce::String ("Hall-Return, wechselnde Blockgroessen, ") + (order == 0 ? "Return zuerst" : "Spur zuerst") + ": sauberer Sinus (Sprung / erlaubt)", maxJump / allowed);
    }

    // 19. ASIO-Guard: the FX channel runs 6000 samples AHEAD of a real-time (armed) track
    {
        SpatzelinoStageProcessor track, room; FakeHead th, rh; th.playing = rh.playing = true;
        track.setPlayHead (&th); room.setPlayHead (&rh);
        setP (room, "mode", 1.0f);
        track.prepareToPlay (48000, 256); room.prepareToPlay (48000, 256);
        setP (track, "erOn", 0.0f);
        setP (room, "preDelayNear", 0.0f); setP (room, "preDelayFar", 0.0f);
        pump (80);
        rh.time = 6000;
        juce::AudioBuffer<float> tb (2, 256), rb (2, 256); juce::MidiBuffer midi;
        double ph = 0; float last = 0; double maxJump = 0, e = 0; juce::int64 total = 0;
        for (int k = 0; k < 800; ++k)
        {
            for (int i = 0; i < 256; ++i) { const float v = 0.3f * (float) std::sin (ph); ph += juce::MathConstants<double>::twoPi * 220.0 / 48000.0; tb.setSample (0, i, v); tb.setSample (1, i, v); }
            rb.clear();
            room.processBlock (rb, midi); track.processBlock (tb, midi);
            th.time += 256; rh.time += 256;
            for (int i = 0; i < 256; ++i)
            {
                const float v = rb.getSample (0, i);
                if (k > 200) { maxJump = juce::jmax (maxJump, (double) std::abs (v - last)); e += (double) v * v; ++total; }
                last = v;
            }
        }
        const double amp = std::sqrt (2.0 * e / juce::jmax ((juce::int64) 1, total));
        const double allowed = juce::MathConstants<double>::twoPi * 220.0 / 48000.0 * amp * 1.3 + 1.0e-6;
        check (e > 1.0 && maxJump < allowed, "Hall-Return 6000 Samples vor der Spur (ASIO-Guard): sauberer Sinus (Sprung / erlaubt)", maxJump / allowed);
        check (room.groessteVerspaetung() > 0 && room.roomSyncState.load() == 3, "Hall-Return vor der Spur: Verspaetung wird gemessen (Samples)", room.groessteVerspaetung());
        {
            bool gemeldet = false;
            for (auto& i : SetupCheck::run (room, {})) gemeldet = gemeldet || i.title.contains (juce::CharPointer_UTF8 ("ms zu sp\xc3\xa4t"));
            check (gemeldet, "Pruefen: verspaeteter Hall wird gemeldet, mit Anleitung", gemeldet);
            // the track is calculated first (what a send in Cubase brings about): exact again
            th.time = rh.time = 400000;
            for (int k = 0; k < 40; ++k)
            {
                rb.clear(); track.processBlock (tb, midi); room.processBlock (rb, midi);
                th.time += 256; rh.time += 256;
            }
            check (room.groessteVerspaetung() == 0 && room.roomSyncState.load() == 1, "Hall-Return nach der Spur: sample-genau", room.groessteVerspaetung());
        }
    }

    // 20. the distance is measured in the real room: same percentage, other room -> other metres
    {
        using namespace RoomModel;
        const float studio = metresAt (preset (0), 1.0f), club = metresAt (preset (1), 1.0f), church = metresAt (preset (3), 1.0f);
        check (std::abs (studio - 3.2f) < 0.01f && std::abs (club - 10.2f) < 0.01f && std::abs (church - 18.2f) < 0.01f,
               "Entfernung 100 % = Raumtiefe - 1,8 m: Studio 3,2 / Club 10,2 / Kirche 18,2 m", church);
        check (metresAt (preset (2), 0.0f) == 1.0f && std::abs (distance01At (preset (2), metresAt (preset (2), 0.37f)) - 0.37f) < 1.0e-5f,
               "Entfernung 0 % = 1 m, Meter <-> Prozent umkehrbar", 1);
        // the level follows the room: a church source at 100 % is quieter than one in a studio
        SpatzelinoStageProcessor rs, rc, ts, tc;
        for (auto* r : { &rs, &rc }) { setP (*r, "mode", 1.0f); r->prepareToPlay (48000, 512); }
        setP (rs, "roomType", 0.0f); setP (rc, "roomType", 3.0f); setP (rc, "bus", 1.0f);
        for (auto* t : { &ts, &tc }) { t->prepareToPlay (48000, 512); setP (*t, "distance", 100.0f); setP (*t, "profile", 2.0f);
                                       for (auto* id : { "erOn", "airOn", "proximityOn", "presenceOn", "transientOn", "narrowOn" }) setP (*t, id, 0.0f); }
        setP (tc, "sendA", -60.0f); setP (tc, "sendB", 0.0f);
        pump (200);
        juce::AudioBuffer<float> b (2, 512), rb (2, 512); juce::MidiBuffer midi;
        for (int k = 0; k < 20; ++k) for (auto* r : { &rs, &rc }) { rb.clear(); r->processBlock (rb, midi); }
        pump (100);
        const double gS = sineGainDb (ts, 48000.0, 1000.0, 0), gC = sineGainDb (tc, 48000.0, 1000.0, 0);
        check (std::abs (gS + 20.0 * std::log10 (studio)) < 0.3 && std::abs (gC + 20.0 * std::log10 (church)) < 0.3,
               "Pegel folgt dem echten Raum: Studio 3,2 m / Kirche 18,2 m (dB Kirche)", gC);
    }
}
