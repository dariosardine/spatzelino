#pragma once

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <juce_osc/juce_osc.h>
#include <atomic>
#include <mutex>
#include <vector>
#include <map>
#include "CrossProcess.h"

class SpatzelinoStageProcessor;

// In-process registry of all Spatzelino instances plus a message-thread service that
// runs independently of open windows:
//   - publishes identity (name, colour, icon, group ...) into the shared memory slots
//   - applies commands from other processes (remote moves), MIDI CC and OSC messages
//   - scene save / recall with morphing
//   - undo / redo of all parameters of all tracks (automatic snapshots)
// Cross-process state (listener, rooms, scenes) lives in the shared memory header (Shm).
class SharedStage : private juce::Timer,
                    private juce::OSCReceiver::Listener<juce::OSCReceiver::MessageLoopCallback>
{
public:
    static SharedStage& get()
    {
        static SharedStage instance;
        return instance;
    }

    void add (SpatzelinoStageProcessor* p);
    void remove (SpatzelinoStageProcessor* p);

    // Message thread. The callback may call into the host (parameter changes), so the lock is
    // NOT held while it runs (no lock-order inversion with a host thread that removes an
    // instance); every element is re-checked before use.
    template <typename Fn>
    void forEach (Fn&& fn)
    {
        std::vector<SpatzelinoStageProcessor*> copy;
        {
            std::lock_guard<std::recursive_mutex> lock (mutex);
            copy = members;
        }
        for (auto* p : copy)
            if (isMember (p))
                fn (p);
    }

    template <typename Fn>
    bool tryForEach (Fn&& fn)
    {
        std::unique_lock<std::recursive_mutex> lock (mutex, std::try_to_lock);
        if (! lock.owns_lock())
            return false;
        for (auto* p : members)
            fn (p);
        return true;
    }

    template <typename Fn>
    bool withMember (SpatzelinoStageProcessor* p, Fn&& fn)
    {
        std::lock_guard<std::recursive_mutex> lock (mutex);
        if (std::find (members.begin(), members.end(), p) == members.end())
            return false;
        fn (p);
        return true;
    }

    bool isMember (SpatzelinoStageProcessor* p)
    {
        std::lock_guard<std::recursive_mutex> lock (mutex);
        return std::find (members.begin(), members.end(), p) != members.end();
    }

    SpatzelinoStageProcessor* findBySlot (int slot);

    // incremented whenever an instance is added or removed: views re-collect before they use
    // a processor pointer they remembered (the instance may have been deleted meanwhile)
    std::uint32_t generation() const { return membersGeneration.load(); }

    // parameter gestures of the editors (no undo snapshots while > 0)
    void beginGesture() { ++gestureDepth; }
    void endGesture()
    {
        int v = gestureDepth.load();
        while (v > 0 && ! gestureDepth.compare_exchange_weak (v, v - 1)) {}
    }

    // ---- shared editing options ----
    std::atomic<bool> snapToGrid { false };
    std::atomic<bool> showOverlap { true };
    std::atomic<bool> showImages { true };   // measured stereo image bands in both views

    // ---- undo / redo of all parameters (message thread) ----
    struct InstanceState
    {
        SpatzelinoStageProcessor* proc;
        std::vector<float> values;   // in the order of undoParamIds()
        bool locked;
        int group;
        bool mirror;
        juce::String extras;         // morph points, scenes, follower source
    };
    using Snapshot = std::vector<InstanceState>;
    std::vector<Snapshot> undoStack, redoStack;
    void commitUndoPoint();          // force a boundary now (before programmatic changes)
    bool undo();
    bool redo();
    static const std::vector<const char*>& undoParamIds();
    std::atomic<int> gestureDepth { 0 }; // > 0 while the user drags (no snapshots mid-gesture)

    // ---- scenes ----
    void saveScene (int scene, int scope = -1);   // 1..8, all tracks (all processes); scope -1 = the shared default
    void recallScene (int scene);    // morph over Shm header sceneMorphMs
    bool sceneHasData (int scene);

    // ---- OSC (one receiver per computer: the first process that can bind the port) ----
    bool oscEnabled() const { return oscOn; }
    // control panel level for all instances: Einfach (essentials) or Profi (everything); stored on this computer
    bool profiMode() const { return profi.load(); }
    void setProfiMode (bool on) { profi.store (on); saveSettings (false, true); }
    int oscPortNumber() const { return oscPort; }
    void setOsc (bool enabled, int port);
    juce::String oscStatus() const { return oscState; }

private:
    SharedStage();
    ~SharedStage() override;
    void timerCallback() override;
    void oscMessageReceived (const juce::OSCMessage&) override;
    void oscBundleReceived (const juce::OSCBundle&) override;
    void handleOsc (const juce::OSCMessage&);
    Snapshot takeSnapshot();
    void restore (const Snapshot&);
    bool sameState (const Snapshot&, const Snapshot&) const;
    void loadSettings();
    void saveSettings (bool osc, bool level);   // writes only the given keys (other programs keep theirs)
    juce::uint32 lastSettingsReadMs = 0;
    juce::uint32 lastAutoSetupMs = 0;

    std::recursive_mutex mutex;
    std::vector<SpatzelinoStageProcessor*> members;
    std::atomic<std::uint32_t> membersGeneration { 0 };
    juce::uint32 lastOscAttemptMs = 0;
    void releaseOsc();

    Snapshot committed, lastTick;
    juce::uint32 lastChangeMs = 0;
    bool pendingChange = false;

    std::uint32_t lastSceneSeq = 0;
    std::uint32_t lastSceneSaveSeq = 0;
    struct Morph { SpatzelinoStageProcessor* proc; float from[16], to[16]; int scope; };   // 16 = SpatzelinoStageProcessor::sceneValues
    std::vector<Morph> morphs;
    double morphStart = 0.0, morphLength = 0.0;
    int morphCurve = 0;
    static float morphShape (int curve, double t);

    juce::OSCReceiver osc;
    bool oscOn = false, oscConnected = false;
    int oscPort = 9010;
    std::atomic<bool> profi { true };
    juce::String oscState;
};
