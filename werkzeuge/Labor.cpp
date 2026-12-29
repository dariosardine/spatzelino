// Workbench: plays real recordings through Level and prints what it finds.
// Labor messen <files...>
#include "LevelProzessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
using namespace Pegel;
struct Kopf : juce::AudioPlayHead { std::int64_t pos = 0; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setTimeInSamples (pos); i.setIsPlaying (true); return i; } };
static void setze (LevelProzessor& p, const char* id, float w) { auto* q = p.werte.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (w)); }
int main (int n, char** v)
{
    juce::ScopedJuceInitialiser_GUI init; juce::AudioFormatManager fm; fm.registerBasicFormats();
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
