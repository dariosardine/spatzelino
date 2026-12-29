#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "CrossProcess.h"
#include "Motion.h"
#include "RoomModel.h"
#include "HeightModel.h"
#include "Biquad.h"
#include "StereoImage.h"
#include "klangkern/Faltung.h"
#include "fundament/HostDaten.h"
#include "StageVerbund.h"

// Spatzelino Stage
//
// Mode "Spur" (track insert): places the source on a virtual stage (pan, distance, width,
//   direction, size, movement). Distance cues, early reflections (image-source room model),
//   reverb feeds to up to four Hall-Returns. All processing keeps the mono sum intact:
//   identical delays/filters on L and R, side-only width tools.
// Mode "Hall-Return": first insert on a reverb FX channel. Collects the feeds of all tracks
//   (any process, sample-accurately aligned via the host timeline), applies the per-track
//   pre-delay, and either passes them on to an external reverb or convolves them itself.
// Mode "Kopfhoerer-Vorschau": monitoring-only crossfeed.
class SpatzelinoStageProcessor : public juce::AudioProcessor,
                                 private juce::AudioProcessorValueTreeState::Listener
{
public:
    enum Mode { modeTrack = 0, modeRoom = 1, modePreview = 2 };
    enum Engine { engineExternal = 0, engineComputed, engineFile };

    SpatzelinoStageProcessor();
    ~SpatzelinoStageProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    bool supportsDoublePrecisionProcessing() const override { return true; }
    int getChunkSize() const noexcept { return chunkSize; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }   // MIDI learn (CC -> parameters)
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return tailSeconds.load(); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Standard"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    void updateTrackProperties (const TrackProperties& properties) override;
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &hostDaten; }

    juce::AudioProcessorValueTreeState apvts;

    // ---- identity (message thread) ----
    juce::String getHostTrackName() const;
    juce::String getDisplayName() const;
    // AutoSetup waits for the host to restore a saved project before it places a new instance
    std::atomic<bool> stateLoaded { false };
    const juce::uint32 createdMs = juce::Time::getMillisecondCounter();
    void setCustomName (const juce::String&);
    juce::String getKanalUid() const;                    // unique channel id from Cubase, "" = unknown
    // main microphone of an orchestra: 0 no, 1 left, 2 centre, 3 right, 4 stereo pair
    int  getHauptmikrofon() const { return juce::jlimit (0, 4, (int) apvts.state.getProperty ("hauptmikrofon", 0)); }
    void setHauptmikrofon (int rolle) { apvts.state.setProperty ("hauptmikrofon", juce::jlimit (0, 4, rolle), nullptr); }
    Mitschnitt mitschnitt;                               // recording for "find the spot in the main microphone"
    std::atomic<double> meterJetzt { 1.0 };              // distance in the room (m)
    // sound version of this instance: 1 = as before 29.12.2026. Old projects keep theirs until
    // Dario switches; new instances get the newest one.
    static constexpr int neuesteKlangversion = 2;
    int  getKlangversion() const { return (int) apvts.state.getProperty ("klangversion", neuesteKlangversion); }
    void setKlangversion (int v) { apvts.state.setProperty ("klangversion", v, nullptr); neuerKlang.store (v >= 2); setParameterValue ("reverbSound", v >= 2 ? 1.0f : 0.0f); irDirty.store (true); }
    juce::Colour getTrackColour() const;
    int getIconCategory() const;
    int getIconSetting() const;
    void setIconSetting (int);
    bool isLocked() const;
    void setLocked (bool);
    int getGroup() const;
    void setGroup (int);
    bool getGroupMirror() const;
    void setGroupMirror (bool);
    void setParameterValue (const char* id, float realValue);   // with host gesture

    int getMode() const { return juce::jlimit (0, 2, (int) modeParam->load()); }
    bool isTrackMode() const { return getMode() == modeTrack; }
    bool isRoomMode() const { return getMode() == modeRoom; }
    bool isComparing() const { return compareParam->load() > 0.5f; }
    int getSlotIndex() const { return slotIndex.load(); }
    std::uint64_t getInstanceId() const { return instanceId; }
    // the own slot, only while we still own it (another process may take over a slot that looked dead)
    Shm::Slot* slot() const
    {
        const int i = slotIndex.load (std::memory_order_acquire);
        if (i < 0 || i >= Shm::maxSlots) return nullptr;
        auto* s = &Shm::region().slots[i];
        return s->ownerId.load (std::memory_order_relaxed) == instanceId ? s : nullptr;
    }

    // ---- service (called ~30x per second by SharedStage on the message thread) ----
    void serviceTick();

    // ---- scenes ----
    // pan, distance, width, direction, size, height | sendA..sendH, level, reverbTrim
    static constexpr int sceneValues = 16;
    static const char* const sceneIds[sceneValues];
    static bool sceneScopeIncludes (int scope, int valueIndex);   // Shm::SceneScope
    void storeScene (int scene, int scope = Shm::scenePositionShape);
    bool getSceneValues (int scene, float out[sceneValues]) const;
    int getSceneScope (int scene) const;                          // what the stored scene recalls
    void getSceneCurrent (float out[sceneValues]) const;
    void setSceneCurrent (const float v[sceneValues], int scope = Shm::scenePositionShape);
    std::atomic<double> bpmNow { 120.0 };   // host tempo (for scene morphs in bars)

    // ---- automation helpers (Phase 11) ----
    bool isAutomatedNow() const;
    bool automationEverSeen() const { return lastAutomationMs.load() != 0; }      // the host automation moved the position in the last ~1.2 s
    int motionBits() const;           // Shm::MotionBits of this instance right now
    static constexpr int morphValues = 6;   // pan, distance, height, width, direction, size
    void setMorphPoint (bool pointB);       // stores the current position as A or B
    bool hasMorphPoint (bool pointB) const;
    bool getMorphPoint (bool pointB, float out[morphValues]) const;
    void writeMorphPoint (bool pointB, const float v[morphValues]);
    bool verschiebeMorph (const juce::String& id, float value);   // false = morph is off, set the parameter
    void recallMorphPoint (bool pointB);    // sets the position parameters from A or B
    bool positionFromMorph() const { return morphOnParam->load() > 0.5f && morphHas[0].load() && morphHas[1].load(); }
    juce::String getFollowSourceName() const;
    void setFollowSourceName (const juce::String&);
    std::atomic<float> followValue { 0.0f };   // 0..1, what the envelope follower outputs (GUI)

    // ---- measured stereo image (StereoImage.h): before the plugin (input) and after ----
    // the displays (stereo image, spectrum) are computed only while a window shows them, while
    // the automatic panning waits for a measurement, or in the first seconds of an instance
    std::atomic<bool> metersWanted { true }, autoWantsImage { false };
    std::atomic<float> duckNow { 0.0f };       // GUI: current "room for the voice" reduction (0..1)
    juce::String getUndoExtras() const;         // morph points, scenes, follower source (for undo)
    void setUndoExtras (const juce::String&);
    StereoImage::Result inputImage() const  { return inMeter.read(); }
    StereoImage::Result outputImage() const { return outMeter.read(); }

    // ---- presets ----
    static juce::StringArray builtInPresetNames();
    void applyBuiltInPreset (int index);
    bool savePreset (const juce::File&, bool withPosition);
    bool loadPreset (const juce::File&);

    // ---- movement path (message thread) ----
    std::vector<Motion::PathPoint> getPath() const;
    void setPath (const std::vector<Motion::PathPoint>&, int axes = Motion::axesBird);
    int getPathAxes() const;
    std::atomic<double> currentBeats { 0.0 };     // host position in quarter notes (for recording)
    std::atomic<double> beatsPerBarNow { 4.0 };   // host time signature in quarter notes per bar
    std::atomic<double> currentBarBeats { 0.0 };  // bar-aligned position (what paths play back with)
    std::atomic<float> currentPathPhase { 0.0f };

    // ---- MIDI learn (message thread) ----
    void startMidiLearn (const juce::String& paramId) { learnParam = paramId; }
    void cancelMidiLearn() { learnParam.clear(); }
    juce::String getMidiLearnParam() const { return learnParam; }
    int getMidiCcFor (const juce::String& paramId) const;
    void clearMidiFor (const juce::String& paramId);

    // ---- impulse response for the convolution engine (message thread) ----
    bool loadImpulseFile (const juce::File&);
    juce::String getImpulseName() const;
    void requestComputedImpulse() { irDirty.store (true); }
    bool irActive_() const { return irActive.load(); }
    float getRt60Mid() const { return rt60Mid.load(); }

    // ---- shown in the GUI ----
    std::atomic<float> correlation { 1.0f };
    std::atomic<float> outputLevel { 0.0f };
    std::atomic<float> displaySpread { 0.0f };
    std::atomic<bool>  sendingToRoom { false };
    std::atomic<int>   roomConnectedTracks { 0 };
    std::atomic<int>   roomDropouts { 0 };
    std::atomic<bool>  roomIsSecondary { false };
    std::atomic<int>   roomLatencyMs { 0 };
    std::atomic<int>   roomSyncState { 0 };   // 0 idle, 1 sample-accurate, 2 free-running, 3 fallback
    // how late the feed of each track reached this Return at the last playback (samples; 0 = exact).
    // Cubase only calculates a track before the Return when it knows a connection (a send, on or off).
    std::array<std::atomic<int>, Shm::maxSlots> roomSpaet {};
    int groessteVerspaetung() const { int m = 0; for (auto& v : roomSpaet) m = juce::jmax (m, v.load()); return m; }
    std::atomic<int>   currentSampleRate { 0 };
    std::atomic<bool>  isNeutral { false };
    std::atomic<bool>  isPlaying { false };
    std::atomic<bool>  neuerKlang { true };
    std::atomic<bool>  schlaeftJetzt { false };    // silent for a while: no audio is computed
    std::atomic<float> compareGainDb { 0.0f };
    std::atomic<bool>  isMutedNow { false };
    std::atomic<int>   primaryBusNow { -1 };
    std::atomic<float> roomDoubleScore { 0.0f };   // Hall-Return: similarity of input and feed envelopes (0..1)
    std::atomic<float> roomInputLevel { 0.0f };    // Hall-Return: FX-channel input level (linear RMS)
    std::atomic<int>   nanResets { 0 };            // number of times a non-finite sample was caught
    std::atomic<float> phaseBandCorr[3] {};   // phase guard: correlation per band
    std::atomic<bool>  phaseBandFlipped[3] {};
    std::atomic<float> effectivePan { 0.0f }, effectiveDistance { 0.0f }, effectiveHeight { 0.0f }; // after path / LFO (normalised)
    std::atomic<int>   iconCache { 10 };

    // spectrum of this instance's output for the frequency/pan view (message thread reads)
    static constexpr int specBins = 512;
    bool copySpectrum (float* magL, float* magR) const;

    static const juce::StringArray& iconNames();
    static juce::StringArray radiationNames();

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged (const juce::String& id, float) override;

    template <typename T> void verarbeite (juce::AudioBuffer<T>&, juce::MidiBuffer&);          // any host format -> 64 bit
    template <typename T> void verarbeiteBypass (juce::AudioBuffer<T>&, juce::MidiBuffer&);
    template <typename T> void inArbeit (juce::AudioBuffer<T>&, int start, int len);
    template <typename T> void ausArbeit (juce::AudioBuffer<T>&, int start, int len);
    void processChunk (juce::AudioBuffer<double>&);
    void resetDspState();
    void writeAbDelay (const juce::AudioBuffer<double>&, int n);
    void readAbDelay (juce::AudioBuffer<double>&, int n, int delaySamples) const;
    void processTrack (juce::AudioBuffer<double>&);
    void processRoom (juce::AudioBuffer<double>&);
    void processPreview (juce::AudioBuffer<double>&);
    void applyMonoBass (juce::AudioBuffer<double>&);
    void applyPhaseGuard (juce::AudioBuffer<double>&);
    void updateDirectFilters (double distance01, double strength, double metres, double awayLevelDb, double awayShelfDb);
    void updateMonoBass (double freq);
    void updateLatency();
    void writeFeed (const juce::AudioBuffer<double>& feed, int n, juce::int64 stamp, bool timeline);
    bool readPlayhead (juce::int64& timeInSamples, double& beats, double& bpm);
    void analyse (const juce::AudioBuffer<double>& out, int n);
    void handleMidiInput (const juce::MidiBuffer&);
    RoomModel::Room roomForBus (int bus) const;

    std::atomic<float>* p (const char* id) { return apvts.getRawParameterValue (id); }

    std::atomic<float> *panParam, *distanceParam, *widthParam, *monoParam, *modeParam, *profileParam,
                       *keepLoudnessParam, *erAmountParam, *erOnParam, *airOnParam, *proximityOnParam,
                       *presenceOnParam, *transientOnParam, *narrowOnParam, *reverbTrimParam, *reverbOffParam,
                       *directionParam, *monoBassOnParam, *monoBassFreqParam,
                       *roomTypeParam, *roomGainParam, *syncBufferParam, *syncOffsetParam,
                       *preNearParam, *preFarParam, *crossfeedParam,
                       *pseudoParam, *bandOnParam, *widthLowParam, *widthMidParam, *widthHighParam,
                       *xoverLowParam, *xoverHighParam, *compareParam, *compareMatchParam,
                       *sizeParam, *radiationParam, *muteParam, *soloParam, *phaseGuardParam, *phaseThreshParam,
                       *sendParam[Shm::numBuses], *busParam, *roomWParam, *roomDParam, *roomHParam, *roomMatParam,
                       *engineParam, *pathOnParam, *pathLengthParam, *pathModeParam, *lfoOnParam, *lfoShapeParam,
                       *lfoRateParam, *lfoPanParam, *lfoDistParam, *lfoPhaseParam, *dopplerOnParam, *dopplerAmtParam,
                       *sceneParam, *heightParam, *heightAmtParam, *earScaleParam, *lfoHeightParam,
                       *busTypeParam, *distPreParam, *distSendParam, *inputPreParam, *routingParam, *levelParam, *panLawParam;
    HeightModel::Filter heightFilter;
    std::atomic<float> *msParam = nullptr, *raumklangParam = nullptr;
    double msBlende = 0.0;                      // audio thread: 0 = L/R input, 1 = decoded from M/S
    HostDaten hostDaten;
    int verzeichnisPlatz = -1;

    std::uint64_t instanceId = 0;
    std::atomic<int> slotIndex { -1 };   // written on the message thread, read by the audio thread

    double sr = 44100.0;
    int maxBlock = 512;
    int chunkSize = 128;                      // internal processing block (~2.7 ms at every sample rate)
    std::atomic<double> tailSeconds { 0.25 };
    std::atomic<bool> latencyDirty { false };   // latency parameters changed (applied on the message thread)
    std::atomic<bool> needsFlush { false };     // after a host bypass: start with clean signal memory
    int dopplerLatencyFloor = 0;                // Hall-Return: a feeding track uses Doppler (its feed is 50 ms later)
    bool groupRestored = false;

    // Phase 11 automation state
    std::atomic<float> *grpLevelParam = nullptr, *grpSendParam = nullptr, *grpMuteParam = nullptr,
                       *listenerXParam = nullptr, *listenerYParam = nullptr, *throwOnParam = nullptr, *throwAmtParam = nullptr,
                       *morphOnParam = nullptr, *morphParam = nullptr, *followOnParam = nullptr, *followTargetParam = nullptr,
                       *followAmtParam = nullptr, *followSrcParam = nullptr, *followAttParam = nullptr, *followRelParam = nullptr,
                       *followThrParam = nullptr, *lfoFadeParam = nullptr, *lfoStartParam = nullptr, *lfoSeedParam = nullptr;
    // A parameter that mirrors a value shared by several instances (group fader, listener):
    // the instance whose parameter is changed (automation, GUI) writes the shared value on the
    // AUDIO thread (exact also in an offline export); the message thread copies the shared
    // value into the parameters of the other instances (marked, so they do not write it back).
    struct SharedMirror
    {
        float lastAudio = std::numeric_limits<float>::quiet_NaN();
        std::atomic<float> mirrored { std::numeric_limits<float>::quiet_NaN() };
        std::atomic<juce::uint32> ownChangeMs { 0 };
    };
    SharedMirror mirrorGrpLevel, mirrorGrpSend, mirrorGrpMute, mirrorListenerX, mirrorListenerY;
    int mirrorGroup = -1;                       // audio thread: group the group mirrors belong to
    void auditMirror (SharedMirror&, float paramValue, std::atomic<float>* shared);   // audio thread
    void auditMirrorInt (SharedMirror&, float paramValue, std::atomic<std::int32_t>* shared);
    void syncMirror (SharedMirror&, const char* paramId, float sharedValue);           // message thread
    std::atomic<juce::uint32> lastAutomationMs { 0 };
    std::atomic<float> morphPoint[2][morphValues] {};
    std::atomic<bool> morphHas[2] {};
    std::atomic<int> followSlot { -1 };         // other track as follower source (-1 = none)
    double followEnvDb = -120.0;                // audio thread
    double followSmoothed = 0.0;
    double lfoGelaufen = 0.0;                   // audio thread: beats since the LFO started
    bool lfoWasRunning = false, wasPlayingLfo = false;
    void readMorphPoints();
    StereoImage::Meter inMeter, outMeter;
    std::atomic<float>* inputBalanceParam = nullptr;
    std::atomic<float> *voxLeadParam = nullptr, *voxDuckParam = nullptr, *throwTargetParam = nullptr;
    double duckSmoothed = 0.0;                  // audio thread: 0..1, how much the lead voice is present
    float cpuSmoothed = 0.0f;
    double rotCos = 1.0, rotSin = 0.0;         // audio thread: current input rotation
    mutable juce::String iconCacheName;
    mutable int iconCacheValue = 10;

    // direct sound (mid/side panner)
    juce::SmoothedValue<double> gMidL, gMidR, gSide, gComp, gFeed, gMute, gLevel;
    juce::SmoothedValue<double> distSmoothed, erGain, transientMaxDb, pseudoAmount, matchGain;
    double sideRatio = 0.0, rmsIn = 0.0, rmsOut = 0.0;
    bool needsInit = true;

    // direct-sound filter chain (double precision, allocation-free):
    // 0 proximity low shelf, 1 directivity (mids/highs, bass stays omni), 2 presence peak,
    // 3 high shelf (presence + directivity), 4 air absorption (ISO 9613-1)
    static constexpr int numDirect = 5;
    Dsp::Coeffs directC[numDirect];
    Dsp::Biquad directBq[numDirect][2];
    double filterKey[6] { -1.0, -1.0, -1.0, -1.0, -1.0, -1.0 };
    int filterKeyFlags = -1;

    // Mono Bass: Linkwitz-Riley 4 high-pass on the side signal (24 dB/oct, -6 dB at fc)
    Dsp::Coeffs monoBassC;
    Dsp::Biquad monoBassBq[2];
    double monoBassFreqNow = -1.0;

    // pseudo stereo
    static constexpr int numAllpass = 6;
    juce::AudioBuffer<double> apBuffer;
    int apSize[numAllpass] {}, apPos[numAllpass] {}, apOffset[numAllpass] {};
    juce::dsp::StateVariableTPTFilter<double> pseudoHp;

    // band width
    juce::dsp::LinkwitzRileyFilter<double> xLow, xHigh, xLowAlign;
    double lastXLow = -1.0, lastXHigh = -1.0;

    // phase guard: 3 bands on L and R
    juce::dsp::LinkwitzRileyFilter<double> pgLow, pgHigh, pgAlign;
    double pgCorr[3][3] {};          // smoothed LR, LL, RR per band
    juce::SmoothedValue<double> pgGain[3];

    // mid delay line: early reflections, reverb feed, doppler (power-of-two sizes, masked index)
    juce::AudioBuffer<double> delayLine;
    int delayWrite = 0, sideWrite = 0, dlMask = 0, sdMask = 0;
    juce::AudioBuffer<double> sideDelay;      // side signal delay (doppler)
    static constexpr int maxReflections = RoomModel::maxReflections;
    double tapDelayPrev[maxReflections] {}, tapDelayNow[maxReflections] {};
    double tapLPrev[maxReflections] {}, tapRPrev[maxReflections] {}, tapLNow[maxReflections] {}, tapRNow[maxReflections] {};
    int tapOrder[maxReflections] {};
    bool tapInit = false;
    // early reflections per order: wall colour (low / high shelf) and air absorption of the path
    Dsp::Coeffs erC[3][3];
    Dsp::Biquad erBq[3][3][2];
    RoomModel::Pattern reflCache;
    double reflKey[8] { -99.0, -99.0, -99.0, -99.0, -99.0, -99.0, -99.0, -99.0 };
    juce::AudioBuffer<double> erDiff;
    int erDiffSize[2] {}, erDiffPos[2] {}, erDiffOff[2] {};

    // doppler: the true propagation delay of the distance change, smoothed and slew-limited
    double dopCur = 0.0;
    bool dopInit = true;
    double dopRef = -1.0, dopRPrev = -1.0;   // reference distance (m), follows only while the source rests
    juce::SmoothedValue<double> dopMix;

    // A/B original and host bypass: the input delayed by the reported latency
    juce::AudioBuffer<double> abDelay;
    int abWrite = 0, abMask = 0;

    juce::int64 stilleSamples = 0;              // digital silence at the input so far
    double envFast = 0.0, envSlow = 0.0, transientGain = 1.0;

    // host position of the current block / chunk
    juce::int64 phTime = 0;
    double phBeats = 0.0, phBpm = 120.0, phBarBeats = 0.0, phBeatsPerBar = 4.0;
    bool phPlaying = false, phHasTime = false, phHasBeats = false;

    // movement
    juce::int64 freeSamples = 0;
    juce::ThreadPool irPool { 1 };
    // built on the loader thread, taken over and cross-faded by the audio thread (Faltung.h)
    void ladeImpuls (juce::AudioBuffer<double>&& ir, double rate, double zielRate, double pegel);
    juce::AudioBuffer<double> arbeit;           // the 64-bit working block, everything runs in here
    mutable juce::SpinLock pathLock;
    std::vector<Motion::PathPoint> pathShared, pathAudio;
    std::atomic<int> pathAxesAudio { Motion::axesBird };
    std::atomic<bool> pathDirty { true };   // message thread -> audio thread (new path waiting)

    // room (return)
    juce::AudioBuffer<double> passDelay;
    int passWrite = 0;
    juce::AudioBuffer<double> scratch, dryCopy, abDry, roomMix, directOnly;   // directOnly: direct sound without reflections (image meter)
    struct ReadState { std::uint64_t owner = 0; juce::int64 readPos = 0, lastEnd = -1; juce::int64 frozenSamples = 0, lastWant = -1; double lag = 0.0; bool resync = true; double pdCur = -1.0; double gainPrev = 0.0; };
    ReadState readState[Shm::maxSlots];
    Klangkern::Faltung::Hall hall;             // built-in reverb: 64-bit convolution without latency
    std::atomic<bool> irDirty { true };
    std::atomic<bool> irLoaded { false };
    std::atomic<bool> irActive { false };   // audio thread: a real IR is active in the convolution
    std::atomic<int>  irSizeNow { 0 };      // samples of the active IR (tail length)
    double envIn = 0.0, envMix = 0.0, dblMeanIn = 0.0, dblMeanMix = 0.0, dblCov = 0.0, dblVarIn = 0.0, dblVarMix = 0.0;
    std::atomic<float> rt60Mid { 0.0f };
    juce::String irName;
    int lastIrHash = 0;
    juce::uint32 lastIrLoadMs = 0;

    // stamps for the feed ring
    juce::int64 freeCounter = 0, lastStampEnd = -1;
    int lastStampWasTimeline = -1;

    // preview (crossfeed)
    juce::AudioBuffer<double> xfDelay;
    int xfWrite = 0, xfMask = 0;
    double xfLp[2] { 0.0, 0.0 };

    // analysis
    juce::AudioBuffer<double> anaBuffer;   // decimated output L/R
    int anaPos = 0, anaDecim = 1, anaDecimCount = 0;
    double anaAccL = 0.0, anaAccR = 0.0;
    juce::dsp::FFT anaFft { 11 };          // 2048 points
    std::vector<float> anaWork;
    double anaWindow[2048] {};
    mutable juce::SpinLock specLock;
    float specL[specBins] {}, specR[specBins] {};
    double statEL = 0.0, statER = 0.0, statELR = 0.0;

    // MIDI learn
    juce::AbstractFifo midiFifo { 256 };
    std::array<std::pair<int, int>, 256> midiEvents {};
    juce::String learnParam;

    double corrLR = 0.0, corrLL = 0.0, corrRR = 0.0, levelSm = 0.0;
    std::uint32_t lastCmdSeq = 0;

    mutable juce::SpinLock trackLock;
    juce::String trackName { "Spur" };
    juce::Colour trackColour { 0xff4fc3a1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpatzelinoStageProcessor)
};
