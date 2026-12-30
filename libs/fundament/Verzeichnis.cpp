#include "Verzeichnis.h"
#include <type_traits>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#else
 #include <fcntl.h>
 #include <sys/mman.h>
 #include <sys/stat.h>
 #include <unistd.h>
#endif

namespace Verzeichnis
{
static_assert (std::is_standard_layout_v<Kopf>);
static_assert (std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<double>::is_always_lock_free);

namespace
{
    constexpr std::uint32_t lebtMs = 3000, totMs = 10000;

    std::uint32_t seit (std::uint32_t dann)
    {
        const auto d = (std::int32_t) (juce::Time::getMillisecondCounter() - dann);
        return d < 0 ? 0u : (std::uint32_t) d;
    }

    struct Abbild
    {
        Kopf* k = nullptr;
        bool geteilt = false;
        juce::HeapBlock<char> privat;

        Abbild()
        {
            const auto g = sizeof (Kopf);
           #if JUCE_WINDOWS
            const auto name = "Local\\SpatzelinoFundament_v" + juce::String (version);
            if (auto h = CreateFileMappingW (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, (DWORD) ((unsigned long long) g >> 32), (DWORD) (g & 0xffffffffu), name.toWideCharPointer()))
                k = static_cast<Kopf*> (MapViewOfFile (h, FILE_MAP_ALL_ACCESS, 0, 0, g));   // stays open until the process ends
           #else
            const auto name = "/spatzelino_fundament_v" + juce::String (version);
            if (const int fd = shm_open (name.toRawUTF8(), O_CREAT | O_RDWR, 0600); fd >= 0)
            {
                struct stat st {};
                if (fstat (fd, &st) == 0 && ((size_t) st.st_size >= g || ftruncate (fd, (off_t) g) == 0))
                    if (void* v = mmap (nullptr, g, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); v != MAP_FAILED)
                        k = static_cast<Kopf*> (v);
                close (fd);
            }
           #endif
            geteilt = k != nullptr;
            if (geteilt)
            {
                std::uint32_t leer = 0;
                if (k->kennzahl.compare_exchange_strong (leer, kennzahl))
                    beschrifte (g);
                else
                    for (int i = 0; i < 400 && k->bereit.load (std::memory_order_acquire) == 0; ++i)
                        juce::Thread::sleep (1);
                if (k->version.load() != version || k->groesse.load() != g || k->bereit.load() == 0)
                    geteilt = false;
            }
            if (! geteilt)
            {
                privat.calloc (g);
                k = reinterpret_cast<Kopf*> (privat.getData());
                beschrifte (g);
            }
        }
        void beschrifte (size_t g)
        {
            k->kennzahl.store (kennzahl);
            k->version.store (version);
            k->groesse.store ((std::uint64_t) g);
            k->bereit.store (1, std::memory_order_release);
        }
    };
    Abbild& abbild() { static Abbild a; return a; }

    // all fields are lock-free atomics of trivially copyable types: zero bytes are the start value
    void leere (Platz& p)
    {
        for (auto* t : { &p.projektId, &p.instanzId }) t->schreibe ("");
        for (auto* t : { &p.kanalUid, &p.kanalName, &p.kanalBereich }) t->schreibe ("");
        p.hostName.schreibe (""); p.akkordText.schreibe (""); p.skalenText.schreibe ("");
        for (auto* a : { &p.ausProjektGeladen, &p.kanalMeldungen, &p.kanalFelder, &p.ort, &p.abtastrate, &p.blockgroesse, &p.bits, &p.kanaele, &p.laeuft, &p.nimmtAuf,
                         &p.taktZaehler, &p.taktNenner, &p.kontextFelder, &p.akkordFeldBloecke, &p.akkordGrundton, &p.akkordBass, &p.akkordMaske,
                         &p.akkordEreignisse, &p.skalenEreignisse, &p.notenEreignisse }) a->store (0);
        for (auto* a : { &p.laufzeitId, &p.kanalIndex, &p.bereichIndex, &p.bloecke, &p.bloeckeLive, &p.bloeckeVorab, &p.bloeckeOffline, &p.position, &p.folge }) a->store (0);
        for (auto* a : { &p.hostZeiger, &p.handlerZeiger, &p.kanalHash }) a->store (0);
        for (auto& s : p.stimmenPlatz) s.store (0);
        p.art.store (0);
        for (auto& w : p.werte) w.store (0);
        p.farbe.store (0); p.tempo.store (0); p.ppq.store (0);
    }
}

Kopf& kopf()            { return *abbild().k; }
bool wirklichGeteilt()  { return abbild().geteilt; }

std::int32_t eigenerProzess()
{
   #if JUCE_WINDOWS
    return (std::int32_t) GetCurrentProcessId();
   #else
    return (std::int32_t) getpid();
   #endif
}

std::uint64_t neueId()
{
    const auto u = juce::Uuid();
    std::uint64_t r = 0;
    for (int i = 0; i < 8; ++i) r = (r << 8) | (std::uint64_t) (u.getRawData()[i] ^ u.getRawData()[i + 8]);
    return r != 0 ? r : 1;
}

std::uint64_t hash (const juce::String& s)
{
    std::uint64_t h = 1469598103934665603ull;            // FNV-1a
    for (auto* c = s.toRawUTF8(); *c != 0; ++c) h = (h ^ (std::uint64_t) (unsigned char) *c) * 1099511628211ull;
    return s.isEmpty() ? 0 : (h != 0 ? h : 1);
}

bool lebt (const Platz& p) { return p.besitzer.load() != 0 && seit (p.herzschlag.load()) < lebtMs; }

int belege (std::uint64_t besitzer)
{
    auto& k = kopf();
    for (int runde = 0; runde < 2; ++runde)              // first free places, then those of crashed programs
        for (int i = 0; i < maxPlaetze; ++i)
        {
            auto& p = k.plaetze[i];
            auto jetzt = p.besitzer.load();
            if (jetzt == 0 || (runde == 1 && seit (p.herzschlag.load()) > totMs))
            {
                if (jetzt == 0) p.herzschlag.store (juce::Time::getMillisecondCounter());
                if (p.besitzer.compare_exchange_strong (jetzt, besitzer))
                {
                    p.herzschlag.store (juce::Time::getMillisecondCounter());
                    leere (p);
                    p.prozess.store (eigenerProzess());
                    return i;
                }
            }
        }
    return -1;
}

void gibFrei (int platz, std::uint64_t besitzer)
{
    if (juce::isPositiveAndBelow (platz, maxPlaetze))
        kopf().plaetze[platz].besitzer.compare_exchange_strong (besitzer, 0);
}

void meldeBlock (int platz, std::int64_t projektPosition, bool laeuft) noexcept
{
    auto& k = kopf();
    auto& ich = k.plaetze[platz];
    const auto folge = k.aufrufZaehler.fetch_add (1) + 1;
    const auto kanal = ich.kanalHash.load (std::memory_order_relaxed);

    // Who of my channel has already processed this position or a later one since my last block?
    // Behind an insert with latency Cubase reports an earlier position, so "exactly the same" is not enough (measured 30.12.2026).
    // Those after me are still at the previous block, so their position is smaller than mine.
    // (while stopped every block has the same position, so only a running project counts)
    // a jump back (loop, new start) gives no vote: then the previous block lies later than this one
    if (laeuft && kanal != 0 && projektPosition >= ich.position.load (std::memory_order_relaxed))
    {
        int vorMir = 0;
        const auto meineLetzte = ich.folge.load (std::memory_order_relaxed);
        for (int i = 0; i < maxPlaetze; ++i)
        {
            const auto& p = k.plaetze[i];
            if (i != platz && p.besitzer.load (std::memory_order_relaxed) != 0 && p.kanalHash.load (std::memory_order_relaxed) == kanal
                && p.prozess.load (std::memory_order_relaxed) == ich.prozess.load (std::memory_order_relaxed)
                && p.position.load (std::memory_order_acquire) >= projektPosition && p.folge.load (std::memory_order_relaxed) > meineLetzte)
                ++vorMir;
        }
        const int platzInKette = juce::jmin (vorMir, 15);
        // old votes fade, so that moving an insert is noticed after a few seconds
        if (ich.stimmenPlatz[platzInKette].fetch_add (1, std::memory_order_relaxed) >= 400)
            for (auto& s : ich.stimmenPlatz) s.store (s.load (std::memory_order_relaxed) / 4, std::memory_order_relaxed);
    }
    ich.folge.store (folge, std::memory_order_relaxed);
    ich.position.store (projektPosition, std::memory_order_release);
}

Reihenfolge reihenfolge (const Platz& p)
{
    Reihenfolge r;
    int beste = 0;
    for (int i = 0; i < 16; ++i)
    {
        const auto s = p.stimmenPlatz[i].load();
        r.stimmen += s;
        if (s > beste) { beste = s; r.nummer = i + 1; }
    }
    if (r.stimmen > 0) r.prozent = (int) ((std::int64_t) beste * 100 / r.stimmen);
    return r;
}
}
