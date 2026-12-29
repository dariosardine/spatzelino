#include "LevelProzessor.h"
#include "LevelBedienfeld.h"
#include <juce_audio_formats/juce_audio_formats.h>
#define U8(x) juce::String::fromUTF8 (x)
using namespace Verzeichnis;

namespace
{
    juce::String zahl (double v, int stellen, bool vorzeichen = false)
    {
        auto s = juce::String (std::abs (v), stellen).replaceCharacter ('.', ',');
        const bool null = s.containsOnly ("0,");
        return (v < 0 && ! null ? U8 ("−") : vorzeichen && ! null ? juce::String ("+") : juce::String()) + s;
    }
    float liesZahl (const juce::String& t) { return t.replace (U8 ("−"), "-").replaceCharacter (',', '.').retainCharacters ("-0123456789.").getFloatValue(); }
}

juce::AudioProcessorValueTreeState::ParameterLayout LevelProzessor::parameter()
{
    using F = juce::AudioParameterFloat; using B = juce::AudioParameterBool; using A = juce::AudioParameterChoice;
    using Fa = juce::AudioParameterFloatAttributes;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto f = [&l] (const char* id, const char* name, float von, float bis, float schritt, float start, const char* einheit, int stellen, bool vz)
    {
        const auto e = U8 (einheit);
        l.add (std::make_unique<F> (juce::ParameterID (id, 1), U8 (name), juce::NormalisableRange<float> (von, bis, schritt), start,
               Fa().withStringFromValueFunction ([=] (float v, int) { return zahl (v, stellen, vz) + e; })
                   .withValueFromStringFunction ([] (const juce::String& t) { return liesZahl (t); })));
    };
    f ("gain",     "Fester Gain",             -48, 48, 0.01f, 0,   " dB",   2, true);
    f ("ziel",     "Ziellautstärke",          -40, 0,  0.1f,  -18, " dBFS", 1, false);
    l.add (std::make_unique<A> (juce::ParameterID ("messwert", 1), "Messwert", juce::StringArray { "RMS", "VU", "Peak", "LUFS momentan", "LUFS kurz", "LUFS gesamt" }, 0));
    l.add (std::make_unique<A> (juce::ParameterID ("messart", 1), "Messart", juce::StringArray { "Durchschnitt", "Anschlag", "Gemischt" }, 0));
    f ("anteil",   "Gemessene laute Stellen", 1, 100, 1,     10,  " %",    0, false);
    l.add (std::make_unique<B> (juce::ParameterID ("spitzenAn", 1), "Spitzen-Schutz", true));
    f ("spitzen",  "Spitzen-Grenze",          -20, 0, 0.1f,  -6,  " dBFS", 1, false);
    l.add (std::make_unique<B> (juce::ParameterID ("lowcutAn", 1), "Mess-Low-Cut", false));
    f ("lowcut",   "Mess-Low-Cut Frequenz",   20, 300, 1,    80,  " Hz",   0, false);
    f ("slaute",   "S-Laute ignorieren",      0, 100, 1,     0,   " %",    0, false);
    l.add (std::make_unique<A> (juce::ParameterID ("stereo", 1), "Stereo-Messung", juce::StringArray { "Lauterer Kanal", "Durchschnitt" }, 0));
    f ("toleranz", "Toleranz",                0, 3, 0.1f,    0,   " dB",   1, false);
    l.add (std::make_unique<B> (juce::ParameterID ("raster", 1), "Verlustfrei-Raster", false));
    l.add (std::make_unique<B> (juce::ParameterID ("pregain", 1), "Pre-Gain-Modus", false));
    f ("vunull",   "0 VU entspricht",         -24, -8, 0.1f, -18, " dBFS", 1, false);
    l.add (std::make_unique<B> (juce::ParameterID ("bypass", 1), "Bypass", false));

    // phase 2. New controls only ever go to the end.
    const auto z = [&l] (const char* id, const char* name, float von, float bis, float schritt, float mitte, float start, std::function<juce::String (float)> text, std::function<float (const juce::String&)> rueck = {})
    {
        juce::NormalisableRange<float> r (von, bis, schritt);
        if (mitte > von && mitte < bis) r.setSkewForCentre (mitte);
        l.add (std::make_unique<F> (juce::ParameterID (id, 1), U8 (name), r, start,
               Fa().withStringFromValueFunction ([text] (float v, int) { return text (v); }).withValueFromStringFunction (rueck ? rueck : [] (const juce::String& t) { return liesZahl (t); })));
    };
    const auto ms = [] (float v) { return v >= 1000 ? zahl (v / 1000, 2) + " s" : juce::String (juce::roundToInt (v)) + " ms"; };
    const auto ausMs = [] (const juce::String& t) { return t.containsIgnoreCase ("inst") ? 0.0f : liesZahl (t) * (t.containsIgnoreCase ("ms") || ! t.containsIgnoreCase ("s") ? 1.0f : 1000.0f); };
    const auto tempo = [ms] (float v) { return v < 1 ? juce::String ("Instant") : ms (v); };
    l.add (std::make_unique<B> (juce::ParameterID ("ride", 1), "Ride", false));
    f ("spanne",   "Erlaubter Unterschied",   0, 24, 0.1f,   6,   " dB",   1, false);
    f ("hoch",     "Maximal anheben",         0, 12, 0.1f,   6,   " dB",   1, false);
    f ("runter",   "Maximal absenken",        0, 12, 0.1f,   6,   " dB",   1, false);
    z ("zeitebene", "Zeitebene",              0.3f, 10, 0.01f, 1.5f, 1.5f, [] (float v) { return zahl (v, v < 1 ? 2 : 1) + " s"; });
    z ("tempoHoch", "Geschwindigkeit Anheben", 0, 2000, 1, 200, 150, tempo, ausMs);
    z ("tempoRunter", "Geschwindigkeit Absenken", 0, 2000, 1, 200, 150, tempo, ausMs);
    l.add (std::make_unique<B> (juce::ParameterID ("tempoGleich", 1), "Geschwindigkeit gekoppelt", true));
    f ("dynamik",  "Songdynamik behalten",    0, 100, 1,     100, " %",    0, false);
    f ("schutz",   "Schutz-Schwelle",         -80, -20, 0.5f, -50, " dBFS", 1, false);
    l.add (std::make_unique<B> (juce::ParameterID ("toene", 1), U8 ("Lange Töne halten"), true));
    f ("staerke",  "Ride-Stärke",             0, 100, 1,     100, " %",    0, false);
    f ("weich",    "Weicher Übergang",        0, 6, 0.1f,    2,   " dB",   1, false);
    z ("atmer",    "Atmer leiser",            -60, 0, 0.5f, 0, 0, [] (float v) { return v <= -59.9f ? juce::String ("ganz aus") : zahl (v, 1) + " dB"; }, [] (const juce::String& t) { return t.containsIgnoreCase ("aus") ? -60.0f : -std::abs (liesZahl (t)); });
    f ("atmerEmpf", "Atmer-Empfindlichkeit",  0, 100, 1,     50,  " %",    0, false);
    l.add (std::make_unique<B> (juce::ParameterID ("stille", 1), "Stille in Pausen", true));
    z ("stilleDb", "Absenkung in Pausen",     -80, -6, 0.5f, 0, -80, [] (float v) { return v <= -79.9f ? U8 ("völlig still") : zahl (v, 1) + " dB"; }, [] (const juce::String& t) { return t.containsIgnoreCase ("still") ? -80.0f : -std::abs (liesZahl (t)); });
    z ("pauseSchwelle", "Schwelle für Pausen", -91, -20, 0.5f, 0, -91, [] (float v) { return v <= -90.6f ? juce::String ("gelernt") : zahl (v, 1) + " dBFS"; }, [] (const juce::String& t) { return t.containsIgnoreCase ("gel") ? -91.0f : -std::abs (liesZahl (t)); });
    z ("pauseKurz", "Kürzeste Pause",         0.1f, 5, 0.01f, 1, 0.5f, [] (float v) { return zahl (v, 2) + " s"; });
    z ("schliessen", "Schließen",             10, 2000, 1, 250, 200, ms, ausMs);
    z ("oeffnen",  "Öffnen",                  1, 50, 0.1f, 12, 10, [] (float v) { return zahl (v, v < 10 ? 1 : 0) + " ms"; });
    z ("vorlauf",  "Vorlauf",                 0, 200, 1, 40, 20, ms, ausMs);
    z ("nachlauf", "Nachlauf",                0, 2000, 1, 250, 150, ms, ausMs);
    f ("abstand",  "Abstand der Schwellen",   0, 12, 0.1f,   4,   " dB",   1, false);
    f ("kSchwelle", "Kompressor Threshold",   -60, 0, 0.1f,  -18, " dBFS", 1, false);
    z ("kRatio",   "Kompressor Ratio",        1, 20, 0.1f, 4, 4, [] (float v) { return zahl (v, 1) + ":1"; }, [] (const juce::String& t) { return liesZahl (t.upToFirstOccurrenceOf (":", false, false)); });
    f ("kKnie",    "Kompressor Knee",         0, 24, 0.1f,   0,   " dB",   1, false);

    // phase 5
    l.add (std::make_unique<B> (juce::ParameterID ("live", 1), "Live-Modus", false));
    f ("musik",    U8 ("Musik-Bezug Stärke").toRawUTF8(), 0, 100, 1, 0, " %", 0, false);
    f ("musikGrenze", "Musik-Bezug Grenze",   0, 6, 0.1f,    3,   " dB",   1, false);
    f ("bass",     U8 ("Bass-Ausgleich Stärke").toRawUTF8(), 0, 100, 1, 0, " %", 0, false);
    f ("bassHz",   "Bass-Ausgleich Frequenz", 80, 400, 1,    200, " Hz",   0, false);
    l.add (std::make_unique<A> (juce::ParameterID ("autoModus", 1), "Ride-Automation", juce::StringArray { "Aus", "Schreiben", "Lesen" }, 0, juce::AudioParameterChoiceAttributes().withAutomatable (false)));
    f ("autoRide", "Ride (Automation)",       -24, 24, 0.01f, 0,  " dB",   2, true);
    return l;
}

LevelProzessor::LevelProzessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo())),
      werte (*this, nullptr, "werte", parameter())
{
    bypass = werte.getParameter ("bypass");
    pGain = werte.getRawParameterValue ("gain"); pRaster = werte.getRawParameterValue ("raster"); pBypass = werte.getRawParameterValue ("bypass");
    pRide = werte.getRawParameterValue ("ride"); pStille = werte.getRawParameterValue ("stille");
    for (auto* id : { "spanne", "hoch", "runter", "zeitebene", "tempoHoch", "tempoRunter", "tempoGleich", "dynamik", "schutz", "toene", "staerke", "weich", "atmer", "atmerEmpf",
                      "stilleDb", "pauseSchwelle", "pauseKurz", "schliessen", "oeffnen", "vorlauf", "nachlauf", "abstand", "stereo", "musik", "musikGrenze", "bass", "bassHz", "anteil" }) werte.addParameterListener (id, this);
    pLive = werte.getRawParameterValue ("live"); pBassHz = werte.getRawParameterValue ("bassHz"); pAutoModus = werte.getRawParameterValue ("autoModus"); pAutoRide = werte.getRawParameterValue ("autoRide");
    { int i = 0; for (auto* id : { "ziel", "spanne", "hoch", "runter", "tempoHoch", "schutz", "staerke", "weich" }) pL[i++] = werte.getRawParameterValue (id); }
    platz = belege (besitzer);
    if (platz >= 0)
    {
        auto& p = kopf().plaetze[platz];
        p.art.store (artLevel);
        p.projektId.schreibe (projektId.toRawUTF8()); p.instanzId.schreibe (instanzId.toRawUTF8());
    }
    hostDaten.setzePlatz (platz);
    Verbund::melde (this, true);
    startTimer (50);
}

LevelProzessor::~LevelProzessor()
{
    stopTimer();
    Verbund::melde (this, false);
    Spurdaten::loesche (instanzId);
    hostDaten.setzePlatz (-1);
    gibFrei (platz, besitzer);
}

bool LevelProzessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto a = l.getMainOutputChannelSet();
    return a == l.getMainInputChannelSet() && (a == juce::AudioChannelSet::mono() || a == juce::AudioChannelSet::stereo());
}

void LevelProzessor::prepareToPlay (double r, int block)
{
    if (! juce::exactlyEqual (r, rate) && lerner.laeuft()) lerner.stoppe();
    rate = r;
    lerner.vorbereiten (r);
    rampenLaenge = juce::jmax (1, juce::roundToInt (r * 0.02));
    frisch = true;
    if (platz >= 0)
    {
        auto& p = kopf().plaetze[platz];
        p.abtastrate.store (juce::roundToInt (r)); p.blockgroesse.store (block);
        p.bits.store (isUsingDoublePrecision() ? 64 : 32); p.kanaele.store (getMainBusNumInputChannels());
    }
}

void LevelProzessor::reset() { frisch = true; }

double LevelProzessor::sollFaktor (bool umgangen) const noexcept
{
    return umgangen || pBypass->load() > 0.5f || (Verbund::zentral().load (std::memory_order_relaxed) & Verbund::ausAlles) != 0 ? 1.0 : Pegel::faktor ((double) pGain->load(), pRaster->load() > 0.5f);
}

template <typename T> void LevelProzessor::vergleiche (const juce::AudioBuffer<T>& b, int kanaele, const Pegel::Fahrt& f, std::int64_t pos, bool stumm)
{
    // Is this still the recording the curve was made for? Compared are the peaks of 50 ms.
    const int n = b.getNumSamples();
    const double pre = preEingerechnet.load (std::memory_order_relaxed) + versatz.load (std::memory_order_relaxed);
    int i = 0;
    while (i < n)
    {
        const double proBlock = rate / Pegel::Vergleich::proSek;
        const int nr = (int) ((double) (pos + i) / proBlock);
        const int bis = juce::jlimit (i + 1, n, (int) (std::ceil ((nr + 1) * proBlock) - (double) pos));
        if (nr != vBlock) { vBlock = nr; vGezaehlt = 0; vSpitze = 0; }
        for (int c = 0; c < kanaele; ++c) vSpitze = juce::jmax (vSpitze, (float) b.getMagnitude (c, i, bis - i));
        vGezaehlt += bis - i;
        i = bis;
        const auto soll = [&] (int k) { return k >= 0 && k < (int) f.soll.size() ? f.soll[(size_t) k] : 999.0f; };
        const auto daneben = [&] (int k) { const auto x = soll (k); return x > 100 ? -200.0 : (double) x; };
        const double ist = Pegel::inDb ((double) vSpitze), s = (double) soll (nr) + pre;
        if (soll (nr) > 100) { if (vGezaehlt >= (int) proBlock) { vFalsch = 0; vAktiv = 0; vPasst = true; } continue; }      // never learned here
        // somebody plays where silence was learned: open at once, do not wait
        if (stumm && ist > f.laut + pre - 40 && ist > juce::jmax (daneben (nr - 1), (double) soll (nr), daneben (nr + 1)) + pre + 12) { vPasst = false; vFalsch = 0x3ff; vAktiv = 10; if (passtNichtBei.load() < 0) passtNichtBei.store (nr / Pegel::Vergleich::proSek); }
        if (vGezaehlt >= (int) proBlock && juce::jmax (ist, s) > f.laut + pre - 30)
        {
            vFalsch = ((vFalsch << 1) | (std::abs (ist - s) > 6 ? 1u : 0u)) & 0x3ff;
            vAktiv = juce::jmin (10, vAktiv + 1);
            int falsch = 0; for (unsigned x = vFalsch; x != 0; x &= x - 1) ++falsch;
            if (vPasst && vAktiv >= 6 && falsch >= 5) { vPasst = false; if (passtNichtBei.load() < 0) passtNichtBei.store (nr / Pegel::Vergleich::proSek); }
            else if (! vPasst && vAktiv >= 10 && falsch <= 1) vPasst = true;
        }
    }
}

template <typename T> void LevelProzessor::spieleKurve (juce::AudioBuffer<T>& b, int kanaele, const Pegel::Fahrt* f, double fest, std::int64_t pos, bool mitRide, bool mitPausen, bool mitHand)
{
    // The gain depends on the song position alone: the same in playback and export, with every block size.
    // It is calculated on a fixed grid of the song and is a straight line in between.
    const int n = b.getNumSamples();
    const std::int64_t gitter = 16 * juce::jmax (1, juce::roundToInt (rate / 48000));
    const auto beiZelle = [&] (std::int64_t zelle, double& gleichBis)
    {
        const double t = (double) (zelle * gitter) / rate;
        double d = mitHand ? leser.hand (f->hand, t, 0) : 0.0, o = leser.atmer (f->atmer, t, 1);
        gleichBis = juce::jmin (leser.hand.gleichBis (f->hand, t), leser.atmer.gleichBis (f->atmer, t));
        if (mitRide) { d += leser.ride (f->ride, t, 0); gleichBis = juce::jmin (gleichBis, leser.ride.gleichBis (f->ride, t)); }
        if (mitPausen) { o *= leser.pausen (f->pausen, t, 1); gleichBis = juce::jmin (gleichBis, leser.pausen.gleichBis (f->pausen, t)); }
        return fest * (d < 0 || d > 0 ? Pegel::inFaktor (d) : 1.0) * o;
    };
    const auto mal = [&] (int von, int bis, double g0, double dg)        // sample i gets g0 + dg * (i - von), plus what is left of a jump
    {
        if (restLaenge > 0)
        {
            const int m = juce::jmin (bis, von + restLaenge);
            for (int c = 0; c < kanaele; ++c) { T* x = b.getWritePointer (c); for (int i = von; i < m; ++i) x[i] = (T) ((double) x[i] * (g0 + dg * (i - von) + rest - restSchritt * (i - von + 1))); }
            rest -= restSchritt * (m - von); restLaenge -= m - von;
            if (restLaenge == 0) rest = 0;
            faktor = g0 + dg * (m - 1 - von) + rest;
            g0 += dg * (m - von); von = m;
            if (von >= bis) return;
        }
        faktor = g0 + dg * (bis - 1 - von);
        if (juce::exactlyEqual (dg, 0.0))
        {
            if (juce::exactlyEqual (g0, 1.0)) return;                    // factor 1: the samples are not touched
            for (int c = 0; c < kanaele; ++c) { T* x = b.getWritePointer (c); for (int i = von; i < bis; ++i) x[i] = (T) ((double) x[i] * g0); }
        }
        else for (int c = 0; c < kanaele; ++c) { T* x = b.getWritePointer (c); for (int i = von; i < bis; ++i) x[i] = (T) ((double) x[i] * (g0 + dg * (i - von))); }
    };
    if (f == nullptr) { mal (0, n, fest, 0); return; }

    int i = 0;
    while (i < n)
    {
        const auto zelle = (pos + i) / gitter;
        double gleich;
        const double g0 = beiZelle (zelle, gleich);
        const auto letzte = (std::int64_t) std::floor (juce::jmin (gleich, 1.0e6) * rate / (double) gitter);       // the value is the same up to this grid line
        if (letzte > zelle) { const int bis = (int) juce::jmin ((std::int64_t) n, letzte * gitter - pos); mal (i, bis, g0, 0); i = bis; continue; }
        double egal;
        const double g1 = beiZelle (zelle + 1, egal), dg = (g1 - g0) / (double) gitter;
        const int bis = (int) juce::jmin ((std::int64_t) n, (zelle + 1) * gitter - pos);
        mal (i, bis, g0 + dg * (double) (pos + i - zelle * gitter), dg);
        i = bis;
    }
}

template <typename T> void LevelProzessor::spieleLive (juce::AudioBuffer<T>& b, int kanaele, double fest)
{
    // Without learning: listens 300 ms and follows. It cannot look ahead, so it is always a bit late.
    const int n = b.getNumSamples(), stueck = 32 * juce::jmax (1, juce::roundToInt (rate / 48000));
    if (! live.lief) { live = {}; live.g = live.g1 = fest; live.lief = true; }
    const double db = Pegel::inDb (fest), sek = stueck / rate;
    const auto c_ = [this] (int i) { return (double) pL[i]->load (std::memory_order_relaxed); };
    int i = 0;
    while (i < n)
    {
        const int m = juce::jmin (n - i, stueck - live.z);
        const double dg = (live.g1 - live.g) / stueck, g0 = live.g + dg * live.z;
        for (int c = 0; c < kanaele; ++c)
        {
            T* x = b.getWritePointer (c, i); double s = 0;
            for (int j = 0; j < m; ++j) { const double e = (double) x[j]; s += e * e; x[j] = (T) (e * (g0 + dg * (j + 1) + (restLaenge > j ? rest - restSchritt * (j + 1) : 0.0))); }
            live.summe[juce::jmin (c, 1)] += s;
        }
        if (restLaenge > 0) { const int k = juce::jmin (m, restLaenge); rest -= restSchritt * k; restLaenge -= k; if (restLaenge == 0) rest = 0; }
        faktor = g0 + dg * m + rest; live.z += m; i += m;
        if (live.z < stueck) continue;
        const double jetzt_ = juce::jmax (live.summe[0], live.summe[1]) / stueck;
        live.schnell += (jetzt_ - live.schnell) * (1 - std::exp (-sek / 0.03));
        const bool aktiv = Pegel::energieDb (live.schnell) + db > c_ (5) && live.schnell > live.q * 0.01;      // a sudden drop is a pause, no soft word
        live.stumm = aktiv ? 0 : live.stumm + sek;
        if (aktiv || live.stumm > 0.5) live.q += (jetzt_ - live.q) * (1 - std::exp (-sek / (live.stumm > 0.5 ? 1.0 : 0.3)));
        live.summe[0] = live.summe[1] = 0; live.z = 0;
        const double pegel = Pegel::energieDb (live.q) + db, d = pegel - c_ (0), ueber = std::abs (d) - c_ (1) / 2, knie = c_ (7);
        const double aussen = knie > 0 && std::abs (ueber) < knie / 2 ? (ueber + knie / 2) * (ueber + knie / 2) / (2 * knie) : juce::jmax (0.0, ueber);
        const double ziel = aktiv ? juce::jlimit (-c_ (3), c_ (2), (d > 0 ? -1 : 1) * aussen * c_ (6) / 100) : juce::jmin (0.0, live.ride);
        live.ride += (ziel - live.ride) * (1 - std::exp (-sek / (aktiv ? juce::jmax (0.1, c_ (4) / 1000) : 0.4)));
        live.g = live.g1; live.g1 = fest * Pegel::inFaktor (live.ride);
    }
}

template <typename T> void LevelProzessor::bassAusgleich (juce::AudioBuffer<T>& b, int kanaele, const Pegel::Fahrt& f, std::int64_t pos)
{
    // The only filter in the plugin: a first order low shelf, x + (g - 1) * low. Where g is 1 the samples stay untouched.
    const int n = b.getNumSamples(); const double a = 1 - std::exp (-juce::MathConstants<double>::twoPi * (double) pBassHz->load() / rate);
    const std::int64_t gitter = 16 * juce::jmax (1, juce::roundToInt (rate / 48000));
    int i = 0;
    while (i < n)
    {
        const auto zelle = (pos + i) / gitter; const int bis = (int) juce::jmin ((std::int64_t) n, (zelle + 1) * gitter - pos);
        const double g0 = Pegel::inFaktor (bassLeser (f.bass, (double) (zelle * gitter) / rate, 0)) - 1, g1 = Pegel::inFaktor (bassLeser (f.bass, (double) ((zelle + 1) * gitter) / rate, 0)) - 1, dg = (g1 - g0) / (double) gitter;
        const double ab = g0 + dg * (double) (pos + i - zelle * gitter); const bool ruhe = juce::exactlyEqual (g0, 0.0) && juce::exactlyEqual (g1, 0.0);
        for (int c = 0; c < juce::jmin (2, kanaele); ++c)
        {
            T* x = b.getWritePointer (c); double t = tiefFilter[c];
            if (ruhe) for (int j = i; j < bis; ++j) t += a * ((double) x[j] - t);
            else for (int j = i; j < bis; ++j) { t += a * ((double) x[j] - t); x[j] = (T) ((double) x[j] + (ab + dg * (j - i)) * t); }
            tiefFilter[c] = std::abs (t) < 1e-30 ? 0.0 : t;
        }
        i = bis;
    }
}

template <typename T> void LevelProzessor::verarbeite (juce::AudioBuffer<T>& b, bool umgangen)
{
    const int n = b.getNumSamples(), kanaele = juce::jmin (getMainBusNumInputChannels(), b.getNumChannels());
    for (int c = kanaele; c < b.getNumChannels(); ++c) b.clear (c, 0, n);
    if (n == 0 || kanaele == 0) return;

    // broken input: visible silence instead of a loud surprise. x * 0 is only non-zero for NaN and infinity.
    double pruefe = 0;
    for (int c = 0; c < kanaele; ++c) { const T* x = b.getReadPointer (c); T s = 0; for (int i = 0; i < n; ++i) s += x[i] * T (0); pruefe += (double) s; }
    if (! juce::exactlyEqual (pruefe, 0.0)) { b.clear(); ungueltig.store (true); return; }

    bool spielt = false, nimmt = false, hatZeit = false; std::int64_t pos = freieZeit;
    if (auto* k = getPlayHead())
        if (const auto p = k->getPosition())
        {
            spielt = p->getIsPlaying(); nimmt = p->getIsRecording();
            if (const auto t = p->getTimeInSamples()) { pos = *t; hatZeit = true; }
        }
    freieZeit = pos + n;
    laeuft.store (spielt, std::memory_order_relaxed);
    if (spielt) letztePosition.store (pos, std::memory_order_relaxed);
    if (spielt && lerner.laeuft() && isNonRealtime()) lerner.pflegeSpeicher();     // an export runs faster than the timer, and it may wait
    if (spielt && lerner.laeuft()) lerner.verarbeite (b.getArrayOfReadPointers(), kanaele, n, pos);

    const bool zeige = fensterOffen.load (std::memory_order_relaxed);
    const auto miss = [&] (std::atomic<float>* ziel)
    {
        for (int c = 0; c < 2; ++c)
        {
            const float m = (float) b.getMagnitude (juce::jmin (c, kanaele - 1), 0, n);
            if (m > ziel[c].load (std::memory_order_relaxed)) ziel[c].store (m, std::memory_order_relaxed);
        }
    };
    if (zeige)
    {
        miss (pegelEin);
        double q = 0;
        for (int c = 0; c < kanaele; ++c) { const double r = (double) b.getRMSLevel (c, 0, n); q = juce::jmax (q, r * r); }
        const double a = std::exp (-n / (rate * 0.3));
        rmsEin.store ((float) (a * (double) rmsEin.load() + (1 - a) * q), std::memory_order_relaxed);
        jetztSekunde.store ((double) pos / rate, std::memory_order_relaxed);
    }

    // In an export a control may be automated: there the curve is calculated right here, so that two exports are the same.
    const bool export_ = isNonRealtime();
    if (export_ && kurveAlt.load()) rechneKurve();

    // take the curve; the other thread frees nothing that is announced here
    const Pegel::Fahrt* f = fahrtFuerAudio.load();
    for (;;) { audioLiest.store (f); const auto* g = fahrtFuerAudio.load(); if (g == f) break; f = g; }

    const int zentral = Verbund::zentral().load (std::memory_order_relaxed);
    const bool aus = umgangen || pBypass->load() > 0.5f || (zentral & Verbund::ausAlles) != 0, sprung = spielt && lief && pos != erwartet, start = spielt && ! lief;
    int l = keineKurve;
    if (f != nullptr)
    {
        if (sprung || start || f != letzteFahrt) { vBlock = -1; vFalsch = 0; vAktiv = 0; vGezaehlt = 0; if (start) vPasst = true; }
        l = ! spielt ? steht : ! hatZeit || pos < 0 ? keinePosition : nimmt ? nimmtAuf : kurveWirkt;
        if (l == kurveWirkt)
        {
            vergleiche (b, kanaele, *f, pos, pStille->load() > 0.5f && juce::jmin (leser.pausen (f->pausen, (double) pos / rate, 1), leser.pausen (f->pausen, (double) (pos + n) / rate, 1)) < 0.5);
            if (! vPasst) l = passtNicht;
        }
    }
    erwartet = pos + n; lief = spielt;
    lage.store (l, std::memory_order_relaxed);
    const bool mitRide = pRide->load() > 0.5f && (zentral & Verbund::ausRide) == 0, mitPausen = pStille->load() > 0.5f && (zentral & Verbund::ausStille) == 0;
    const Pegel::Fahrt* wirkt = l == kurveWirkt && ! aus ? f : nullptr;
    const int hoer = export_ || ! zeige ? (int) normal : hoeren.load (std::memory_order_relaxed);
    if (hoer == vorherGleichLaut) wirkt = nullptr;
    const bool ohneKurve = f == nullptr || l == passtNicht || l == keinePosition;
    const bool liveAn = pLive->load() > 0.5f && ! aus && spielt && ! nimmt && ohneKurve && hoer != vorherGleichLaut;
    const bool liest = pAutoModus->load() > 1.5f && ! aus && hoer != vorherGleichLaut;           // the automation of Cubase replaces the ride
    double fest = hoer == vorherGleichLaut ? vorherFaktor.load() : sollFaktor (umgangen);
    if (liest) fest *= Pegel::inFaktor ((double) pAutoRide->load());
    if (liveAn) lage.store (liveWirkt, std::memory_order_relaxed);

    // A change of anything but the song position is blended over 20 ms, a jump in the song over 5 ms.
    // The start of the playback needs no blend: before it there was silence.
    const int art = (wirkt != nullptr ? 1 : 0) + (mitRide ? 2 : 0) + (mitPausen ? 4 : 0) + hoer * 8 + (liveAn ? 64 : 0) + (liest ? 128 : 0);
    const bool neu = frisch.exchange (false) || (start && ! zeige && hoer == normal) || start;
    if (neu) { rest = 0; restLaenge = 0; }
    else if (! juce::exactlyEqual (fest, zielFest) || art != letzteArt || (wirkt != nullptr && (f != letzteFahrt || sprung)))
    {
        double r = fest, o = 1;
        if (wirkt != nullptr)
        {
            const double t = (double) pos / rate;
            if (! liest) r *= Pegel::inFaktor (leser.hand (f->hand, t, 0) + (mitRide ? leser.ride (f->ride, t, 0) : 0.0));
            o = leser.atmer (f->atmer, t, 1) * (mitPausen ? leser.pausen (f->pausen, t, 1) : 1.0);
        }
        rest = faktor - r * o;
        restLaenge = sprung && juce::exactlyEqual (fest, zielFest) && art == letzteArt ? juce::jmax (1, rampenLaenge / 4) : rampenLaenge;
        restSchritt = rest / restLaenge;
        if (juce::exactlyEqual (rest, 0.0)) restLaenge = 0;
    }
    zielFest = fest; letzteArt = art; letzteFahrt = f;

    if (wirkt != nullptr && ! wirkt->bass.empty()) { if (start || sprung) tiefFilter[0] = tiefFilter[1] = 0; if (hoer != differenz) bassAusgleich (b, kanaele, *wirkt, pos); }
    if (! liveAn) live.lief = false;
    if (hoer == differenz)
    {
        // what the plugin takes away or adds: input minus output, made without extra memory
        constexpr int stueck = 256; double alt[2][stueck];
        for (int i0 = 0; i0 < n; i0 += stueck)
        {
            const int m = juce::jmin (stueck, n - i0);
            for (int c = 0; c < juce::jmin (2, kanaele); ++c) { const T* x = b.getReadPointer (c) + i0; for (int i = 0; i < m; ++i) alt[c][i] = (double) x[i]; }
            T* z[2] = { b.getWritePointer (0) + i0, b.getWritePointer (juce::jmin (1, kanaele - 1)) + i0 };
            juce::AudioBuffer<T> teil (z, juce::jmin (2, kanaele), m);
            if (wirkt != nullptr && ! wirkt->bass.empty()) bassAusgleich (teil, juce::jmin (2, kanaele), *wirkt, pos + i0);
            if (liveAn) spieleLive (teil, juce::jmin (2, kanaele), fest); else spieleKurve (teil, juce::jmin (2, kanaele), wirkt, fest, pos + i0, mitRide && ! liest, mitPausen, ! liest);
            for (int c = 0; c < juce::jmin (2, kanaele); ++c) for (int i = 0; i < m; ++i) z[c][i] = (T) (alt[c][i] - (double) z[c][i]);
        }
    }
    else if (liveAn) spieleLive (b, kanaele, fest);
    else spieleKurve (b, kanaele, wirkt, fest, pos, mitRide && ! liest, mitPausen, ! liest);

    if (wirkt != nullptr)
    {
        const double t = (double) (pos + n - 1) / rate;
        jetztOffen.store ((float) (mitPausen ? leser.pausen (f->pausen, t, 1) : 1.0), std::memory_order_relaxed);
        if (zeige || pAutoModus->load() > 0.5f) jetztRide.store ((float) (leser.hand (f->hand, t, 0) + (mitRide ? leser.ride (f->ride, t, 0) : 0.0)), std::memory_order_relaxed);
    }
    else { jetztOffen.store (1, std::memory_order_relaxed); jetztRide.store (liveAn ? (float) live.ride : 0.0f, std::memory_order_relaxed); }
    audioLiest.store (nullptr);
    if (zeige) miss (pegelAus);
}

//==============================================================================
void LevelProzessor::setzeFahrt (std::shared_ptr<const Pegel::Fahrt> f)
{
    if (aktiveFahrt != nullptr) alteFahrten.push_back (aktiveFahrt);
    aktiveFahrt = std::move (f);
    fahrtFuerAudio.store (aktiveFahrt.get());
    passtNichtBei.store (-1);
}

Pegel::FahrtVorgaben LevelProzessor::vorgaben (double versatz) const
{
    // rounded: a control comes back from the project file with a tiny difference, the curve must not notice
    const auto w = [this] (const char* id) { return std::round (wert (id) * 1000) / 1000; };
    Pegel::FahrtVorgaben v;
    v.spanne = w ("spanne"); v.hoch = w ("hoch"); v.runter = w ("runter"); v.zeitebene = w ("zeitebene");
    v.hochZeit = w ("tempoHoch") / 1000; v.runterZeit = w ("tempoGleich") > 0.5 ? v.hochZeit : w ("tempoRunter") / 1000;
    v.dynamik = w ("dynamik") / 100; v.staerke = w ("staerke") / 100; v.weich = w ("weich"); v.toene = w ("toene") > 0.5; v.anteil = w ("anteil") / 100;
    v.schutz = w ("schutz") - versatz;            // the control means the level after the gain
    v.atmerDb = w ("atmer"); v.stilleDb = w ("stilleDb"); v.stilleSchwelle = w ("pauseSchwelle") <= -90.6 ? 0 : w ("pauseSchwelle");
    v.kuerzeste = w ("pauseKurz"); v.schliessen = w ("schliessen") / 1000; v.oeffnen = w ("oeffnen") / 1000;
    v.vorlauf = w ("vorlauf") / 1000; v.nachlauf = w ("nachlauf") / 1000; v.abstand = w ("abstand");
    v.musikStaerke = w ("musik") / 100; v.musikGrenze = w ("musikGrenze"); v.bass = w ("bass") / 100; v.bassHz = w ("bassHz");
    v.hand = edits->hand; v.teile = edits->teile; v.offenLassen = edits->offen;
    return v;
}

static Pegel::FahrtVorgaben mitMusik (Pegel::FahrtVorgaben v, const std::vector<float>& m) { v.musik = m; return v; }

void LevelProzessor::rechneKurve()
{
    const juce::ScopedLock sl (rechenSperre);
    kurveAlt.store (false);
    if (inBenutzung == nullptr) { if (aktiveFahrt != nullptr) setzeFahrt (nullptr); return; }
    auto& g = *inBenutzung;
    const double e = atmerSuche(); const bool l = wert ("stereo") < 0.5;
    if (! juce::exactlyEqual (e, g.empfindlichkeit) || l != g.lauterer) { g.analyse = Pegel::analysiere (*g.punkte, l, e); g.empfindlichkeit = e; g.lauterer = l; }
    auto f = std::make_shared<Pegel::Fahrt> (Pegel::berechne (g.analyse, mitMusik (vorgaben (g.gain), g.musik)));
    if (edits->gewollt) f->ride.clear();
    if (g.eigene != nullptr) Pegel::setzeVergleich (*f, *g.eigene);
    setzeFahrt (f);
}

double LevelProzessor::atmerSuche() const
{
    // the scratch of a guitar string looks like a breath, so only voices and wind instruments are searched
    if (auto* i = Vorlagen::instrument (vorlage.instrument)) if (const juce::String g = i->gruppe; g != "Gesang" && g != "Orchester" && vorlage.instrument != "unbekannt") return -1;
    return wert ("atmerEmpf") / 100;
}

std::shared_ptr<const Pegel::Fahrt> LevelProzessor::vorschau (double gain) const
{
    if (! hatGelernt()) return nullptr;
    const bool l = wert ("stereo") < 0.5;
    auto f = std::make_shared<Pegel::Fahrt> (Pegel::berechne (Pegel::analysiere (lerner, l, atmerSuche()), mitMusik (vorgaben (gain), wert ("musik") > 0 ? andereSpuren() : std::vector<float>())));
    if (edits->gewollt) f->ride.clear();
    return f;
}

Pegel::Ergebnis LevelProzessor::nachher (const Pegel::Fahrt& f, double gain) const
{
    Pegel::Lerner k; k.setzeAufnahme (lerner.aufnahme());
    Pegel::Leser l1, l2, l3, l4; const bool r = wert ("ride") > 0.5 && ! edits->gewollt, s = wert ("stille") > 0.5;
    for (int i = 0, n = lerner.ende(); i < n; ++i)
        if (auto* p = lerner.punkt (i); p != nullptr && p->gueltig.load() != 0)
        {
            const double t = (i + 0.5) / Pegel::proSekunde, d = gain + l1 (f.hand, t, 0) + (r ? l2 (f.ride, t, 0) : 0.0);
            const float g = (float) (Pegel::inFaktor (d) * l3 (f.atmer, t, 1) * (s ? l4 (f.pausen, t, 1) : 1.0)), q = g * g;
            auto* z = k.erzwinge (i);
            for (int c = 0; c < 2; ++c) { z->quadrat[c].store (p->quadrat[c].load() * q); z->betrag[c].store (p->betrag[c].load() * g); }
            z->spitze.store (p->spitze.load() * g); z->k.store (p->k.load() * q); z->gueltig.store (1);
        }
    k.setzeEnde (lerner.ende());
    Pegel::Vorgaben v; v.lautererKanal = wert ("stereo") < 0.5; v.von = edits->messVon; v.bis = edits->messBis;
    return Pegel::werteAus (k, v);
}

void LevelProzessor::nimmKurveWeg()
{
    if (sperre || inBenutzung == nullptr) return;
    merkeStand();
    { const juce::ScopedLock sl (rechenSperre); inBenutzung = nullptr; }
    rechneKurve();
    merkeStand();
}

void LevelProzessor::bearbeite (std::function<void (Bearbeitung&)> was)
{
    if (sperre) return;
    merkeStand();
    auto b = std::make_shared<Bearbeitung> (*edits);
    was (*b);
    { const juce::ScopedLock sl (rechenSperre); edits = std::move (b); }
    rechneKurve();
    merkeStand();
}

double LevelProzessor::lautheitsUnterschied() const
{
    // K-weighted energy of everything that was learned, before and after
    const double fest = pBypass->load() > 0.5f ? 0.0 : Pegel::inDb (sollFaktor (false));
    if (inBenutzung == nullptr || aktiveFahrt == nullptr) return fest;
    Pegel::Leser l1, l2, l3, l4; double vor = 0, nach = 0;
    const bool r = wert ("ride") > 0.5, s = wert ("stille") > 0.5;
    for (int i = 0, n = inBenutzung->punkte->ende(); i < n; ++i)
        if (auto* p = inBenutzung->punkte->punkt (i); p != nullptr && p->gueltig.load() != 0)
        {
            const double t = (i + 0.5) / Pegel::proSekunde, k = (double) p->k.load();
            const double g = Pegel::inFaktor (l1 (aktiveFahrt->hand, t, 0) + (r ? l2 (aktiveFahrt->ride, t, 0) : 0.0)) * l3 (aktiveFahrt->atmer, t, 1) * (s ? l4 (aktiveFahrt->pausen, t, 1) : 1.0);
            vor += k; nach += k * g * g;
        }
    return vor > 0 && nach > 0 ? fest + Pegel::energieDb (nach / vor) : fest;
}

std::vector<float> LevelProzessor::andereSpuren() const
{
    // sum of all instruments after their gain, without voices and buses
    std::vector<double> s;
    for (auto* p : Verbund::alle())
    {
        if (p == this || p->istBus() || p->rolle() != normaleRolle || p->lernt() || ! p->hatGelernt()) continue;
        if (auto* i = Vorlagen::instrument (p->instrumentId()); i != nullptr && juce::String (i->gruppe) == "Gesang") continue;
        const double g = std::pow (10.0, (p->wert ("gain") + p->preGain()) / 10); const int e = p->lerner.ende();
        if (s.size() < (size_t) (e / 100 + 1)) s.resize ((size_t) (e / 100 + 1), 0.0);
        for (int i = 0; i < e; ++i) if (auto* q = p->lerner.punkt (i); q != nullptr && q->gueltig.load() != 0) s[(size_t) (i / 100)] += g * (double) q->k.load() / 100;
    }
    std::vector<float> r; for (double x : s) r.push_back ((float) (std::round (Pegel::energieDb (x) * 10) / 10));
    return r;
}

void LevelProzessor::schreibeAutomation()
{
    // Cubase records what a control does while "W" is on for the track
    auto* p = werte.getParameter ("autoRide");
    const bool an = pAutoModus->load() > 0.5f && pAutoModus->load() < 1.5f && laeuft.load() && lage.load() == kurveWirkt;
    if (an && ! schreibt) p->beginChangeGesture();
    if (an) p->setValueNotifyingHost (p->convertTo0to1 (jetztRide.load()));
    if (! an && schreibt) p->endChangeGesture();
    schreibt = an;
}

void LevelProzessor::timerCallback()
{
    if (pAutoModus->load() > 0.5f || schreibt) schreibeAutomation();
    if (kurveAlt.load()) rechneKurve();
    if (! alteFahrten.empty())
    {
        const juce::ScopedLock sl (rechenSperre);
        const auto* liest = audioLiest.load();
        std::erase_if (alteFahrten, [liest] (auto& f) { return f.get() != liest && f.use_count() == 1; });
    }
    if (++uhr % 5 != 0) return;
    // tell the other plugins, but only when nobody has moved a control for a second
    if (gemeldet != aktiveFahrt.get()) { gemeldet = aktiveFahrt.get(); gemeldetSeit = 0; gemeldetFertig = false; }
    else if (! gemeldetFertig && ++gemeldetSeit >= 4) { gemeldetFertig = true; if (aktiveFahrt != nullptr) Spurdaten::schreibe (spurdaten()); else Spurdaten::loesche (instanzId); }
    if (lerner.laeuft())
    {
        lerner.pflegeSpeicher();
        const bool s = laeuft.load();
        // stopping the song ends the learning, a short stop between two loops does not
        if (s) { warAmSpielen = true; stillSeit = 0; }
        else if (warAmSpielen && lerner.ende() > 0 && ++stillSeit >= 3) beendeLernen();
    }
    if (platz >= 0)
    {
        auto& p = kopf().plaetze[platz];
        p.herzschlag.store (juce::Time::getMillisecondCounter());
        p.werte[levelGain].store ((double) pGain->load());
        p.werte[levelZiel].store (wert ("ziel"));
        p.werte[levelStatus].store (lerner.laeuft() ? (lerner.ende() > 0 ? 2 : 1) : lerner.ende() > 0 ? 3 : 0);
    }
}

void LevelProzessor::lerneNeu (bool nurAbschnitt)
{
    if (nurAbschnitt && hatGelernt())                // the filters stay: old and new points must fit together
    {
        warAmSpielen = false; stillSeit = 0;
        if (std::abs (preEingerechnet) > 0.0001)     // the new points contain the pre-gain of Cubase, the old ones not yet
        {
            lerner.stoppe(); lerner.skaliere (Pegel::inFaktor (preEingerechnet)); versatz = versatz + preEingerechnet; preEingerechnet = 0;
        }
        lerner.starte (gelerntMit, juce::jmax (1, getMainBusNumInputChannels()), (double) letztePosition.load(), true);
        ++datenStand;
        return;
    }
    gelerntMit.lowCut = wert ("lowcutAn") > 0.5; gelerntMit.lowCutHz = wert ("lowcut"); gelerntMit.sLaute = wert ("slaute") / 100;
    warAmSpielen = false; stillSeit = 0;
    versatz = versatz + preEingerechnet;             // the curve in use still belongs to the signal without it
    preEingerechnet = 0;                             // what is entered in Cubase now arrives in the signal
    lerner.starte (gelerntMit, juce::jmax (1, getMainBusNumInputChannels()), (double) letztePosition.load());
    ++datenStand;
}
void LevelProzessor::holeAngewendete()
{
    if (inBenutzung == nullptr || lerner.laeuft()) return;
    const auto& q = inBenutzung->eigene != nullptr ? *inBenutzung->eigene : *inBenutzung->punkte;
    lerner.leere(); lerner.setzeAufnahme (q.aufnahme());
    const auto v = Pegel::packe (q); Pegel::entpacke (lerner, v.data(), v.size());
    gelerntMit = inBenutzung->filter; preEingerechnet = preEingerechnet + versatz; versatz = 0;
    inBenutzung->stand = ++datenStand;
}
void LevelProzessor::beendeLernen() { lerner.stoppe(); ++datenStand; if (lerner.ende() == 0) holeAngewendete(); if (platz >= 0) kopf().plaetze[platz].werte[levelGemessen].store (ergebnis().gemessen); }

bool LevelProzessor::filterGeaendert() const
{
    if (! hatGelernt()) return false;
    const bool an = wert ("lowcutAn") > 0.5;
    return an != gelerntMit.lowCut || (an && std::abs (wert ("lowcut") - gelerntMit.lowCutHz) > 0.5) || std::abs (wert ("slaute") / 100 - gelerntMit.sLaute) > 0.005;
}

Pegel::Ergebnis LevelProzessor::ergebnis() const
{
    Pegel::Vorgaben v;
    v.ziel = wert ("ziel"); v.anteil = wert ("anteil") / 100; v.spitzenSchutz = wert ("spitzenAn") > 0.5; v.spitzenGrenze = wert ("spitzen");
    v.toleranz = wert ("toleranz"); v.jetzigerGain = wert ("pregain") > 0.5 ? 0 : wert ("gain"); v.preGain = preEingerechnet;
    v.raster = wert ("raster") > 0.5; v.lautererKanal = wert ("stereo") < 0.5;
    v.messwert = (Pegel::Messwert) (int) wert ("messwert"); v.messart = (Pegel::Messart) (int) wert ("messart");
    v.von = edits->messVon; v.bis = edits->messBis;
    if (meineRolle != normaleRolle)
    {
        // second instance at the end of the chain
        auto* erste = Verbund::vorgaenger (*this);
        if (erste == nullptr) { auto e = Pegel::werteAus (lerner, v); e.genug = false; return e; }
        if (meineRolle == balanceRolle)              // takes the gain of the first one back, the faders stay right
        {
            Pegel::Ergebnis e = lerner.ende() > 0 ? Pegel::werteAus (lerner, v) : Pegel::Ergebnis();
            e.genug = true; e.spitzeBremst = e.inToleranz = e.amAnschlag = e.nurRauschen = e.einzelneSpitze = false;
            e.gain = juce::jlimit (-48.0, 48.0, -(erste->wert ("gain") + erste->preGain()));
            return e;
        }
        const auto davor = erste->ergebnis();        // same loudness as before the chain
        if (! davor.genug) { auto e = Pegel::werteAus (lerner, v); e.genug = false; return e; }
        v.messwert = Pegel::Messwert::lufsGesamt; v.messart = Pegel::Messart::durchschnitt; v.spitzenSchutz = false;
        v.ziel = Pegel::lufs (erste->lerner, v.messwert, v.anteil) + erste->wert ("gain") + erste->preGain();
    }
    return Pegel::werteAus (lerner, v);
}

static void setze (juce::AudioProcessorValueTreeState& w, const juce::String& id, float wert)
{
    auto* p = w.getParameter (id);
    const auto n = p->convertTo0to1 (wert);
    if (juce::exactlyEqual (p->getValue(), n)) return;
    p->beginChangeGesture(); p->setValueNotifyingHost (n); p->endChangeGesture();
}

bool LevelProzessor::wendeAn()
{
    if (sperre) return false;
    const auto e = ergebnis();
    if (! e.genug) return false;
    merkeStand();
    if (wert ("pregain") > 0.5) { preEingerechnet = preEingerechnet + e.gain; setze (werte, "gain", 0); }
    else setze (werte, "gain", (float) e.gain);
    if (! lerner.laeuft() && lerner.ende() > 0 && meineRolle == normaleRolle && (inBenutzung == nullptr || inBenutzung->stand != datenStand.load() || inBenutzung->eigene != nullptr))
    {
        auto g = macheGelernt (lerner, nullptr);
        const juce::ScopedLock sl (rechenSperre);
        inBenutzung = std::move (g); versatz = 0;
    }
    if (inBenutzung != nullptr) inBenutzung->gain = wert ("pregain") > 0.5 ? preEingerechnet.load() : e.gain;
    rechneKurve();
    merkeStand();
    return true;
}

std::shared_ptr<LevelProzessor::Gelernt> LevelProzessor::macheGelernt (const Pegel::Lerner& kurve, const Pegel::Lerner* eigene) const
{
    // the same way through the packed form as a saved project: after loading everything is identical
    auto g = std::make_shared<Gelernt>();
    const auto kopie = [] (const Pegel::Lerner& l)
    {
        auto k = std::make_unique<Pegel::Lerner>(); k->setzeAufnahme (l.aufnahme());
        const auto v = Pegel::packe (l); Pegel::entpacke (*k, v.data(), v.size());
        return k;
    };
    g->punkte = kopie (kurve); g->gepackt = packe (kurve);
    if (eigene != nullptr) { g->eigene = kopie (*eigene); g->eigeneGepackt = packe (*eigene); }
    g->filter = gelerntMit; g->stand = datenStand.load();
    g->musik = andereSpuren();
    return g;
}

void LevelProzessor::wendeAnInGruppe (double gain, const Pegel::Lerner& gemeinsam, const LevelProzessor& fuehrt)
{
    if (sperre) return;
    merkeStand();
    if (&fuehrt != this)                             // one curve needs one set of controls
        for (auto* id : { "ride", "spanne", "hoch", "runter", "zeitebene", "tempoHoch", "tempoRunter", "tempoGleich", "dynamik", "schutz", "toene", "staerke", "weich", "atmer", "atmerEmpf", "stille",
                          "stilleDb", "pauseSchwelle", "pauseKurz", "schliessen", "oeffnen", "vorlauf", "nachlauf", "abstand" }) setze (werte, id, (float) fuehrt.wert (id));
    if (wert ("pregain") > 0.5) { preEingerechnet = gain; setze (werte, "gain", 0); }
    else setze (werte, "gain", (float) (gain - preEingerechnet));
    auto g = macheGelernt (gemeinsam, &lerner);
    g->gain = gain;
    { const juce::ScopedLock sl (rechenSperre); inBenutzung = std::move (g); versatz = 0; if (&fuehrt != this) edits = fuehrt.edits; }
    rechneKurve();
    merkeStand();
}

juce::String LevelProzessor::spurname() const { return platz >= 0 ? kopf().plaetze[platz].kanalName.lies() : juce::String(); }

Spurdaten::Daten LevelProzessor::spurdaten() const
{
    Spurdaten::Daten d;
    d.instanzId = instanzId; d.spurname = spurname(); d.instrument = vorlage.instrument; d.genre = vorlage.genre;
    if (platz >= 0) d.kanalUid = kopf().plaetze[platz].kanalUid.lies();
    if (inBenutzung == nullptr || aktiveFahrt == nullptr) return d;
    const auto& a = inBenutzung->analyse; const auto& f = *aktiveFahrt; const double g = inBenutzung->gain;
    d.ziel = (float) wert ("ziel"); d.erlaubt = (float) wert ("spanne"); d.gain = (float) g;
    d.rauschen = (float) (a.rauschen + g); d.laut = (float) (a.laut + g); d.tiefsterTon = (float) a.tiefsterTon;
    Pegel::Leser l1, l2, l3, l4; const bool r = wert ("ride") > 0.5, s = wert ("stille") > 0.5;
    for (size_t i = 0; i < a.pegel.size(); ++i)
    {
        const double t = ((double) i + 0.5) / Pegel::proSekunde;
        const double p = a.pegel[i] + g + l1 (f.hand, t, 0) + (r ? l2 (f.ride, t, 0) : 0.0) + Pegel::inDb (l3 (f.atmer, t, 1) * (s ? l4 (f.pausen, t, 1) : 1.0));
        d.pegel.push_back ((std::int16_t) juce::roundToInt (juce::jlimit (-200.0, 60.0, p) * 100));
    }
    const auto um = [] (const std::vector<Pegel::Bereich>& v) { std::vector<Spurdaten::Bereich> z; for (auto& b : v) z.push_back ({ (float) b.von / Pegel::proSekunde, (float) b.bis / Pegel::proSekunde }); return z; };
    d.pausen = um (f.stumm); d.atmer = um (a.atmer); d.sLaute = um (a.slaute);
    for (int o : a.einsaetze) d.einsaetze.push_back ((float) o / Pegel::proSekunde);
    for (auto& t : edits->teile) d.teile.push_back ({ (float) t.ab, t.art });
    return d;
}

const Pegel::Ergebnis& LevelProzessor::letztesErgebnis()
{
    std::vector<float> k;
    for (auto* id : { "ziel", "messwert", "messart", "anteil", "spitzenAn", "spitzen", "stereo", "toleranz", "raster", "pregain", "gain" }) k.push_back ((float) wert (id));
    k.push_back ((float) datenStand.load()); k.push_back ((float) preEingerechnet.load()); k.push_back ((float) edits->messVon); k.push_back ((float) edits->messBis); k.push_back ((float) meineRolle.load());
    if (lerner.laeuft()) k.push_back ((float) (lerner.ende() / 100));
    if (meineRolle != normaleRolle) if (auto* v = Verbund::vorgaenger (*this)) { k.push_back ((float) v->wert ("gain")); k.push_back ((float) v->datenStand.load()); }
    if (k != cacheFuer) { cache = ergebnis(); cacheFuer = std::move (k); }
    return cache;
}

juce::String LevelProzessor::warnung (const Pegel::Ergebnis& e) const
{
    auto db = [] (double v) { return zahl (v, 1); };
    if (! hatGelernt() || lerner.laeuft() || edits->gewollt) return {};      // half a song says nothing yet
    if (passtNichtBei.load() >= 0) return U8 ("Ton passt ab ") + juce::String (passtNichtBei.load() / 60) + ":" + juce::String (passtNichtBei.load() % 60).paddedLeft ('0', 2) + U8 (" nicht mehr zur Kurve");
    if (e.nurRauschen) return U8 ("fast nur Rauschen, kein Vorschlag");
    if (e.uebersteuert) return U8 ("übersteuert an ") + juce::String (e.uebersteuertStellen) + " Stellen";
    if (e.amAnschlag) return U8 ("mehr als 48 dB nötig");
    if (e.einzelneSpitze) return U8 ("einzelne Spitze bei ") + juce::String ((int) e.spitzeBei / 60) + ":" + juce::String ((int) e.spitzeBei % 60).paddedLeft ('0', 2) + " bremst um " + db (e.ohneSpitze - e.gain) + " dB";
    if (e.spitzeBremst && e.fehltZumZiel > 3 && (int) wert ("messart") != 2) return U8 ("Spitzen-Schutz: ") + db (e.fehltZumZiel) + " dB unter dem Ziel";
    if (e.gleichspannung) return "Gleichspannung " + db (e.gleichspannungDb) + " dBFS";
    if (e.rauscht) return "Rauschen in Pausen " + db (e.grundrauschen) + " dBFS";
    if (e.zuLeise) return "sehr leise aufgenommen";
    if ((int) wert ("messart") == 1 && e.schlagStreuung > 6) return U8 ("Schläge schwanken um ") + db (e.schlagStreuung) + " dB";
    return {};
}

//==============================================================================
void LevelProzessor::ladeVorlage (const juce::String& i, const juce::String& g, const juce::String& name, const Vorlagen::Werte* eigene)
{
    if (sperre) return;
    Vorlage v { i, g, name, {} };
    if (eigene != nullptr) v.werte = *eigene;
    else if (auto* q = Vorlagen::instrument (i)) v.werte = Vorlagen::werte (*q, Vorlagen::genre (g));
    if (v.werte.empty()) return;
    merkeStand();
    vorlage = std::move (v);
    for (auto& [id, w] : vorlage.werte)
        if (auto* p = werte.getParameter (id); p != nullptr && ! hatSchloss (id) && id != "gain" && id != "bypass" && id != "pregain") setze (werte, id, juce::jlimit (p->getNormalisableRange().start, p->getNormalisableRange().end, (float) w));
    rechneKurve();
    merkeStand();
}
bool LevelProzessor::abweichend (const juce::String& id) const
{
    const auto i = vorlage.werte.find (id);
    if (i == vorlage.werte.end()) return false;
    auto* p = werte.getParameter (id);
    return p != nullptr && std::abs (p->getValue() - p->convertTo0to1 ((float) i->second)) > 0.0006f;
}
juce::String LevelProzessor::vorlagenName() const
{
    if (vorlage.werte.empty()) return "Kein Preset";
    juce::String s = vorlage.name;
    if (s.isEmpty()) { if (auto* i = Vorlagen::instrument (vorlage.instrument)) s = U8 (i->name); if (auto* g = Vorlagen::genre (vorlage.genre)) s << " / " << U8 (g->name); }
    for (auto& [id, w] : vorlage.werte) if (abweichend (id)) return s + " (angepasst)";
    return s;
}
Vorlagen::Werte LevelProzessor::jetzigeWerte() const
{
    Vorlagen::Werte w;
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p)) if (const auto id = r->getParameterID(); id != "gain" && id != "bypass" && id != "pregain") w[id] = std::round ((double) r->convertFrom0to1 (r->getValue()) * 1000) / 1000;
    return w;
}
bool LevelProzessor::lerneReferenz (const juce::File& f, juce::String& meldung)
{
    juce::AudioFormatManager m; m.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (m.createReaderFor (f));
    if (r == nullptr) { meldung = U8 ("Diese Datei lässt sich nicht lesen."); return false; }
    Pegel::Lerner l; l.vorbereiten (r->sampleRate);
    Pegel::Lerner::Filter fi; fi.lowCut = wert ("lowcutAn") > 0.5; fi.lowCutHz = wert ("lowcut"); fi.sLaute = wert ("slaute") / 100;
    const int k = (int) juce::jlimit (1u, 2u, r->numChannels);
    l.starte (fi, k, 0);
    juce::AudioBuffer<float> b (k, 8192);
    const auto n = juce::jmin (r->lengthInSamples, (juce::int64) (r->sampleRate * 1200));
    for (juce::int64 i = 0; i < n; i += 8192) { const int c = (int) juce::jmin ((juce::int64) 8192, n - i); r->read (&b, 0, c, i, true, k > 1); l.pflegeSpeicher(); l.verarbeite (b.getArrayOfReadPointers(), k, c, i); }
    l.stoppe();
    Pegel::Vorgaben v; v.anteil = wert ("anteil") / 100; v.lautererKanal = wert ("stereo") < 0.5; v.messwert = (Pegel::Messwert) (int) wert ("messwert"); v.messart = (Pegel::Messart) (int) wert ("messart");
    const auto e = Pegel::werteAus (l, v);
    if (! e.genug) { meldung = "In dieser Datei ist zu wenig zu hören."; return false; }
    // range: how far 90 % of the words are away from their surroundings
    Pegel::FahrtVorgaben fv; fv.spanne = 0; fv.weich = 0; fv.hoch = fv.runter = 24; fv.toene = false; fv.ohneAusgleich = true; fv.zeitebene = wert ("zeitebene"); fv.schutz = e.laut - 35;
    std::vector<float> d; for (auto& x : Pegel::berechne (Pegel::analysiere (l, v.lautererKanal), fv).einheiten) d.push_back (std::abs (x.ride));
    std::sort (d.begin(), d.end());
    const double spanne = d.empty() ? 6.0 : juce::jlimit (2.0, 24.0, 2.0 * (double) d[(size_t) (0.9 * (double) (d.size() - 1))]);
    merkeStand();
    if (! hatSchloss ("ziel")) setze (werte, "ziel", (float) juce::jlimit (-40.0, 0.0, e.gemessen));
    if (! hatSchloss ("spanne")) setze (werte, "spanne", (float) spanne);
    merkeStand();
    meldung = "Aus " + f.getFileNameWithoutExtension() + ": Ziel " + zahl (e.gemessen, 1) + ", erlaubter Unterschied " + zahl (spanne, 1) + " dB";
    return true;
}

LevelProzessor::Stand LevelProzessor::jetzt() const
{
    Stand s; s.pre = preEingerechnet; s.versatz = versatz; s.g = inBenutzung; s.b = edits; s.v = vorlage;
    for (auto* p : getParameters()) if (p != bypass) s.w.push_back (p == werte.getParameter ("autoRide") ? p->getDefaultValue() : p->getValue());     // the written automation is no step of the user
    return s;
}
void LevelProzessor::stelleHer (const Stand& s)
{
    size_t i = 0;
    for (auto* p : getParameters())
        if (p != bypass) { const float v = s.w[i++]; if (p != werte.getParameter ("autoRide") && ! juce::exactlyEqual (v, p->getValue())) { p->beginChangeGesture(); p->setValueNotifyingHost (v); p->endChangeGesture(); } }
    preEingerechnet = s.pre; versatz = s.versatz; vorlage = s.v;
    { const juce::ScopedLock sl (rechenSperre); inBenutzung = s.g; edits = s.b != nullptr ? s.b : std::make_shared<const Bearbeitung>(); }
    rechneKurve();
}
void LevelProzessor::merkeStand()
{
    auto s = jetzt();
    if (stelle >= 0 && verlauf[(size_t) stelle] == s) return;
    verlauf.resize ((size_t) (stelle + 1));
    verlauf.push_back (std::move (s));
    if (verlauf.size() > 100) verlauf.erase (verlauf.begin());
    stelle = (int) verlauf.size() - 1;
}
void LevelProzessor::zurueck() { if (! sperre) { merkeStand(); if (kannZurueck()) stelleHer (verlauf[(size_t) --stelle]); } }
void LevelProzessor::vor()     { if (! sperre && kannVor()) stelleHer (verlauf[(size_t) ++stelle]); }
void LevelProzessor::setzeAllesZurueck()
{
    if (sperre) return;
    merkeStand();
    for (auto* p : getParameters()) if (p != bypass && ! juce::exactlyEqual (p->getValue(), p->getDefaultValue())) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
    versatz = versatz + preEingerechnet; preEingerechnet = 0;      // Cubase still adds it, the curve has to know
    merkeStand();
}

void LevelProzessor::wechsleAB()
{
    if (sperre) return;
    merkeStand();
    abStand[ab] = jetzt(); ab = 1 - ab;
    if (! abStand[ab].w.empty()) stelleHer (abStand[ab]);        // the other place is empty at first: then it starts as a copy
    merkeStand();
}
void LevelProzessor::kopiereAB() { abStand[1 - ab] = jetzt(); }

void LevelProzessor::rasteEin()
{
    if (! sperre && wert ("raster") > 0.5) setze (werte, "gain", (float) (std::round (wert ("gain") / Pegel::rasterDb) * Pegel::rasterDb));
}

LevelProzessor::Garantie LevelProzessor::garantie() const
{
    if (ungueltig.load()) return Garantie::stumm;
    const auto f = aktiveFahrt;
    const bool kurve = pLive->load() > 0.5f || pAutoModus->load() > 1.5f || (f != nullptr && (! f->hand.empty() || ! f->bass.empty() || ! f->atmer.empty() || (! f->ride.empty() && pRide->load() > 0.5f)));
    if (! kurve && juce::exactlyEqual (sollFaktor (false), 1.0)) return Garantie::bitPerfekt;
    return ! kurve && pRaster->load() > 0.5f ? Garantie::verlustfrei : Garantie::eineRundung;
}

//==============================================================================
juce::MemoryBlock LevelProzessor::packe (const Pegel::Lerner& l) const
{
    juce::MemoryBlock m;
    juce::MemoryOutputStream o (m, false);
    { juce::GZIPCompressorOutputStream z (o, 6); for (auto i : Pegel::packe (l)) z.writeShort (i); }
    o.flush();
    return m;
}
void LevelProzessor::schreibe (juce::XmlElement& d, const Pegel::Lerner& l, const Pegel::Lerner::Filter& f, const juce::MemoryBlock& m) const
{
    const auto a = l.aufnahme();
    d.setAttribute ("fassung", 2);
    d.setAttribute ("kanaele", a.kanaele); d.setAttribute ("uebersteuert", (double) a.uebersteuert); d.setAttribute ("gleichspannung", a.gleichspannung);
    d.setAttribute ("lowCut", f.lowCut); d.setAttribute ("lowCutHz", f.lowCutHz); d.setAttribute ("sLaute", f.sLaute);
    d.setAttribute ("daten", m.toBase64Encoding());
}
bool LevelProzessor::lies (const juce::XmlElement& d, Pegel::Lerner& l, Pegel::Lerner::Filter& f) const
{
    juce::MemoryBlock b;
    Pegel::Aufnahme a; a.kanaele = juce::jlimit (1, 2, d.getIntAttribute ("kanaele", 2)); a.uebersteuert = (std::int64_t) d.getDoubleAttribute ("uebersteuert"); a.gleichspannung = d.getDoubleAttribute ("gleichspannung");
    f.lowCut = d.getBoolAttribute ("lowCut"); f.lowCutHz = juce::jlimit (20.0, 300.0, d.getDoubleAttribute ("lowCutHz", 80)); f.sLaute = juce::jlimit (0.0, 1.0, d.getDoubleAttribute ("sLaute"));
    l.setzeAufnahme (a);
    if (! b.fromBase64Encoding (d.getStringAttribute ("daten"))) return false;
    juce::MemoryInputStream roh (b, false);
    juce::GZIPDecompressorInputStream z (roh);
    std::vector<std::int16_t> v;
    const size_t hoechstens = (size_t) (Pegel::proStueck * Pegel::maxStuecke) * 10;
    char puffer[4096];
    for (int n; v.size() < hoechstens && (n = z.read (puffer, sizeof (puffer))) > 1;)
        for (int i = 0; i + 1 < n; i += 2) v.push_back ((std::int16_t) juce::ByteOrder::littleEndianShort (puffer + i));
    if (Pegel::entpacke (l, v.data(), v.size(), d.getIntAttribute ("fassung", 1) < 2) && l.ende() > 0) return true;
    l.leere();
    return false;
}

static void schreibe (juce::XmlElement& x, const LevelProzessor::Bearbeitung& b)
{
    auto zahlText = [] (double v) { return juce::String (v, 3); };
    for (auto& h : b.hand) { auto* e = x.createNewChildElement ("Hand"); e->setAttribute ("von", zahlText (h.von)); e->setAttribute ("bis", zahlText (h.bis)); e->setAttribute ("db", zahlText (h.db)); if (h.gewollt) e->setAttribute ("gewollt", 1); }
    for (auto& t : b.teile) { auto* e = x.createNewChildElement ("Teil"); e->setAttribute ("ab", zahlText (t.ab)); e->setAttribute ("art", t.art); e->setAttribute ("db", zahlText (t.db)); }
    for (double o : b.offen) x.createNewChildElement ("Offen")->setAttribute ("bei", zahlText (o));
    if (b.gewollt) x.setAttribute ("gewollt", 1);
    if (b.messBis > b.messVon) { x.setAttribute ("messVon", zahlText (b.messVon)); x.setAttribute ("messBis", zahlText (b.messBis)); }
}
static LevelProzessor::Bearbeitung liesBearbeitung (const juce::XmlElement* x)
{
    LevelProzessor::Bearbeitung b;
    if (x == nullptr) return b;
    auto z = [] (const juce::XmlElement& e, const char* n, double von, double bis) { const double v = e.getDoubleAttribute (n); return std::isfinite (v) ? juce::jlimit (von, bis, v) : 0.0; };
    for (auto* e : x->getChildIterator())
    {
        if (e->hasTagName ("Hand") && b.hand.size() < 5000) b.hand.push_back ({ z (*e, "von", 0, 20000), z (*e, "bis", 0, 20000), z (*e, "db", -24, 24), e->getBoolAttribute ("gewollt") });
        else if (e->hasTagName ("Teil") && b.teile.size() < 200) b.teile.push_back ({ z (*e, "ab", 0, 20000), juce::jlimit (0, 7, e->getIntAttribute ("art")), z (*e, "db", -12, 12) });
        else if (e->hasTagName ("Offen") && b.offen.size() < 5000) b.offen.push_back (z (*e, "bei", 0, 20000));
    }
    b.gewollt = x->getBoolAttribute ("gewollt");
    b.messVon = z (*x, "messVon", 0, 20000); b.messBis = z (*x, "messBis", 0, 20000);
    std::sort (b.teile.begin(), b.teile.end(), [] (auto& p, auto& q) { return p.ab < q.ab; });
    return b;
}

void LevelProzessor::getStateInformation (juce::MemoryBlock& m)
{
    const juce::ScopedLock sl (zustandSperre);
    juce::XmlElement x ("SpatzelinoLevel");
    x.setAttribute ("format", 2);
    x.setAttribute ("klangversion", klangversion);
    x.setAttribute ("projektId", projektId); x.setAttribute ("instanzId", instanzId);
    x.setAttribute ("preGain", preEingerechnet.load()); x.setAttribute ("versatz", versatz.load()); x.setAttribute ("gesperrt", sperre.load());
    // plain values, readable and independent of the range of a control
    const auto schreibeWerte = [this] (juce::XmlElement& w, const Stand* st)
    {
        size_t i = 0;
        for (auto* p : getParameters())
        {
            const bool im = p != bypass;
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p); r != nullptr && (st == nullptr || im))
                w.setAttribute (r->getParameterID(), (double) r->convertFrom0to1 (st != nullptr ? st->w[i] : r->getValue()));
            if (im) ++i;
        }
    };
    schreibeWerte (*x.createNewChildElement ("Werte"), nullptr);
    ::schreibe (*x.createNewChildElement ("Bearbeitung"), *edits);
    if (! schloesser.empty()) { juce::StringArray a; for (auto& i : schloesser) a.add (i); x.setAttribute ("schloesser", a.joinIntoString (" ")); }
    x.setAttribute ("ab", ab);
    x.setAttribute ("gruppe", gruppenNr.load()); x.setAttribute ("rolle", meineRolle.load()); x.setAttribute ("fenster", (double) fensterMass.load());
    if (hatVorlage())
    {
        auto* e = x.createNewChildElement ("Vorlage"); e->setAttribute ("instrument", vorlage.instrument); e->setAttribute ("genre", vorlage.genre); e->setAttribute ("name", vorlage.name);
        for (auto& [id, w] : vorlage.werte) e->setAttribute (id, w);
    }
    if (const auto& o = abStand[1 - ab]; ! o.w.empty())
    {
        auto* e = x.createNewChildElement ("AndererPlatz");
        e->setAttribute ("preGain", o.pre); schreibeWerte (*e->createNewChildElement ("Werte"), &o);
        if (o.b != nullptr) ::schreibe (*e->createNewChildElement ("Bearbeitung"), *o.b);
    }
    const auto g = inBenutzung;
    const bool gleich = g != nullptr && g->eigene == nullptr && g->stand == datenStand.load();
    if (g != nullptr) { auto* d = x.createNewChildElement ("Angewendet"); schreibe (*d, *g->punkte, g->filter, g->gepackt); d->setAttribute ("gain", g->gain); d->setAttribute ("gleich", gleich);
        if (! g->musik.empty()) { juce::String t; for (float q : g->musik) t << juce::roundToInt (juce::jmax (-200.0f, q) * 10) << " "; d->setAttribute ("musik", t.trimEnd()); }
        if (g->eigene != nullptr) schreibe (*x.createNewChildElement ("Eigene"), *g->eigene, g->filter, g->eigeneGepackt); }
    if (! gleich && lerner.ende() > 0 && ! lerner.laeuft())
    {
        if (const int s = datenStand.load(); s != gepacktFuer) { gepackt = packe (lerner); gepacktFuer = s; }      // Cubase asks often, pack only once
        auto* d = x.createNewChildElement ("Gelernt"); schreibe (*d, lerner, gelerntMit, gepackt); d->setAttribute ("angewendet", g != nullptr && g->stand == datenStand.load());
    }
    copyXmlToBinary (x, m);
}

void LevelProzessor::setStateInformation (const void* daten, int n)
{
    auto x = getXmlFromBinary (daten, n);
    if (x == nullptr || ! x->hasTagName ("SpatzelinoLevel")) return;
    const juce::ScopedLock sl (zustandSperre);
    projektId = x->getStringAttribute ("projektId", projektId).substring (0, 39);
    instanzId = x->getStringAttribute ("instanzId", instanzId).substring (0, 39);
    const auto gutPre = [] (double p) { return std::isfinite (p) ? juce::jlimit (-200.0, 200.0, p) : 0.0; };
    preEingerechnet = gutPre (x->getDoubleAttribute ("preGain")); versatz = gutPre (x->getDoubleAttribute ("versatz"));
    sperre = x->getBoolAttribute ("gesperrt");
    const auto lesen = [] (const juce::XmlElement& w, juce::RangedAudioParameter& r)
    {
        const auto v = w.getDoubleAttribute (r.getParameterID(), (double) r.convertFrom0to1 (r.getDefaultValue()));
        return std::isfinite (v) ? r.convertTo0to1 ((float) v) : r.getDefaultValue();
    };
    if (auto* w = x->getChildByName ("Werte"))
        for (auto* p : getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p)) r->setValueNotifyingHost (lesen (*w, *r));
    schloesser.clear();
    for (auto& i : juce::StringArray::fromTokens (x->getStringAttribute ("schloesser"), " ", {})) if (werte.getParameter (i) != nullptr) schloesser.insert (i);
    ab = juce::jlimit (0, 1, x->getIntAttribute ("ab"));
    abStand[0] = {}; abStand[1] = {};
    gruppenNr = juce::jlimit (0, 32, x->getIntAttribute ("gruppe")); meineRolle = juce::jlimit (0, 2, x->getIntAttribute ("rolle"));
    fensterMass = juce::jlimit (0.6f, 3.0f, (float) x->getDoubleAttribute ("fenster", 1));
    vorlage = {};
    if (auto* e = x->getChildByName ("Vorlage"))
    {
        vorlage.instrument = e->getStringAttribute ("instrument"); vorlage.genre = e->getStringAttribute ("genre"); vorlage.name = e->getStringAttribute ("name");
        for (int i = 0; i < e->getNumAttributes(); ++i)
            if (auto* p = werte.getParameter (e->getAttributeName (i)); p != nullptr) if (const double w = e->getAttributeValue (i).getDoubleValue(); std::isfinite (w)) vorlage.werte[e->getAttributeName (i)] = w;
    }
    lerner.stoppe();
    lerner.leere();
    ++datenStand;
    std::shared_ptr<Gelernt> g;
    if (auto* d = x->getChildByName ("Angewendet"))
    {
        g = std::make_shared<Gelernt>(); g->punkte = std::make_unique<Pegel::Lerner>();
        if (lies (*d, *g->punkte, g->filter))
        {
            g->gepackt.fromBase64Encoding (d->getStringAttribute ("daten"));
            g->gain = gutPre (d->getDoubleAttribute ("gain"));
            for (auto& t : juce::StringArray::fromTokens (d->getStringAttribute ("musik").substring (0, 100000), " ", {})) g->musik.push_back ((float) juce::jlimit (-2000, 200, t.getIntValue()) / 10.0f);
            g->stand = -1;
            if (d->getBoolAttribute ("gleich") && lies (*d, lerner, gelerntMit)) g->stand = datenStand.load();
            if (auto* o = x->getChildByName ("Eigene"))
            {
                g->eigene = std::make_unique<Pegel::Lerner>(); Pegel::Lerner::Filter egal;
                if (lies (*o, *g->eigene, egal)) g->eigeneGepackt.fromBase64Encoding (o->getStringAttribute ("daten")); else g->eigene = nullptr;
            }
        }
        else g = nullptr;
    }
    if (auto* d = x->getChildByName ("Gelernt")) { lies (*d, lerner, gelerntMit); if (g != nullptr) g->stand = d->getBoolAttribute ("angewendet") ? datenStand.load() : -1; }
    {
        const juce::ScopedLock sl2 (rechenSperre);
        inBenutzung = g;
        edits = std::make_shared<Bearbeitung> (liesBearbeitung (x->getChildByName ("Bearbeitung")));
    }
    if (lerner.ende() == 0) holeAngewendete();         // saved in the middle of learning
    if (auto* e = x->getChildByName ("AndererPlatz"))
        if (auto* w = e->getChildByName ("Werte"))
        {
            auto& o = abStand[1 - ab];
            for (auto* p : getParameters()) if (p != bypass) { auto* r = dynamic_cast<juce::RangedAudioParameter*> (p); o.w.push_back (r != nullptr ? lesen (*w, *r) : p->getValue()); }
            o.pre = gutPre (e->getDoubleAttribute ("preGain")); o.g = g; o.b = std::make_shared<Bearbeitung> (liesBearbeitung (e->getChildByName ("Bearbeitung")));
        }
    rechneKurve();
    frisch = true;
    verlauf.clear(); stelle = -1;
    if (platz >= 0)
    {
        auto& p = kopf().plaetze[platz];
        p.projektId.schreibe (projektId.toRawUTF8()); p.instanzId.schreibe (instanzId.toRawUTF8());
        p.ausProjektGeladen.store (1);
    }
}

juce::AudioProcessorEditor* LevelProzessor::createEditor() { return new LevelBedienfeld (*this); }
#ifndef SPATZELINO_TEST
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LevelProzessor(); }
#endif
