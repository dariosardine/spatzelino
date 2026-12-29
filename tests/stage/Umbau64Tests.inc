// Rebuild of 29.12.2026: 64 bit, all sample rates, sound version, connections, fixed old points
static void umbauTests()
{
    using P = SpatzelinoStageProcessor;
    auto& h = Shm::region();
    auto dB = [] (double x) { return x > 0 ? 20.0 * std::log10 (x) : -999.0; };
    // ---- both host formats: neutral = bit for bit ----------------------------------------------
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0, 352800.0, 384000.0, 705600.0, 768000.0 })
    {
        P a, b; a.setProcessingPrecision (juce::AudioProcessor::doublePrecision);
        a.prepareToPlay (sr, 512); b.prepareToPlay (sr, 512);
        juce::AudioBuffer<double> d (2, 512), dRef (2, 512); juce::AudioBuffer<float> f (2, 512), fRef (2, 512);
        juce::MidiBuffer midi; juce::Random rng (5); bool gleich = true;
        for (int k = 0; k < 40; ++k)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { d.setSample (c, i, rng.nextDouble() * 2.3 - 1.15); f.setSample (c, i, rng.nextFloat() * 2.3f - 1.15f); }
            dRef.makeCopyOf (d); fRef.makeCopyOf (f);
            a.processBlock (d, midi); b.processBlock (f, midi);
            for (int c = 0; c < 2; ++c)
                gleich = gleich && std::memcmp (d.getReadPointer (c), dRef.getReadPointer (c), 512 * sizeof (double)) == 0
                                && std::memcmp (f.getReadPointer (c), fRef.getReadPointer (c), 512 * sizeof (float)) == 0;
        }
        check (gleich, "Neutral bit-perfekt in 32 und 64 Bit @ " + juce::String (sr / 1000.0, 1) + " kHz", gleich);
    }
    check (P().supportsDoublePrecisionProcessing(), "Meldet Cubase 64-Bit-Verarbeitung", 1);
    // ---- purity of the active path: a sine stays a sine --------------------------------------
    for (double sr : { 48000.0, 192000.0, 768000.0 })
    {
        P p; p.setProcessingPrecision (juce::AudioProcessor::doublePrecision); p.prepareToPlay (sr, 512);
        setP (p, "pan", 30); setP (p, "distance", 60); setP (p, "height", 25); setP (p, "direction", 80); setP (p, "transientOn", 0);
        const double w = juce::MathConstants<double>::twoPi * 997.0 / sr; juce::int64 t = 0; juce::MidiBuffer midi; juce::AudioBuffer<double> b (2, 512);
        const int bloecke = (int) (2.0 * sr / 512), messe = (int) (0.25 * sr / 512); std::vector<double> x;
        for (int k = 0; k < bloecke; ++k)
        {
            for (int i = 0; i < 512; ++i, ++t) { const double v = 0.5 * std::sin (w * (double) t); b.setSample (0, i, v); b.setSample (1, i, v); }
            p.processBlock (b, midi);
            if (k >= bloecke - messe) for (int i = 0; i < 512; ++i) x.push_back (b.getSample (0, i));
        }
        // least squares fit of sine + cosine, the rest is distortion and noise
        double ss = 0, cc = 0, sc = 0, xs = 0, xc = 0, e = 0, r = 0; const auto t0 = t - (juce::int64) x.size();
        for (size_t i = 0; i < x.size(); ++i) { const double s = std::sin (w * (double) (t0 + (juce::int64) i)), c = std::cos (w * (double) (t0 + (juce::int64) i)); ss += s * s; cc += c * c; sc += s * c; xs += x[i] * s; xc += x[i] * c; }
        const double det = ss * cc - sc * sc, A = (xs * cc - xc * sc) / det, B = (xc * ss - xs * sc) / det;
        for (size_t i = 0; i < x.size(); ++i) { const double y = A * std::sin (w * (double) (t0 + (juce::int64) i)) + B * std::cos (w * (double) (t0 + (juce::int64) i)); e += y * y; r += (x[i] - y) * (x[i] - y); }
        const double thd = 10.0 * std::log10 (r / e);
        check (thd < -200.0, "Verzerrung + Rauschen des ganzen Wegs (Pan, Entfernung, Hoehe, Raum) @ " + juce::String (sr / 1000.0, 0) + " kHz (dB)", thd);
    }
    // ---- the same sound at every sample rate (level of a 1 kHz and an 8 kHz tone) --------------
    for (double hz : { 1000.0, 8000.0 })
    {
        double ref = 0, weit = 0;
        for (double sr : { 48000.0, 96000.0, 192000.0, 768000.0 })
        {
            P p; p.prepareToPlay (sr, 512); setP (p, "distance", 70); setP (p, "height", 30); setP (p, "erOn", 0); setP (p, "transientOn", 0);
            juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; double e = 0; juce::int64 t = 0; const int bl = (int) (0.8 * sr / 512);
            for (int k = 0; k < bl; ++k) { for (int i = 0; i < 512; ++i, ++t) { const float v = (float) (0.5 * std::sin (juce::MathConstants<double>::twoPi * hz * (double) t / sr)); b.setSample (0, i, v); b.setSample (1, i, v); } p.processBlock (b, midi); if (k > bl / 2) for (int i = 0; i < 512; ++i) e += b.getSample (0, i) * b.getSample (0, i); }
            const double l = 10.0 * std::log10 (e / ((bl - 1 - bl / 2) * 512)); if (sr < 50000.0) ref = l; weit = juce::jmax (weit, std::abs (l - ref));
        }
        check (weit < 0.25, "Gleicher Klang von 48 bis 768 kHz bei " + juce::String (hz, 0) + " Hz (groesste Abweichung dB)", weit);
    }
    // ---- built-in reverb: silent before the first response, same loudness at every rate ----------
    {
        double laut[2][2] {}; int z = 0;
        for (double sr : { 48000.0, 96000.0 })
        {
            for (int neu : { 0, 1 })
            {
                P r; setP (r, "mode", 1); setP (r, "reverbEngine", 1); setP (r, "reverbSound", (float) neu); r.prepareToPlay (sr, 512);
                juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; juce::Random rng (8);
                fillNoise (b, rng, 0.3f); r.processBlock (b, midi);
                if (z == 0 && neu == 0) check (b.getMagnitude (0, 512) == 0.0f, "Hall: still, solange noch keine Impulsantwort da ist", b.getMagnitude (0, 512));
                for (int k = 0; k < 60; ++k) { pump (50); for (int i = 0; i < 6; ++i) { b.clear(); r.processBlock (b, midi); } }
                double e = 0; const int bl = (int) (3.0 * sr / 512);
                // pink-ish test noise with the same spectrum at both rates: 48 kHz noise, held at 96 kHz
                float vl = 0, vr = 0; int zaehler = 0; const int halte = juce::roundToInt (sr / 48000.0);
                for (int k = 0; k < bl; ++k)
                {
                    for (int i = 0; i < 512; ++i) { if (zaehler++ % halte == 0) { vl += 0.1f * (rng.nextFloat() - 0.5f - vl); vr += 0.1f * (rng.nextFloat() - 0.5f - vr); } b.setSample (0, i, vl); b.setSample (1, i, vr); }
                    r.processBlock (b, midi); if (k > bl / 2) for (int i = 0; i < 512; ++i) e += b.getSample (0, i) * b.getSample (0, i);
                }
                laut[z][neu] = 10.0 * std::log10 (juce::jmax (1e-30, e / (bl / 2 * 512)));
                check (r.irActive_() && laut[z][neu] > -80.0, juce::String ("Hall ") + (neu ? "natuerlich" : "klassisch") + " klingt @ " + juce::String (sr / 1000, 0) + " kHz (dB)", laut[z][neu]);
            }
            ++z;
        }
        check (std::abs (laut[1][1] - laut[0][1]) < 1.0, "Hall natuerlich: gleich laut bei 48 und 96 kHz (Unterschied dB)", laut[1][1] - laut[0][1]);
        check (std::abs (laut[0][1] - laut[0][0]) < 3.0, "Hall natuerlich gegen klassisch: aehnlich laut (Unterschied dB)", laut[0][1] - laut[0][0]);
    }
    // ---- sound version -------------------------------------------------------------------------
    {
        P neu; check (neu.getKlangversion() == 2 && param (neu, "reverbSound") > 0.5f, "Neue Instanz: neueste Klangversion", neu.getKlangversion());
        juce::MemoryBlock m; neu.getStateInformation (m);
        P zwei; zwei.setStateInformation (m.getData(), (int) m.getSize());
        check (zwei.getKlangversion() == 2 && param (zwei, "reverbSound") > 0.5f, "Neues Projekt laden: Klangversion bleibt", zwei.getKlangversion());
        auto x = juce::AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize());
        x->removeAttribute ("klangversion");
        for (auto* c = x->getFirstChildElement(); c != nullptr;) { auto* n = c->getNextElement(); const auto id = c->getStringAttribute ("id"); if (id == "reverbSound" || id == "msDecode") x->removeChildElement (c, true); c = n; }
        juce::MemoryBlock alt; juce::AudioProcessor::copyXmlToBinary (*x, alt);
        P drei; drei.setStateInformation (alt.getData(), (int) alt.getSize());
        check (drei.getKlangversion() == 1 && param (drei, "reverbSound") < 0.5f && param (drei, "msDecode") < 0.5f, "Projekt der alten Version: klassischer Klang bleibt", drei.getKlangversion());
        juce::MemoryBlock m2; drei.getStateInformation (m2); P vier; vier.setStateInformation (m2.getData(), (int) m2.getSize());
        check (vier.getKlangversion() == 1, "Altes Projekt neu gespeichert: bleibt bei der alten Klangversion", vier.getKlangversion());
        vier.setKlangversion (2); check (vier.getKlangversion() == 2 && param (vier, "reverbSound") > 0.5f, "Klangversion auf Klick erneuert", vier.getKlangversion());
    }
    // ---- two exports are identical, any block size -------------------------------------------------
    {
        auto exportiere = [] (int bs) { P p; p.prepareToPlay (48000, bs); setP (p, "pan", 40); setP (p, "distance", 50); setP (p, "lfoOn", 1); setP (p, "lfoPanDepth", 50); setP (p, "lfoSeed", 3); FakeHead kopf; kopf.withBeats = true; p.setPlayHead (&kopf);
            juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer midi; juce::Random rng (12); std::vector<float> aus;
            for (int k = 0; k < 96000 / bs; ++k) { kopf.time = k * bs; fillNoise (b, rng, 0.4f); p.processBlock (b, midi); aus.insert (aus.end(), b.getReadPointer (0), b.getReadPointer (0) + bs); } p.setPlayHead (nullptr); return aus; };
        const auto a = exportiere (512), b = exportiere (512);
        check (a == b, "Zweimal exportiert: Bit fuer Bit gleich", a == b);
    }
    // ---- M/S recording -----------------------------------------------------------------------------
    {
        P p; p.setProcessingPrecision (juce::AudioProcessor::doublePrecision); p.prepareToPlay (48000, 512); setP (p, "msDecode", 1);
        juce::AudioBuffer<double> b (2, 512); juce::MidiBuffer midi; juce::Random rng (6); double fehler = 0;
        for (int k = 0; k < 30; ++k) { std::vector<double> l (512), r (512); for (int i = 0; i < 512; ++i) { l[(size_t) i] = rng.nextDouble() - 0.5; r[(size_t) i] = rng.nextDouble() - 0.5; b.setSample (0, i, 0.5 * (l[(size_t) i] + r[(size_t) i])); b.setSample (1, i, 0.5 * (l[(size_t) i] - r[(size_t) i])); } p.processBlock (b, midi); if (k > 20) for (int i = 0; i < 512; ++i) fehler = juce::jmax (fehler, std::abs (b.getSample (0, i) - l[(size_t) i]), std::abs (b.getSample (1, i) - r[(size_t) i])); }
        check (fehler < 1e-14, "M/S-Dekoder: links und rechts exakt zurueck (dB)", dB (fehler));
    }
    // ---- fixed old points -----------------------------------------------------------------------------
    {   // LFO fade-in survives a cycle
        P p; p.prepareToPlay (48000, 512); FakeHead kopf; kopf.withBeats = true; p.setPlayHead (&kopf); setP (p, "lfoOn", 1); setP (p, "lfoPanDepth", 100); setP (p, "lfoFade", 1); setP (p, "lfoRate", 3);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi; double vorher = 0, nachher = 0; const juce::int64 loop = 96000 * 2;
        for (juce::int64 t = 0; t < 3 * loop; t += 512) { kopf.time = t % loop; b.clear(); b.setSample (0, 0, 0.1f); p.processBlock (b, midi); const double v = std::abs (p.effectivePan.load()); if (t > loop - 96000 && t < loop) vorher = juce::jmax (vorher, v); if (t > loop && t < loop + 48000) nachher = juce::jmax (nachher, v); }
        p.setPlayHead (nullptr);
        check (vorher > 0.9 && nachher > 0.9, "LFO-Einblendung: ein Zyklus blendet nicht neu ein", nachher);
    }
    {   // scenes turn the short way
        P p; p.prepareToPlay (48000, 512); setP (p, "direction", 170); pump (60); SharedStage::get().saveScene (3, Shm::scenePositionShape); setP (p, "direction", -170); pump (60);
        h.sceneMorphMs.store (400); h.sceneMorphBars.store (0); SharedStage::get().recallScene (3); float kleinster = 180;
        for (int k = 0; k < 30; ++k) { pump (20); kleinster = juce::jmin (kleinster, std::abs (param (p, "direction"))); }
        check (kleinster > 165.0f && std::abs (param (p, "direction") - 170.0f) < 1.1f, "Szene: Ausrichtung dreht auf dem kurzen Weg", kleinster);
    }
    {   // throw with Cubase sends
        P hall, t; setP (hall, "mode", 1); hall.prepareToPlay (48000, 512); t.prepareToPlay (48000, 512); setP (t, "reverbRouting", 1);
        for (int k = 0; k < 10; ++k) { blocks ({ &hall, &t }, 1); pump (20); }
        const int bus = (int) param (hall, "bus"); auto& s = h.slots[t.getSlotIndex()]; const float ohne = s.busGain[bus].load(); setP (t, "throwOn", 1); blocks ({ &t }, 1); const float mit = s.busGain[bus].load(); setP (t, "throwOn", 0); blocks ({ &t }, 1);
        check (ohne == 0.0f && mit > 0.5f && s.busGain[bus].load() == 0.0f, "Throw wirkt auch bei Cubase-Sends", mit);
    }
    {   // group values of a closed project do not win over the loaded one
        juce::MemoryBlock m; { P a; a.prepareToPlay (48000, 512); a.setGroup (7); pump (80); Shm::writeGroupName (7, "Chor"); h.group[7].levelDb.store (-5.0f); h.group[7].sendDb.store (2.0f); pump (80); a.getStateInformation (m); }
        h.group[7].levelDb.store (3.0f); h.group[7].sendDb.store (-9.0f); Shm::writeGroupName (7, "Altes Projekt"); h.group[7].mute.store (1);
        P b, c; b.prepareToPlay (48000, 512); c.prepareToPlay (48000, 512); b.setStateInformation (m.getData(), (int) m.getSize()); c.setStateInformation (m.getData(), (int) m.getSize()); pump (120);
        check (h.group[7].levelDb.load() == -5.0f && h.group[7].sendDb.load() == 2.0f && Shm::groupName (7) == "Chor" && h.group[7].mute.load() == 0, "Projekt laden: Gruppenpegel, Gruppen-Hall und Name aus DIESEM Projekt", h.group[7].levelDb.load());
        b.setGroup (0); c.setGroup (0); pump (80); h.group[7].levelDb.store (0); h.group[7].sendDb.store (0); Shm::writeGroupName (7, {});
    }
    {   // dragging while morph is on
        P p; p.prepareToPlay (48000, 512); setP (p, "pan", -40); p.setMorphPoint (false); setP (p, "pan", 40); p.setMorphPoint (true); setP (p, "morphOn", 1); setP (p, "morph", 50);
        const bool ok = p.verschiebeMorph ("pan", 20.0f); blocks ({ &p }, 2, 0.1f); check (ok && std::abs (p.effectivePan.load() - 0.2f) < 0.01f, "Morph an: ziehen bewegt die Spur", p.effectivePan.load());
        setP (p, "morph", 0); p.verschiebeMorph ("pan", -70.0f); float a[P::morphValues], b[P::morphValues]; p.getMorphPoint (false, a); p.getMorphPoint (true, b);
        check (std::abs (a[0] + 70.0f) < 0.01f && std::abs (b[0] - 60.0f) < 0.01f, "Morph bei 0 %: nur Punkt A bewegt sich", a[0]);
    }
    {   // a silent track sleeps and wakes without a difference
        P a, b; for (auto* p : { &a, &b }) { p->prepareToPlay (48000, 512); setP (*p, "distance", 50); setP (*p, "pan", 20); setP (*p, "erOn", 1); }
        juce::AudioBuffer<float> x (2, 512), y (2, 512); juce::MidiBuffer midi; juce::Random rng (3); for (int k = 0; k < 40; ++k) { fillNoise (x, rng, 0.3f); a.processBlock (x, midi); }
        double wach = 0, schlaf = 0; for (int k = 0; k < 400; ++k) { x.clear(); const auto t0 = juce::Time::getHighResolutionTicks(); a.processBlock (x, midi); (k < 60 ? wach : schlaf) += juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0); }
        check (a.schlaeftJetzt.load() && x.getMagnitude (0, 512) == 0.0f, "Stille Spur schlaeft", a.schlaeftJetzt.load());
        check (schlaf / 340 < 0.6 * wach / 60, "Stille Spur: Rechenlast schlafend / wach", (schlaf / 340) / (wach / 60));
        juce::Random r1 (9), r2 (9); double fehler = 0; for (int k = 0; k < 30; ++k) { fillNoise (y, r2, 0.0f); b.processBlock (y, midi); }
        for (int k = 0; k < 60; ++k) { fillNoise (x, r1, 0.3f); fillNoise (y, r2, 0.3f); y.makeCopyOf (x); a.processBlock (x, midi); b.processBlock (y, midi); if (k > 40) for (int i = 0; i < 512; ++i) fehler = juce::jmax (fehler, (double) std::abs (x.getSample (0, i) - y.getSample (0, i))); }
        check (! a.schlaeftJetzt.load() && fehler < 0.02, "Aufgewacht: gleicher Klang wie eine frische Spur (max. Abweichung)", fehler);
    }
    // ---- connections ----------------------------------------------------------------------------------
    {
        const auto bal = StageVerbund::ordner().getChildFile ("Balance.xml"), kar = StageVerbund::ordner().getChildFile ("Songkarte.xml");
        juce::MemoryBlock s1, s2; const bool hatte1 = bal.loadFileAsData (s1), hatte2 = kar.loadFileAsData (s2);
        bal.getParentDirectory().createDirectory();
        bal.replaceWithText ("<Balance fassung=\"1\" projektId=\"x\"><Spur name=\"Verbund Bass\" rolle=\"Bass\" lufs=\"-20.10\" wegInDenMix=\"-3.00\" vorschlag=\"1.5\"/><Spur name=\"Verbund Gesang\" rolle=\"Gesang\" lufs=\"-18.00\" vorschlag=\"-2.0\"/><Spur name=\"Doppelt\" rolle=\"Gitarre\" lufs=\"-22\" vorschlag=\"3\"/><Spur name=\"Doppelt\" rolle=\"Gitarre\" lufs=\"-23\" vorschlag=\"2\"/></Balance>");
        kar.replaceWithText ("<Songkarte fassung=\"1\" tonart=\"A-Moll\" bpm=\"128.000\"/>");
        P bass, ges, dop; for (auto [p, n] : { std::pair { &bass, "Verbund Bass" }, std::pair { &ges, "Verbund Gesang" }, std::pair { &dop, "Doppelt" } }) { p->prepareToPlay (48000, 512); p->updateTrackProperties ({ juce::String (n), {} }); }
        setP (bass, "level", -4); StageVerbund::tick(); pump (450); StageVerbund::Vorschlag v;
        check (StageVerbund::lage (bass, v) == StageVerbund::Lage::offen && v.vorschlag == 1.5, "Balance aus Messen: Vorschlag fuer die Spur gefunden", v.vorschlag);
        check (StageVerbund::lage (dop, v) == StageVerbund::Lage::keine, "Balance: doppelter Spurname bekommt keinen Vorschlag", 0);
        check (param (bass, "level") == -4.0f, "Balance: ohne Klick bewegt sich nichts", param (bass, "level"));
        const int n = StageVerbund::uebernimmAlle(); const float b1 = param (bass, "level"), g1 = param (ges, "level");
        check (n == 2 && std::abs (b1 + 2.5f) < 0.06f && std::abs (g1 + 2.0f) < 0.06f, "Balance: alle offenen Vorschlaege uebernommen", b1);
        check (StageVerbund::uebernimmAlle() == 0 && StageVerbund::lage (bass, v) == StageVerbund::Lage::uebernommen, "Balance: nicht zweimal", param (bass, "level"));
        SharedStage::get().undo(); check (std::abs (param (bass, "level") + 4.0f) < 0.06f && std::abs (param (ges, "level")) < 0.06f && StageVerbund::lage (bass, v) == StageVerbund::Lage::offen, "Balance: in einem Schritt rueckgaengig", param (bass, "level"));
        check (StageVerbund::karte().text().contains ("A-Moll") && StageVerbund::karte().text().contains ("128"), "Songkarte gelesen: " + StageVerbund::karte().text(), StageVerbund::karte().bpm);
        StageVerbund::schreibeBuehne(); const auto x = juce::parseXML (StageVerbund::ordner().getChildFile ("Buehne.xml")); bool da = false; if (x != nullptr) for (auto* c : x->getChildIterator()) da = da || (c->getStringAttribute ("name") == "Verbund Bass" && c->getStringAttribute ("instrument").isNotEmpty());
        check (da, "Buehne.xml fuer die anderen Plugins: Position und Instrument", da);
        bool imVerzeichnis = false; for (auto& q : Verzeichnis::kopf().plaetze) imVerzeichnis = imVerzeichnis || (q.besitzer.load() == bass.getInstanceId() && q.art.load() == Verzeichnis::artStage);
        check (imVerzeichnis, "Im gemeinsamen Verzeichnis angemeldet", imVerzeichnis);
        if (hatte1) bal.replaceWithData (s1.getData(), s1.getSize()); else bal.deleteFile();
        if (hatte2) kar.replaceWithData (s2.getData(), s2.getSize()); else kar.deleteFile();
        StageVerbund::tick();
    }
    // ---- spot microphone in the main pair ------------------------------------------------------------
    for (double soll : { -60.0, 0.0, 35.0 })
    {
        juce::Random rng (21); const int n = 48000 * 6; std::vector<float> s ((size_t) n), l ((size_t) n), r ((size_t) n); float v = 0;
        for (auto& x : s) { v += 0.3f * (rng.nextFloat() - 0.5f - v); x = v * (float) std::exp (-(double) ((&x - s.data()) % 12000) / 4000.0); }
        const double w = (soll / 100.0 + 1.0) * juce::MathConstants<double>::pi / 4.0; const int weg = 480;
        for (int i = 0; i < n; ++i) { const float q = i >= weg ? s[(size_t) (i - weg)] : 0.0f, k = (rng.nextFloat() - 0.5f) * 0.05f, k2 = (rng.nextFloat() - 0.5f) * 0.05f; l[(size_t) i] = (float) std::cos (w) * q + k; r[(size_t) i] = (float) std::sin (w) * q + k2; }
        const auto e = StageVerbund::findeStuetze (s, l, r, 48000);
        check (e.gut && std::abs (e.pan - soll) < 4.0 && std::abs (e.abstandMs - 10.0) < 0.1, "Stuetze im Hauptmikrofon gefunden, Soll " + juce::String (soll, 0) + " %", e.pan);
    }
    {
        juce::Random rng (22); std::vector<float> a (48000 * 4), b (48000 * 4), c (48000 * 4); for (auto* q : { &a, &b, &c }) for (auto& x : *q) x = rng.nextFloat() - 0.5f;
        const auto e = StageVerbund::findeStuetze (a, b, c, 48000); check (! e.gut, "Stuetze: fremdes Signal wird nicht erfunden (Sicherheit)", e.sicher);
    }
}
