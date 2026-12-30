#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <cstdint>

// Directory of all Spatzelino instances on this computer (shared memory, also across processes).
// Every instance owns one slot and is the only writer of it. Everything here is display data:
// it never changes sound (basic rule "only learned data changes the sound").
namespace Verzeichnis
{
    constexpr std::uint32_t kennzahl = 0x535A4642;   // "SZFB"
    constexpr std::uint32_t version  = 2;            // raise it with every change of the layout
    constexpr int maxPlaetze = 256;

    // Text that one thread writes and everybody reads without locks
    template <int N> struct Text
    {
        std::atomic<std::uint32_t> folge;            // odd while writing
        std::array<std::atomic<char>, (size_t) N> z;

        void schreibe (const char* utf8) noexcept    // real-time safe
        {
            const auto f = folge.load (std::memory_order_relaxed);
            folge.store (f + 1, std::memory_order_relaxed);
            std::atomic_thread_fence (std::memory_order_release);
            int i = 0;
            for (; i < N - 1 && utf8[i] != 0; ++i) z[(size_t) i].store (utf8[i], std::memory_order_relaxed);
            if (i == N - 1) while (i > 0 && ((unsigned char) utf8[i] & 0xc0) == 0x80) --i;   // do not cut a character in half
            for (; i < N; ++i) z[(size_t) i].store (0, std::memory_order_relaxed);
            folge.store (f + 2, std::memory_order_release);
        }
        juce::String lies() const
        {
            std::array<char, (size_t) N> k {};
            for (int versuch = 0; versuch < 50; ++versuch)
            {
                const auto a = folge.load (std::memory_order_acquire);
                if ((a & 1u) == 0)
                {
                    for (int i = 0; i < N; ++i) k[(size_t) i] = z[(size_t) i].load (std::memory_order_relaxed);
                    std::atomic_thread_fence (std::memory_order_acquire);
                    if (folge.load (std::memory_order_relaxed) == a) { k.back() = 0; return juce::String::fromUTF8 (k.data()); }
                }
                juce::Thread::yield();
            }
            return {};
        }
    };

    using I32 = std::atomic<std::int32_t>;
    using I64 = std::atomic<std::int64_t>;
    using U64 = std::atomic<std::uint64_t>;

    struct Platz
    {
        U64 besitzer;                    // 0 = free
        std::atomic<std::uint32_t> herzschlag;
        I32 prozess;
        Text<40> projektId, instanzId;   // stored in the Cubase project
        I32 ausProjektGeladen;           // 1 = the host has restored a state
        I32 art;                         // which plugin, see enum Art
        std::atomic<double> werte[16];   // display values of the plugin, meaning depends on the plugin
        U64 hostZeiger, handlerZeiger;   // only to compare: do instances of one project share them?
        Text<64> hostName;

        // channel information from the host
        I32 kanalMeldungen;              // how often the host has reported
        I32 kanalFelder;                 // which fields came (KanalFeld bits)
        Text<128> kanalUid, kanalName, kanalBereich;
        I64 laufzeitId, kanalIndex, bereichIndex;
        I32 ort;                         // 0 before the fader, 1 after, 2 as panner
        std::atomic<std::uint32_t> farbe;
        U64 kanalHash;                   // hash of the channel id, 0 = unknown

        // audio
        I32 abtastrate, blockgroesse, bits, kanaele;
        I64 bloecke, bloeckeLive, bloeckeVorab, bloeckeOffline;
        I64 position;                    // project time in samples of the last block
        I64 folge;                       // global call number of the last block
        I32 laeuft, nimmtAuf;
        std::atomic<double> tempo, ppq;
        I32 taktZaehler, taktNenner, kontextFelder;
        I32 stimmenPlatz[16];            // votes: how often was this instance the n-th of its channel

        // harmony
        I32 akkordFeldBloecke;           // blocks with a valid chord field
        I32 akkordGrundton, akkordBass, akkordMaske;
        I32 akkordEreignisse, skalenEreignisse, notenEreignisse;
        Text<48> akkordText, skalenText;
    };
    enum Art { artTestplugin = 1, artLevel = 2, artMessen = 3, artStage = 4, artDynamik = 5 };
    enum DynWert { dynGr, dynModule };       // dB of the whole chain, modules in use
    enum StageWert { stagePan, stageMeter, stageHoehe, stageBreite, stagePegel, stageArt, stageGruppe };   // %, m, degrees, %, dB, icon 1-10, 0 = none
    enum MessWert { messKurz, messGesamt, messSpitze, messKorrelation };   // LUFS short-term, LUFS integrated, dBTP, correlation
    enum LevelWert { levelGain, levelZiel, levelGemessen, levelStatus };   // status: 0 not learned, 1 learning, 2 provisional, 3 learned
    enum KanalFeld { feldName = 1, feldUid = 2, feldLaufzeit = 4, feldIndex = 8, feldFarbe = 16, feldBereich = 32, feldBereichIndex = 64, feldOrt = 128 };

    struct Kopf
    {
        std::atomic<std::uint32_t> kennzahl, version;
        U64 groesse;
        I32 bereit;
        I64 aufrufZaehler;
        Platz plaetze[maxPlaetze];
    };

    Kopf& kopf();
    bool wirklichGeteilt();              // false = the system refused shared memory
    std::uint64_t neueId();
    std::int32_t eigenerProzess();
    std::uint64_t hash (const juce::String&);

    int  belege (std::uint64_t besitzer);   // -1 = full
    void gibFrei (int platz, std::uint64_t besitzer);
    bool lebt (const Platz&);

    // Audio thread: stores position and call number, finds the place in the insert chain of the channel.
    void meldeBlock (int platz, std::int64_t projektPosition, bool laeuft) noexcept;
    struct Reihenfolge { int nummer = 0; int prozent = 0; std::int64_t stimmen = 0; };
    Reihenfolge reihenfolge (const Platz&);
}
