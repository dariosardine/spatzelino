// Phase 3 and 4: presets, names, groups, all tracks. Included by LevelTests.cpp
static void name (LevelProzessor& p, const char* n, int nr, std::uint64_t kanal = 0) { if (p.platzNummer() < 0) return; auto& q = Verzeichnis::kopf().plaetze[p.platzNummer()]; q.kanalName.schreibe (n); q.kanalIndex.store (nr); q.kanalHash.store (kanal != 0 ? kanal : (std::uint64_t) nr + 5000); }

static void vorlagen()
{
    juce::StringArray ids; bool gut = true;
    for (auto& i : Vorlagen::instrumente()) { gut = gut && ! ids.contains (i.id); ids.add (i.id); }
    pruefe (gut && Vorlagen::instrumente().size() >= 60 && Vorlagen::genres().size() == 18, "Presets: " + juce::String ((int) Vorlagen::instrumente().size()) + " Instrumente mal 18 Genres, keine Kennung doppelt");
    bool ok = true; int n = 0;
    LevelProzessor p;
    for (auto& i : Vorlagen::instrumente()) for (auto& g : Vorlagen::genres()) for (auto& [id, w] : Vorlagen::werte (i, &g)) { auto* q = p.werte.getParameter (id); const auto r = q != nullptr ? q->getNormalisableRange() : juce::NormalisableRange<float>(); const bool o = q != nullptr && w >= (double) r.start - 1e-3 && w <= (double) r.end + 1e-3; if (! o && ok) std::cout << i.id << " " << id << " " << w << std::endl; ok = ok && o; ++n; }
    pruefe (ok, "Alle " + juce::String (n) + " Preset-Werte liegen im Bereich ihrer Regler");
    const std::pair<const char*, const char*> namen[] = { { "Lead Intim", "leadintim" }, { "Lead Klimax", "leadvocal" }, { "Main Vocal", "leadvocal" }, { "Harmony Vocal", "backing" }, { "Background Vocal", "backing" }, { "Vocal_chor", "chor" }, { "E-Bass", "ebass" }, { "Kick In", "kick" }, { "Snare Top", "snare" },
        { "Hi-Hat", "hihat" }, { "OH_Dyn", "overhead" }, { "OH L", "overhead" }, { "Amb_Ribbon", "raum" }, { "Floortom_1", "toms" }, { "Left_Acoustic_Guitar", "akgeschlagen" }, { "Lead_E-Guitar", "sologitarre" }, { "Chord_E-Guitar", "egclean" }, { "Klavier", "klavier" }, { "Orgel", "epiano" }, { "Synth-Pad", "pad" },
        { "Viola", "sologeige" }, { "Violine", "sologeige" }, { "chellos_1", "streicher" }, { "Horn", "blech" }, { "Schellenkranz", "shaker" }, { "Saxophon", "saxophon" }, { "Stereo Out", "summe" }, { "Audio 07", "" }, { "Bohne", "" }, { "Vocal Bus", "vocalbus" } };
    for (auto& [t, id] : namen) { auto* i = Vorlagen::erkenne (t); const juce::String e = i != nullptr ? i->id : ""; pruefe (e == id, "~Name " + juce::String (t) + " -> " + e + ", erwartet " + id); }
    std::cout << "  (30 Spurnamen geprueft)" << std::endl;

    lerne (p, sinus (-24)); setze (p, "ziel", -12); p.setzeSchloss ("ziel", true); p.ladeVorlage ("rap", "hiphop");
    pruefe (p.wert ("gain") == 0, "Preset laden aendert den Klang nicht");
    pruefe (std::abs (p.wert ("ziel") - -12) < 0.01 && std::abs (p.wert ("tempoHoch") - 15) < 0.1 && std::abs (p.wert ("spanne") - 2) < 0.05, "Preset fuellt Regler, abgeschlossene bleiben, Spanne nie unter 2 dB");
    pruefe (p.abweichend ("ziel") && ! p.abweichend ("spanne") && p.vorlagenName().endsWith ("(angepasst)"), "Abweichungen sind markiert");
    p.zurueck(); pruefe (! p.hatVorlage() && std::abs (p.wert ("spanne") - 6) < 0.05, "Preset-Wechsel rueckgaengig"); p.vor();
    juce::MemoryBlock m; p.getStateInformation (m); LevelProzessor q; q.setStateInformation (m.getData(), (int) m.getSize());
    pruefe (q.vorlagenName() == p.vorlagenName() && q.hatSchloss ("ziel"), "Preset und Schloesser werden gespeichert");
    {   auto w = p.jetzigeWerte(); const juce::String nm = "ZZ Test Pruefung"; const auto da = Vorlagen::ordner().getChildFile (nm + ".xml"); pruefe (Vorlagen::speichere (nm, w, "rap", ""), "Eigenes Preset speichern");
        Vorlagen::Werte w2; juce::String i, g; pruefe (Vorlagen::lade (da, w2, i, g) && w2 == w && i == "rap", "Eigenes Preset laden"); da.deleteFile(); }
    {   auto f = juce::File::createTempFile (".wav"); { juce::WavAudioFormat wf; std::unique_ptr<juce::AudioFormatWriter> wr (wf.createWriterFor (new juce::FileOutputStream (f), 48000, 1, 24, {}, 0)); juce::AudioBuffer<float> b (1, 48000 * 28); for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, (float) gesangTest (i / 48000.0, 0)); wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
        LevelProzessor r; juce::String t; const bool g = r.lerneReferenz (f, t); pruefe (g && std::abs (r.wert ("ziel") - lerne (q, gesangTest, 28).gemessen) < 1.2 && r.wert ("spanne") > 6, "Von Referenz gelernt: " + t); f.deleteFile(); }
}

static void preGain()
{
    LevelProzessor p; setze (p, "ride", 1); setze (p, "pregain", 1); setze (p, "spitzenAn", 0); setze (p, "ziel", -8);
    lerne (p, gesangTest, 28); p.wendeAn(); const double g = p.preGain(); const auto mit = [g] (double t, int c) { return inFaktor (g) * gesangTest (t, c); };
    pruefe (std::abs (g) > 7 && juce::exactlyEqual (p.wert ("gain"), 0.0), "Pre-Gain-Modus: Wert zum Eintragen " + juce::String (g, 2) + " dB");
    const auto x = spieleAb<double> (p, mit, 28); pruefe (p.passtNichtBei.load() < 0 && p.lage.load() == LevelProzessor::kurveWirkt, "Pre-Gain-Modus: Kurve passt nach dem Eintragen");
    p.lerneNeu(); spieleAb<double> (p, mit, 28); p.beendeLernen();
    pruefe (gleich (x, spieleAb<double> (p, mit, 28)) && p.passtNichtBei.load() < 0, "Pre-Gain-Modus: alte Kurve gilt weiter, bis neu Gelerntes angewendet ist");
    { juce::MemoryBlock m; p.getStateInformation (m); LevelProzessor q; q.setStateInformation (m.getData(), (int) m.getSize()); pruefe (gleich (x, spieleAb<double> (q, mit, 28)) && q.passtNichtBei.load() < 0, "Pre-Gain-Modus: ebenso nach dem Laden"); }
    p.wendeAn(); spieleAb<double> (p, mit, 28); pruefe (p.passtNichtBei.load() < 0 && std::abs (p.preGain()) < 0.02, "Pre-Gain-Modus: nach Neulernen nichts mehr einzutragen, " + juce::String (p.preGain(), 2));
    {   LevelProzessor r; lerne (r, gesangTest, 28); r.wendeAn(); const auto vor = spieleAb<double> (r, gesangTest, 28); r.lerneNeu(); juce::MemoryBlock m; r.getStateInformation (m); r.beendeLernen();
        pruefe (r.hatGelernt() && ! r.neuesNichtAngewendet() && gleich (vor, spieleAb<double> (r, gesangTest, 28)), "Lernen abgebrochen: alles wie vorher");
        LevelProzessor s; s.setStateInformation (m.getData(), (int) m.getSize()); pruefe (s.hatGelernt() && ! s.neuesNichtAngewendet() && gleich (vor, spieleAb<double> (s, gesangTest, 28)), "Mitten im Lernen gespeichert: nach dem Laden gilt das Angewendete"); }
    LevelProzessor q; setze (q, "pregain", 1); setze (q, "spitzenAn", 0); setze (q, "ziel", -8); lerne (q, gesangTest, 28); q.wendeAn(); const double soll = q.ergebnis().gemessen;
    Abspieler a; q.setPlayHead (&a); q.lerneNeu (true); spiele<double> (q, a, 48000, 5, mit, 512, nullptr, 9); q.beendeLernen(); pruefe (std::abs (q.ergebnis().gemessen - soll) < 0.05, "Pre-Gain-Modus: Abschnitt neu gelernt passt zum Rest, " + juce::String (q.ergebnis().gemessen - soll, 3));
}

static void verbund()
{
    LevelProzessor a, b, c; name (a, "OH L", 11); name (b, "OH R", 12); name (c, "Drum Bus", 13); c.ladeVorlage ("drumbus", "");
    const auto paare = Verbund::paare(); pruefe (paare.size() == 1 && paare[0].a == &a && paare[0].b == &b, "Paar am Namen erkannt");
    Verbund::koppele ({ &a, &b }, 1);
    const Klang ka = gesangTest, kb = [] (double t, int k) { return 0.6 * gesangTest (t, k); };
    for (auto* p : { &a, &b }) { setze (*p, "ride", 1); setze (*p, "spanne", 3); setze (*p, "spitzenAn", 0); }
    lerne (a, ka, 28); lerne (b, kb, 28);
    pruefe (Verbund::busWartet (c), "Bus wartet, bis die Einzelspuren angewendet sind");
    pruefe (Verbund::wendeAlleAn() == 2, "Alle anwenden");
    pruefe (juce::exactlyEqual (a.wert ("gain"), b.wert ("gain")) && std::abs (a.wert ("gain") - a.ergebnis().gain) < 0.02, "Paar: ein Gain, gemessen am lauteren Mikrofon: " + juce::String (a.wert ("gain"), 2));
    bool ok = a.fahrt()->ride.size() == b.fahrt()->ride.size() && ! a.fahrt()->ride.empty(); for (size_t i = 0; ok && i < a.fahrt()->ride.size(); ++i) ok = std::memcmp (&a.fahrt()->ride[i], &b.fahrt()->ride[i], sizeof (Knoten)) == 0;
    pruefe (ok, "Paar: Ride-Kurve ist auf beiden Spuren Bit fuer Bit gleich");
    const auto xa = spieleAb<double> (a, ka, 28), xb = spieleAb<double> (b, kb, 28); double d = 0; for (int i = 0; i < xa.getNumSamples(); ++i) d = std::max (d, std::abs (xa.getSample (0, i) * 0.6 - xb.getSample (0, i)));
    pruefe (d < 1e-12 && b.passtNichtBei.load() < 0, "Paar: Stereobild bleibt in jedem Sample, Abweichung " + juce::String (d, 16));
    juce::MemoryBlock m; b.getStateInformation (m); { LevelProzessor q; q.setStateInformation (m.getData(), (int) m.getSize()); pruefe (q.gruppe() == 1 && gleich (xb, spieleAb<double> (q, kb, 28)) && q.passtNichtBei.load() < 0 && ! q.neuesNichtAngewendet(), "Paar nach dem Laden Bit fuer Bit gleich"); }
    { bool fertig = true; for (auto& z : Verbund::uebersicht()) if (z.gruppe == 1) fertig = fertig && z.status == "angewendet"; pruefe (fertig, "Uebersicht: Gruppe gilt als angewendet"); }
    pruefe (! Verbund::busWartet (c), "Danach darf der Bus lernen");
    // switches
    juce::MemoryBlock v1, v2; a.getStateInformation (v1); Verbund::zentral().store (Verbund::ausAlles); const auto aus = spieleAb<double> (a, ka, 28); juce::AudioBuffer<double> ein (2, aus.getNumSamples()); for (int k = 0; k < 2; ++k) for (int i = 0; i < ein.getNumSamples(); ++i) ein.setSample (k, i, ka (i / 48000.0, k));
    pruefe (gleich (aus, ein), "Zentral alles aus: Ausgang gleich Eingang"); Verbund::zentral().store (0); a.getStateInformation (v2);
    pruefe (gleich (xa, spieleAb<double> (a, ka, 28)) && v1 == v2, "Zentral wieder an: Klang und Einstellungen exakt wie vorher");
    pruefe (Verbund::bericht().contains ("OH L"), "Bericht enthaelt die Spuren");
    // second instance at the end of the chain
    LevelProzessor e1, e2; name (e1, "Bass", 20, 777); name (e2, "Bass", 20, 777); e2.setzeRolle (LevelProzessor::balanceRolle); lerne (e1, sinus (-30), 5); e1.wendeAn();
    if (Verbund::vorgaenger (e2) != nullptr) { const bool an = e2.wendeAn(); pruefe (an && std::abs (e2.wert ("gain") + e1.wert ("gain")) < 0.011, "Balance behalten: zweite Instanz nimmt den Gain zurueck");
        e2.setzeRolle (LevelProzessor::abgleichRolle); const double g = e1.wert ("gain"); lerne (e2, sinus (-30 + g - 4.2), 5); e2.wendeAn(); pruefe (std::abs (e2.wert ("gain") - 4.2) < 0.03, "Ketten-Abgleich: gleich laut wie vor der Kette, " + juce::String (e2.wert ("gain"), 2)); }
    // song parts
    LevelProzessor s1, s2; name (s1, "Git", 30); name (s2, "Voc", 31); for (auto* p : { &a, &b, &e1, &e2 }) p->lerner.leere(); 
    lerne (s1, [] (double t, int k) { return (t < 20 ? 0.02 : t < 50 ? 0.06 : t < 80 ? 0.25 : 0.05) * rauschen (t, k); }, 100, 8000); lerne (s2, [] (double t, int k) { return (t < 20 ? 0.0 : t < 50 ? 0.05 : t < 80 ? 0.2 : 0.0) * rauschen (t, k); }, 100, 8000);
    const auto t = Verbund::songteile (s1); juce::String txt; for (auto& x : t) txt << x.ab << ":" << x.art << " "; pruefe (t.size() == 4 && std::abs (t[1].ab - 20) <= 1 && std::abs (t[2].ab - 50) <= 1 && std::abs (t[3].ab - 80) <= 1 && t[2].art == teilRefrain && t[0].art == teilIntro, "Songteile vorgeschlagen: " + txt);
}
