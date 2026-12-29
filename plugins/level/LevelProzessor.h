#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "fundament/HostDaten.h"
#include "fundament/Spurdaten.h"
#include "klangkern/Fahrt.h"
#include "Verbund.h"
#include "Vorlagen.h"
#include <set>

// Spatzelino Level: measure, fixed gain, ride along the song position, silence in pauses.
// Basic rules: without a click the sound never changes; at 0 dB the samples are not touched at all.
class LevelProzessor final : public juce::AudioProcessor, private juce::Timer, private juce::AudioProcessorValueTreeState::Listener
{
public:
    static constexpr int klangversion = 1;       // raise it only if the sound of old projects would change

    LevelProzessor();
    ~LevelProzessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override           { verarbeite (b, false); }
    void processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer&) override          { verarbeite (b, false); }
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override   { verarbeite (b, true); }
    void processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer&) override  { verarbeite (b, true); }
    bool supportsDoublePrecisionProcessing() const override { return true; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypass; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Spatzelino Level"; }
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
    // For the window (message thread)
    juce::AudioProcessorValueTreeState werte;
    double wert (const char* id) const { return (double) werte.getRawParameterValue (id)->load(); }

    void lerneNeu (bool nurAbschnitt = false);   // waits for playback, then measures. Section: everything that is not played stays
    void beendeLernen();
    bool lernt() const noexcept { return lerner.laeuft(); }
    bool vorlaeufig() const noexcept { return lerner.laeuft(); }
    bool hatGelernt() const noexcept { return lerner.ende() > 0; }
    bool spielt() const noexcept { return laeuft.load(); }
    bool filterGeaendert() const;                // low cut or S sounds changed after learning
    Pegel::Ergebnis ergebnis() const;            // calculated from the learned points and the controls
    bool wendeAn();                              // sets the gain (or notes the pre-gain), false = locked or nothing to do
    double preGain() const noexcept { return preEingerechnet; }

    // What the user marks by hand. Never changed in place: every edit makes a new one, so undo is one pointer.
    struct Bearbeitung
    {
        std::vector<Pegel::Korrektur> hand; std::vector<Pegel::Songteil> teile; std::vector<double> offen;
        double messVon = 0, messBis = 0;         // measured section
        bool gewollt = false;                    // the whole track: no warnings, no ride
    };
    std::shared_ptr<const Bearbeitung> bearbeitung() const { return edits; }
    void bearbeite (std::function<void (Bearbeitung&)>);        // makes a history step

    // The learned data that is in use. A new learning replaces it only after "Anwenden".
    struct Gelernt
    {
        std::unique_ptr<Pegel::Lerner> punkte;   // the curve comes from these
        std::unique_ptr<Pegel::Lerner> eigene; juce::MemoryBlock eigeneGepackt;   // only in a group: this track alone, for the comparison
         Pegel::Lerner::Filter filter; double gain = 0; int stand = 0;
        std::vector<float> musik;                // loudness of the other tracks when "Anwenden" was pressed, dB per second
        juce::MemoryBlock gepackt;
        Pegel::Analyse analyse; double empfindlichkeit = -1; bool lauterer = true;
    };
    std::shared_ptr<const Pegel::Fahrt> fahrt() const { return aktiveFahrt; }         // null = nothing applied
    std::shared_ptr<Gelernt> angewendet() const { return inBenutzung; }
    bool neuesNichtAngewendet() const { return hatGelernt() && ! lernt() && (inBenutzung == nullptr || inBenutzung->stand != datenStand.load()); }
    void rechneJetzt() { rechneKurve(); }
    void nimmKurveWeg();                         // back to the fixed gain only
    Pegel::FahrtVorgaben vorgaben (double gain) const;
    double atmerSuche() const;                   // sensitivity, negative = nobody breathes here
    std::shared_ptr<const Pegel::Fahrt> vorschau (double gain) const;   // what "Anwenden" would do
    Pegel::Ergebnis nachher (const Pegel::Fahrt&, double gain) const;   // measured again with the curve in it
    int lernStand() const { return datenStand.load(); }
    std::atomic<float> fensterMass { 1 };        // size of the window, saved in the project
    double lautheitsUnterschied() const;         // dB, after minus before, for a fair comparison

    enum Hoeren { normal, differenz, vorherGleichLaut };
    std::atomic<int> hoeren { normal };          // never saved, never in an export
    std::atomic<double> vorherFaktor { 1 };

    enum KurvenLage { keineKurve, kurveWirkt, keinePosition, nimmtAuf, passtNicht, steht, liveWirkt };
    enum AutoModus { autoAus, autoSchreiben, autoLesen };
    std::atomic<int> lage { keineKurve };
    std::atomic<float> jetztRide { 0 }, jetztOffen { 1 };
    std::atomic<double> jetztSekunde { 0 };
    std::atomic<int> passtNichtBei { -1 };       // second in the song where the track first differed

    // A/B memory
    int abPlatz() const noexcept { return ab; }
    void wechsleAB();
    void kopiereAB();

    // locks for single controls: a preset leaves them alone
    bool hatSchloss (const juce::String& id) const { return schloesser.count (id) > 0; }
    void setzeSchloss (const juce::String& id, bool an) { if (an) schloesser.insert (id); else schloesser.erase (id); }

    // presets
    void ladeVorlage (const juce::String& instrument, const juce::String& genre, const juce::String& eigenerName = {}, const Vorlagen::Werte* eigeneWerte = nullptr);
    void vergissVorlage() { vorlage = {}; kurveAlt.store (true); }     // back to manual, all values stay
    bool hatVorlage() const { return ! vorlage.werte.empty(); }
    juce::String vorlagenName() const;           // with "angepasst" if something was changed
    juce::String instrumentId() const { return vorlage.instrument; }
    juce::String genreId() const { return vorlage.genre; }
    bool abweichend (const juce::String& id) const;
    const Vorlagen::Werte& vorlagenWerte() const { return vorlage.werte; }
    Vorlagen::Werte jetzigeWerte() const;
    bool lerneReferenz (const juce::File&, juce::String& meldung);      // a good single track gives target and range

    // together with the other instances
    juce::String spurname() const;
    bool istBus() const { auto* i = Vorlagen::instrument (vorlage.instrument); return i != nullptr && juce::String (i->gruppe) == "Busse"; }
    int gruppe() const noexcept { return gruppenNr; }
    void setzeGruppe (int g) { gruppenNr = g; }
    void wendeAnInGruppe (double gain, const Pegel::Lerner& gemeinsam, const LevelProzessor& fuehrt);
    enum Rolle { normaleRolle, balanceRolle, abgleichRolle };           // the last two: second instance at the end of the chain
    int rolle() const noexcept { return meineRolle; }
    void setzeRolle (int r) { meineRolle = r; }
    Spurdaten::Daten spurdaten() const;          // for the other plugins
    const Pegel::Ergebnis& letztesErgebnis();    // cached
    juce::String warnung (const Pegel::Ergebnis&) const;                // the most important one

    bool gesperrt() const noexcept { return sperre; }
    void setzeSperre (bool s) { sperre = s; }

    // history: the window reports settled states, undo and redo walk through them
    void merkeStand();
    bool kannZurueck() const { return stelle > 0; }
    bool kannVor() const { return stelle + 1 < (int) verlauf.size(); }
    void zurueck();
    void vor();
    void setzeAllesZurueck();
    void rasteEin();                             // grid on: the knob shows the gain that is really used

    enum class Garantie { bitPerfekt, verlustfrei, eineRundung, stumm };
    Garantie garantie() const;

    std::atomic<bool> fensterOffen { false };
    std::atomic<float> pegelEin[2] {}, pegelAus[2] {};   // highest sample since the last look
    std::atomic<float> rmsEin { 0 };
    std::atomic<bool> ungueltig { false };       // the input delivered NaN or infinity: muted
    int platzNummer() const noexcept { return platz; }
    Pegel::Lerner lerner;

private:
    void timerCallback() override;
    template <typename T> void verarbeite (juce::AudioBuffer<T>&, bool umgangen);
    static juce::AudioProcessorValueTreeState::ParameterLayout parameter();
    double sollFaktor (bool umgangen) const noexcept;

    void parameterChanged (const juce::String&, float) override { kurveAlt.store (true); }
    void holeAngewendete();                      // nothing newer there: the applied points are the learned ones again
    void rechneKurve();                          // any thread but the audio thread (offline rendering may)
    void setzeFahrt (std::shared_ptr<const Pegel::Fahrt>);
    template <typename T> void spieleKurve (juce::AudioBuffer<T>&, int kanaele, const Pegel::Fahrt*, double fest, std::int64_t pos, bool mitRide, bool mitPausen, bool mitHand);
    template <typename T> void spieleLive (juce::AudioBuffer<T>&, int kanaele, double fest);
    template <typename T> void bassAusgleich (juce::AudioBuffer<T>&, int kanaele, const Pegel::Fahrt&, std::int64_t pos);
    std::vector<float> andereSpuren() const;
    void schreibeAutomation();
    template <typename T> void vergleiche (const juce::AudioBuffer<T>&, int kanaele, const Pegel::Fahrt&, std::int64_t pos, bool stumm);
    juce::MemoryBlock packe (const Pegel::Lerner&) const;
    void schreibe (juce::XmlElement&, const Pegel::Lerner&, const Pegel::Lerner::Filter&, const juce::MemoryBlock&) const;
    bool lies (const juce::XmlElement&, Pegel::Lerner&, Pegel::Lerner::Filter&) const;

    struct Vorlage { juce::String instrument, genre, name; Vorlagen::Werte werte; bool operator== (const Vorlage&) const = default; };
    std::atomic<double> versatz { 0 };           // dB, pre-gain entered in Cubase after the applied points were learned and already learned anew
    struct Stand
    {
        std::vector<float> w; double pre; double versatz {}; std::shared_ptr<Gelernt> g; std::shared_ptr<const Bearbeitung> b; Vorlage v {};
        bool operator== (const Stand& o) const { return w == o.w && v == o.v && juce::exactlyEqual (pre, o.pre) && juce::exactlyEqual (versatz, o.versatz) && g == o.g && b == o.b; }
    };
    Stand jetzt() const;
    void stelleHer (const Stand&);

    HostDaten hostDaten;
    const std::uint64_t besitzer = Verzeichnis::neueId();
    int platz = -1;
    juce::AudioProcessorParameter* bypass = nullptr;
    std::atomic<float>* pGain = nullptr; std::atomic<float>* pRaster = nullptr; std::atomic<float>* pBypass = nullptr; std::atomic<float>* pRide = nullptr; std::atomic<float>* pStille = nullptr; std::atomic<float>* pLive = nullptr; std::atomic<float>* pBassHz = nullptr; std::atomic<float>* pAutoModus = nullptr; std::atomic<float>* pAutoRide = nullptr;
    std::atomic<float>* pL[8] {};               // controls of the live mode

    juce::CriticalSection zustandSperre;
    juce::String projektId = juce::Uuid().toDashedString(), instanzId = juce::Uuid().toDashedString();
    std::atomic<double> preEingerechnet { 0 };
    std::atomic<bool> sperre { false };
    Pegel::Lerner::Filter gelerntMit;
    std::vector<Stand> verlauf; int stelle = -1;
    Stand abStand[2]; int ab = 0;
    std::set<juce::String> schloesser;
    Vorlage vorlage;
    std::atomic<int> gruppenNr { 0 }, meineRolle { 0 };
    Pegel::Ergebnis cache; std::vector<float> cacheFuer;
    std::shared_ptr<Gelernt> macheGelernt (const Pegel::Lerner& kurve, const Pegel::Lerner* eigene) const;

    std::shared_ptr<Gelernt> inBenutzung;
    std::shared_ptr<const Bearbeitung> edits = std::make_shared<Bearbeitung>();
    std::shared_ptr<const Pegel::Fahrt> aktiveFahrt;
    juce::CriticalSection rechenSperre;
    std::vector<std::shared_ptr<const Pegel::Fahrt>> alteFahrten;                     // freed when the audio thread has let go
    std::atomic<const Pegel::Fahrt*> fahrtFuerAudio { nullptr }, audioLiest { nullptr };
    std::atomic<bool> kurveAlt { false };

    // audio thread
    double faktor = 1, zielFest = 1, rest = 0, restSchritt = 0; int restLaenge = 0, rampenLaenge = 960;
    const Pegel::Fahrt* letzteFahrt = nullptr; int letzteArt = 0;
    std::int64_t erwartet = -1; bool lief = false;
    struct { Pegel::Leser ride, hand, pausen, atmer; } leser;
    struct { double q = 0, ride = 0, g = 1, g1 = 1, summe[2] {}, schnell = 0, stumm = 0; int z = 0; bool lief = false; } live;
    double tiefFilter[2] {}; Pegel::Leser bassLeser; bool schreibt = false;
    int vBlock = -1, vGezaehlt = 0; float vSpitze = 0; unsigned vFalsch = 0; int vAktiv = 0; bool vPasst = true;
    std::atomic<bool> frisch { true }; std::int64_t freieZeit = 0;
    std::atomic<bool> laeuft { false };
    std::atomic<std::int64_t> letztePosition { 0 };
    double rate = 48000;
    const Pegel::Fahrt* gemeldet = nullptr; int gemeldetSeit = 0; bool gemeldetFertig = true;
    bool warAmSpielen = false; int stillSeit = 0;
    juce::MemoryBlock gepackt; int gepacktFuer = -1; std::atomic<int> datenStand { 0 }; int uhr = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelProzessor)
};
