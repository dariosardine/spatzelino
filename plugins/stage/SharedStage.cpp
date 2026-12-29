#include "SharedStage.h"
#include "HeightModel.h"
#include "PluginProcessor.h"
#include "AutoSetup.h"

SharedStage::SharedStage()
{
    lastSceneSeq = Shm::region().sceneSeq.load();
    lastSceneSaveSeq = Shm::region().sceneSaveSeq.load();
    loadSettings();
}

SharedStage::~SharedStage()
{
    stopTimer();
    releaseOsc();
}

void SharedStage::releaseOsc()
{
    if (oscConnected)
    {
        osc.removeListener (this);
        osc.disconnect();
        oscConnected = false;
    }
    int expected = Shm::currentPid();
    Shm::region().oscOwnerPid.compare_exchange_strong (expected, 0);   // let another program take over
}

void SharedStage::add (SpatzelinoStageProcessor* p)
{
    bool first = false;
    {
        std::lock_guard<std::recursive_mutex> lock (mutex);
        first = members.empty();
        members.push_back (p);
        ++membersGeneration;
    }
    // the service timer runs only while instances exist (no timer / OSC port after the last one)
    if (first)
    {
        if (juce::MessageManager::existsAndIsCurrentThread())
            startTimerHz (30);
        else
            juce::MessageManager::callAsync ([] { auto& st = SharedStage::get(); if (! st.isTimerRunning()) st.startTimerHz (30); });
    }
}

void SharedStage::remove (SpatzelinoStageProcessor* p)
{
    std::lock_guard<std::recursive_mutex> lock (mutex);
    members.erase (std::remove (members.begin(), members.end(), p), members.end());
    ++membersGeneration;
    if (members.empty() && juce::MessageManager::existsAndIsCurrentThread())
    {
        stopTimer();
        releaseOsc();
        oscState = oscOn ? juce::String::fromUTF8 ("verbinde…") : juce::String ("aus");
    }
    for (auto* stack : { &undoStack, &redoStack })
        for (auto& snap : *stack)
            snap.erase (std::remove_if (snap.begin(), snap.end(), [p] (const InstanceState& s) { return s.proc == p; }), snap.end());
    committed.erase (std::remove_if (committed.begin(), committed.end(), [p] (const InstanceState& s) { return s.proc == p; }), committed.end());
    morphs.erase (std::remove_if (morphs.begin(), morphs.end(), [p] (const Morph& m) { return m.proc == p; }), morphs.end());
}

SpatzelinoStageProcessor* SharedStage::findBySlot (int slot)
{
    std::lock_guard<std::recursive_mutex> lock (mutex);
    for (auto* p : members)
        if (p->getSlotIndex() == slot)
            return p;
    return nullptr;
}

//==============================================================================
const std::vector<const char*>& SharedStage::undoParamIds()
{
    static const std::vector<const char*> ids {
        "pan", "distance", "height", "heightAmount", "earScale", "lfoHeightDepth", "width", "direction", "size", "radiation", "panLaw", "monoCheck", "profile", "keepLoudness", "erAmount",
        "erOn", "airOn", "proximityOn", "presenceOn", "transientOn", "narrowOn", "reverbTrim", "reverbOff",
        "sendA", "sendB", "sendC", "sendD", "sendE", "sendF", "sendG", "sendH", "reverbRouting", "level", "busType", "distPre", "distSend", "inputPreDelay", "monoBassOn", "monoBassFreq", "pseudoStereo", "bandWidthOn", "widthLow",
        "widthMid", "widthHigh", "xoverLow", "xoverHigh", "phaseGuardOn", "phaseGuardThreshold", "mute", "solo",
        "pathOn", "pathLength", "pathMode", "lfoOn", "lfoShape", "lfoRate", "lfoPanDepth", "lfoDistDepth", "lfoPhase",
        "dopplerOn", "dopplerAmount", "roomType", "roomW", "roomD", "roomH", "roomMaterial", "reverbEngine", "bus",
        "roomGain", "syncBuffer", "syncOffset", "preDelayNear", "preDelayFar", "crossfeed",
        "throwAmount", "throwTarget", "voxLead", "voxDuck", "inputBalance", "msDecode", "reverbSound", "morphOn", "morph", "followOn", "followTarget", "followAmount", "followSource", "followAttack", "followRelease",
        "followThreshold", "lfoFade", "lfoStart", "lfoSeed", "grpLevel", "grpSend", "grpMute", "listenerPosX", "listenerPosY" };
    return ids;
}

SharedStage::Snapshot SharedStage::takeSnapshot()
{
    Snapshot snap;
    const auto& ids = undoParamIds();
    std::lock_guard<std::recursive_mutex> lock (mutex);
    for (auto* p : members)
    {
        InstanceState st { p, {}, p->isLocked(), p->getGroup(), p->getGroupMirror(), p->getUndoExtras() };
        st.values.reserve (ids.size());
        for (auto* id : ids)
            st.values.push_back (p->apvts.getRawParameterValue (id)->load());
        snap.push_back (std::move (st));
    }
    return snap;
}

bool SharedStage::sameState (const Snapshot& a, const Snapshot& b) const
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].proc != b[i].proc || a[i].values != b[i].values || a[i].locked != b[i].locked
            || a[i].group != b[i].group || a[i].mirror != b[i].mirror || a[i].extras != b[i].extras)
            return false;
    return true;
}

void SharedStage::restore (const Snapshot& snap)
{
    const auto& ids = undoParamIds();
    std::lock_guard<std::recursive_mutex> lock (mutex);
    for (auto& st : snap)
    {
        if (std::find (members.begin(), members.end(), st.proc) == members.end())
            continue;
        for (size_t k = 0; k < ids.size() && k < st.values.size(); ++k)
            if (std::abs (st.proc->apvts.getRawParameterValue (ids[k])->load() - st.values[k]) > 0.0f)
                st.proc->setParameterValue (ids[k], st.values[k]);
        st.proc->setLocked (st.locked);
        st.proc->setGroup (st.group);
        st.proc->setGroupMirror (st.mirror);
        if (st.proc->getUndoExtras() != st.extras) st.proc->setUndoExtras (st.extras);
    }
}

void SharedStage::commitUndoPoint()
{
    JUCE_ASSERT_MESSAGE_THREAD
    auto now = takeSnapshot();
    if (! committed.empty() && ! sameState (now, committed))
    {
        undoStack.push_back (committed);
        if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
        redoStack.clear();
    }
    committed = std::move (now);
    pendingChange = false;
}

bool SharedStage::undo()
{
    JUCE_ASSERT_MESSAGE_THREAD
    commitUndoPoint();
    if (undoStack.empty())
        return false;
    redoStack.push_back (committed);
    auto snap = undoStack.back();
    undoStack.pop_back();
    restore (snap);
    committed = takeSnapshot();
    pendingChange = false;
    return true;
}

bool SharedStage::redo()
{
    JUCE_ASSERT_MESSAGE_THREAD
    commitUndoPoint();
    if (redoStack.empty())
        return false;
    undoStack.push_back (committed);
    auto snap = redoStack.back();
    redoStack.pop_back();
    restore (snap);
    committed = takeSnapshot();
    pendingChange = false;
    return true;
}

//==============================================================================
void SharedStage::saveScene (int scene, int scope)
{
    auto& h = Shm::region();
    if (scope >= 0) h.sceneSaveScope.store (juce::jlimit (0, Shm::numSceneScopes - 1, scope));
    scope = juce::jlimit (0, Shm::numSceneScopes - 1, h.sceneSaveScope.load());
    h.sceneSaveScene.store (juce::jlimit (1, Shm::numScenes, scene));
    // handled for the local instances right away; other processes pick it up in their timer
    lastSceneSaveSeq = h.sceneSaveSeq.fetch_add (1) + 1;
    forEach ([scene, scope] (SpatzelinoStageProcessor* p) { if (p->isTrackMode()) p->storeScene (scene, scope); });
}

float SharedStage::morphShape (int curve, double t)
{
    t = juce::jlimit (0.0, 1.0, t);
    switch (curve)
    {
        case 1:  return (float) t;                               // linear
        case 2:  return (float) (1.0 - (1.0 - t) * (1.0 - t));   // fast start
        case 3:  return (float) (t * t);                         // slow start
        default: return (float) (0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * t));   // smooth start and end
    }
}

bool SharedStage::sceneHasData (int scene)
{
    bool any = false;
    forEach ([&] (SpatzelinoStageProcessor* p) { float v[SpatzelinoStageProcessor::sceneValues]; if (p->getSceneValues (scene, v)) any = true; });
    return any;
}

void SharedStage::recallScene (int scene)
{
    auto& h = Shm::region();
    h.activeScene.store (juce::jlimit (0, Shm::numScenes, scene));
    h.sceneSeq.fetch_add (1);
}

//==============================================================================
void SharedStage::loadSettings()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Spatzelino Stage";
    o.filenameSuffix = ".settings";
    o.folderName = "Spatzelino Stage";
    o.osxLibrarySubFolder = "Application Support";
    juce::PropertiesFile props (o);
    oscOn = props.getBoolValue ("oscEnabled", false);
    oscPort = props.getIntValue ("oscPort", 9010);
    profi.store (props.getBoolValue ("profiMode", true));
}

void SharedStage::saveSettings (bool osc, bool level)
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Spatzelino Stage";
    o.filenameSuffix = ".settings";
    o.folderName = "Spatzelino Stage";
    o.osxLibrarySubFolder = "Application Support";
    juce::PropertiesFile props (o);   // reads the file: changes of other programs stay
    if (osc) { props.setValue ("oscEnabled", oscOn); props.setValue ("oscPort", oscPort); }
    if (level) props.setValue ("profiMode", profi.load());
    props.saveIfNeeded();
}

void SharedStage::setOsc (bool enabled, int port)
{
    oscOn = enabled;
    oscPort = juce::jlimit (1024, 65535, port);
    releaseOsc();
    lastOscAttemptMs = 0;
    saveSettings (true, false);
    oscState = oscOn ? juce::String::fromUTF8 ("verbinde…") : juce::String ("aus");
}

void SharedStage::oscBundleReceived (const juce::OSCBundle& b)
{
    for (auto& e : b)
    {
        if (e.isMessage()) handleOsc (e.getMessage());
        else if (e.isBundle()) oscBundleReceived (e.getBundle());
    }
}

void SharedStage::oscMessageReceived (const juce::OSCMessage& m) { handleOsc (m); }

void SharedStage::handleOsc (const juce::OSCMessage& m)
{
    // /spatzelino/<track name or index>/<pan|distance|width|direction|mute|solo> value
    // /spatzelino/scene <1..8>      /spatzelino/listener <x -1..1> <y 0..0.5>
    const auto addr = m.getAddressPattern().toString();
    juce::StringArray parts;
    parts.addTokens (addr, "/", {});
    parts.removeEmptyStrings();
    if (parts.size() < 2 || parts[0].toLowerCase() != "spatzelino")
        return;
    auto num = [&m] (int i) -> float
    {
        if (m.size() <= i) return 0.0f;
        if (m[i].isFloat32()) return m[i].getFloat32();
        if (m[i].isInt32()) return (float) m[i].getInt32();
        return 0.0f;
    };
    for (int i = 0; i < m.size() && i < 2; ++i)
        if (! std::isfinite (num (i)))
            return;   // NaN / Inf from the network never reaches a parameter
    if (parts[1] == "scene") { recallScene ((int) juce::jlimit (0.0f, (float) Shm::numScenes, num (0))); return; }
    if (parts[1] == "listener")
    {
        Shm::region().listenerX.store (juce::jlimit (-1.0f, 1.0f, num (0)));
        Shm::region().listenerY.store (juce::jlimit (0.0f, 0.5f, num (1)));
        return;
    }
    if (parts.size() < 3 || m.size() < 1)
        return;
    const auto target = parts[1].replaceCharacter ('_', ' ').toLowerCase();
    const auto what = parts[2].toLowerCase();
    const int index = parts[1].containsOnly ("0123456789") ? parts[1].getIntValue() : -1;

    auto& h = Shm::region();
    int i = 0;
    for (int s = 0; s < Shm::maxSlots; ++s)
    {
        auto& slot = h.slots[s];
        if (! Shm::isAlive (slot) || slot.mode.load() != 0)
            continue;
        ++i;
        const bool match = index > 0 ? (i == index) : Shm::readName (slot).toLowerCase() == target;
        if (! match)
            continue;
        const float v = num (0);
        int mask = 0;
        if (what == "pan")       { slot.cmdPan.store (juce::jlimit (-100.0f, 100.0f, v)); mask |= 1; }
        if (what == "distance")  { slot.cmdDistance.store (juce::jlimit (0.0f, 100.0f, v)); mask |= 2; }
        if (what == "direction") { slot.cmdDirection.store (juce::jlimit (-180.0f, 180.0f, v)); mask |= 4; }
        if (what == "mute")      { slot.cmdMute.store (v > 0.5f ? 1 : 0); mask |= 8; }
        if (what == "solo")      { slot.cmdSolo.store (v > 0.5f ? 1 : 0); mask |= 16; }
        if (what == "width")     { slot.cmdWidth.store (juce::jlimit (0.0f, 200.0f, v)); mask |= 64; }
        if (what == "height" || what == "elevation") { slot.cmdHeight.store (juce::jlimit (HeightModel::minDeg, HeightModel::maxDeg, v)); mask |= 128; }
        if (mask != 0)
        {
            slot.cmdMask.fetch_or (mask);
            slot.cmdSeq.fetch_add (1);
        }
    }
}

//==============================================================================
void SharedStage::timerCallback()
{
    auto& h = Shm::region();

    // Einfach/Profi chosen in another program (every 2 s from the settings file)
    if (Shm::msSince (juce::Time::getMillisecondCounter(), lastSettingsReadMs) > 2000)
    {
        lastSettingsReadMs = juce::Time::getMillisecondCounter();
        juce::PropertiesFile::Options o;
        o.applicationName = "Spatzelino Stage"; o.filenameSuffix = ".settings";
        o.folderName = "Spatzelino Stage"; o.osxLibrarySubFolder = "Application Support";
        juce::PropertiesFile props (o);
        profi.store (props.getBoolValue ("profiMode", profi.load()));
    }

    // automatic placement by track name (about once per second, only when something changed)
    if (Shm::msSince (juce::Time::getMillisecondCounter(), lastAutoSetupMs) > 1000)
    {
        lastAutoSetupMs = juce::Time::getMillisecondCounter();
        AutoSetup::tick();
        StageVerbund::tick();
    }

    // identity, heartbeat, remote commands, MIDI for every local instance
    forEach ([] (SpatzelinoStageProcessor* p) { p->serviceTick(); });

    // scenes: save requests and recalls coming from any process
    if (h.sceneSaveSeq.load() != lastSceneSaveSeq)
    {
        lastSceneSaveSeq = h.sceneSaveSeq.load();
        const int scene = h.sceneSaveScene.load();
        const int scope = juce::jlimit (0, Shm::numSceneScopes - 1, h.sceneSaveScope.load());
        forEach ([scene, scope] (SpatzelinoStageProcessor* p) { if (p->isTrackMode()) p->storeScene (scene, scope); });
    }
    if (h.sceneSeq.load() != lastSceneSeq)
    {
        lastSceneSeq = h.sceneSeq.load();
        const int scene = h.activeScene.load();
        commitUndoPoint();
        morphs.clear();
        if (scene > 0)
            forEach ([&] (SpatzelinoStageProcessor* p)
            {
                Morph m { p, {}, {}, p->getSceneScope (scene) };
                if (! p->isTrackMode() || ! p->getSceneValues (scene, m.to))
                    return;
                p->getSceneCurrent (m.from);
                morphs.push_back (m);
            });
        morphStart = juce::Time::getMillisecondCounterHiRes();
        morphLength = juce::jmax (0.0, (double) h.sceneMorphMs.load());
        morphCurve = juce::jlimit (0, 3, h.sceneMorphCurve.load());
        // tempo synced morph: the length in bars at the current song tempo
        if (const float bars = h.sceneMorphBars.load(); bars > 0.0f)
        {
            double bpm = 120.0, bpb = 4.0;
            bool found = false;
            forEach ([&] (SpatzelinoStageProcessor* p) { if (! found) { bpm = p->bpmNow.load(); bpb = p->beatsPerBarNow.load(); found = true; } });
            morphLength = bars * bpb * 60000.0 / juce::jlimit (20.0, 999.0, bpm);
        }
    }
    if (! morphs.empty())
    {
        const double t = morphLength <= 0.0 ? 1.0 : juce::jlimit (0.0, 1.0, (juce::Time::getMillisecondCounterHiRes() - morphStart) / morphLength);
        const float e = morphShape (morphCurve, t);
        for (auto& m : morphs)
        {
            if (! isMember (m.proc))
                continue;
            float v[SpatzelinoStageProcessor::sceneValues];
            for (int k = 0; k < SpatzelinoStageProcessor::sceneValues; ++k)
            {
                float weg = m.to[k] - m.from[k];
                if (k == 3) weg = std::fmod (weg + 540.0f, 360.0f) - 180.0f;   // direction: the short way round
                v[k] = t >= 1.0 ? m.to[k] : m.from[k] + weg * e;
                if (k == 3) v[k] = v[k] > 180.0f ? v[k] - 360.0f : v[k] < -180.0f ? v[k] + 360.0f : v[k];
            }
            m.proc->setSceneCurrent (v, m.scope);
        }
        if (t >= 1.0)
        {
            morphs.clear();
            commitUndoPoint();
        }
    }

    // OSC: one process binds the port (retry every 2 s; an owner process that died is replaced)
    if (oscOn && ! oscConnected && juce::Time::getMillisecondCounter() - lastOscAttemptMs > 2000)
    {
        lastOscAttemptMs = juce::Time::getMillisecondCounter();
        int expected = 0;
        const int me = Shm::currentPid();
        int owner = h.oscOwnerPid.load();
        if (owner != 0 && owner != me && ! Shm::processAlive (owner))
            h.oscOwnerPid.compare_exchange_strong (owner, 0);
        owner = h.oscOwnerPid.load();
        if (owner == me || h.oscOwnerPid.compare_exchange_strong (expected, me))
        {
            if (osc.connect (oscPort))
            {
                osc.addListener (this);
                oscConnected = true;
                oscState = "aktiv auf Port " + juce::String (oscPort);
            }
            else
            {
                h.oscOwnerPid.compare_exchange_strong (expected = me, 0);
                oscState = "Port " + juce::String (oscPort) + " belegt";
            }
        }
        else
            oscState = juce::String::fromUTF8 ("läuft in einem anderen Programm");
    }

    // automatic undo snapshots (not during gestures, not while playing back automation)
    bool playing = false;
    forEach ([&playing] (SpatzelinoStageProcessor* p) { if (p->isPlaying.load()) playing = true; });
    const auto now = juce::Time::getMillisecondCounter();
    if (gestureDepth.load() == 0 && morphs.empty() && ! playing)
    {
        auto snap = takeSnapshot();
        if (! sameState (snap, lastTick))
        {
            lastChangeMs = now;           // still changing
            lastTick = snap;
        }
        if (committed.empty())
            committed = snap;
        else if (! sameState (snap, committed) && now - lastChangeMs > 350) // settled: one undo step per edit
            commitUndoPoint();
    }
}
