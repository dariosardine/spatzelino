#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <set>
#include "fundament/HostDaten.h"
#include "dynamikkern/Kette.h"
#include "DynLernen.h"

namespace Dynamik
{
constexpr int reglerZahl = 377, ersterModul = 24, ersterFreier = 24 + 12 * 24, anzeigeGr = 376;
inline int modulRegler (int modul, int fest) { return ersterModul + modul * Dyn::festeJeModul + fest; }
juce::String reglerKennung (int index);          // the texts of docs/dynamik-regler.txt
inline juce::String u (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
inline juce::String u (const char* s) { return juce::String::fromUTF8 (s); }

class Prozessor;
// A fixed parameter. It stores 0..1; what this means depends on the kind of module in this place.
class Regler final : public juce::AudioProcessorParameterWithID
{
public:
    Regler (Prozessor&, int index);
    float getValue() const override { return n.load (std::memory_order_relaxed); }
    void setValue (float v) override { n.store (juce::jlimit (0.0f, 1.0f, v), std::memory_order_relaxed); }
    float getDefaultValue() const override;
    juce::String getName (int laenge) const override;
    juce::String getLabel() const override { return {}; }
    juce::String getText (float, int) const override;
    float getValueForText (const juce::String&) const override;
    bool isAutomatable() const override;
    const Dyn::Skala* skala() const;             // nullptr = not in use
    double wert() const;
    const int index;
private:
    Prozessor& p; std::atomic<float> n { 0 };
};

class Prozessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    static constexpr int klangversion = 1;       // raise it only if the sound of old projects would change
    Prozessor();
    ~Prozessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { neustart.store (true); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { verarbeite (b, m, false); }
    void processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) override { verarbeite (b, m, false); }
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { verarbeite (b, m, true); }
    void processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) override { verarbeite (b, m, true); }
    bool supportsDoublePrecisionProcessing() const override { return true; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return regler[Dyn::gBypass]; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Spatzelino Dynamik"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Standard"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &host; }

    // ------------------------------------------------------------------ values (message thread)
    std::array<Regler*, reglerZahl> regler {};
    double g (int global) const { return regler[(size_t) global]->wert(); }
    double f (int modul, int fest) const { return regler[(size_t) modulRegler (modul, fest)]->wert(); }
    double z (int modul, int zusatz) const { return zusatz_[(size_t) modul][(size_t) zusatz].load (std::memory_order_relaxed); }
    void setzeZ (int modul, int zusatz, double);
    void setzeRegler (int index, double wert);   // real unit, tells the host
    int art (int modul) const { return (int) f (modul, Dyn::rArt); }
    static int skalenFuer (int a) { return a == Dyn::artStimme || a == Dyn::artFaerbung ? a : (int) Dyn::artKompressor; }
    int skalenArt (int modul) const { return skalenFuer (art (modul)); }      // an empty place keeps the scales of the compressor
    Dyn::ModulWerte modulWerte (int modul) const;
    void waehleVerhalten (int modul, int verhalten);   // detector and listening point go back to "wie Verhalten"
    void oeffneVerhalten (int modul);            // copies the values of the behaviour into the laboratory

    std::vector<int> reihe() const;              // modules in use, in order
    int neuesModul (int art = Dyn::artKompressor);                            // -1 = all places are taken
    void loescheModul (int);
    void verdoppleModul (int);
    void verschiebe (int modul, int vorPlatz);   // position in reihe()
    double wegPegel (int w) const { return weg[(size_t) w].load(); }
    void setzeWegPegel (int w, double db) { weg[(size_t) w].store (db); geaendert(); }
    std::atomic<bool> polLinks { false }, polRechts { false }, einsingen { false };
    std::atomic<int> exportQualitaet { 0 };      // 0 automatic, otherwise like the oversampling choice
    std::atomic<float> fensterMass { 1 }; std::atomic<int> ansicht { 0 }; std::atomic<bool> kompakt { false };
    std::atomic<double> tiefsterTon { 0 };       // Hz typed by hand, 0 = from Level or E1
    void geaendert() { stand.fetch_add (1, std::memory_order_release); }

    // free automation places
    int freiZiel (int platz) const { return freie[(size_t) platz].load(); }                // module * 256 + extra value, -1 = empty
    int freiFuer (int modul, int zusatz) const;  // place or -1
    int belegeFrei (int modul, int zusatz);
    void loeseFrei (int platz);

    bool quelleErreichbar (int modul) const;     // the module it listens to is calculated before it
    std::unique_ptr<juce::ThreadPool> pool;      // small calculations for the window, exists once the window was open

    // memory
    struct Stand
    {
        std::array<float, reglerZahl> n {}; std::array<std::array<double, Dyn::zEnde>, Dyn::module> z {}; std::array<int, Dyn::module> ordnung {}; std::array<double, Dyn::wege> weg {};
        std::array<int, Dyn::frei> frei {}; bool pol[2] {}; int exportQ = 0; bool operator== (const Stand&) const = default;
    };
    Stand jetzt() const;
    void lade (const Stand&, bool globales = true);
    static Stand start();
    static juce::String alsText (const Stand&);
    static bool ausText (const juce::String&, Stand&);
    void merkeStand();                           // a history step, if something changed
    bool kannZurueck() const { return stelle > 0; }
    bool kannVor() const { return stelle + 1 < (int) verlauf.size(); }
    void zurueck(); void vor();
    int abPlatz() const { return ab; }
    void wechsleAB(); void kopiereAB();

    // makeup
    void starteMakeup (int modul);
    void beendeMakeup (bool uebernehmen);
    int makeupModul() const { return makeup; }
    double makeupBisher() const { return makeupDb.load(); }

    // MIDI learn
    void lerneController (int index) { lerntCc.store (index); }
    int lerntController() const { return lerntCc.load(); }
    int controllerFuer (int index) const { for (int i = 0; i < 128; ++i) if (ccZiel[(size_t) i].load() == index) return i; return -1; }
    void vergissController (int index) { for (auto& c : ccZiel) if (c.load() == index) c.store (-1); }

    // ------------------------------------------------------------------ learned song
    std::unique_ptr<Lernwerk> lern; std::atomic<int> klangart { -1 };        // -1 = as Level says
    std::atomic<double> eigenesFenster { 0 };                                // dB, 0 = from Level or the kind of instrument
    int klangartJetzt() const; double fensterJetzt (bool& ausLevel) const; std::set<int> gewollteWarnungen;     // message thread
    Dyn::KettenWerte kettenWerte() const; Lernwerk::Quelle lernQuelle() const;
    const Dyn::KettenWerte& rechenWerte() const { return w; }              // what the audio thread uses, only for tests
    std::atomic<bool> karteStimmt { true };                                  // false: what arrives does not fit to the map, the live detection has taken over
    void passeSchwelleAn (int modul);                                        // the first turn of the ratio puts the threshold to the working level

    // ------------------------------------------------------------------ for the window
    Dyn::Kette kette;
    std::atomic<bool> fensterOffen { false }, laeuft { false }, ungueltig { false };
    struct Spalte { std::atomic<float> ein, aus, gr, sek; std::atomic<float> m[Dyn::module]; };     // peaks in dB
    static constexpr int spalten = 32768, jeSekunde = 1000, songSpalten = 72000;                    // 32 s fine, 2 hours with 10 per second
    std::unique_ptr<Spalte[]> bildSpeicher; std::atomic<Spalte*> verlaufBild { nullptr };            // only after the window was open once
    void oeffneBild() { if (! bildSpeicher) { bildSpeicher.reset (new Spalte[(size_t) spalten]); for (int i = 0; i < spalten; ++i) { auto& s = bildSpeicher[(size_t) i]; s.ein = s.aus = -200; s.gr = 0; s.sek = -1; for (auto& m : s.m) m = 0; } verlaufBild.store (bildSpeicher.get()); } }
    std::atomic<std::int64_t> spalte { 0 };
    struct SongSpalte { std::atomic<float> ein { -200 }, gr { 0 }; };
    std::vector<SongSpalte> song { (size_t) songSpalten };
    std::atomic<double> sekunde { 0 }, tempo { 120 };
    std::atomic<float> spitzeEin[2] { -200, -200 }, spitzeAus[2] { -200, -200 };
    double rate() const { return fs; }
    int latenzPlay() const { return bau.latenz; }
    int feinJetzt() const { return 1 << bau.stufen; }
    juce::String feinText() const;
    double arbeitspegel (bool& ausLevel) const;  // dBFS
    juce::String spurname() const;
    int platzNummer() const { return platz; }
    void pruefeBau();                            // latency and oversampling as chosen now
    void testPunkt (int r, int sample, float n) { host.punkte.push_back ({ r, sample, n }); regler[(size_t) r]->setValue (n); }   // tests only: what the host would send
    double tonFuerBass (juce::String& woher) const;

private:
    template <typename T> void verarbeite (juce::AudioBuffer<T>&, juce::MidiBuffer&, bool bypass);
    void timerCallback() override;
    Dyn::Kette::Bau sollBau (bool export_) const;
    int stufen (int wahl, bool export_) const;
    void baueNeu();

    struct Host final : HostDaten
    {
        void spatzelinoProcessData (void* daten, int modus) override;
        struct Punkt { int regler, sample; float wert; };
        std::vector<Punkt> punkte; std::unordered_map<std::uint32_t, int> nummern;
    } host;
    const std::uint64_t besitzer = Verzeichnis::neueId(); int platz = -1;
    juce::String projektId { juce::Uuid().toString() }, instanzId { juce::Uuid().toString() };

    std::array<std::array<std::atomic<double>, Dyn::zEnde>, Dyn::module> zusatz_; std::array<std::atomic<int>, Dyn::module> ordnung; std::array<std::atomic<double>, Dyn::wege> weg; std::array<std::atomic<int>, Dyn::frei> freie;
    std::atomic<unsigned> stand { 1 }; unsigned standGelesen = 0; std::array<float, reglerZahl> gelesen {};

    // audio thread
    double fs = 48000; Dyn::Kette::Bau bau; bool bauExport = false; Dyn::KettenWerte w; std::atomic<bool> neustart { false };
    std::uint32_t notenZahl[128] {}; float notenStaerke[128] {}; double ppqFrei = 0;
    void uebernimm (int index, float n); void uebernimmAlles();
    struct Sammel { double ein = 0, aus = 0, gr = 0; double m[Dyn::module] {}; int n = 0; } sammel; int spaltenLaenge = 120; double songEin = 0, songGr = 0; int songNr = -1;

    std::vector<Stand> verlauf; int stelle = -1; int ab = 0; std::optional<Stand> anderer;
    int makeup = -1; std::atomic<double> makeupDb { 0 };
    std::array<std::atomic<int>, 128> ccZiel; std::array<std::atomic<int>, 128> ccWert; std::atomic<int> lerntCc { -1 };
    int uhr = 0; mutable std::mutex levelSchloss; mutable juce::String levelInstrument; mutable double levelErlaubt = 0; mutable juce::uint32 levelGelesen = 0; void liesLevel() const;
    struct Vergleich { double live = 0, karte = 0; int ms = -1, schlecht = 0, gut = 0; bool stimmt = true; double db = 0; } vgl; std::int64_t letztePos = -1; bool regelungPasst = false;     // audio thread: does the map still fit?
    void vergleicheKarte (const Dyn::Gelerntes&) noexcept;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Prozessor)
};
}
