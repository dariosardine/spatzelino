#include "CrossProcess.h"
#include <new>
#include <cstring>
#include <thread>
#include <cerrno>
#include <cstddef>
#if ! JUCE_WINDOWS
 #include <signal.h>
#endif
#include <type_traits>

#if JUCE_WINDOWS
 #include <windows.h>
#else
 #include <sys/mman.h>
 #include <sys/stat.h>
 #include <fcntl.h>
 #include <unistd.h>
#endif

namespace Shm
{
namespace
{
    // The layout is shared between processes: every atomic must be lock-free and address-free
    // (true for x64 / arm64 with MSVC, clang and gcc), the header a standard-layout type.
    static_assert (std::atomic<std::uint64_t>::is_always_lock_free, "shared memory needs lock-free 64-bit atomics");
    static_assert (std::atomic<std::int64_t>::is_always_lock_free, "shared memory needs lock-free 64-bit atomics");
    static_assert (std::atomic<std::uint32_t>::is_always_lock_free && std::atomic<std::int32_t>::is_always_lock_free, "lock-free 32-bit atomics");
    static_assert (std::atomic<float>::is_always_lock_free, "lock-free float atomics");
    static_assert (std::atomic<double>::is_always_lock_free, "lock-free double atomics");
    static_assert (std::is_standard_layout_v<Header>, "the shared header must be standard layout");
    static_assert (sizeof (std::atomic<float>) == sizeof (float), "atomic<float> must have the size of float");

    void writeDefaults (Header& h)
    {
        h.listenerX.store (0.0f);
        h.listenerY.store (0.0f);
        h.sceneMorphMs.store (1000.0f);
        h.sceneMorphBars.store (0.0f); h.sceneMorphCurve.store (0); h.sceneSaveScope.store (1);
        for (auto& b : h.bus)
        {
            b.roomType.store (1);
            b.roomW.store (15.0f); b.roomD.store (12.0f); b.roomH.store (5.0f);
            b.material.store (2);
            b.preNearMs.store (30.0f); b.preFarMs.store (0.0f);
            b.busType.store (0);
            b.distPrePct.store (100.0f);
            b.distSendDb.store (0.0f);
        }
        for (auto& g : h.group)
        {
            g.nameSeq.store (0); std::memset (g.name, 0, sizeof (g.name));
            g.levelDb.store (0.0f); g.sendDb.store (0.0f);
            g.mute.store (0); g.solo.store (0); g.collapsed.store (0); g.colour.store (0);
        }
    }

    struct Mapping
    {
        Header* header = nullptr;
        bool shared = false;
        void* privat = nullptr;           // lives until process exit (audio threads may still use it)
#if JUCE_WINDOWS
        HANDLE handle = nullptr;
#endif

        Mapping()
        {
            const size_t size = sizeof (Header);
#if JUCE_WINDOWS
            // only address space (SEC_RESERVE): the front part is committed here, a ring when its slot is claimed
            handle = CreateFileMappingW (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE | SEC_RESERVE,
                                         (DWORD) ((unsigned long long) size >> 32), (DWORD) (size & 0xffffffffu),
                                         L"Local\\SpatzelinoStageShm_v11");
            if (handle != nullptr)
            {
                void* view = MapViewOfFile (handle, FILE_MAP_ALL_ACCESS, 0, 0, size);
                if (view != nullptr && VirtualAlloc (view, offsetof (Header, ringe), MEM_COMMIT, PAGE_READWRITE) == nullptr)
                { UnmapViewOfFile (view); view = nullptr; }
                if (view != nullptr)
                {
                    header = static_cast<Header*> (view);
                    shared = true;
                }
            }
#else
            const int fd = shm_open ("/spatzelino_stage_v11", O_CREAT | O_RDWR, 0600);
            if (fd >= 0)
            {
                struct stat st {};
                bool ok = fstat (fd, &st) == 0;
                if (ok && (size_t) st.st_size < size)
                    ok = ftruncate (fd, (off_t) size) == 0;
                if (ok)
                {
                    void* view = mmap (nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
                    if (view != MAP_FAILED)
                    {
                        header = static_cast<Header*> (view);
                        shared = true;
                    }
                }
                close (fd);
            }
#endif
            if (header == nullptr)
            {
                usePrivate (size);
                return;
            }

            // A fresh region is all zero bytes (atomics of zero are valid). The first process wins
            // the magic and writes the defaults; the others wait until it has published them.
            std::uint32_t expected = 0;
            if (header->magic.compare_exchange_strong (expected, magic))
            {
                header->version.store (version);
                header->layoutSize.store ((std::uint64_t) size);
                writeDefaults (*header);
                header->initialised.store (1, std::memory_order_release);
                return;
            }
            if (expected == magic)
                for (int wait = 0; wait < 400 && header->initialised.load (std::memory_order_acquire) == 0; ++wait)
                    juce::Thread::sleep (1);   // the creator is still writing the defaults (normally < 1 ms)
            if (expected != magic || header->version.load() != version || header->layoutSize.load() != (std::uint64_t) size
                || header->initialised.load (std::memory_order_acquire) == 0)
                usePrivate (size);   // other version / layout (or a creator that died while initialising)
        }

        void usePrivate (size_t size)
        {
#if JUCE_WINDOWS
            privat = VirtualAlloc (nullptr, size, MEM_RESERVE, PAGE_READWRITE);
            if (privat != nullptr) VirtualAlloc (privat, offsetof (Header, ringe), MEM_COMMIT, PAGE_READWRITE);
#else
            privat = mmap (nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
            if (privat == MAP_FAILED) privat = nullptr;
#endif
            jassert (privat != nullptr);
            header = static_cast<Header*> (privat);
            shared = false;
            header->magic.store (magic);
            header->version.store (version);
            header->layoutSize.store ((std::uint64_t) size);
            writeDefaults (*header);
            header->initialised.store (1, std::memory_order_release);
        }
    };

    Mapping& mapping()
    {
        static Mapping m;
        return m;
    }
}

Header& region()        { return *mapping().header; }
bool isTrulyShared()    { return mapping().shared; }

bool ringBereit ([[maybe_unused]] int slot)
{
#if JUCE_WINDOWS
    return VirtualAlloc (&region().ringe[slot], sizeof (Ring), MEM_COMMIT, PAGE_READWRITE) != nullptr;
#else
    return true;
#endif
}

std::int32_t currentPid()
{
#if JUCE_WINDOWS
    return (std::int32_t) GetCurrentProcessId();
#else
    return (std::int32_t) getpid();
#endif
}

bool processAlive (std::int32_t pid)
{
    if (pid <= 0) return false;
#if JUCE_WINDOWS
    HANDLE h = OpenProcess (SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD) pid);
    if (h == nullptr)
        return GetLastError() == ERROR_ACCESS_DENIED;   // exists, but we may not open it
    const bool running = WaitForSingleObject (h, 0) == WAIT_TIMEOUT;
    CloseHandle (h);
    return running;
#else
    return kill ((pid_t) pid, 0) == 0 || errno == EPERM;
#endif
}

std::uint64_t newInstanceId()
{
    // pid + random bits + counter: unique even after a crash and pid reuse
    static std::atomic<std::uint32_t> counter { 0 };
    const auto pid = (std::uint64_t) (std::uint32_t) currentPid();
    const auto rnd = (std::uint64_t) (juce::Random::getSystemRandom().nextInt() & 0xffff);
    const auto id = (pid << 32) | (rnd << 16) | (std::uint64_t) ((++counter) & 0xffffu);
    return id != 0 ? id : 1;
}

bool isAlive (const Slot& s)
{
    return s.ownerId.load() != 0 && msSince (juce::Time::getMillisecondCounter(), s.heartbeat.load()) < 2000;
}

int claimSlot (std::uint64_t ownerId)
{
    auto& h = region();
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < maxSlots; ++i)
        {
            auto& s = h.slots[i];
            const auto now = juce::Time::getMillisecondCounter();
            std::uint64_t current = s.ownerId.load();
            const bool stale = current != 0 && msSince (now, s.heartbeat.load()) > 5000; // crashed / closed process
            if (current == 0)
                s.heartbeat.store (now);   // fresh heartbeat BEFORE the claim: nobody can mistake it for stale meanwhile
            if (current == 0 || (pass == 1 && stale))
                if (ringBereit (i) && s.ownerId.compare_exchange_strong (current, ownerId))
                {
                    // reset everything the previous owner left behind
                    s.pid.store (currentPid());
                    s.heartbeat.store (juce::Time::getMillisecondCounter());
                    s.ringEpoch.store ((s.ringEpoch.load() | 1u) + 1u);   // even (a crashed writer may have left it odd)
                    s.ringStart.store (0); s.ringEnd.store (0); s.ringMask.store (ringFramesFor (0) - 1);
                    s.stampTimeline.store (0);
                    s.sending.store (0);
                    s.cmdMask.store (0);
                    s.cmdSendMask.store (0);
                    for (auto& g : s.busGain) g.store (0.0f);
                    for (auto& d : s.sendDb) d.store (-60.0f);
                    s.mute.store (0); s.solo.store (0); s.locked.store (0); s.group.store (0); s.groupMirror.store (0);
                    s.flags.store (0); s.connected.store (0); s.level.store (0.0f);
                    s.envDb.store (-120.0f); s.motion.store (0);
                    s.imgIn.valid.store (0); s.imgOut.valid.store (0);
                    s.cpu.store (0.0f); s.blockSize.store (0); s.lead.store (0);
                    s.pan.store (0.0f); s.distance.store (0.0f); s.height.store (0.0f);
                    s.effPan.store (0.0f); s.effDist.store (0.0f); s.effHeight.store (0.0f);
                    s.nameSeq.store ((s.nameSeq.load() | 1u) + 1u);         // even (a crashed writer may have left it odd)
                    s.nameSeq.fetch_add (1);
                    std::memset (s.name, 0, sizeof (s.name));
                    s.nameSeq.fetch_add (1);
                    return i;
                }
        }
    return -1;
}

void releaseSlot (int index, std::uint64_t ownerId)
{
    if (index < 0 || index >= maxSlots)
        return;
    auto& s = region().slots[index];
    s.sending.store (0);
    s.solo.store (0);
    for (auto& g : s.busGain) g.store (0.0f);
    s.heartbeat.store (juce::Time::getMillisecondCounter());
    std::uint64_t expected = ownerId;
    s.ownerId.compare_exchange_strong (expected, 0);
}

void writeName (Slot& s, const juce::String& name)
{
    s.nameSeq.fetch_add (1); // odd: writing
    std::memset (s.name, 0, sizeof (s.name));
    name.copyToUTF8 (s.name, sizeof (s.name) - 1);
    s.nameSeq.fetch_add (1); // even: done
}

juce::String readName (const Slot& s)
{
    char copy[64];
    for (int attempt = 0; attempt < 4; ++attempt)
    {
        const auto before = s.nameSeq.load();
        if (before & 1u) { std::this_thread::yield(); continue; }
        std::memcpy (copy, s.name, sizeof (copy));
        std::atomic_thread_fence (std::memory_order_acquire);   // the copy happens before the re-check
        if (s.nameSeq.load() == before)
        {
            copy[63] = 0;
            return juce::String::fromUTF8 (copy);
        }
    }
    return {};
}

bool busAlive (int bus)
{
    const auto& b = region().bus[juce::jlimit (0, numBuses - 1, bus)];
    return b.owner.load() != 0 && msSince (juce::Time::getMillisecondCounter(), b.tick.load()) < 500;
}

void writeBusName (BusInfo& b, const juce::String& name)
{
    b.nameSeq.fetch_add (1);
    std::memset (b.name, 0, sizeof (b.name));
    name.copyToUTF8 (b.name, sizeof (b.name) - 1);
    b.nameSeq.fetch_add (1);
}

juce::String readBusName (const BusInfo& b)
{
    char copy[sizeof (BusInfo::name)];
    for (int attempt = 0; attempt < 4; ++attempt)
    {
        const auto before = b.nameSeq.load();
        if (before & 1u) { std::this_thread::yield(); continue; }
        std::memcpy (copy, b.name, sizeof (copy));
        std::atomic_thread_fence (std::memory_order_acquire);   // the copy happens before the re-check
        if (b.nameSeq.load() == before)
        {
            copy[sizeof (copy) - 1] = 0;
            return juce::String::fromUTF8 (copy);
        }
    }
    return {};
}

juce::StringArray busTypeNames()
{
    return { "Raum", "Hall", "Plate", "Effekt" };
}

juce::String busLabel (int bus)
{
    const char letters[] = "ABCDEFGH";
    juce::String label = juce::String::charToString ((juce::juce_wchar) letters[juce::jlimit (0, numBuses - 1, bus)]);
    if (! busAlive (bus))
        return label;
    const auto& b = region().bus[bus];
    auto name = readBusName (b).trim();
    if (name.isEmpty())
        name = busTypeNames()[juce::jlimit (0, numBusTypes - 1, b.busType.load())];
    return label + juce::String::fromUTF8 (" · ") + name;
}

//==============================================================================
void writeGroupName (int group, const juce::String& name)
{
    if (group < 1 || group > numGroups) return;
    auto& g = region().group[group];
    juce::String current;
    if (tryGroupName (group, current) && current == name.trim()) return;   // nothing to do (no needless writes)
    // writers are serialised: only the one that turns the counter from even to odd may write
    for (int spin = 0; spin < 1000; ++spin)
    {
        auto seq = g.nameSeq.load();
        if ((seq & 1u) == 0 && g.nameSeq.compare_exchange_weak (seq, seq + 1))
        {
            std::atomic_thread_fence (std::memory_order_release);
            std::memset (g.name, 0, sizeof (g.name));
            name.trim().copyToUTF8 (g.name, sizeof (g.name) - 1);
            g.nameSeq.store (seq + 2, std::memory_order_release);
            return;
        }
        std::this_thread::yield();
    }
    // a writer crashed mid-write (counter stuck odd): take over and repair the parity
    const auto seq = g.nameSeq.load() | 1u;
    std::memset (g.name, 0, sizeof (g.name));
    name.trim().copyToUTF8 (g.name, sizeof (g.name) - 1);
    g.nameSeq.store (seq + 1, std::memory_order_release);
}

bool tryGroupName (int group, juce::String& out)
{
    if (group < 1 || group > numGroups) return false;
    const auto& g = region().group[group];
    char copy[sizeof (GroupInfo::name)];
    for (int attempt = 0; attempt < 8; ++attempt)
    {
        const auto before = g.nameSeq.load (std::memory_order_acquire);
        if (before & 1u) { std::this_thread::yield(); continue; }
        std::memcpy (copy, g.name, sizeof (copy));
        std::atomic_thread_fence (std::memory_order_acquire);
        if (g.nameSeq.load() == before)
        {
            copy[sizeof (copy) - 1] = 0;
            out = juce::String::fromUTF8 (copy).trim();
            return true;
        }
    }
    return false;
}

juce::String groupName (int group)
{
    if (group < 1 || group > numGroups) return {};
    juce::String n;
    if (tryGroupName (group, n) && n.isNotEmpty()) return n;
    return juce::String ("Gruppe ") + juce::String (group);
}

bool groupHasMembers (int group, int except)
{
    for (auto& s : region().slots)
        if (&s - region().slots != except && isAlive (s) && s.mode.load() == 0 && s.group.load() == group) return true;
    return false;
}

int findGroup (const juce::String& name)
{
    for (int g = 1; g <= numGroups; ++g)
        if (groupName (g).equalsIgnoreCase (name)) return g;
    return 0;
}

int freeGroup()
{
    for (int g = 1; g <= numGroups; ++g)
        if (! groupHasMembers (g)) return g;
    return 0;
}
}
