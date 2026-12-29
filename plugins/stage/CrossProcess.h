#pragma once

#include <juce_core/juce_core.h>
#include <atomic>
#include <cstdint>

// Shared memory between ALL Spatzelino instances on this computer, also across processes
// (DAWs that run plugins in separate sandboxes). One slot per instance holds identity,
// position, statistics, a command mailbox (so other processes can move it) and its
// timeline-stamped reverb-feed ring. If the operating system refuses shared memory,
// a process-local block with the same layout is used (everything works, just not
// across processes).
namespace Shm
{
    constexpr std::uint32_t magic       = 0x535A5354; // "SZST"
    constexpr std::uint32_t version     = 11;   // 2: height, 3: 8 buses, 4: status flags for the setup check, 5: named groups, 6: automation (envelope, motion flags, scene scope/curve)
    constexpr int maxSlots              = 128;
    constexpr int ringFrames            = 1 << 18;   // 0.34 s @ 768 kHz
    // used part of the ring: 2.7 s @ 48 kHz; the rest of the memory is never touched at normal rates
    constexpr int ringFramesFor (int sampleRate) { return sampleRate > 200000 ? ringFrames : ringFrames / 2; }
    constexpr int numBuses              = 8;
    constexpr int numSpecBands          = 10;        // octave bands 31 Hz .. 16 kHz
    constexpr int numScenes             = 16;
    constexpr int numGroups             = 16;        // groups 1..16 (0 = no group)

    // measured stereo image (see StereoImage.h), published by every track for every view
    constexpr int imageBins = 64;
    struct ImageInfo
    {
        std::atomic<std::int32_t> valid;
        std::atomic<float> centre, lo, hi, corr, anti, levelDb;
        std::atomic<float> hist[imageBins];
    };

    struct Slot
    {
        // identity / liveness
        std::atomic<std::uint64_t> ownerId;   // 0 = free
        std::atomic<std::int32_t>  pid;
        std::atomic<std::uint32_t> heartbeat; // ms counter
        std::atomic<std::int32_t>  mode;      // 0 track, 1 return, 2 preview
        std::atomic<std::uint32_t> nameSeq;   // seqlock for name (odd while writing)
        char name[64];
        std::atomic<std::uint32_t> colour;
        std::atomic<std::int32_t>  icon, group, groupMirror, locked, mute, solo, bus, sampleRate;

        // position (parameters) and effective position (after path / LFO)
        std::atomic<float> pan, distance, width, direction, size, spread, effPan, effDist;
        std::atomic<float> height, effHeight;   // elevation in degrees (-45 .. +45)
        std::atomic<float> hfShare;             // share of energy above 4 kHz (height cue strength)

        // statistics for analysis (smoothed): energies, bands of mid/side, spectrum of mid
        std::atomic<float> level, corr, eL, eR, eLR;
        std::atomic<float> bandMid[3], bandSide[3];
        std::atomic<float> spectrum[numSpecBands];

        // reverb feed: send level per bus (linear), distance for the pre-delay
        std::atomic<float> busGain[numBuses];
        std::atomic<float> sendDb[numBuses];        // send parameters (dB, -60 = off) for the send matrix
        std::atomic<std::int32_t> routing;          // 0 = Spatzelino feed, 1 = Cubase sends
        std::atomic<float> levelDb;                 // track level (Spatzelino fader)
        std::atomic<std::int32_t> flags;            // status for the setup check (Flag bits below)
        std::atomic<std::int32_t> connected;        // Hall-Return: number of tracks feeding it
        std::atomic<float> inputLevel;              // Hall-Return: level of the FX-channel input (Cubase sends)
        std::atomic<float> doubleScore;             // Hall-Return: similarity of input and Spatzelino feed (0..1)
        std::atomic<float> feedDistance;
        std::atomic<std::int32_t> sending;
        std::atomic<float> envDb;                   // fast input envelope (dB, peak per chunk) for envelope followers
        std::atomic<std::int32_t> motion;           // Motion bits below: what moves this source right now
        ImageInfo imgIn, imgOut;
        std::atomic<float> cpu;                     // share of one core this instance uses (0..1, smoothed)
        std::atomic<std::int32_t> blockSize;        // host block size of the last callback
        std::atomic<std::int32_t> lead;             // 1 = lead voice: others make room for it                    // stereo image BEFORE (input) and AFTER the plugin

        // command mailbox: other instances (any process) request changes
        std::atomic<std::uint32_t> cmdSeq;    // incremented after the values are written
        std::atomic<std::int32_t>  cmdMask;   // bit 0 pan, 1 distance, 2 direction, 3 mute, 4 solo, 5 lock, 6 width, 7 height,
                                              // 8 mono check off, 9 A/B off, 10 bus, 11 level
        std::atomic<float> cmdPan, cmdDistance, cmdDirection, cmdWidth, cmdHeight;
        std::atomic<std::int32_t> cmdMute, cmdSolo, cmdLock;
        std::atomic<float> cmdSend[numBuses];
        std::atomic<std::int32_t> cmdBus;           // mask 1024
        std::atomic<float> cmdLevel;                // mask 2048
        std::atomic<std::int32_t> cmdSendMask;      // bit per bus: new send value waiting

        // feed ring (written only by the owner's audio thread)
        std::atomic<std::int64_t> ringStart, ringEnd;
        std::atomic<std::int32_t> stampTimeline;
        std::atomic<std::uint32_t> ringEpoch;   // seqlock around a jump of ringStart/ringEnd (odd while resetting)
        std::atomic<std::int32_t> ringMask;     // frames in use - 1 (depends on the sample rate)
    };
    // reverb feed of one slot in 64 bit. Memory is only committed for slots that were in use.
    struct alignas (4096) Ring { double ton[2][ringFrames]; };

    // Slot::flags
    enum Flag
    {
        flagMonoCheck    = 1 << 0,    // mono check button on (output is mono!)
        flagCompare      = 1 << 1,    // A/B on (original is heard)
        flagPhaseFlipped = 1 << 2,    // phase guard flipped a band
        flagDoppler      = 1 << 3,    // Doppler on (+50 ms latency)
        flagLevelOff     = 1 << 4,    // track level at "off"
        flagSecondary    = 1 << 5,    // Hall-Return: bus already owned by another return
        flagCubaseSends  = 1 << 6,    // track: reverb via Cubase sends
        flagReverbOff    = 1 << 7,    // track: "Kein Hall"
        flagIrMissing    = 1 << 8,    // Hall-Return: convolution selected but no impulse response active
        flagHeightNoHf   = 1 << 9,    // track: height set but hardly any energy above 4 kHz
        flagNanCaught    = 1 << 10    // a non-finite sample was caught (the signal memory was reset)
    };

    struct BusInfo
    {
        std::atomic<std::uint64_t> owner;     // Hall-Return instance id, 0 = none
        std::atomic<std::uint32_t> tick;
        std::atomic<std::int32_t>  roomType;  // 0 Studio, 1 Club, 2 Saal, 3 Kirche, 4 custom
        std::atomic<float> roomW, roomD, roomH;
        std::atomic<std::int32_t>  material;
        std::atomic<float> preNearMs, preFarMs;
        std::atomic<std::int32_t> busType;    // 0 Raum, 1 Hall, 2 Plate, 3 Effekt
        std::atomic<float> distPrePct;        // how much the distance moves the pre-delay (0..100 %)
        std::atomic<float> distSendDb;        // send change at distance 100 % (dB)
        std::atomic<std::uint32_t> nameSeq;   // seqlock for the name (odd while writing)
        char name[48];                        // name of the FX channel (from Cubase)
    };

    // A named group (Schlagzeug, Streicher ...): shared by all members, in every process
    struct GroupInfo
    {
        std::atomic<std::uint32_t> nameSeq;   // seqlock for the name
        char name[40];
        std::atomic<float> levelDb;           // group fader: added to every member's level (dB)
        std::atomic<float> sendDb;            // added to every member's reverb sends (dB)
        std::atomic<std::int32_t> mute, solo, collapsed;
        std::atomic<std::uint32_t> colour;     // ARGB of every member on the stage, 0 = automatic (palette)
    };

    struct Header
    {
        std::atomic<std::uint32_t> magic, version;
        std::atomic<std::int32_t>  initialised;   // 1 after the first process has written the defaults (release)
        std::atomic<std::uint64_t> layoutSize;    // sizeof (Header) of the creator: guards against layout changes
        BusInfo bus[numBuses];
        std::atomic<float> listenerX, listenerY;
        std::atomic<std::int32_t>  activeScene;   // 0 none, 1..8
        std::atomic<std::uint32_t> sceneSeq;      // incremented on every recall
        std::atomic<std::int32_t>  sceneSaveScene;
        std::atomic<std::uint32_t> sceneSaveSeq;  // incremented on every "save scene"
        std::atomic<std::uint32_t> viewerMs;         // last time any window showed the stage (meters run only then)
        std::atomic<float>         sceneMorphMs;
        std::atomic<float>         sceneMorphBars;   // > 0: morph time in bars (tempo synced) instead of ms
        std::atomic<std::int32_t>  sceneMorphCurve;  // 0 smooth (S), 1 linear, 2 fast start, 3 slow start
        std::atomic<std::int32_t>  sceneSaveScope;   // what a save request stores (SceneScope)
        std::atomic<std::int32_t>  oscOwnerPid;
        GroupInfo group[numGroups + 1];           // index 1..16
        Slot slots[maxSlots];
        Ring ringe[maxSlots];                     // always last
    };

    // milliseconds since 'then', wrap-safe (32-bit counter wraps after 49.7 days); a time stamp
    // slightly in the future (written by another thread after 'now' was read) counts as 0
    inline std::int32_t msSince (std::uint32_t now, std::uint32_t then) { return juce::jmax (0, (std::int32_t) (now - then)); }

    // the parameter ids of the 8 reverb sends (one table for the whole plugin)
    inline constexpr const char* sendParamIds[8] = { "sendA", "sendB", "sendC", "sendD", "sendE", "sendF", "sendG", "sendH" };
    static_assert (numBuses == 8, "sendParamIds must list one id per bus");

    // The mapped region (created on first use)
    Header& region();
    bool isTrulyShared();            // false = process-local fallback
    std::int32_t currentPid();
    bool ringBereit (int slot);          // makes the ring memory of a slot usable (message thread), false = no memory
    bool processAlive (std::int32_t pid);   // false if no process with this id runs any more
    std::uint64_t newInstanceId();

    // Slot management (message thread)
    int  claimSlot (std::uint64_t ownerId);   // -1 if full
    void releaseSlot (int index, std::uint64_t ownerId);
    bool isAlive (const Slot&);              // heartbeat < 2 s

    // Name (seqlock)
    void writeName (Slot&, const juce::String&);
    juce::String readName (const Slot&);

    // Room bus helpers
    bool busAlive (int bus);
    void writeBusName (BusInfo&, const juce::String&);
    juce::String readBusName (const BusInfo&);
    // what moves a source (Slot::motion), shown on the stage
    enum MotionBits { motionAutomation = 1, motionLfo = 2, motionPath = 4, motionFollow = 8, motionMorph = 16, motionThrow = 32 };
    // what a scene stores and recalls
    enum SceneScope { scenePosition = 0, scenePositionShape = 1, sceneAll = 2, numSceneScopes };

    enum BusType { busRoom = 0, busHall, busPlate, busEffect, numBusTypes };
    juce::StringArray busTypeNames();
    juce::String busLabel (int bus);          // "A · Vocal Plate" (or "A · Plate" without name)

    // Groups
    void writeGroupName (int group, const juce::String&);
    bool tryGroupName (int group, juce::String& out);   // raw name ("" = none); false while it could not be read
    juce::String groupName (int group);       // "Gruppe 3" when no name is set
    int findGroup (const juce::String& name); // 0 = none with this name
    int freeGroup();                          // a group without living members and without a name, 0 = none
    bool groupHasMembers (int group, int except = -1);   // except: slot that does not count
}
