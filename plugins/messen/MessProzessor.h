#pragma once
#include <map>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "fundament/HostDaten.h"
#include "fundament/Spurdaten.h"
#include "messkern/Mischung.h"

// Spatzelino Messen: only looks. The sound passes untouched, bit for bit, with no latency.
// The one exception is the section "Hoeren" (mono, solo of a range, reference, test tone): it has to be
// switched on by hand, is never saved and never reaches an export.
class MessProzessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    MessProzessor();
    ~MessProzessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override           { verarbeite (b, false); }
    void processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer&) override          { verarbeite (b, false); }
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override   { verarbeite (b, true); }
    void processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer&) override  { verarbeite (b, true); }
    bool supportsDoublePrecisionProcessing() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Spatzelino Messen"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Standard"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &hostDaten; }

    //==============================================================================
    Mess::Messwerk kern;                         // hold kern.schloss while reading
    void holeAb();                               // moves the waiting sound into the core (worker, or audio thread in an export)

    // settings, message thread. Everything that belongs to the display lives in this tree.
    juce::ValueTree einst { "Einstellungen" };
    double zahl (const char* id, double sonst) const { return (double) einst.getProperty (id, sonst); }
    void setze (const char* id, const juce::var& w) { einst.setProperty (id, w, nullptr); uebernimm(); updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); }
    void uebernimm();                            // settings -> core
    void ruecksetzen() { kern.ruecksetzen(); }
    double tpGrenze() const { return zahl ("tpGrenze", -1); }
    double kammerton() const { return zahl ("kammerton", 440); }

    enum Hoeren { normal, mono, mitte, seite, links, rechts, bereich, referenz, vorher, testton };
    std::atomic<int> hoeren { normal };
    std::atomic<double> bereichVon { 100 }, bereichBis { 200 };
    std::atomic<double> hoerGain { 1 };          // reference or "before": equally loud
    enum Ton { sinus, sweep, weiss, rosa, impuls };
    std::atomic<int> tonArt { sinus }; std::atomic<double> tonHz { 1000 }, tonDb { -18 };

    struct Referenz
    {
        juce::String name, pfad; Mess::Klangbild bild; Mess::Werte werte; bool aktiv = true, fehlt = false;
        std::vector<float> verlauf;              // short-term loudness, 1 per second
        std::array<double, 12> chroma {}; double bpm = 0;
        std::shared_ptr<juce::AudioBuffer<float>> ton; double tonRate = 0;       // for listening, only in memory
        double marke = 0, schleifeBis = 0;
    };
    std::vector<std::shared_ptr<Referenz>> referenzen;
    void ladeReferenz (const juce::File&);       // in the background
    void ladeOrdner (const juce::File&);         // many songs become one target range
    void ladeSammlung();                         // built in: average of the music collection
    void gibZielWeiter();                        // target range as a file for the other plugins
    void entferneReferenz (int); int gewaehlteReferenz = 0;
    void hoereReferenz (bool an);
    std::atomic<int> refModus { 0 };             // 0 goes on, 1 always from the mark, 2 along with the song
    std::atomic<double> refSekunde { 0 }, springeZu { -1 };
    Mess::Klangbild zielbereich() const;         // all active references together
    std::atomic<int> laedt { 0 }, fortschritt { 0 }; juce::String letzteMeldung; int refStand = 0;

    // a file checked from start to end, faster than real time
    struct Datei { bool da = false; juce::String name, format; Mess::Werte w; std::vector<Mess::Zelle> song; std::vector<Mess::Welle> wellen; std::vector<Mess::Ereignis> ereignisse; double rate = 0, sekunden = 0, stillAnfang = 0, stillEnde = 0, gleich = 0; int bits = 0, kanaele = 0; Mess::Klangbild bild; std::array<double, 12> chroma {}; Mess::Tempo tempo;
        juce::String pfad, codec, dekodiert, tagGain; bool verlustfrei = false, tagDa = false; double tagDb = 0, gleichK[2] {}; juce::int64 bytes = 0, samples = 0; int bitsBenutzt = 0; Mess::Inhalt inhalt; std::vector<juce::uint8> fein[2]; static constexpr int feinN = 900; struct Ogg { int kbit; double spitze, lufs; bool aac = false; }; std::vector<Ogg> ogg; };
    static void oggProbe (const juce::File&, Datei&);      // encode for real and measure again
    std::shared_ptr<const Datei> datei; void pruefeDatei (const juce::File&);
    static bool analysiere (const juce::File&, Datei&, bool mitOgg, std::shared_ptr<juce::AudioBuffer<float>>* ton = nullptr, std::vector<Mess::Anschlag>* schlaege = nullptr);

    struct Eintrag { juce::String name, wert, hilfe; int farbe = 0; static juce::String u (const char* t) { return juce::String::fromUTF8 (t); } static juce::String u (const juce::String& t) { return t; } template <class N> Eintrag (const N& n, juce::String w, const char* h, int f) : name (u (n)), wert (std::move (w)), hilfe (u (h)), farbe (f) {} }; struct Gruppe { juce::String titel, warnung; std::vector<Eintrag> l; };       // farbe: 0 normal, 1 good, 2 look, 3 problem
    std::vector<Gruppe> analyseSong(); static std::vector<Gruppe> analyseDatei (const Datei&, double tpGrenze);
    std::map<std::string, std::string> ursachen; juce::uint32 ursachenZeit = 0;                          // which track is behind a hint, refreshed every 3 s
    struct Stand { juce::String name; juce::int64 zeit = 0; Mess::Werte w; Mess::Klangbild bild; };          // saved versions of the mix
    std::vector<Stand> staende; void merkeStand (const juce::String& name);
    struct Standbild { juce::String name; std::array<float, Mess::spalten> db; bool sichtbar = true; };
    std::vector<Standbild> standbilder;
    struct Teil { double ab; juce::String name; };
    std::vector<Teil> eigeneTeile; std::vector<Teil> teile() const;                                      // own ones, else the ones from Level

    // all tracks together, see Gesamtbild.cpp. Message thread only.
    struct Mischung { struct Spur { juce::String name, id; juce::Colour farbe; int rolle = 0; Mess::Werte w; std::shared_ptr<const std::vector<Mess::Zelle>> song; double db = 0; bool sicher = false; }; std::vector<Spur> l; double guete = 0; bool hatSumme = false; std::vector<Mess::Mixspur> spuren() const; };
    static std::shared_ptr<const Mischung> mischung (bool frisch = false); static bool istSumme (const juce::String&); int rolle() const;
    const Mess::Tempoverlauf& tempoverlauf (const std::vector<Mess::Anschlag>&); Mess::Tempoverlauf tempoV; double tempoStand = -1; juce::uint32 tempoWann = 0, tempoPause = 0;      // refreshed at most every 3 s
    static double vorschlag (const Mess::Rollenwert&); void gibBalanceWeiter (const Mischung&, const std::array<Mess::Rollenwert, Mess::rollenZahl>&) const;
    struct Songkarte { int ton = -1; double bpm = 0; }; static Songkarte songkarte(); void setzeSongkarte (Songkarte);      // key 0..11 major, 12..23 minor; agreed on by hand, valid for all tracks

    // the other instances of this project
    static std::vector<MessProzessor*> alle();
    juce::String spurname() const; juce::Colour farbe() const; juce::int64 kanalNr() const;
    juce::String instanz() const { return instanzId; }
    int platzNummer() const noexcept { return platz; }
    std::atomic<MessProzessor*> vorherQuelle { nullptr };                                                // compare the chain with this instance
    std::atomic<int> vorherVersatz { 0 };
    void waehleVorher (MessProzessor*);
    static constexpr int sendLaenge = 1 << 17;
    std::unique_ptr<std::atomic<float>[]> sendung[2]; std::atomic<int> zuhoerer { 0 }; std::atomic<std::int64_t> gesendetBis { 0 };

    // blind test between "now" and the reference or "before"
    struct Blind { bool laeuft = false; int runde = 0, richtig = 0, was = 0, mit = vorher; } blind;
    void blindStart (int mit); void blindAntwort (int was);

    std::vector<Mess::Hinweis> pruefung();       // the check of what was heard so far
    juce::String berichtText(); juce::String berichtHtml(); juce::String berichtCsv();
    static juce::File ordner();

    std::atomic<int> fenster { 0 }; int fensterB = 1240, fensterH = 780;
    std::atomic<bool> spielt { false };

private:
    void timerCallback() override;
    template <typename T> void verarbeite (juce::AudioBuffer<T>&, bool umgangen);
    template <typename T> void hoerbar (juce::AudioBuffer<T>&, std::int64_t pos);
    void loeseVorher(); int zielStand = -1;

    HostDaten hostDaten;
    const std::uint64_t besitzer = Verzeichnis::neueId();
    int platz = -1;
    juce::String projektId = juce::Uuid().toDashedString(), instanzId = juce::Uuid().toDashedString();
    juce::CriticalSection zustand;

    static constexpr int ringGroesse = 1024;
    std::unique_ptr<Mess::Stueck[]> ring; std::atomic<std::uint32_t> geschrieben { 0 }, gelesen { 0 }; std::atomic<std::int64_t> verloren { 0 };
    std::mutex leseSchloss;
    double rate = 48000; std::int64_t frei = 0, erwartet = -1; bool lief = false, luecke = true;

    // listening, audio thread
    double anteil = 0; int hoertGerade = normal; double fG = 1; Mess::Bq bf[2][4]; double fVon = 0, fBis = 0; double refPos = 0, tonPhase = 0, rosa_[2][7] {}; std::int64_t tonZeit = 0; juce::Random zufall; bool refLief = false;
    std::atomic<Referenz*> refFuerAudio { nullptr }; std::vector<std::shared_ptr<Referenz>> gehalten; std::atomic<int> audioDrin { 0 };
    std::unique_ptr<juce::ThreadPool> aufgaben; juce::ThreadPool& pool();
    int uhr = 0;
    JUCE_DECLARE_WEAK_REFERENCEABLE (MessProzessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MessProzessor)
};
