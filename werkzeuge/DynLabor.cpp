// Tries presets on recordings and prints numbers only. Runs where the recordings are; nothing is stored or sent.
// DynLabor <wav>=<preset> ...
// DynLabor rechne <in.wav> <out.wav> <threshold> <ratio> <knee> <attack> <release>   renders one clean compressor, 32 bit float
#include "DynBedienfeld.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include "dynamikkern/Karte.h"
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
    if (n >= 3 && juce::String (v[1]) == "karte")          // DynLabor karte <wav>=<instrument> ...   learns, compares the calculated with the real gain, suggests
    {
        for (int i = 2; i < n; ++i)
        {
            const auto a = juce::String::fromUTF8 (v[i]); const juce::File d (juce::File::getCurrentWorkingDirectory().getChildFile (a.upToLastOccurrenceOf ("=", false, false))); const auto art = a.fromLastOccurrenceOf ("=", false, false);
            std::unique_ptr<juce::AudioFormatReader> r (f.createReaderFor (d)); if (r == nullptr) { std::cout << d.getFileName() << ": nicht lesbar\n"; continue; }
            juce::AudioBuffer<float> b (2, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true); juce::AudioBuffer<double> x; x.makeCopyOf (b); const double fs = r->sampleRate; const int len = x.getNumSamples();
            auto sch = std::make_unique<Schreiber>(); sch->bereite (fs); auto t0 = juce::Time::getMillisecondCounterHiRes(); for (int k = 0; k + stueck <= len; k += stueck) { if (k % 480000 < stueck) sch->sorge ((int) (k * 1000.0 / fs)); sch->rechne (x.getReadPointer (0, k), x.getReadPointer (1, k), stueck, k); } const double lernen = juce::Time::getMillisecondCounterHiRes() - t0;
            Karte k; double u = 0; sch->uebertrage (k, &u); t0 = juce::Time::getMillisecondCounterHiRes(); const auto an = analysiere (k); const double lesen = juce::Time::getMillisecondCounterHiRes() - t0;
            std::cout << "\n== " << d.getFileNameWithoutExtension() << ", " << k.ms / 1000 << " s: Lernen " << juce::String (lernen / (k.ms * 0.01), 2) << " % Kern, Lesen " << juce::String (lesen, 0) << " ms, gepackt " << (int) packe (k).size() / 1024 << " kB\n   laut " << juce::String (an.laut, 1) << ", Schwankung " << juce::String (an.schwankung, 1) << " (langsam " << juce::String (an.langsam, 1) << "), Anschlaege " << (int) an.anschlaege.size() << ", Abstand " << juce::String (an.abstand, 2) << " s, Anstieg " << juce::String (an.anstieg, 1) << " ms, Ausklang " << juce::String (an.ausklang, 0) << " ms, tiefster Ton " << juce::String (an.tiefsterTon, 1) << " Hz, Bass " << juce::String (an.bassAnteil * 100, 0) << " %, Dichte " << juce::String (an.dichte, 2) << ", Vibrato " << (int) an.vibrato.size() << "\n";
            const auto pruefe = [&] (const juce::String& name, KettenWerte w)
            {
                auto kt = std::make_unique<Kette>(); kt->bereite (fs, {}); std::vector<double> e, g; Vorschau vs; t0 = juce::Time::getMillisecondCounterHiRes(); rechneVoraus (k, an, w, 120, {}, vs); const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
                std::vector<double> sum ((size_t) k.ms, 0.0); std::vector<int> z ((size_t) k.ms, 0); double q[2][stueck]; Takt tk; for (int p = 0; p + stueck <= len; p += stueck) { for (int c = 0; c < 2; ++c) std::copy (x.getReadPointer (c, p), x.getReadPointer (c, p) + stueck, q[c]); kt->rechne (q[0], q[1], stueck, w, nullptr, tk); for (int j = 0; j < stueck; ++j) if (const auto o = (size_t) ((p + j) * 1000.0 / fs); o < sum.size()) { double s = 0; for (int m = 0; m < module; ++m) if ((int) w.m[(size_t) m].f[rArt] == artKompressor) s += std::min (kt->modulKern[m].regelung[0][j], kt->modulKern[m].regelung[1][j]); sum[o] += s; ++z[o]; } }
                double ma = 0, mg = 0; for (int j = 200; j < k.ms; ++j) if (z[(size_t) j] && k.gehoert (j) && k.pegel (j) > an.laut - 40) { const double s = sum[(size_t) j] / z[(size_t) j]; e.push_back (std::abs (s - vs.gr[(size_t) j])); ma += s - vs.gr[(size_t) j]; mg += s; } if (e.empty()) return; std::sort (e.begin(), e.end()); double m = 0; for (double y : e) m += y;
                std::cout << "   " << name.paddedRight (' ', 26) << " echt " << juce::String (mg / e.size(), 2) << " dB, Fehler Mittel " << juce::String (m / e.size(), 3) << ", schief " << juce::String (ma / e.size(), 3) << ", 95 % unter " << juce::String (e[e.size() * 95 / 100], 3) << ", groesster " << juce::String (e.back(), 2) << " dB, " << juce::String (ms, 0) << " ms" << (vs.ungefaehr ? ", ungefaehr" : "") << "\n";
            };
            for (int vh = 0; vh < vEigen; ++vh) { KettenWerte w; auto& m = w.m[0]; m.f[rVerhalten] = vh; m.f[rThreshold] = an.leise; m.f[rRatio] = 1 - 1 / 3.0; m.f[rAttack] = 5; m.f[rRelease] = 120; pruefe (Dynamik::u (festeSkala (1, rVerhalten).wahltext (vh)), w); }
            const Klangart* ka = &klangarten().back(); for (auto& q : klangarten()) if (art == q.id) ka = &q;
            Umstand um; um.fenster = ka->fenster; t0 = juce::Time::getMillisecondCounterHiRes(); const auto vo = schlageVor (k, an, *ka, um); std::cout << "   Vorschlag fuer " << ka->name << " (" << juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) << " ms): " << vo.kopf << "\n"; KettenWerte w; size_t nr = 0;
            for (auto& q : vo.zeilen) { w.m[nr++] = q.werte; std::cout << "   - " << q.titel << ": "; for (int p : { (int) rVerhalten, (int) rThreshold, (int) rRatio, (int) rAttack, (int) rRelease, (int) rHold, (int) rStaerke, (int) rMakeup }) std::cout << festeSkala (1, p).name << " " << festeSkala (1, p).text (q.werte.f[(size_t) p]) << ", "; std::cout << "\n     " << q.grund << "\n"; }
            if (! vo.zeilen.empty()) { pruefe ("Vorschlag", w); Vorschau vs; um.gemisch = ka->gemisch; rechneVoraus (k, an, w, 120, {}, vs); const auto ur = urteile (k, an, vs, um); std::cout << "   Schwankung " << juce::String (an.schwankung, 1) << " -> " << juce::String (ur.schwankungNach, 1) << ", Punch " << juce::String (ur.vor.punch, 1) << " -> " << juce::String (ur.nach.punch, 1) << ", Crest " << juce::String (ur.vor.crest, 1) << " -> " << juce::String (ur.nach.crest, 1) << ", LUFS " << juce::String (ur.vor.laut, 1) << " -> " << juce::String (ur.nach.laut, 1) << "\n"; for (auto& q : ur.warnungen) std::cout << "   ! " << q.nr << " " << q.text << " [" << q.knopf << "]\n"; for (auto& s : ur.satz) if (! s.empty()) std::cout << "   " << s << "\n"; }
        }
        return 0;
    }
    if (n >= 3 && juce::String (v[1]) == "stimme")         // DynLabor stimme <wav> ...   syllables and plosives on real voices: numbers only
    {
        std::cout << "Datei | Silben gegen Umfeld vorher | live 50 % | gelernt 50 % | gelernt 100 %, Ausdruck 0 | schnellste Bewegung dB je 10 ms | Plosive je Minute | staerkster Eingriff\n";
        for (int i = 2; i < n; ++i)
        {
            const juce::File d (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (v[i]))); std::unique_ptr<juce::AudioFormatReader> r (f.createReaderFor (d)); if (r == nullptr) continue;
            juce::AudioBuffer<float> b (2, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true); juce::AudioBuffer<double> x; x.makeCopyOf (b); const double fs = r->sampleRate; const int len = x.getNumSamples();
            const auto lerne = [&] (const juce::AudioBuffer<double>& y, Karte& k) { auto sch = std::make_unique<Schreiber>(); sch->bereite (fs); for (int p = 0; p + stueck <= len; p += stueck) { if (p % 480000 < stueck) sch->sorge ((int) (p * 1000.0 / fs)); sch->rechne (y.getReadPointer (0, p), y.getReadPointer (1, p), stueck, p); } sch->uebertrage (k, nullptr); };
            Karte k; lerne (x, k); const auto an = analysiere (k);
            // spread of 100 ms levels around their own 1.4 s, on the same places before and after
            const auto streu = [&] (const Karte& q) { std::vector<double> L; for (int j = 0; j + 100 <= k.ms; j += 25) { double e = 0; int z = 0; for (int o = j; o < j + 100; ++o) if (q.gehoert (o)) { e += std::pow (10, q.pegel (o) * 0.1); ++z; } L.push_back (z > 50 ? 10 * std::log10 (e / z) : -200); } std::vector<double> ab; for (int j = 0; j < (int) L.size(); ++j) { if (L[(size_t) j] < an.laut - 30) continue; double s = 0; int z = 0; for (int o = std::max (0, j - 28); o < std::min ((int) L.size(), j + 29); ++o) if (L[(size_t) o] > an.laut - 30) { s += L[(size_t) o]; ++z; } ab.push_back (L[(size_t) j] - s / z); } double m = 0; for (double q2 : ab) m += q2 * q2; return std::sqrt (m / std::max<size_t> (1, ab.size())); };
            const auto lauf = [&] (double silben, double ausdruck, double plo, bool gelernt, double* tempo, int* zahl_, double* tief) { KettenWerte w; w.m[0] = ModulWerte (artStimme); w.m[0].f[sSilben] = silben; w.m[0].f[sBewegung] = ausdruck; w.m[0].f[sPlosive] = plo; Gelerntes g; g.ms = k.ms; g.passt = true; g.betrieb = gelernt ? bGelernt : bLive; g.grundton = an.tiefsterTon; if (gelernt) { g.da[0] = true; g.kurve[0] = silbenKurve (k, w.m[0]); }
                auto kt = std::make_unique<Kette>(); kt->bereite (fs, {}); juce::AudioBuffer<double> y; y.makeCopyOf (x); Takt t; double alt = 0; bool war = false; for (int p = 0; p + stueck <= len; p += stueck) { double* c[2] { y.getWritePointer (0, p), y.getWritePointer (1, p) }; kt->fuehre (&g, p * 1000 / fs, 1000 / fs, true, 0); kt->rechne (c[0], c[1], stueck, w, nullptr, t); if (tempo && p % 512 == 0) { const double q = kt->stimmKern[0].gr.load(); *tempo = std::max (*tempo, std::abs (q - alt) * 0.01 * fs / 512); alt = q; } const double q = kt->stimmKern[0].plosiv.load(); if (tief) *tief = std::min (*tief, q); if (zahl_ && q < -3 && ! war) ++*zahl_; war = q < -1; } return y; };
            Karte a, c, e; double tempo = 0, tief = 0; int z = 0; lerne (lauf (50, 30, 0, false, nullptr, nullptr, nullptr), a); lerne (lauf (50, 30, 0, true, nullptr, nullptr, nullptr), c); lerne (lauf (100, 0, 0, true, &tempo, nullptr, nullptr), e); lauf (0, 0, 100, false, nullptr, &z, &tief);
            const auto t2 = [] (double q) { return juce::String (q, 2); }; std::cout << d.getFileNameWithoutExtension() << " | " << t2 (streu (k)) << " | " << t2 (streu (a)) << " | " << t2 (streu (c)) << " | " << t2 (streu (e)) << " | " << t2 (tempo) << " | " << t2 (z * 60000.0 / k.ms) << " | " << t2 (tief) << "\n";
        }
        return 0;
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
