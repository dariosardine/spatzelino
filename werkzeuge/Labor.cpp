// Workbench: plays real recordings through Level and prints what it finds.
// Labor messen <files...>     what the measuring finds
// Labor kurve <genre> <folder or -> <files...>     preset by name, learn, apply, play: what ride and silence do; writes the result as wav
#include "LevelProzessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
using namespace Pegel;
struct Kopf : juce::AudioPlayHead { std::int64_t pos = 0; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setTimeInSamples (pos); i.setIsPlaying (true); return i; } };
static void setze (LevelProzessor& p, const char* id, float w) { auto* q = p.werte.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (w)); }
int main (int n, char** v)
{
    juce::ScopedJuceInitialiser_GUI init; juce::AudioFormatManager fm; fm.registerBasicFormats();
    if (juce::String (v[1]) == "song")           // Labor song <genre> <stems...>: the whole project at once
    {
        juce::OwnedArray<LevelProzessor> l; std::vector<std::unique_ptr<juce::AudioFormatReader>> r; Kopf k; std::int64_t lang = 0;
        for (int i = 3; i < n; ++i)
        {
            juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (v[i])); std::unique_ptr<juce::AudioFormatReader> x (fm.createReaderFor (f)); if (x == nullptr) continue;
            auto* p = l.add (new LevelProzessor()); p->setPlayHead (&k); p->setProcessingPrecision (juce::AudioProcessor::singlePrecision); p->setRateAndBufferSizeDetails (x->sampleRate, 1024); p->prepareToPlay (x->sampleRate, 1024);
            const auto nm = f.getFileNameWithoutExtension().fromFirstOccurrenceOf ("_", false, false).replaceCharacter ('_', ' ');
            if (p->platzNummer() >= 0) { auto& q = Verzeichnis::kopf().plaetze[p->platzNummer()]; q.kanalName.schreibe (nm.toRawUTF8()); q.kanalIndex.store (i); q.kanalHash.store ((std::uint64_t) i + 90); }
            if (auto* vo = Vorlagen::erkenne (nm)) p->ladeVorlage (vo->id, v[2]);
            lang = std::max (lang, (std::int64_t) x->lengthInSamples); r.push_back (std::move (x));
        }
        for (auto& x : Verbund::paare()) printf ("Paar: %s + %s\n", x.a->spurname().toRawUTF8(), x.b->spurname().toRawUTF8());
        juce::AudioBuffer<float> b (2, 1024); juce::MidiBuffer m;
        const auto spiele = [&] { for (std::int64_t x = 0; x < lang; x += 1024) { k.pos = x; for (int i = 0; i < l.size(); ++i) { if (x / 1024 % 50 == 0) l[i]->lerner.pflegeSpeicher(); r[(size_t) i]->read (&b, 0, 1024, x, true, true); l[i]->processBlock (b, m); } } };
        const auto t0 = juce::Time::getMillisecondCounterHiRes(); Verbund::lerneAlle(); spiele(); Verbund::beendeAlle(); const int a = Verbund::wendeAlleAn(); spiele();
        printf ("%d angewendet, %.0f s\n%s\n", a, (juce::Time::getMillisecondCounterHiRes() - t0) / 1000, Verbund::bericht().toRawUTF8());
        for (auto& x : Verbund::songteile (*l[0])) printf ("Teil ab %d:%02d  Art %d  Pegel %.2f\n", (int) x.ab / 60, (int) x.ab % 60, x.art, x.pegel);
        for (auto* p : l) if (p->instrumentId().startsWith ("lead") || p->instrumentId() == "backing") { p->werte.getParameter ("musik")->setValueNotifyingHost (0.5f); p->rechneJetzt(); double lo = 9, hi = -9; for (auto& e : p->fahrt()->einheiten) { lo = std::min (lo, (double) e.musik); hi = std::max (hi, (double) e.musik); } printf ("Musik-Bezug %s: %.1f bis %+.1f dB\n", p->spurname().toRawUTF8(), lo, hi); }
        juce::MemoryBlock z; size_t sum = 0; for (auto* p : l) { z.reset(); p->getStateInformation (z); sum += z.getSize(); } printf ("Projektdaten zusammen %.1f MB\n", (double) sum / 1e6);
        return 0;
    }
    if (juce::String (v[1]) == "kurve")
    {
        printf ("%-30s %-14s %6s %6s %5s | %5s %5s %5s %5s | %5s %5s | %4s %6s %6s | %4s %5s | %s\n", "Datei", "Preset", "gem.", "Gain", "Ziel", "hoch", "runt", "vor", "nach", "GRv", "GRn", "still", "Sek", "darin", "Atm", "fehlt", "Hinweis");
        for (int i = 4; i < n; ++i)
        {
            juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (v[i])); std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f)); if (r == nullptr) continue;
            LevelProzessor p; Kopf k; p.setPlayHead (&k); const int kan = juce::jmin (2, (int) r->numChannels);
            juce::AudioProcessor::BusesLayout l; const auto s = kan == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo(); l.inputBuses.add (s); l.outputBuses.add (s); p.setBusesLayout (l);
            p.setProcessingPrecision (juce::AudioProcessor::singlePrecision); p.setRateAndBufferSizeDetails (r->sampleRate, 1024); p.prepareToPlay (r->sampleRate, 1024);
            const auto* vo = Vorlagen::erkenne (f.getFileNameWithoutExtension().fromFirstOccurrenceOf ("_", false, false)); if (vo == nullptr) vo = Vorlagen::instrument ("unbekannt");
            p.ladeVorlage (vo->id, v[2]);
            juce::AudioBuffer<float> b (kan, 1024); juce::MidiBuffer m; std::unique_ptr<juce::AudioFormatWriter> w;
            if (juce::String (v[3]) == "bild") {}
            else if (juce::String (v[3]) != "-") { juce::WavAudioFormat wf; auto z = juce::File (v[3]).getChildFile (f.getFileNameWithoutExtension() + ".wav"); z.deleteFile(); w.reset (wf.createWriterFor (new juce::FileOutputStream (z), r->sampleRate, (unsigned) kan, 32, {}, 0)); }
            int passtNicht = 0;
            for (int lauf = 0; lauf < 2; ++lauf)
            {
                if (lauf == 0) p.lerneNeu();
                for (std::int64_t x = 0; x < r->lengthInSamples; x += 1024)
                {
                    r->read (&b, 0, 1024, x, true, true); k.pos = x; if (x / 1024 % 50 == 0) p.lerner.pflegeSpeicher(); p.processBlock (b, m);
                    if (lauf == 1) { passtNicht += p.lage.load() == LevelProzessor::passtNicht ? 1 : 0; if (w != nullptr) w->writeFromAudioSampleBuffer (b, 0, 1024); }
                }
                if (lauf == 0) { p.beendeLernen(); p.wendeAn(); }
            }
            if (juce::String (v[3]) == "bild")
            {
                p.werte.getParameter ("atmer")->setValueNotifyingHost (0.8f); p.rechneJetzt(); if (p.platzNummer() >= 0) Verzeichnis::kopf().plaetze[p.platzNummer()].kanalName.schreibe (f.getFileNameWithoutExtension().toRawUTF8());
                std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); for (int q = 0; q < 6; ++q) juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
                juce::File z ("/tmp/fenster_" + f.getFileNameWithoutExtension() + ".png"); z.deleteFile(); juce::FileOutputStream o (z); juce::PNGImageFormat png; png.writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.3f), o);
            }
            const auto e = p.ergebnis(); const auto fa = p.fahrt();
            double hoch = 0, runter = 0, vor = 0, nach = 0, still = 0, darin = -200; Schwankung g; int atmer = 0;
            if (fa != nullptr)
            {
                std::vector<float> a, c; for (auto& x : fa->einheiten) { hoch = std::max (hoch, (double) x.ride); runter = std::min (runter, (double) x.ride); if (x.pegel > e.laut - 30) { a.push_back (x.pegel); c.push_back (x.pegel + (p.wert ("ride") > .5 ? x.ride : 0)); } }
                std::sort (a.begin(), a.end()); std::sort (c.begin(), c.end()); if (! a.empty()) { auto q = [] (auto& t, double y) { return t[(size_t) (y * (double) (t.size() - 1))]; }; vor = q (a, .95) - q (a, .05); nach = q (c, .95) - q (c, .05); }
                g = schwankung (*fa, { -24, 4, 6 }, p.wert ("gain"), p.wert ("ride") > .5); const auto& an = p.angewendet()->analyse; atmer = (int) an.atmer.size();
                for (auto& x : fa->stumm) { still += x.sek(); for (int j = x.von + 15; j < x.bis - 3; ++j) darin = std::max (darin, (double) an.oben[(size_t) j] - an.laut); }
            }
            printf ("%-30s %-14s %6.1f %+6.1f %5.0f | %+5.1f %+5.1f %5.1f %5.1f | %5.1f %5.1f | %4d %6.0f %6.0f | %4d %5.1f | %s\n", f.getFileNameWithoutExtension().toRawUTF8(), vo->id, e.gemessen, p.wert ("gain"), p.wert ("ziel"), hoch, runter, vor, nach, g.vorher, g.nachher,
                    fa ? (int) fa->stumm.size() : 0, still, darin, atmer, passtNicht * 1024 / r->sampleRate, p.warnung (e).toRawUTF8()); fflush (stdout);
        }
        return 0;
    }
    const bool punkte = juce::String (v[1]) == "punkte";
    if (! punkte) printf ("%-34s %5s %7s %7s %7s %7s %7s %7s %7s %5s %6s %6s %s\n", "Datei", "aktiv", "RMS", "VU", "Schlag", "LUFS", "Spitze", "laut", "leise", "n", "Rausch", "Gain", "Meldungen");
    for (int i = 2; i < n; ++i)
    {
        juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (v[i]));
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f)); if (r == nullptr) { printf ("%s ?\n", v[i]); continue; }
        LevelProzessor p; Kopf k; p.setPlayHead (&k);
        const int kan = juce::jmin (2, (int) r->numChannels);
        juce::AudioProcessor::BusesLayout l; const auto s = kan == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo(); l.inputBuses.add (s); l.outputBuses.add (s); p.setBusesLayout (l);
        p.setProcessingPrecision (juce::AudioProcessor::singlePrecision); p.setRateAndBufferSizeDetails (r->sampleRate, 1024); p.prepareToPlay (r->sampleRate, 1024);
        p.lerneNeu(); juce::AudioBuffer<float> b (kan, 1024); juce::MidiBuffer m;
        for (std::int64_t x = 0; x < r->lengthInSamples; x += 1024) { r->read (&b, 0, 1024, x, true, true); k.pos = x; if (x / 1024 % 50 == 0) p.lerner.pflegeSpeicher(); p.processBlock (b, m); }
        p.beendeLernen();
        if (punkte)
        {
            auto* o = fopen (("/tmp/p_" + f.getFileNameWithoutExtension() + ".csv").toRawUTF8(), "w");
            for (int j = 0; j < p.lerner.ende(); ++j) { auto* q = p.lerner.punkt (j); fprintf (o, "%g,%g,%g,%g,%g,%g\n", (double) q->quadrat[0].load(), (double) q->spitze.load(), (double) q->hoch.load(), (double) q->tief.load(), (double) q->ton.load(), (double) q->hz.load()); }
            fclose (o); continue;
        }
        const auto e = p.ergebnis(); setze (p, "messwert", 1); const auto vu = p.ergebnis(); setze (p, "messwert", 5); const auto lu = p.ergebnis(); setze (p, "messwert", 0); setze (p, "messart", 1); const auto a = p.ergebnis();
        printf ("%-34s %5.0f %7.1f %7.1f %7.1f %7.1f %7.1f %7.1f %7.1f %5d %6.0f %+6.1f %s%s%s%s%s\n", f.getFileNameWithoutExtension().toRawUTF8(), e.aktivSekunden, e.gemessen, vu.gemessen, a.gemessen, lu.gemessen, e.hoechsteSpitze, e.laut, e.leise, e.schlaege, e.grundrauschen, e.gain, e.spitzeBremst ? "Spitze " : "", e.uebersteuert ? "UEBERSTEUERT " : "", e.gleichspannung ? "DC " : "", e.rauscht ? "rauscht " : "", e.zuLeise ? "leise" : "");
        fflush (stdout);
    }
}
