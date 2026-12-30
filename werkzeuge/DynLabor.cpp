// Tries presets on recordings and prints numbers only. Runs where the recordings are; nothing is stored or sent.
// DynLabor <wav>=<preset> ...
// DynLabor rechne <in.wav> <out.wav> <threshold> <ratio> <knee> <attack> <release>   renders one clean compressor, 32 bit float
#include "DynBedienfeld.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
using namespace Dynamik; using namespace Dyn;
int main (int n, char** v)
{
    juce::ScopedJuceInitialiser_GUI gui; juce::AudioFormatManager f; f.registerBasicFormats(); const auto alle = Vorlagen::alle();
    if (n == 9 && juce::String (v[1]) == "rechne")
    {
        const auto pfad = [&] (int i) { return juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (v[i])); }; const auto z = [&] (int i) { return juce::String (v[i]).getDoubleValue(); };
        std::unique_ptr<juce::AudioFormatReader> r (f.createReaderFor (pfad (2))); if (r == nullptr) return 1;
        auto stand = Prozessor::start(); const auto setze = [&] (int k, double q) { stand.n[(size_t) modulRegler (0, k)] = (float) festeSkala (artKompressor, k).norm (q); };
        setze (rArt, artKompressor); setze (rVerhalten, vSauber); setze (rThreshold, z (4)); setze (rRatio, 1 - 1 / z (5)); setze (rKnee, z (6)); setze (rAttack, z (7)); setze (rRelease, z (8)); const int len = (int) r->lengthInSamples, block = 512;
        Prozessor p; p.setProcessingPrecision (juce::AudioProcessor::doublePrecision); p.lade (stand, false); p.setNonRealtime (true); p.pruefeBau(); p.prepareToPlay (r->sampleRate, block); const int lat = p.getLatencySamples();
        juce::AudioBuffer<float> b (2, len + lat + block); b.clear(); r->read (&b, 0, len, 0, true, true); juce::AudioBuffer<double> x; x.makeCopyOf (b); juce::MidiBuffer m;
        for (int k = 0; k + block <= x.getNumSamples(); k += block) { double* c[2] { x.getWritePointer (0, k), x.getWritePointer (1, k) }; juce::AudioBuffer<double> q (c, 2, block); p.processBlock (q, m); }
        b.makeCopyOf (x); pfad (3).deleteFile(); std::unique_ptr<juce::OutputStream> o = pfad (3).createOutputStream(); juce::WavAudioFormat w; const auto s = w.createWriterFor (o, juce::AudioFormatWriterOptions {}.withSampleRate (r->sampleRate).withNumChannels (2).withBitsPerSample (32).withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        return s != nullptr && s->writeFromAudioSampleBuffer (b, lat, len) ? 0 : 1;
    }
    std::cout << "Datei | Preset | dB im Schnitt (aktiv) | haeufig hoechstens (95 %) | Maximum | Scheitel vorher | nachher | gleich laut dB | Last %\n";
    for (int i = 1; i < n; ++i)
    {
        const auto a = juce::String::fromUTF8 (v[i]); const juce::File d (juce::File::getCurrentWorkingDirectory().getChildFile (a.upToLastOccurrenceOf ("=", false, false))); const auto name = a.fromLastOccurrenceOf ("=", false, false);
        std::unique_ptr<juce::AudioFormatReader> r (f.createReaderFor (d)); if (r == nullptr) { std::cout << d.getFileName() << " | nicht lesbar\n"; continue; }
        juce::AudioBuffer<float> b (2, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true); juce::AudioBuffer<double> x; x.makeCopyOf (b); const int len = x.getNumSamples(), block = (int) (r->sampleRate * 0.01);
        const Vorlagen::Eintrag* e = nullptr; for (auto& q : alle) if (q.name == name) e = &q; if (e == nullptr) { std::cout << "kein Preset " << name << "\n"; continue; }
        // working level like Level sets it: average of the active parts, for drums the strong hits
        std::vector<double> rms, sp; for (int k = 0; k + block <= len; k += block) { double s = 0, h = 0; for (int c = 0; c < 2; ++c) for (int j = 0; j < block; ++j) { const double q = x.getSample (c, k + j); s += q * q; h = std::max (h, std::abs (q)); } rms.push_back (s / (2 * block)); sp.push_back (h); }
        double top = 0; for (double q : rms) top = std::max (top, q); double sum = 0; int z = 0; for (double q : rms) if (q > top * 1e-3) { sum += q; ++z; } auto s2 = sp; std::sort (s2.begin(), s2.end()); if (z == 0) { std::cout << d.getFileName() << " | leer\n"; continue; }
        const double pegel = e->gruppe == "Drums" ? inDb (s2[(size_t) ((double) s2.size() * 0.98)]) + 10 : 10 * std::log10 (sum / z) + 18; x.applyGain (faktor (-pegel)); const auto o = x;
        Prozessor p; p.setProcessingPrecision (juce::AudioProcessor::doublePrecision); Vorlagen::lade (p, *e); p.setNonRealtime (true); p.pruefeBau(); p.prepareToPlay (r->sampleRate, block); p.kette.lautMessen = true; const int lat = p.getLatencySamples();
        std::vector<double> gr; juce::MidiBuffer m; const auto t = juce::Time::getMillisecondCounterHiRes(); size_t nr = 0;
        for (int k = 0; k + block <= len; k += block, ++nr) { double* c[2] { x.getWritePointer (0, k), x.getWritePointer (1, k) }; juce::AudioBuffer<double> q (c, 2, block); p.processBlock (q, m); if (rms[nr] > top * 1e-3) { double g = 0; for (int mo : p.reihe()) g += p.kette.modulKern[mo].anzeige.gr.load(); gr.push_back (-g); } }
        const double last = (juce::Time::getMillisecondCounterHiRes() - t) / 10 / ((double) len / r->sampleRate); std::sort (gr.begin(), gr.end()); double mittel = 0; for (double g : gr) mittel += g; mittel /= (double) gr.size(); (void) lat;
        const auto scheitel = [&] (const juce::AudioBuffer<double>& y) { double h = 0, s = 0; for (int c = 0; c < 2; ++c) for (int j = 0; j < len; ++j) { const double q = y.getSample (c, j); h = std::max (h, std::abs (q)); s += q * q; } return inDb (h) - 10 * std::log10 (s / (2.0 * len)); };
        std::cout << d.getFileNameWithoutExtension() << " | " << name << " | " << juce::String (mittel, 1) << " | " << juce::String (gr[(size_t) ((double) gr.size() * 0.95)], 1) << " | " << juce::String (gr.back(), 1) << " | " << juce::String (scheitel (o), 1) << " | " << juce::String (scheitel (x), 1) << " | " << juce::String (p.kette.lautGesamt.unterschied(), 1) << " | " << juce::String (last, 2) << std::endl;
    }
}
