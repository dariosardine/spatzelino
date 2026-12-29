#include "PluginProcessor.h"
#include "HeightModel.h"

#if defined (__GNUC__)
 #pragma GCC diagnostic ignored "-Wfloat-equal" // exact comparisons are intentional (bit-perfect paths)
#endif

#include "PluginEditor.h"
#include "SharedStage.h"
#include "Keywords.h"
#include "InstrumentDb.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace
{
    inline double wert (const std::atomic<float>* p) noexcept { return (double) p->load (std::memory_order_relaxed); }

    // ---- distance model -----------------------------------------------------------------
    // d = Distance (0..1), s = profile strength. Distance in metres m = 1 + d * (room depth range),
    // measured in the actual room; effective ratio r = m^s (Realistisch: s = 1 = physics).
    // Every cue is exactly neutral at d = 0 (front centre = bit-perfect).
    //   direct level  -20*log10(r)  (inverse distance law)
    //   air           ISO 9613-1 over (m - 1) metres (20 degC, 50 % RH)
    //   image width   r^(-1/3)      reflections ~ (1 - 1/r)
    //   reverb feed   constant: the diffuse field of a room does not depend on where the
    //                 source stands (Kuttruff) - neither its level nor its colour
    // Psychoacoustic mix cues (optional, NOT physics): presence dip and a gentle treble shelf.
    constexpr double highShelfFreq       = 5000.0;
    constexpr double presenceShelfMaxDb  = -3.0;   // part of "Praesenzverlust" (mix convention)
    constexpr double warmthFreq          = 150.0;
    constexpr double warmthMaxCutDb      = -3.0;
    constexpr double presenceFreq        = 3000.0;
    constexpr double presenceMaxCutDb    = -3.0;
    constexpr double directivityFreq     = 700.0;  // below ~500 Hz instruments radiate (almost) omni
    constexpr double widthExponent       = -1.0 / 3.0;
    constexpr double transientMaxCutDb   = 6.0;
    constexpr double erMaxDb             = -16.0;
    constexpr double feedDb              = -10.0;
    constexpr double maxCompensationDb   = 12.0;
    constexpr double pseudoMaxSide       = 0.2;    // per-channel ripple max. +1.6 / -1.9 dB
    constexpr double sendOffDb           = -60.0;
    constexpr double levelOffDb          = -80.0;   // track level: -80 dB = off
    // Doppler: true propagation delay (r - 8.5 m) / c around a fixed latency of 50 ms
    // (covers +/-7.5 m at up to 2x exaggeration = +/-43.7 ms)
    constexpr double dopplerBaseSec      = 0.05;
    constexpr double dopplerMaxRate     = 0.15;    // max |d delay / dt| = 15 % pitch (~2.4 semitones)

    // ---- directivity patterns: level / treble loss when turned away (180 deg) ----------
    // levelDb: mids and highs (high shelf at 700 Hz; the bass stays omni), shelfDb: extra
    // treble loss above 5 kHz. The reverb feed does not change: the radiated POWER and with it
    // the diffuse field stay the same, only the direct sound towards the listener drops.
    struct Radiation { double levelDb, shelfDb, exponent, erDb; };
    constexpr Radiation radiation[6] = {
        { 0.0,  0.0,  1.0, 0.0 },   // 0 = auto (resolved per instrument)
        { 0.0, -1.5,  1.0, 0.5 },   // Kugel (omni): percussion
        { -1.5, -4.0, 1.0, 1.0 },   // Breit: strings, guitar, piano, drums
        { -3.0, -7.0, 1.0, 2.0 },   // Niere (cardioid): voice, amps
        { -5.0, -11.0, 0.7, 3.0 },  // Gerichtet: brass
        { -7.0, -15.0, 0.5, 4.0 }   // Stark gerichtet
    };
    int autoRadiation (int icon)
    {
        switch (icon)
        {
            case 1: return 3; case 2: return 2; case 3: return 3; case 4: return 2; case 5: return 2;
            case 6: return 2; case 7: return 4; case 8: return 3; case 9: return 1; default: return 2;
        }
    }

    constexpr double profileStrength[3] = { 0.5, 0.8, 1.0 };
    constexpr double syncBufferMs[4]    = { 10.0, 20.0, 40.0, 80.0 };
    constexpr double maxDelaySeconds    = 0.4;

    // Constant-power pan law for a mono signal: unity at the centre, exactly 0 on the far side at +/-100 %.
    void panGains (double pos, double& left, double& right)
    {
        const double pp = juce::jlimit (-1.0, 1.0, (double) pos);
        const double angle = (pp + 1.0) * juce::MathConstants<double>::pi * 0.25;
        left  = pp >=  1.0 ? 0.0 : (double) (std::cos (angle) * juce::MathConstants<double>::sqrt2);
        right = pp <= -1.0 ? 0.0 : (double) (std::sin (angle) * juce::MathConstants<double>::sqrt2);
    }

    int nextPow2 (int v) { int p = 1; while (p < v) p <<= 1; return p; }

    // Delay-line reads with an exact integer / fraction split (double position: no precision
    // loss in long lines at 384 kHz). 'mask' = size - 1 of a power-of-two line. Whole-sample
    // delays are exact copies. Fractions: see Dsp::hermite (reflections) / Dsp::readSinc (direct).
    inline double readHermite (const double* buf, int mask, int writePos, double delay)
    {
        const double rp = (double) writePos - delay;
        const double fl = std::floor (rp);
        const int i0 = (int) fl;
        const double frac = (double) (rp - fl);
        if (frac == 0.0) return buf[i0 & mask];   // whole samples: exact
        return Dsp::hermite (buf[(i0 - 1) & mask], buf[i0 & mask], buf[(i0 + 1) & mask], buf[(i0 + 2) & mask], frac);
    }
    inline double readLinear (const double* buf, int mask, int writePos, double delay)
    {
        const double rp = (double) writePos - delay;
        const double fl = std::floor (rp);
        const int i0 = (int) fl;
        const double frac = (double) (rp - fl);
        const double a = buf[i0 & mask];
        return frac == 0.0 ? a : a + (buf[(i0 + 1) & mask] - a) * frac;
    }

    int detectIcon (const juce::String& trackName)
    {
        if (const auto m = InstrumentDb::recognise (trackName); m.profile != nullptr)
            return m.profile->icon;
        const Keywords::Name n (trackName);
        auto any = [&n] (std::initializer_list<const char*> words) { return Keywords::any (n, words); };
        // order matters: specific instruments before the generic words they contain
        if (any ({ "kick", "bassdrum", "bass drum", "snare", "hihat", "hi-hat", "hi hat", "tom", "overhead", "cymbal",
                   "becken", "drum", "schlagzeug", "ride", "crash" }))                                                   return 4;
        if (any ({ "perc", "shaker", "cajon", "conga", "bongo", "tamb", "clap", "pauke", "timpani", "glocken" }))      return 9;
        if (any ({ "horn", "trompete", "trumpet", "posaune", "trombone", "sax", "flöte", "flute", "klarinette",
                   "clarinet", "oboe", "fagott", "bassoon", "brass", "bläser", "tuba", "harmonica", "mundharmonika",
                   "flügelhorn", "waldhorn", "englischhorn", "posaun" }))                                              return 7;
        if (any ({ "violin", "geige", "viola", "bratsche", "cello", "vc=", "vln=", "vla=", "string", "streicher",
                   "kontrabass", "contrabass", "double bass", "harfe", "harp" }))                                    return 6;
        if (any ({ "piano", "klavier", "keys", "flügel", "rhodes", "wurli", "orgel", "organ", "celesta", "cembalo" })) return 5;
        if (any ({ "synth", "pad", "arp", "pluck", "lead synth" }))                                                     return 8;
        if (any ({ "bass", "sub", "808" }))                                                                             return 3;   // before guitar: "Bassgitarre"
        if (any ({ "gitarre", "guitar", "gtr", "git" }))                                                                return 2;
        if (any ({ "vocal", "vox", "gesang", "voice", "stimme", "lead", "sing", "chor=", "choir", "chöre", "backing",
                   "bgv", "bvox", "sopran", "alt=", "alto", "tenor", "bariton", "harmony", "harmonies" }))              return 1;
        return 10;
    }

}

const juce::StringArray& SpatzelinoStageProcessor::iconNames()
{
    static const juce::StringArray names {
        "Automatisch", "Gesang", "Gitarre", "Bass", "Schlagzeug", "Klavier / Keys",
        "Streicher", juce::String::fromUTF8 ("Bläser"), "Synth / Pad", "Percussion", "Sonstiges" };
    return names;
}

juce::StringArray SpatzelinoStageProcessor::radiationNames()
{
    return { "Automatisch", "Kugel (rundum)", "Breit", "Niere", "Gerichtet", "Stark gerichtet" };
}

namespace
{
    // parameters the processor listens to: the first four for latency / scenes, the others to
    // notice host automation of the position (shown on the stage)
    const char* const listenedIds[] = { "mode", "syncBuffer", "dopplerOn", "scene",
                                        "pan", "distance", "height", "width", "direction", "size", "morph" };
    bool isLatencyParam (const juce::String& id) { return id == "mode" || id == "syncBuffer" || id == "dopplerOn" || id == "scene"; }
}

//==============================================================================
SpatzelinoStageProcessor::SpatzelinoStageProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    panParam          = p ("pan");
    distanceParam     = p ("distance");
    widthParam        = p ("width");
    monoParam         = p ("monoCheck");
    modeParam         = p ("mode");
    profileParam      = p ("profile");
    keepLoudnessParam = p ("keepLoudness");
    erAmountParam     = p ("erAmount");
    erOnParam         = p ("erOn");
    airOnParam        = p ("airOn");
    proximityOnParam  = p ("proximityOn");
    presenceOnParam   = p ("presenceOn");
    transientOnParam  = p ("transientOn");
    narrowOnParam     = p ("narrowOn");
    reverbTrimParam   = p ("reverbTrim");
    reverbOffParam    = p ("reverbOff");
    directionParam    = p ("direction");
    monoBassOnParam   = p ("monoBassOn");
    monoBassFreqParam = p ("monoBassFreq");
    roomTypeParam     = p ("roomType");
    roomGainParam     = p ("roomGain");
    syncBufferParam   = p ("syncBuffer");
    syncOffsetParam   = p ("syncOffset");
    preNearParam      = p ("preDelayNear");
    preFarParam       = p ("preDelayFar");
    crossfeedParam    = p ("crossfeed");
    pseudoParam       = p ("pseudoStereo");
    bandOnParam       = p ("bandWidthOn");
    widthLowParam     = p ("widthLow");
    widthMidParam     = p ("widthMid");
    widthHighParam    = p ("widthHigh");
    xoverLowParam     = p ("xoverLow");
    xoverHighParam    = p ("xoverHigh");
    compareParam      = p ("compare");
    compareMatchParam = p ("compareMatch");
    sizeParam         = p ("size");
    radiationParam    = p ("radiation");
    muteParam         = p ("mute");
    soloParam         = p ("solo");
    phaseGuardParam   = p ("phaseGuardOn");
    phaseThreshParam  = p ("phaseGuardThreshold");
    for (int b = 0; b < Shm::numBuses; ++b)
        sendParam[b]  = p (Shm::sendParamIds[b]);
    busParam          = p ("bus");
    busTypeParam      = p ("busType");
    distPreParam      = p ("distPre");
    distSendParam     = p ("distSend");
    inputPreParam     = p ("inputPreDelay");
    routingParam      = p ("reverbRouting");
    levelParam        = p ("level");
    roomWParam        = p ("roomW");
    roomDParam        = p ("roomD");
    roomHParam        = p ("roomH");
    roomMatParam      = p ("roomMaterial");
    engineParam       = p ("reverbEngine");
    pathOnParam       = p ("pathOn");
    pathLengthParam   = p ("pathLength");
    pathModeParam     = p ("pathMode");
    lfoOnParam        = p ("lfoOn");
    lfoShapeParam     = p ("lfoShape");
    lfoRateParam      = p ("lfoRate");
    lfoPanParam       = p ("lfoPanDepth");
    lfoDistParam      = p ("lfoDistDepth");
    lfoPhaseParam     = p ("lfoPhase");
    dopplerOnParam    = p ("dopplerOn");
    dopplerAmtParam   = p ("dopplerAmount");
    sceneParam        = p ("scene");
    heightParam       = p ("height");
    heightAmtParam    = p ("heightAmount");
    earScaleParam     = p ("earScale");
    lfoHeightParam    = p ("lfoHeightDepth");
    panLawParam       = p ("panLaw");
    grpLevelParam     = p ("grpLevel");
    grpSendParam      = p ("grpSend");
    grpMuteParam      = p ("grpMute");
    listenerXParam    = p ("listenerPosX");
    listenerYParam    = p ("listenerPosY");
    throwOnParam      = p ("throwOn");
    throwAmtParam     = p ("throwAmount");
    morphOnParam      = p ("morphOn");
    morphParam        = p ("morph");
    followOnParam     = p ("followOn");
    followTargetParam = p ("followTarget");
    followAmtParam    = p ("followAmount");
    followSrcParam    = p ("followSource");
    followAttParam    = p ("followAttack");
    followRelParam    = p ("followRelease");
    followThrParam    = p ("followThreshold");
    lfoFadeParam      = p ("lfoFade");
    lfoStartParam     = p ("lfoStart");
    lfoSeedParam      = p ("lfoSeed");
    inputBalanceParam = p ("inputBalance");
    voxLeadParam      = p ("voxLead");
    voxDuckParam      = p ("voxDuck");
    throwTargetParam  = p ("throwTarget");
    msParam           = p ("msDecode");
    raumklangParam    = p ("reverbSound");

    for (auto* id : listenedIds)
        apvts.addParameterListener (id, this);

    instanceId = Shm::newInstanceId();
    slotIndex.store (Shm::claimSlot (instanceId));
    apvts.state.setProperty ("klangversion", neuesteKlangversion, nullptr);
    verzeichnisPlatz = Verzeichnis::belege (instanceId);
    if (verzeichnisPlatz >= 0)
    {
        auto& v = Verzeichnis::kopf().plaetze[verzeichnisPlatz];
        v.art.store (Verzeichnis::artStage);
        v.instanzId.schreibe (juce::String::toHexString ((juce::int64) instanceId).toRawUTF8());
    }
    hostDaten.setzePlatz (verzeichnisPlatz);
    SharedStage::get().add (this);
}

SpatzelinoStageProcessor::~SpatzelinoStageProcessor()
{
    // the IR job uses 'hall', which is destroyed BEFORE the thread pool (member order)
    irPool.removeAllJobs (true, 10000);
    for (auto* id : listenedIds)
        apvts.removeParameterListener (id, this);
    SharedStage::get().remove (this);
    hostDaten.setzePlatz (-1);
    Verzeichnis::gibFrei (verzeichnisPlatz, instanceId);

    auto& h = Shm::region();
    for (auto& b : h.bus)
    {
        auto expected = instanceId;
        b.owner.compare_exchange_strong (expected, 0);
    }
    Shm::releaseSlot (slotIndex.load(), instanceId);
}

juce::AudioProcessorValueTreeState::ParameterLayout SpatzelinoStageProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto percent = AudioParameterFloatAttributes().withLabel ("%");
    auto db = AudioParameterFloatAttributes().withLabel ("dB");
    auto ms = AudioParameterFloatAttributes().withLabel ("ms");
    auto m  = AudioParameterFloatAttributes().withLabel ("m");

    auto addFloat = [&] (const char* id, int version, const char* name, NormalisableRange<float> range, float def, AudioParameterFloatAttributes attr)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, version }, name, range, def, attr));
    };
    auto addBool = [&] (const char* id, int version, const char* name, bool def)
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, version }, name, def));
    };
    auto addChoice = [&] (const char* id, int version, const char* name, StringArray items, int def)
    {
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, version }, name, items, def));
    };
    // parameters that change the plugin latency must not be automated: a host cannot
    // re-compensate the delay sample-accurately during playback
    auto addChoiceFixed = [&] (const char* id, int version, const char* name, StringArray items, int def)
    {
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, version }, name, items, def,
                                                            AudioParameterChoiceAttributes().withAutomatable (false)));
    };
    auto addBoolFixed = [&] (const char* id, int version, const char* name, bool def)
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id, version }, name, def,
                                                          AudioParameterBoolAttributes().withAutomatable (false)));
    };

    // position
    addFloat ("pan", 1, "Pan", { -100.0f, 100.0f, 0.1f }, 0.0f, percent);
    addFloat ("distance", 1, "Distance", { 0.0f, 100.0f, 0.1f }, 0.0f, percent);
    addFloat ("width", 1, "Width", { 0.0f, 200.0f, 0.1f }, 100.0f, percent);
    addFloat ("direction", 3, "Direction", { -180.0f, 180.0f, 1.0f }, 0.0f, AudioParameterFloatAttributes().withLabel (String::fromUTF8 ("°")));
    addFloat ("height", 6, "Height", { HeightModel::minDeg, HeightModel::maxDeg, 0.1f }, 0.0f, AudioParameterFloatAttributes().withLabel (String::fromUTF8 ("°")));
    addFloat ("heightAmount", 6, "Height Strength", { 0.0f, 200.0f, 0.1f }, 100.0f, percent);
    addFloat ("earScale", 6, "Ear Size", { 85.0f, 115.0f, 0.1f }, 100.0f, percent);
    addFloat ("size", 5, "Source Size", { 0.0f, 100.0f, 0.1f }, 0.0f, percent);
    addChoice ("radiation", 5, "Radiation", radiationNames(), 0);
    // pan law: "0 dB Mitte" keeps the centre bit-perfect (+3 dB per side at +/-100 %, constant
    // power); "-3 dB Mitte" is the classic console law (0 dB at the sides)
    addChoice ("panLaw", 8, "Pan Law", { String::fromUTF8 ("0 dB Mitte (+3 dB außen)"), String::fromUTF8 ("-3 dB Mitte (0 dB außen)") }, 0);
    addBool  ("monoCheck", 1, "Mono Check", false);
    addBool  ("mute", 5, "Mute", false);
    addBool  ("solo", 5, "Solo", false);

    addChoiceFixed ("mode", 2, "Mode", { "Spur", "Hall-Return", String::fromUTF8 ("Kopfhörer-Vorschau") }, 0);

    // distance
    addChoice ("profile", 2, "Profile", { "Dezent", String::fromUTF8 ("Natürlich"), "Realistisch" }, 1);
    addBool  ("keepLoudness", 2, "Keep Loudness", false);
    addFloat ("erAmount", 2, "Reflections", { 0.0f, 100.0f, 0.1f }, 50.0f, percent);
    addBool  ("erOn", 2, "Reflections On", true);
    addBool  ("airOn", 2, "Air Absorption", true);
    addBool  ("proximityOn", 2, "Proximity Bass", true);
    addBool  ("presenceOn", 2, "Presence Loss", true);
    addBool  ("transientOn", 2, "Transient Softening", true);
    addBool  ("narrowOn", 2, "Narrow With Distance", true);

    // reverb sends (Hall A-D)
    addFloat ("reverbTrim", 2, "Reverb Amount", { -24.0f, 12.0f, 0.1f }, 0.0f, db);
    addBool  ("reverbOff", 2, "No Reverb", false);
    addFloat ("sendA", 5, "Send A", { sendOffDb, 6.0f, 0.1f }, 0.0f, db);
    addFloat ("sendB", 5, "Send B", { sendOffDb, 6.0f, 0.1f }, sendOffDb, db);
    addFloat ("sendC", 5, "Send C", { sendOffDb, 6.0f, 0.1f }, sendOffDb, db);
    addFloat ("sendD", 5, "Send D", { sendOffDb, 6.0f, 0.1f }, sendOffDb, db);
    addFloat ("sendE", 7, "Send E", { sendOffDb, 6.0f, 0.1f }, sendOffDb, db);
    addFloat ("sendF", 7, "Send F", { sendOffDb, 6.0f, 0.1f }, sendOffDb, db);
    addFloat ("sendG", 7, "Send G", { sendOffDb, 6.0f, 0.1f }, sendOffDb, db);
    addFloat ("sendH", 7, "Send H", { sendOffDb, 6.0f, 0.1f }, sendOffDb, db);
    addChoice ("reverbRouting", 7, "Reverb Routing", { String::fromUTF8 ("Spatzelino (Abstand)"), String::fromUTF8 ("Cubase-Sends") }, 0);
    addFloat ("level", 7, "Level", { levelOffDb, 12.0f, 0.01f, 2.5f }, 0.0f, db);

    // width tools
    addFloat ("pseudoStereo", 4, "Mono Widening", { 0.0f, 100.0f, 0.1f }, 0.0f, percent);
    addBool  ("bandWidthOn", 4, "Band Width", false);
    addFloat ("widthLow", 4, "Width Low", { 0.0f, 200.0f, 0.1f }, 100.0f, percent);
    addFloat ("widthMid", 4, "Width Mid", { 0.0f, 200.0f, 0.1f }, 100.0f, percent);
    addFloat ("widthHigh", 4, "Width High", { 0.0f, 200.0f, 0.1f }, 100.0f, percent);
    addFloat ("xoverLow", 4, "Crossover Low", NormalisableRange<float> (60.0f, 1000.0f, 1.0f, 0.4f), 250.0f, AudioParameterFloatAttributes().withLabel ("Hz"));
    addFloat ("xoverHigh", 4, "Crossover High", NormalisableRange<float> (1000.0f, 12000.0f, 1.0f, 0.4f), 4000.0f, AudioParameterFloatAttributes().withLabel ("Hz"));
    addBool  ("monoBassOn", 3, "Mono Bass", false);
    addFloat ("monoBassFreq", 3, "Mono Bass Freq", NormalisableRange<float> (40.0f, 300.0f, 1.0f, 0.5f), 120.0f, AudioParameterFloatAttributes().withLabel ("Hz"));
    addBool  ("phaseGuardOn", 5, "Phase Guard", false);
    addFloat ("phaseGuardThreshold", 5, "Phase Guard Threshold", { -0.9f, -0.1f, 0.01f }, -0.3f, AudioParameterFloatAttributes());

    // movement
    addBool  ("pathOn", 5, "Path", false);
    addChoice ("pathLength", 5, "Path Length", Motion::pathLengthNames(), 2);
    addChoice ("pathMode", 5, "Path Mode", { "Schleife", "Hin und her", "Einmal" }, 0);
    addBool  ("lfoOn", 5, "LFO", false);
    addChoice ("lfoShape", 5, "LFO Shape", { "Sinus", "Dreieck", "Rechteck (weich)", "Zufall", "Kreis" }, 0);
    addChoice ("lfoRate", 5, "LFO Rate", Motion::rateNames(), 4);
    addFloat ("lfoPanDepth", 5, "LFO Pan Depth", { 0.0f, 100.0f, 0.1f }, 50.0f, percent);
    addFloat ("lfoDistDepth", 5, "LFO Distance Depth", { 0.0f, 100.0f, 0.1f }, 0.0f, percent);
    addFloat ("lfoHeightDepth", 6, "LFO Height Depth", { 0.0f, 100.0f, 0.1f }, 0.0f, percent);
    addFloat ("lfoPhase", 5, "LFO Phase", { 0.0f, 360.0f, 1.0f }, 0.0f, AudioParameterFloatAttributes().withLabel (String::fromUTF8 ("°")));
    addBoolFixed ("dopplerOn", 5, "Doppler", false);
    addFloat ("dopplerAmount", 5, "Doppler Amount", { 0.0f, 100.0f, 0.1f }, 50.0f, percent);
    {
        StringArray scenes { "Aus" };
        for (int k = 1; k <= Shm::numScenes; ++k) scenes.add (String (k));   // 16: one per song part
        addChoice ("scene", 10, "Scene", scenes, 0);
    }

    // automation (Phase 11): shared group fader / listener, throw, morph, follower, LFO extras
    addFloat ("grpLevel", 9, "Group Level", { levelOffDb, 12.0f, 0.01f, 2.5f }, 0.0f, db);
    addFloat ("grpSend", 9, "Group Reverb Send", { -24.0f, 12.0f, 0.1f }, 0.0f, db);
    addBool  ("grpMute", 9, "Group Mute", false);
    addFloat ("listenerPosX", 9, "Listener X", { -1.0f, 1.0f, 0.001f }, 0.0f, AudioParameterFloatAttributes());
    addFloat ("listenerPosY", 9, "Listener Y", { 0.0f, 0.5f, 0.001f }, 0.0f, AudioParameterFloatAttributes());
    addBool  ("throwOn", 9, "Reverb Throw", false);
    addFloat ("throwAmount", 9, "Throw Amount", { 0.0f, 24.0f, 0.1f }, 12.0f, db);
    addBool  ("morphOn", 9, "Morph A-B", false);
    addFloat ("morph", 9, "Morph A -> B", { 0.0f, 100.0f, 0.1f }, 0.0f, percent);
    addBool  ("followOn", 9, "Envelope Follower", false);
    addChoice ("followTarget", 9, "Follower Target", { "Entfernung", "Pan", String::fromUTF8 ("Höhe"), "Breite" }, 0);
    addFloat ("followAmount", 9, "Follower Amount", { -100.0f, 100.0f, 0.1f }, -30.0f, percent);
    addChoice ("followSource", 9, "Follower Source", { "Diese Spur", "Andere Spur" }, 0);
    addFloat ("followAttack", 9, "Follower Attack", NormalisableRange<float> (1.0f, 200.0f, 0.1f, 0.5f), 10.0f, ms);
    addFloat ("followRelease", 9, "Follower Release", NormalisableRange<float> (20.0f, 2000.0f, 1.0f, 0.4f), 250.0f, ms);
    addFloat ("followThreshold", 9, "Follower Threshold", { -60.0f, 0.0f, 0.1f }, -40.0f, db);
    addChoice ("lfoFade", 9, "LFO Fade-In", { "Aus", "1 Takt", "2 Takte", "4 Takte", "8 Takte" }, 0);
    addChoice ("lfoStart", 9, "LFO Start", { "Songposition", "Wiedergabe-Start" }, 0);
    addFloat ("lfoSeed", 9, "LFO Random Seed", { 0.0f, 99.0f, 1.0f }, 0.0f, AudioParameterFloatAttributes());
    // where an already panned recording sits: the input is turned (rotation of the L/R plane,
    // energy preserving) so that this position becomes the centre - then "Pan" is the TRUE
    // position. 0 = off (bit-perfect).
    // room for the voice: tracks marked as lead voice make the reverb / reflections of the others duck
    addBool  ("voxLead", 11, "Lead Voice", false);
    addFloat ("voxDuck", 11, "Room For Voice", { 0.0f, 12.0f, 0.1f }, 0.0f, db);
    addChoice ("throwTarget", 11, "Throw Target", { "Alle aktiven Sends", "Raum", "Hall", "Plate", "Effekt / Delay" }, 0);
    // recordings with a mid/side microphone: left = mid, right = side
    addBool  ("msDecode", 12, "M/S Decode", false);
    // sound of the computed reverb; projects from before 29.12.2026 keep "Klassisch"
    addChoice ("reverbSound", 12, "Reverb Sound", { "Klassisch", String::fromUTF8 ("Natürlich") }, 1);
    addFloat ("inputBalance", 10, "Input Pan Compensation", { -100.0f, 100.0f, 0.1f }, 0.0f, percent);

    // Hall-Return
    addChoice ("bus", 5, "Return Bus", { "A", "B", "C", "D", "E", "F", "G", "H" }, 0);
    addChoice ("busType", 7, "Bus Type", Shm::busTypeNames(), 0);
    addFloat ("distPre", 7, "Distance -> Pre-Delay", { 0.0f, 100.0f, 0.1f }, 100.0f, percent);
    addFloat ("distSend", 7, "Distance -> Send", { -12.0f, 12.0f, 0.1f }, 0.0f, db);
    addFloat ("inputPreDelay", 7, "Input Pre-Delay", { 0.0f, 100.0f, 0.1f }, 0.0f, ms);
    addChoice ("roomType", 5, "Room Type", RoomModel::roomTypeNames(), 1);
    addFloat ("roomW", 5, "Room Width", { 2.0f, 60.0f, 0.1f }, 15.0f, m);
    addFloat ("roomD", 5, "Room Depth", { 2.0f, 80.0f, 0.1f }, 12.0f, m);
    addFloat ("roomH", 5, "Room Height", { 2.0f, 30.0f, 0.1f }, 5.0f, m);
    addChoice ("roomMaterial", 5, "Room Material", RoomModel::materialNames(), 2);
    addChoice ("reverbEngine", 5, "Reverb Engine", { "Externer Hall", "Faltung (berechnet)", "Faltung (IR-Datei)" }, 0);
    addFloat ("roomGain", 2, "Room Feed Gain", { -24.0f, 12.0f, 0.1f }, 0.0f, db);
    addChoiceFixed ("syncBuffer", 3, "Sync Buffer", { "10 ms", "20 ms", "40 ms", "80 ms" }, 1);
    addFloat ("syncOffset", 3, "Sync Fine Offset", { -30.0f, 30.0f, 0.1f }, 0.0f, ms);
    addFloat ("preDelayNear", 3, "Pre-Delay Near", { 0.0f, 80.0f, 0.1f }, 30.0f, ms);
    addFloat ("preDelayFar", 3, "Pre-Delay Far", { 0.0f, 40.0f, 0.1f }, 0.0f, ms);

    // preview + A/B
    addFloat ("crossfeed", 3, "Crossfeed", { 0.0f, 100.0f, 0.1f }, 60.0f, percent);
    addBool  ("compare", 4, "A/B Original", false);
    addBool  ("compareMatch", 4, "A/B Level Match", true);
    return layout;
}

bool SpatzelinoStageProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo())
        return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void SpatzelinoStageProcessor::parameterChanged (const juce::String& id, float value)
{
    if (! isLatencyParam (id))
    {
        // a position parameter changed OUTSIDE the message thread = host automation (VST3 hosts
        // deliver automation in the audio callback; GUI, MIDI learn and OSC run on the message thread)
        if (! juce::MessageManager::existsAndIsCurrentThread())
            lastAutomationMs.store (juce::Time::getMillisecondCounter());
        return;
    }
    if (id == "scene")
    {
        const int scene = juce::roundToInt (value);
        // every change of the automation lane to a scene recalls it (lock-free: only atomics in the header)
        if (scene > 0)
            SharedStage::get().recallScene (scene);
        return;
    }
    // may arrive on the audio thread (host automation, state restore): the host is told on
    // the message thread (serviceTick), never from inside the audio callback
    latencyDirty.store (true);
}

void SpatzelinoStageProcessor::updateLatency()
{
    int newLatency = 0;
    const int mode = getMode();
    if (mode == modeRoom)
    {
        const int choice = juce::jlimit (0, 3, (int) syncBufferParam->load());
        // at least one host block: a host may process the tracks and the FX channel of the same
        // block in parallel, the feed of the current block can then arrive one block late
        // ... and at least the Doppler latency of a feeding track (its feed is stamped that much later)
        newLatency = juce::jmax (juce::roundToInt (syncBufferMs[choice] * 0.001 * sr), maxBlock, dopplerLatencyFloor);
        roomLatencyMs.store (juce::roundToInt (1000.0 * newLatency / sr));
    }
    else
    {
        roomLatencyMs.store (0);
        if (mode == modeTrack && dopplerOnParam->load() > 0.5f)
            newLatency = juce::roundToInt (dopplerBaseSec * sr);
    }
    if (newLatency != getLatencySamples())
        setLatencySamples (newLatency);
}

void SpatzelinoStageProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    currentSampleRate.store ((int) sampleRate);
    inMeter.prepare (sampleRate);
    outMeter.prepare (sampleRate);
    maxBlock = juce::jmax (samplesPerBlock, 32);
    // internal processing block of ~2.7 ms (128 samples at 44.1/48 kHz, 1024 at 384 kHz): filter
    // coefficients, reflection taps and routing get the same time resolution at every sample
    // rate and every host buffer size; larger host blocks are split (no buffer overruns)
    chunkSize = juce::jlimit (32, 2048, nextPow2 ((int) std::ceil (sr / 375.0)));
    RoomModel::warmUp();   // calibration constants: never computed on the audio thread
    Dsp::sincTable(); Dsp::sincKurz();      // interpolation table, built once
    heightFilter.prepare (sampleRate);

    for (auto* g : { &gMidL, &gMidR, &gSide, &gFeed })
        g->reset (sr, 0.03);
    gComp.reset (sr, 0.2);
    gComp.setCurrentAndTargetValue (1.0);
    gMute.reset (sr, 0.01);
    gMute.setCurrentAndTargetValue (1.0);
    gLevel.reset (sr, 0.02);
    gLevel.setCurrentAndTargetValue (1.0);
    pseudoAmount.reset (sr, 0.05);
    matchGain.reset (sr, 0.05);
    matchGain.setCurrentAndTargetValue (1.0);
    distSmoothed.reset (sr, 0.05);
    erGain.reset (sr, 0.05);
    transientMaxDb.reset (sr, 0.05);
    dopMix.reset (sr, 0.02);
    dopMix.setCurrentAndTargetValue (wert (dopplerOnParam) > 0.5 ? 1.0 : 0.0);
    for (auto& g : pgGain) { g.reset (sr, 0.05); g.setCurrentAndTargetValue (1.0); }
    sideRatio = 0.0;
    rmsIn = rmsOut = 0.0;
    std::memset (pgCorr, 0, sizeof (pgCorr));

    juce::dsp::ProcessSpec mono { sr, (juce::uint32) chunkSize, 1 };
    juce::dsp::ProcessSpec stereo { sr, (juce::uint32) chunkSize, 2 };
    filterKeyFlags = -1;
    updateDirectFilters (0.0, profileStrength[1], 1.0, 0.0, 0.0);
    monoBassFreqNow = -1.0;
    updateMonoBass (wert (monoBassFreqParam));

    {
        const double apMs[numAllpass] = { 0.71, 1.13, 1.79, 2.83, 4.47, 7.07 };
        int total = 0;
        for (int k = 0; k < numAllpass; ++k)
        {
            apSize[k] = juce::jmax (1, (int) (apMs[k] * 0.001 * sr));
            apOffset[k] = total;
            apPos[k] = 0;
            total += apSize[k];
        }
        apBuffer.setSize (1, total);
    }
    pseudoHp.prepare (mono);
    pseudoHp.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    pseudoHp.setResonance (1.0 / juce::MathConstants<double>::sqrt2);
    pseudoHp.setCutoffFrequency (250.0);
    for (auto* f : { &xLow, &xHigh, &xLowAlign })
        f->prepare (mono);
    xLowAlign.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
    for (auto* f : { &pgLow, &pgHigh, &pgAlign })
        f->prepare (stereo);
    pgAlign.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
    lastXLow = lastXHigh = -1.0;

    // delay lines (power of two, masked index): reflections <= 150 ms + Doppler <= 94 ms
    delayLine.setSize (1, nextPow2 ((int) (maxDelaySeconds * sr) + chunkSize + 8));
    dlMask = delayLine.getNumSamples() - 1;
    sideDelay.setSize (1, nextPow2 ((int) (0.12 * sr) + chunkSize + 8));
    sdMask = sideDelay.getNumSamples() - 1;
    delayWrite = sideWrite = 0;
    {
        const double diffMs[2] = { 0.83, 1.91 };
        int total = 0;
        for (int k = 0; k < 2; ++k)
        {
            erDiffSize[k] = juce::jmax (1, (int) (diffMs[k] * 0.001 * sr));
            erDiffOff[k] = total;
            erDiffPos[k] = 0;
            total += erDiffSize[k];
        }
        erDiff.setSize (2, total);
    }
    std::fill (std::begin (reflKey), std::end (reflKey), -99.0);

    // A/B original and host bypass: input delayed by up to the largest possible latency
    const int maxLatency = juce::jmax ((int) (syncBufferMs[3] * 0.001 * sr), (int) (dopplerBaseSec * sr), maxBlock) + 1;
    abDelay.setSize (2, nextPow2 (maxLatency + chunkSize + 8));
    abMask = abDelay.getNumSamples() - 1;
    abWrite = 0;

    passDelay.setSize (2, maxLatency + (int) (0.101 * sr) + juce::jmax (maxBlock, 16384));   // + input pre-delay (max 100 ms)
    passWrite = 0;
    const int big = juce::jmax (chunkSize, 2048);
    for (auto* b : { &scratch, &dryCopy, &abDry, &roomMix, &directOnly })
        b->setSize (2, big);

    hall.vorbereiten (sr, chunkSize);
    arbeit.setSize (2, chunkSize);
    irDirty.store (true);

    xfDelay.setSize (2, nextPow2 ((int) (0.002 * sr) + 8));
    xfMask = xfDelay.getNumSamples() - 1;
    xfWrite = 0;

    anaDecim = juce::jmax (1, (int) std::round (sr / 48000.0));
    anaBuffer.setSize (2, 2048);
    anaBuffer.clear();
    anaPos = anaDecimCount = 0;
    anaAccL = anaAccR = 0.0;
    anaWork.assign (4096 * 2, 0.0);
    for (int k = 0; k < 2048; ++k)   // periodic Hann window
        anaWindow[k] = (double) (0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * k / 2048.0));

    lastStampEnd = -1; lastStampWasTimeline = -1;
    resetDspState();
    updateLatency();
}

void SpatzelinoStageProcessor::resetDspState()
{
    // clears every signal memory (delay lines, filter states, envelopes); parameters stay
    for (auto& f : directBq) for (auto& b : f) b.reset();
    for (auto& b : monoBassBq) b.reset();
    for (auto& o : erBq) for (auto& st : o) for (auto& b : st) b.reset();
    heightFilter.reset();
    for (auto* b : { &apBuffer, &delayLine, &sideDelay, &erDiff, &passDelay, &abDelay, &xfDelay })
        b->clear();
    xfLp[0] = xfLp[1] = 0.0;
    pseudoHp.reset();
    for (auto* f : { &xLow, &xHigh, &xLowAlign, &pgLow, &pgHigh, &pgAlign })
        f->reset();
    envFast = envSlow = 0.0;
    transientGain = 1.0;
    for (auto& rs : readState) rs = ReadState();
    hall.leeren();
    stilleSamples = 0;
    tapInit = false;
    dopInit = true;
    dopRef = -1.0;
    needsInit = true;
}

void SpatzelinoStageProcessor::reset() { resetDspState(); }
void SpatzelinoStageProcessor::releaseResources() { resetDspState(); }

void SpatzelinoStageProcessor::updateDirectFilters (double d, double s, double metres, double awayLevelDb, double awayShelfDb)
{
    const int flags = (wert (airOnParam) > 0.5 ? 1 : 0) | (wert (proximityOnParam) > 0.5 ? 2 : 0) | (wert (presenceOnParam) > 0.5 ? 4 : 0);
    if (flags == filterKeyFlags && std::abs (d - filterKey[0]) < 0.0005 && s == filterKey[1]
        && std::abs (awayLevelDb - filterKey[2]) < 0.01 && std::abs (awayShelfDb - filterKey[3]) < 0.01
        && std::abs (metres - filterKey[4]) < 0.005)
        return;
    filterKeyFlags = flags;
    filterKey[0] = d; filterKey[1] = s; filterKey[2] = awayLevelDb; filterKey[3] = awayShelfDb; filterKey[4] = metres;

    const double u = s * d;   // psychoacoustic cues follow the position on the stage
    const bool air = (flags & 1) != 0, prox = (flags & 2) != 0, pres = (flags & 4) != 0;
    // proximity: a close microphone has proximity bass that a distant one does not pick up
    directC[0] = Dsp::lowShelf  (sr, warmthFreq, prox ? warmthMaxCutDb * s * d : 0.0);
    // directivity: turned away, the mids and highs drop, the bass radiates (almost) omni
    directC[1] = Dsp::highShelf (sr, directivityFreq, awayLevelDb);
    // presence loss (mix convention): dip at 3 kHz plus a gentle treble shelf
    directC[2] = Dsp::peaking   (sr, presenceFreq, 0.8, pres ? presenceMaxCutDb * s * d : 0.0);
    directC[3] = Dsp::highShelf (sr, highShelfFreq, (pres ? presenceShelfMaxDb * u : 0.0) + awayShelfDb);
    // air absorption over the extra path relative to the 1 m reference (ISO 9613-1)
    directC[4] = air ? Dsp::airAbsorption (sr, (double) juce::jmax (0.0, metres - 1.0)) : Dsp::Coeffs {};
}

void SpatzelinoStageProcessor::updateMonoBass (double f)
{
    if (std::abs (f - monoBassFreqNow) < 0.5)
        return;
    monoBassFreqNow = f;
    monoBassC = Dsp::butterHighPass (sr, (double) f);
}

bool SpatzelinoStageProcessor::readPlayhead (juce::int64& t, double& beats, double& bpm)
{
    phHasBeats = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) if (*b > 1.0 && *b < 1000.0) { bpm = *b; bpmNow.store (bpm); }
            if (auto sig = pos->getTimeSignature())
                if (sig->numerator > 0 && sig->denominator > 0)
                    phBeatsPerBar = juce::jlimit (0.25, 64.0, sig->numerator * 4.0 / sig->denominator);
            beatsPerBarNow.store (phBeatsPerBar);
            if (auto q = pos->getPpqPosition())
            {
                beats = *q;
                phHasBeats = true;
                // bar-aligned position: (bars so far) x bar length + position inside the bar, so
                // that a path of N bars starts on a bar line even after a time-signature change
                phBarBeats = *q;
                if (auto bar = pos->getBarCount())
                    if (auto barStart = pos->getPpqPositionOfLastBarStart())
                        phBarBeats = (double) *bar * phBeatsPerBar + (*q - *barStart);
            }
            if (pos->getIsPlaying())
                if (auto samples = pos->getTimeInSamples())
                {
                    t = *samples;
                    return true;
                }
        }
    return false;
}

RoomModel::Room SpatzelinoStageProcessor::roomForBus (int bus) const
{
    if (bus >= 0 && Shm::busAlive (bus))
    {
        const auto& b = Shm::region().bus[bus];
        return { b.roomW.load(), b.roomD.load(), b.roomH.load(), b.material.load() };
    }
    return RoomModel::preset (1);
}

void SpatzelinoStageProcessor::writeAbDelay (const juce::AudioBuffer<double>& in, int n)
{
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* dst = abDelay.getWritePointer (ch);
        const auto* src = in.getReadPointer (ch);
        for (int i = 0; i < n; ++i)
            dst[(abWrite + i) & abMask] = src[i];
    }
}

void SpatzelinoStageProcessor::readAbDelay (juce::AudioBuffer<double>& out, int n, int delaySamples) const
{
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto* src = abDelay.getReadPointer (ch);
        auto* dst = out.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
            dst[i] = src[(abWrite + i - delaySamples) & abMask];
    }
}

//==============================================================================
// Everything between input and output runs in the 64-bit block 'arbeit'. With a 32-bit host the
// result is rounded exactly once, here at the output.
// Copies between host and working block keep even denormal numbers (neutral = bit for bit), the
// signal processing in between flushes them.
struct MitDenormalen
{
    juce::ScopedNoDenormals merker;      // restores the mode at the end
    MitDenormalen() { juce::FloatVectorOperations::disableDenormalisedNumberSupport (false); }
};

template <typename T> void SpatzelinoStageProcessor::inArbeit (juce::AudioBuffer<T>& b, int start, int len)
{
    const MitDenormalen genau;
    const bool mono = getTotalNumInputChannels() < 2;
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto* q = b.getReadPointer (mono ? 0 : ch) + start;
        auto* z = arbeit.getWritePointer (ch);
        for (int i = 0; i < len; ++i) z[i] = (double) q[i];
    }
}
template <typename T> void SpatzelinoStageProcessor::ausArbeit (juce::AudioBuffer<T>& b, int start, int len)
{
    const MitDenormalen genau;
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto* q = arbeit.getReadPointer (ch);
        auto* z = b.getWritePointer (ch) + start;
        for (int i = 0; i < len; ++i) z[i] = (T) q[i];
    }
}

void SpatzelinoStageProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)          { verarbeite (b, m); }
void SpatzelinoStageProcessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m)         { verarbeite (b, m); }
void SpatzelinoStageProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)  { verarbeiteBypass (b, m); }
void SpatzelinoStageProcessor::processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) { verarbeiteBypass (b, m); }

template <typename T> void SpatzelinoStageProcessor::verarbeite (juce::AudioBuffer<T>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    struct CpuScope
    {
        SpatzelinoStageProcessor& p; juce::int64 t0; int n;
        ~CpuScope()
        {
            if (n <= 0 || p.sr <= 0.0) return;
            const double used = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) / ((double) n / p.sr);
            p.cpuSmoothed += 0.05f * ((float) used - p.cpuSmoothed);
            if (auto* sl = p.slot()) { sl->cpu.store (p.cpuSmoothed); sl->blockSize.store (n); }
        }
    } cpuScope { *this, juce::Time::getHighResolutionTicks(), n };
    handleMidiInput (midi);
    midi.clear();
    if (buffer.getNumChannels() < 2 || n == 0 || arbeit.getNumSamples() < chunkSize)
        return;

    phPlaying = readPlayhead (phTime, phBeats, phBpm);
    phHasTime = phPlaying;
    isPlaying.store (phPlaying);
    if (phHasBeats) { currentBeats.store (phBeats); currentBarBeats.store (phBarBeats); }

    // the host block is processed in chunks of ~2.7 ms (the host position advances per chunk)
    const juce::int64 time0 = phTime;
    const double beats0 = phBeats, bars0 = phBarBeats;
    for (int start = 0; start < n; start += chunkSize)
    {
        const int len = juce::jmin (chunkSize, n - start);
        inArbeit (buffer, start, len);
        juce::AudioBuffer<double> chunk (arbeit.getArrayOfWritePointers(), 2, len);   // refers, no allocation
        const double dBeats = (double) start / sr * phBpm / 60.0;
        phTime = time0 + start;
        phBeats = beats0 + dBeats;
        phBarBeats = bars0 + dBeats;
        processChunk (chunk);
        ausArbeit (buffer, start, len);
    }
}

template <typename T> void SpatzelinoStageProcessor::verarbeiteBypass (juce::AudioBuffer<T>& buffer, juce::MidiBuffer& midi)
{
    // host bypass: the dry input, delayed by the reported latency (the host still compensates
    // it), so that a bypassed track stays in time with the others. No feed to the Returns.
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0 || arbeit.getNumSamples() < chunkSize)
        return;
    const int lat = getLatencySamples();
    for (int start = 0; start < n; start += chunkSize)
    {
        const int len = juce::jmin (chunkSize, n - start);
        inArbeit (buffer, start, len);
        writeAbDelay (arbeit, len);
        readAbDelay (arbeit, len, lat);
        ausArbeit (buffer, start, len);
        abWrite = (abWrite + len) & abMask;
    }
    sendingToRoom.store (false);
    isNeutral.store (false);
    lastStampEnd = -1;
    needsFlush.store (true);   // no stale reflections / reverb tail after the bypass
    if (auto* s = slot())
    {
        s->heartbeat.store (juce::Time::getMillisecondCounter());
        s->sending.store (0);
        for (auto& g : s->busGain) g.store (0.0f);
    }
}

void SpatzelinoStageProcessor::processChunk (juce::AudioBuffer<double>& buffer)
{
    const int n = buffer.getNumSamples();
    const int mode = getMode();
    if (mode != modeRoom)
    {
        for (auto& b : Shm::region().bus)
        {
            auto expected = instanceId;
            b.owner.compare_exchange_strong (expected, 0);
        }
        roomIsSecondary.store (false);
    }
    if (auto* s = slot())
    {
        s->heartbeat.store (juce::Time::getMillisecondCounter());
        s->mode.store (mode);
        s->sampleRate.store ((int) sr);
    }

    if (needsFlush.exchange (false))
        resetDspState();
    // a non-finite INPUT sample is removed before it reaches any filter or the shared feed ring
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* x = buffer.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
            if (! std::isfinite (x[i])) { buffer.clear (0, n); resetDspState(); nanResets.fetch_add (1); ch = 2; break; }
    }
    // the input, delayed by the latency, is the A/B original (sample-aligned with the result)
    writeAbDelay (buffer, n);
    const bool comparing = isComparing();
    double eIn = 0.0;
    if (mode == modeTrack && ! comparing)
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* x = buffer.getReadPointer (ch);
            for (int i = 0; i < n; ++i) eIn += (double) x[i] * x[i];
        }

    if (mode == modeRoom)         processRoom (buffer);
    else if (mode == modePreview) processPreview (buffer);
    else                          processTrack (buffer);

    if (mode == modeRoom && wert (monoBassOnParam) > 0.5)
        applyMonoBass (buffer);

    // safety: a non-finite sample (NaN / Inf from a broken input or a numerical accident) would
    // poison every filter state forever -> silence this chunk and start the signal memory anew
    {
        bool finite = true;
        for (int ch = 0; ch < 2 && finite; ++ch)
        {
            const auto* x = buffer.getReadPointer (ch);
            for (int i = 0; i < n; ++i)
                if (! std::isfinite (x[i])) { finite = false; break; }
        }
        if (! finite)
        {
            buffer.clear (0, n);
            resetDspState();
            nanResets.fetch_add (1);
        }
    }

    if (mode == modeTrack && ! comparing)
    {
        double eOut = 0.0;
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* x = buffer.getReadPointer (ch);
            for (int i = 0; i < n; ++i) eOut += (double) x[i] * x[i];
        }
        if (eIn > 1.0e-9 * n)
        {
            const double a = 1.0 - std::exp (-(double) n / (3.0 * (double) sr));
            rmsIn  += a * ((double) std::sqrt (eIn / (2 * n)) - rmsIn);
            rmsOut += a * ((double) std::sqrt (eOut / (2 * n)) - rmsOut);
        }
    }
    if (comparing)
    {
        const bool match = wert (compareMatchParam) > 0.5 && mode == modeTrack && rmsIn > 1.0e-6;
        const double g = match ? juce::jlimit (0.0625, 16.0, rmsOut / rmsIn) : 1.0;
        compareGainDb.store (juce::Decibels::gainToDecibels (g));
        matchGain.setTargetValue (g);
        if (mode != modeRoom)
        {
            readAbDelay (buffer, n, getLatencySamples());
            if (matchGain.isSmoothing() || matchGain.getCurrentValue() != 1.0)
            {
                auto* l = buffer.getWritePointer (0);
                auto* r = buffer.getWritePointer (1);
                for (int i = 0; i < n; ++i)
                {
                    const double gg = matchGain.getNextValue();
                    l[i] *= gg;
                    r[i] *= gg;
                }
            }
        }
    }
    else
        matchGain.setCurrentAndTargetValue (1.0);
    abWrite = (abWrite + n) & abMask;

    // metering (before the mono check, so the meter shows the real stereo image)
    auto* left  = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (1);
    double sLR = 0.0, sLL = 0.0, sRR = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double l = left[i], r = right[i];
        sLR += l * r; sLL += l * l; sRR += r * r;
    }
    const double a = 1.0 - std::exp (-(double) n / (0.1 * sr));
    corrLR += a * (sLR / n - corrLR);
    corrLL += a * (sLL / n - corrLL);
    corrRR += a * (sRR / n - corrRR);
    const double denom = std::sqrt (corrLL * corrRR);
    correlation.store (denom > 1.0e-20 ? (double) juce::jlimit (-1.0, 1.0, corrLR / denom) : 1.0);
    levelSm += a * (std::sqrt (0.5 * (sLL + sRR) / n) - levelSm);
    outputLevel.store ((double) levelSm);

    if (mode == modeTrack)
        analyse (buffer, n);

    if (wert (monoParam) > 0.5)
        for (int i = 0; i < n; ++i)
            left[i] = right[i] = 0.5 * (left[i] + right[i]);
}

void SpatzelinoStageProcessor::applyMonoBass (juce::AudioBuffer<double>& buffer)
{
    // Linkwitz-Riley 4 high-pass on the side signal: below the frequency the image is mono,
    // the mid (= the mono sum) is not touched at all
    updateMonoBass (wert (monoBassFreqParam));
    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    for (int i = 0, n = buffer.getNumSamples(); i < n; ++i)
    {
        const double mid = 0.5 * ((double) l[i] + (double) r[i]);
        const double side = monoBassBq[1].process (monoBassC, monoBassBq[0].process (monoBassC, 0.5 * ((double) l[i] - (double) r[i])));
        l[i] = (double) (mid + side);
        r[i] = (double) (mid - side);
    }
    monoBassBq[0].flush(); monoBassBq[1].flush();
}

void SpatzelinoStageProcessor::applyPhaseGuard (juce::AudioBuffer<double>& buffer)
{
    // Splits L and R into three bands (same crossovers as "Breite pro Band"). If a band of the
    // INPUT is clearly out of phase (correlation below the threshold), the right channel of that
    // band is inverted. Out-of-phase content would vanish in mono; inverted it is preserved.
    const int n = buffer.getNumSamples();
    const double fl = wert (xoverLowParam), fh = juce::jmax (wert (xoverHighParam), fl * 1.5);
    pgLow.setCutoffFrequency (fl);
    pgHigh.setCutoffFrequency (fh);
    pgAlign.setCutoffFrequency (fh);
    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    double acc[3][3] {};
    double bandsL[3], bandsR[3];
    for (int i = 0; i < n; ++i)
    {
        double restL, restR;
        pgLow.processSample (0, l[i], bandsL[0], restL);
        pgLow.processSample (1, r[i], bandsR[0], restR);
        pgHigh.processSample (0, restL, bandsL[1], bandsL[2]);
        pgHigh.processSample (1, restR, bandsR[1], bandsR[2]);
        bandsL[0] = pgAlign.processSample (0, bandsL[0]);
        bandsR[0] = pgAlign.processSample (1, bandsR[0]);
        double outL = 0.0, outR = 0.0;
        for (int b = 0; b < 3; ++b)
        {
            acc[b][0] += bandsL[b] * bandsR[b];
            acc[b][1] += bandsL[b] * bandsL[b];
            acc[b][2] += bandsR[b] * bandsR[b];
            outL += bandsL[b];
            outR += bandsR[b] * pgGain[b].getNextValue();
        }
        l[i] = outL;
        r[i] = outR;
    }
    const double a = 1.0 - std::exp (-(double) n / (0.3 * (double) sr));
    const double thr = wert (phaseThreshParam);
    for (int b = 0; b < 3; ++b)
    {
        for (int k = 0; k < 3; ++k)
            pgCorr[b][k] += a * (acc[b][k] / (double) n - pgCorr[b][k]);
        const double den = std::sqrt (pgCorr[b][1] * pgCorr[b][2]);
        const double c = den > 1.0e-10 ? pgCorr[b][0] / den : 0.0;
        phaseBandCorr[b].store (c);
        bool flipped = phaseBandFlipped[b].load();
        if (! flipped && c < thr && den > 1.0e-8)           flipped = true;
        else if (flipped && (c > thr * 0.5 || den < 1.0e-9)) flipped = false; // hysteresis
        phaseBandFlipped[b].store (flipped);
        pgGain[b].setTargetValue (flipped ? -1.0 : 1.0);
    }
}

//==============================================================================
void SpatzelinoStageProcessor::processTrack (juce::AudioBuffer<double>& buffer)
{
    const int n = buffer.getNumSamples();
    const bool stereoIn = getTotalNumInputChannels() >= 2;
    auto& h = Shm::region();
    auto* sl = slot();

    // a silent track sleeps: after one second of digital silence every tail (reflections, Doppler,
    // filters) has ended and only the control part keeps running
    {
        bool stumm = true;
        for (int ch = 0; ch < 2 && stumm; ++ch)
        {
            const auto* x = buffer.getReadPointer (ch);
            for (int i = 0; i < n && stumm; ++i) stumm = x[i] == 0.0;
        }
        stilleSamples = stumm ? juce::jmin (stilleSamples + n, (juce::int64) (10.0 * sr)) : 0;
    }
    const bool schlaeft = stilleSamples > (juce::int64) sr;
    schlaeftJetzt.store (schlaeft);

    // ---- fast input envelope (peak per chunk, before any processing): envelope followers ----
    double inEnvDb = -120.0;
    {
        double pk = 0.0;
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            pk = juce::jmax (pk, buffer.getMagnitude (ch, 0, n));
        if (std::isfinite (pk) && pk > 1.0e-6) inEnvDb = juce::jmin (20.0, 20.0 * std::log10 (pk));
        if (sl) sl->envDb.store (inEnvDb);
    }

    // ---- M/S recording -> L/R (glides over one chunk when switched) ------------------------
    if (const double ziel = stereoIn && wert (msParam) > 0.5 ? 1.0 : 0.0; ziel > 0.0 || msBlende > 0.0)
    {
        auto* L = buffer.getWritePointer (0); auto* R = buffer.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            const double g = msBlende + (ziel - msBlende) * (i + 1) / n, m = L[i], s0 = R[i];
            L[i] = m + g * s0;
            R[i] = (1.0 - g) * s0 + g * (m - s0);
        }
        msBlende = ziel;
    }
    if (mitschnitt.laeuft() && phHasTime) mitschnitt.nimm (buffer.getReadPointer (0), buffer.getReadPointer (1), n, phTime);

    // ---- stereo image of the INPUT (before anything here), then the pan compensation ----
    const bool meters = metersWanted.load (std::memory_order_relaxed);
    if (meters && ! schlaeft) inMeter.push (buffer.getReadPointer (0), stereoIn ? buffer.getReadPointer (1) : nullptr, n);
    {
        // rotation of the L/R plane by -q*pi/4: a source recorded at pan q ends up in the centre
        // (constant power: a mono source panned with any equal-power law is restored exactly)
        const double q = juce::jlimit (-1.0, 1.0, wert (inputBalanceParam) / 100.0);
        const double alpha = -q * juce::MathConstants<double>::pi * 0.25;
        const double c1 = std::cos (alpha), s1 = std::sin (alpha);
        if (stereoIn && (q != 0.0 || rotSin != 0.0))
        {
            auto* L = buffer.getWritePointer (0);
            auto* R = buffer.getWritePointer (1);
            const double c0 = rotCos, s0 = rotSin;
            const bool still = c0 == c1 && s0 == s1;
            for (int i = 0; i < n; ++i)
            {
                const double t = still ? 1.0 : (double) (i + 1) / (double) n;   // glide over the chunk (no zipper)
                const double c = c0 + (c1 - c0) * t, sn = s0 + (s1 - s0) * t;
                const double l = L[i], r = R[i];
                L[i] = c * l - sn * r;
                R[i] = sn * l + c * r;
            }
        }
        rotCos = c1; rotSin = s1;
    }

    // ---- shared values automated on any member: group fader / send / mute, listener ----
    {
        const int grpNow = sl != nullptr ? juce::jlimit (0, Shm::numGroups, sl->group.load()) : 0;
        if (grpNow != mirrorGroup)
        {
            // joined / left a group: start from the group's values, never push ours into it
            mirrorGroup = grpNow;
            mirrorGrpLevel.lastAudio = mirrorGrpSend.lastAudio = mirrorGrpMute.lastAudio = std::numeric_limits<double>::quiet_NaN();
        }
        if (grpNow > 0)
        {
            auditMirror (mirrorGrpLevel, wert (grpLevelParam), &h.group[grpNow].levelDb);
            auditMirror (mirrorGrpSend, wert (grpSendParam), &h.group[grpNow].sendDb);
            auditMirrorInt (mirrorGrpMute, wert (grpMuteParam), &h.group[grpNow].mute);
        }
        auditMirror (mirrorListenerX, wert (listenerXParam), &h.listenerX);
        auditMirror (mirrorListenerY, wert (listenerYParam), &h.listenerY);
    }

    const bool phaseGuard = wert (phaseGuardParam) > 0.5 && stereoIn;
    if (phaseGuard && ! schlaeft)
        applyPhaseGuard (buffer);

    const int profile = juce::jlimit (0, 2, (int) wert (profileParam));
    const double s = profileStrength[profile];

    // ---- effective position: parameters, path, LFO, listener --------------------------
    double basePan = wert (panParam) / 100.0;
    double baseDist = wert (distanceParam) / 100.0;
    double baseHeight = wert (heightParam);
    double posWidth = wert (widthParam), posDir = wert (directionParam), posSize = wert (sizeParam);
    // morph A -> B: one automatable fader instead of five lanes (replaces the position parameters)
    if (wert (morphOnParam) > 0.5 && morphHas[0].load() && morphHas[1].load())
    {
        const double m = juce::jlimit (0.0, 1.0, wert (morphParam) / 100.0);
        auto mix = [this, m] (int k) { const double a = morphPoint[0][k].load(), b = morphPoint[1][k].load(); return a + (b - a) * m; };
        basePan = mix (0) / 100.0; baseDist = mix (1) / 100.0; baseHeight = mix (2);
        posWidth = mix (3);
        // direction takes the short way round (-170 -> 170 passes 180, not 0)
        {
            const double a = morphPoint[0][4].load(), b = morphPoint[1][4].load();
            double d = std::fmod (b - a + 540.0, 360.0) - 180.0;
            double v = a + d * m;
            if (v > 180.0) v -= 360.0; else if (v < -180.0) v += 360.0;
            posDir = v;
        }
        posSize = mix (5);
    }
    const bool pathOn = wert (pathOnParam) > 0.5;
    const bool lfoOn = wert (lfoOnParam) > 0.5;
    {
        const juce::SpinLock::ScopedTryLockType lock (pathLock);
        // swap instead of copy: no memory allocation on the audio thread
        if (lock.isLocked() && pathDirty.load()) { std::swap (pathAudio, pathShared); pathDirty.store (false); }
    }
    const double freeBeats = (double) freeSamples / sr * phBpm / 60.0;
    if (pathOn && ! pathAudio.empty())
    {
        const double ph = Motion::pathPhase (phHasBeats ? phBarBeats : freeBeats,
                                            Motion::pathLengthBeats ((int) wert (pathLengthParam), phBeatsPerBar), (int) wert (pathModeParam));
        currentPathPhase.store (ph);
        float pp = (float) basePan, pd = (float) baseDist, ph2 = (float) baseHeight;
        Motion::evalPath (pathAudio, (float) ph, pp, pd, ph2);
        const int axes = pathAxesAudio.load();
        basePan = pp;
        if (axes & Motion::axisDistance) baseDist = pd;
        if (axes & Motion::axisHeight)   baseHeight = ph2;
    }
    const bool playingSynced = phPlaying && phHasBeats;
    if (lfoOn)
    {
        // synced to the song position while playing, free running (at the song tempo) when stopped
        double beatsLfo = playingSynced ? phBarBeats : freeBeats;
        // beats since the LFO started (playback start or LFO switched on). Counted, not derived
        // from the position: a cycle jumping back does not fade it in again.
        if (! lfoWasRunning || playingSynced != wasPlayingLfo) lfoGelaufen = 0.0;
        const double sinceStart = lfoGelaufen;
        lfoGelaufen += (double) n / sr * phBpm / 60.0;
        if (wert (lfoStartParam) > 0.5) beatsLfo = sinceStart;   // phase 0 at the start of playback
        const double phase = beatsLfo / Motion::rateBeats ((int) wert (lfoRateParam), phBeatsPerBar) + wert (lfoPhaseParam) / 360.0;
        // random shape: a fixed seed gives the same course in every session (slot numbers change)
        const int seedParam = juce::roundToInt (wert (lfoSeedParam));
        const auto seed = seedParam > 0 ? (std::uint32_t) seedParam * 7919u : (std::uint32_t) slotIndex.load();
        float x, y;
        Motion::lfo ((int) wert (lfoShapeParam), phase, x, y, seed);
        // fade-in of the depth over 0 / 1 / 2 / 4 / 8 bars after the start (S-curve)
        static const double fadeBars[] = { 0.0, 1.0, 2.0, 4.0, 8.0 };
        const double bars = fadeBars[juce::jlimit (0, 4, (int) wert (lfoFadeParam))];
        double depth = 1.0;
        if (bars > 0.0)
        {
            const double f = (double) juce::jlimit (0.0, 1.0, sinceStart / (bars * phBeatsPerBar));
            depth = f * f * (3.0 - 2.0 * f);
        }
        basePan += depth * wert (lfoPanParam) / 100.0 * x;
        baseDist += depth * wert (lfoDistParam) / 100.0 * 0.5 * y;
        baseHeight += depth * wert (lfoHeightParam) / 100.0 * HeightModel::maxDeg * y;
    }
    lfoWasRunning = lfoOn;
    wasPlayingLfo = playingSynced;

    // envelope follower: the loudness of this track (or another one) moves the source
    if (wert (followOnParam) > 0.5)
    {
        double srcDb = inEnvDb;
        if (wert (followSrcParam) > 0.5)
        {
            const int fs = followSlot.load();
            srcDb = (fs >= 0 && fs < Shm::maxSlots && Shm::isAlive (h.slots[fs])) ? h.slots[fs].envDb.load() : -120.0;
            if (! std::isfinite (srcDb)) srcDb = -120.0;
            srcDb = juce::jlimit (-120.0, 20.0, srcDb);
        }
        if (! std::isfinite (followEnvDb)) followEnvDb = -120.0;
        const double tA = juce::jmax (0.1, wert (followAttParam)) * 0.001, tR = juce::jmax (1.0, wert (followRelParam)) * 0.001;
        const double c = std::exp (-(double) n / ((double) sr * (srcDb > followEnvDb ? tA : tR)));
        followEnvDb = srcDb + (followEnvDb - srcDb) * c;
        const double thr = juce::jmin (-1.0, wert (followThrParam));
        const double v = juce::jlimit (0.0, 1.0, (followEnvDb - thr) / -thr);   // 0 at the threshold, 1 at 0 dBFS
        followValue.store (v);
        const double amt = wert (followAmtParam) / 100.0 * v;
        switch ((int) wert (followTargetParam))
        {
            case 1:  basePan += amt; break;
            case 2:  baseHeight += amt * HeightModel::maxDeg; break;
            case 3:  posWidth = juce::jlimit (0.0, 200.0, posWidth * (1.0 + amt)); break;
            default: baseDist += amt; break;
        }
    }
    else
    {
        followEnvDb = -120.0;
        followValue.store (0.0);
    }
    freeSamples += n;
    basePan = juce::jlimit (-1.0, 1.0, basePan);
    baseDist = juce::jlimit (0.0, 1.0, baseDist);
    baseHeight = juce::jlimit ((double) HeightModel::minDeg, (double) HeightModel::maxDeg, baseHeight);
    effectivePan.store (basePan);
    effectiveHeight.store (baseHeight);
    if (sl) sl->effHeight.store (baseHeight);
    effectiveDistance.store (baseDist);
    if (sl) { sl->effPan.store (basePan); sl->effDist.store (baseDist); }

    const double pan = juce::jlimit (-1.0, 1.0, basePan - h.listenerX.load());
    const double dTarget = juce::jlimit (0.0, 1.0, baseDist - h.listenerY.load());

    // ---- height (elevation): relative pinna filter, identical on L and R ------------------
    const double heightAmount = wert (heightAmtParam) / 100.0;
    heightFilter.setTarget (heightAmount > 0.0 ? baseHeight : 0.0, heightAmount, wert (earScaleParam) / 100.0);
    if (needsInit) heightFilter.snap();
    const bool heightActive = ! heightFilter.isNeutral();

    // ---- directivity of the instrument ---------------------------------------------------
    const double dirDeg = posDir;
    int rad = (int) wert (radiationParam);
    if (rad == 0) rad = autoRadiation (iconCache.load());
    const auto& pattern = radiation[juce::jlimit (1, 5, rad)];
    const double away = dirDeg == 0.0 ? 0.0
                     : std::pow (0.5 * (1.0 - std::cos (juce::degreesToRadians (dirDeg))), pattern.exponent);
    const bool keepLoudness = wert (keepLoudnessParam) > 0.5;
    const bool comparing = isComparing();
    const double sizeAmt = posSize / 100.0;

    // side-signal tools (all only touch S -> mono sum unchanged)
    const double pseudo = juce::jmax (wert (pseudoParam) / 100.0, sizeAmt);
    const bool monoBass = wert (monoBassOnParam) > 0.5;
    const bool bands = wert (bandOnParam) > 0.5;
    const double wLow = wert (widthLowParam) / 100.0, wMid = wert (widthMidParam) / 100.0, wHigh = wert (widthHighParam) / 100.0;
    const bool bandsActive = bands && ! (wLow == 1.0 && wMid == 1.0 && wHigh == 1.0);
    const bool hasSide = stereoIn || pseudo > 0.0 || pseudoAmount.isSmoothing() || pseudoAmount.getCurrentValue() > 0.0;

    // ---- reverb routing: primary bus = the highest send to a living Hall-Return ----------
    // The room for the early reflections comes from the highest send to a living ROOM or HALL
    // return (a plate or effect return has no room). With Cubase sends: the first living room.
    double busGain[Shm::numBuses] {};
    int primaryBus = -1;
    double best = 0.0;
    const bool reverbOff = wert (reverbOffParam) > 0.5;
    const bool cubaseSends = wert (routingParam) > 0.5;
    bool anyBus = false;
    // named group of this track: shared fader, mute/solo and send offset (all members, all processes)
    const int grp = sl != nullptr ? juce::jlimit (0, Shm::numGroups, sl->group.load()) : 0;
    const auto* gi = grp > 0 ? &h.group[grp] : nullptr;
    const double groupSendDb = gi != nullptr ? gi->sendDb.load() : 0.0;
    // reverb throw: all active sends up by the throw amount (max +6 dB); with no active send the
    // first living return gets (amount - 12) dB, so a throw is heard on a dry track too
    const bool throwing = wert (throwOnParam) > 0.5;
    const double throwDb = wert (throwAmtParam);
    int throwFallback = -1;
    if (throwing)
    {
        bool anySend = false;
        for (int b = 0; b < Shm::numBuses && ! cubaseSends; ++b) anySend = anySend || wert (sendParam[b]) > sendOffDb;
        for (int b = 0; b < Shm::numBuses && ! anySend && throwFallback < 0; ++b)
            if (Shm::busAlive (b)) throwFallback = b;
    }
    // throw target: all active sends, or only the first living return of one type (e.g. a delay)
    const int throwType = (int) wert (throwTargetParam) - 1;
    int throwBus = -1;
    if (throwing && throwType >= 0)
        for (int b = 0; b < Shm::numBuses && throwBus < 0; ++b)
            if (Shm::busAlive (b) && h.bus[b].busType.load() == throwType) throwBus = b;

    // room for the voice: while a track marked "lead voice" sounds, reverb sends and reflections
    // of this track go down by up to voxDuck dB (30 ms in, 400 ms back)
    const bool isLead = wert (voxLeadParam) > 0.5;
    if (sl) sl->lead.store (isLead ? 1 : 0);
    const double duckMax = isLead ? 0.0 : wert (voxDuckParam);
    double duckGain = 1.0;
    if (duckMax > 0.0)
    {
        double leadDb = -120.0;
        for (int i = 0; i < Shm::maxSlots; ++i)
            if (h.slots[i].lead.load (std::memory_order_relaxed) != 0 && Shm::isAlive (h.slots[i]))
                leadDb = juce::jmax (leadDb, (double) h.slots[i].envDb.load (std::memory_order_relaxed));
        if (! std::isfinite (leadDb)) leadDb = -120.0;
        const double want = juce::jlimit (0.0, 1.0, (leadDb + 50.0) / 20.0);   // -50 dB: nothing, -30 dB: full
        const double tc = want > duckSmoothed ? 0.03 : 0.4;
        duckSmoothed = want + (duckSmoothed - want) * std::exp (-(double) n / ((double) sr * tc));
        duckGain = juce::Decibels::decibelsToGain (-duckMax * duckSmoothed);
    }
    else
        duckSmoothed = 0.0;
    duckNow.store (duckSmoothed);

    for (int b = 0; b < Shm::numBuses; ++b)
    {
        double sdb = cubaseSends ? sendOffDb : wert (sendParam[b]);   // Cubase sends: only a throw is added from here
        if (throwing && throwType >= 0)
        {
            if (b == throwBus) sdb = juce::jmin (6.0, juce::jmax (sdb + throwDb, throwDb - 12.0));
        }
        else if (throwing)
            sdb = b == throwFallback ? juce::jmin (6.0, throwDb - 12.0) : (sdb > sendOffDb ? juce::jmin (6.0, sdb + throwDb) : sdb);
        busGain[b] = (reverbOff || sdb <= sendOffDb) ? 0.0 : juce::Decibels::decibelsToGain (sdb + groupSendDb) * duckGain;
        if (busGain[b] > 0.0 && Shm::busAlive (b))
        {
            anyBus = true;
            const int type = h.bus[b].busType.load();
            if ((type == Shm::busRoom || type == Shm::busHall) && busGain[b] > best) { best = busGain[b]; primaryBus = b; }
        }
    }
    if (cubaseSends)
        for (int b = 0; b < Shm::numBuses && primaryBus < 0; ++b)
            if (Shm::busAlive (b) && (h.bus[b].busType.load() == Shm::busRoom || h.bus[b].busType.load() == Shm::busHall))
                primaryBus = b;
    primaryBusNow.store (primaryBus);
    const auto room = roomForBus (primaryBus);

    if (needsInit)
    {
        distSmoothed.setCurrentAndTargetValue (dTarget);
        pseudoAmount.setCurrentAndTargetValue (pseudo);
    }
    distSmoothed.setTargetValue (dTarget);
    distSmoothed.skip (n);
    pseudoAmount.setTargetValue (pseudo);
    const double d = distSmoothed.getCurrentValue();
    // distance in METRES in the actual room of the primary Hall-Return (or the reference club):
    // 0 % = 1 m in front of the listener, 100 % = 0.3 m before the back wall. All geometry
    // (air, reflections, Doppler, the drawing) uses these metres; the profile scales only how
    // strongly the level and the other cues follow them (Realistisch = inverse distance law).
    const double distMetres = RoomModel::metresAt (room, d);
    meterJetzt.store (distMetres, std::memory_order_relaxed);
    const double r = std::pow (distMetres, s);   // effective distance ratio for the level cues
    updateDirectFilters (d, s, distMetres, pattern.levelDb * away, pattern.shelfDb * away);

    // band crossovers run all the time (no stale state -> no click when switched on)
    {
        const double fl = wert (xoverLowParam), fh = juce::jmax (wert (xoverHighParam), fl * 1.5);
        if (fl != lastXLow)  { xLow.setCutoffFrequency (fl); lastXLow = fl; }
        if (fh != lastXHigh) { xHigh.setCutoffFrequency (fh); xLowAlign.setCutoffFrequency (fh); lastXHigh = fh; }
    }
    if (monoBass)
        updateMonoBass (wert (monoBassFreqParam));


    // ---- mute / solo (solo works across all instances on this computer) ------------------
    bool anySolo = false;
    for (int i = 0; i < Shm::maxSlots && ! anySolo; ++i)
    {
        const auto& other = h.slots[i];
        if (other.mode.load() == 0 && Shm::isAlive (other))
        {
            const int og = other.group.load();
            if (other.solo.load() == 1 || (og > 0 && og <= Shm::numGroups && h.group[og].solo.load() != 0))
                anySolo = true;
        }
    }
    const bool groupSolo = gi != nullptr && gi->solo.load() != 0;
    const bool soloMe = wert (soloParam) > 0.5 || groupSolo;
    if (sl) sl->solo.store (wert (soloParam) > 0.5 ? 1 : 0);
    const bool muted = wert (muteParam) > 0.5 || (gi != nullptr && gi->mute.load() != 0) || (anySolo && ! soloMe);
    isMutedNow.store (muted);
    gMute.setTargetValue (muted ? 0.0 : 1.0);
    // track level (the Spatzelino fader): direct sound, reflections AND reverb feed together
    const double levelDb = wert (levelParam);
    const double groupLevelDb = gi != nullptr ? gi->levelDb.load() : 0.0;
    const double levelGain = (levelDb <= levelOffDb || groupLevelDb <= levelOffDb) ? 0.0
                          : (levelDb + groupLevelDb == 0.0 ? 1.0 : juce::Decibels::decibelsToGain (levelDb + groupLevelDb));
    if (needsInit) gLevel.setCurrentAndTargetValue (levelGain); else gLevel.setTargetValue (levelGain);

    // ---- Doppler: the true propagation delay of the distance CHANGE -----------------------
    // delay = latency + (r - ref) / c. While the source moves, ref stays fixed: the pitch is
    // exactly the physical one, 1 - v/c, without the glide back of a high-passed model. Only
    // while the source rests does ref follow r, so slowly (<= 0.05 % speed, < 1 cent, below the
    // pitch JND) that it cannot be heard: a resting source ends up without a time offset again.
    const bool doppler = wert (dopplerOnParam) > 0.5;
    if (needsInit) dopMix.setCurrentAndTargetValue (doppler ? 1.0 : 0.0);
    dopMix.setTargetValue (doppler ? 1.0 : 0.0);
    const bool dopplerRun = doppler || dopMix.isSmoothing() || dopMix.getCurrentValue() > 0.0;
    const double dopBase = (double) dopplerBaseSec * sr;
    const double dopAmt = juce::jmax (0.01, (double) wert (dopplerAmtParam) / 50.0);
    double dopTarget = dopBase;
    if (dopplerRun)
    {
        const double chunkSec = (double) n / (double) sr;
        if (dopRef < 0.0 || dopInit) { dopRef = r; dopRPrev = r; }
        const bool moving = std::abs (r - dopRPrev) > 0.02 * chunkSec;   // faster than 2 cm/s
        dopRPrev = r;
        if (! moving)
        {
            const double maxStep = (double) (0.0005 * RoomModel::speedOfSound / dopAmt) * chunkSec;
            if (std::abs (r - dopRef) <= maxStep) dopRef = r;
            else dopRef += r > dopRef ? maxStep : -maxStep;
        }
        // keep the excursion inside the latency budget (margin for the sinc interpolator)
        const double maxExc = dopBase - (double) (Dsp::SincTable::half + 4);
        const double exc = (double) (r - dopRef) / RoomModel::speedOfSound * dopAmt * sr;
        if (std::abs (exc) > maxExc)
            dopRef = r - (double) (std::copysign (maxExc, exc) / (dopAmt * sr) * RoomModel::speedOfSound);
        dopTarget = dopBase + juce::jlimit (-maxExc, maxExc, exc);
        // at rest and re-centred: whole samples (an exact copy, no interpolation at all). Not
        // while ref still creeps, that would turn the creep into 1-sample steps.
        if (! moving && dopRef == r) dopTarget = std::round (dopTarget);
    }
    else
        dopRef = -1.0;
    if (dopInit || ! dopplerRun) { dopCur = dopTarget; dopInit = false; }
    const double dopSmooth = 1.0 - std::exp (-1.0 / (0.02 * sr));   // 20 ms: rounds the corners of the distance ramps

    // ---- direct sound: mid/side panner with constant power -------------------------------
    const bool lawMinus3 = wert (panLawParam) > 0.5;
    const double lawGain = lawMinus3 ? 0.70710678 : 1.0;
    double width = hasSide ? posWidth / 100.0 * (1.0 + 0.5 * sizeAmt) : 0.0;
    if (wert (narrowOnParam) > 0.5)
        width *= std::pow (r, widthExponent);
    const double k = width * (1.0 - std::abs (pan));
    const double compSq = 1.0 + (width * width - k * k) * sideRatio;
    const double comp = juce::jlimit (1.0, juce::MathConstants<double>::sqrt2, std::sqrt (compSq));

    const double distanceDb = -20.0 * std::log10 (r);
    const double directDb = keepLoudness ? 0.0 : distanceDb;   // directivity acts as a filter (bass stays)
    const double directGain = (directDb == 0.0 ? 1.0 : juce::Decibels::decibelsToGain (directDb)) * lawGain;
    double ml, mr;
    panGains (pan, ml, mr);
    const double compensationDb = keepLoudness ? juce::jmin (maxCompensationDb, -distanceDb) : 0.0;

    auto setSm = [this] (juce::SmoothedValue<double>& v, double target)
    {
        if (needsInit) v.setCurrentAndTargetValue (target);
        else           v.setTargetValue (target);
    };
    setSm (gMidL, ml * directGain);
    setSm (gMidR, mr * directGain);
    setSm (gSide, k * directGain);
    setSm (gComp, comp);
    displaySpread.store (juce::jmin (1.5, k * juce::jmin (1.0, std::sqrt (sideRatio)) + 0.15 * sizeAmt));
    transientMaxDb.setTargetValue (wert (transientOnParam) > 0.5 ? transientMaxCutDb * s * d : 0.0);

    // ---- early reflections from the room model (all image sources up to 3rd order) ---------
    // recomputed only when the geometry changes; every image keeps its tap (stable identity)
    const bool airOn = wert (airOnParam) > 0.5;
    bool geometryMoving = false;
    {
        const double key[8] = { room.w, room.d, room.h, (double) room.material, pan, distMetres, heightFilter.getCurrent(), airOn ? 1.0 : 0.0 };
        if (! std::equal (key, key + 8, reflKey))
        {
            geometryMoving = true;
            std::copy (key, key + 8, reflKey);
            reflCache = RoomModel::reflections (room, pan, distMetres, 0.0, 0.0, heightFilter.getCurrent());
            for (int o = 0; o < 3; ++o)
            {
                // each wall hit: (1 - alpha_band) / (1 - alpha_mid); air over the whole path
                erC[o][0] = Dsp::lowShelf  (sr, 250.0, (o + 1) * reflCache.lowDbPerReflection);
                erC[o][1] = Dsp::highShelf (sr, 2000.0, (o + 1) * reflCache.highDbPerReflection);
                erC[o][2] = airOn ? Dsp::airAbsorption (sr, juce::jmax (0.0, (double) reflCache.orderDistanceM[o] - 1.0)) : Dsp::Coeffs {};
            }
        }
    }
    const auto& refl = reflCache;
    const double maxTap = (double) (dlMask + 1) - (double) n - dopBase * 2.0 - 8.0;
    const double spread = 1.0 + sizeAmt;
    int activeTaps[maxReflections];
    int numActive = 0;
    for (int t = 0; t < refl.count; ++t)
    {
        const auto& rf = refl.refl[(size_t) t];
        // at rest the taps sit on whole samples (exact, no interpolation loss; the timing error
        // of <= half a sample is 11 us at 44.1 kHz); while moving they glide fractionally
        const double dly = juce::jmin (maxTap, (double) rf.delayMs * 0.001 * sr);
        tapDelayNow[t] = geometryMoving ? dly : std::round (dly);
        const double tp = juce::jlimit (-1.0, 1.0, pan + (rf.pan - pan) * spread * (1.0 - std::abs (pan))); // collapses at +/-100 %
        double pl, pr;
        panGains (tp, pl, pr);
        tapLNow[t] = rf.gain * pl * 0.7071 * lawGain;
        tapRNow[t] = rf.gain * pr * 0.7071 * lawGain;
        tapOrder[t] = juce::jlimit (0, 2, rf.order - 1);
    }
    if (! tapInit)
    {
        std::copy (tapDelayNow, tapDelayNow + maxReflections, tapDelayPrev);
        std::copy (tapLNow, tapLNow + maxReflections, tapLPrev);
        std::copy (tapRNow, tapRNow + maxReflections, tapRPrev);
        tapInit = true;
    }
    // taps at rest (same whole-sample delay and gain as in the last chunk): fast path without
    // per-sample interpolation - the usual case for a source that is not moving
    bool tapsStatic = true;
    int tapInt[maxReflections];
    for (int t = 0; t < refl.count; ++t)
    {
        if (tapLNow[t] != 0.0 || tapRNow[t] != 0.0 || tapLPrev[t] != 0.0 || tapRPrev[t] != 0.0)
            activeTaps[numActive++] = t;
        tapsStatic = tapsStatic && tapDelayPrev[t] == tapDelayNow[t] && tapLPrev[t] == tapLNow[t] && tapRPrev[t] == tapRNow[t];
        tapInt[t] = (int) tapDelayNow[t];
    }
    const bool erOn = wert (erOnParam) > 0.5;
    const double erLevel = (1.0 - 1.0 / r)
                        * juce::Decibels::decibelsToGain (erMaxDb + refl.levelDb + pattern.erDb * away + compensationDb)
                        * (wert (erAmountParam) / 50.0);
    setSm (erGain, erOn ? erLevel * duckGain : 0.0);
    const bool scharf = neuerKlang.load (std::memory_order_relaxed) && sr < 150000.0;   // full treble while the source moves
    const bool hermiteTaps = sr < 150000.0;   // above, linear interpolation is already flat to 0.1 dB at 20 kHz

    // ---- reverb feed (constant level and colour = diffuse field), pre-delay in the Return --
    const bool feedOn = anyBus && ! comparing;
    sendingToRoom.store (feedOn);
    const double feedGainDb = feedDb + compensationDb + wert (reverbTrimParam);
    double fl, fr;
    panGains (pan, fl, fr);
    setSm (gFeed, feedOn ? juce::Decibels::decibelsToGain (feedGainDb) * 0.7071 * lawGain : 0.0);
    if (sl)
    {
        for (int b = 0; b < Shm::numBuses; ++b) sl->busGain[b].store (feedOn ? busGain[b] : 0.0);
        sl->routing.store (cubaseSends ? 1 : 0);
        sl->levelDb.store (levelDb);
        sl->feedDistance.store (d);
        sl->sending.store (feedOn ? 1 : 0);
    }
    needsInit = false;

    // ---- exact neutral position -> bit-perfect --------------------------------------------
    const bool neutral = pan == 0.0 && dTarget == 0.0 && d == 0.0 && away == 0.0 && ! lawMinus3
                      && pseudo == 0.0 && ! pseudoAmount.isSmoothing() && pseudoAmount.getCurrentValue() == 0.0
                      && ! monoBass && ! bandsActive && ! phaseGuard && ! dopplerRun && sizeAmt == 0.0 && ! heightActive
                      && (! stereoIn || width == 1.0)
                      && ! gMidL.isSmoothing() && ! gMidR.isSmoothing() && ! gSide.isSmoothing()
                      && erGain.getCurrentValue() == 0.0 && ! erGain.isSmoothing()
                      && transientMaxDb.getCurrentValue() == 0.0 && ! transientMaxDb.isSmoothing()
                      && gMute.getCurrentValue() == 1.0 && ! gMute.isSmoothing()
                      && gLevel.getCurrentValue() == 1.0 && ! gLevel.isSmoothing();
    isNeutral.store (neutral);
    if (neutral)
        for (int ch = 0; ch < 2; ++ch)
            dryCopy.copyFrom (ch, 0, buffer, ch, 0, n);   // preallocated: no allocation
    if (schlaeft)
    {
        for (auto* v : { &gMidL, &gMidR, &gSide, &gComp, &gFeed, &gMute, &gLevel, &erGain, &transientMaxDb, &pseudoAmount, &dopMix }) v->skip (n);
        if (heightFilter.isMoving()) heightFilter.snap();
        dopCur = dopTarget;
        envFast = envSlow = 0.0; transientGain = 1.0;
        std::copy (tapDelayNow, tapDelayNow + maxReflections, tapDelayPrev);
        std::copy (tapLNow, tapLNow + maxReflections, tapLPrev);
        std::copy (tapRNow, tapRNow + maxReflections, tapRPrev);
        buffer.clear();
        if (feedOn) { scratch.clear (0, n); writeFeed (scratch, n, (phHasTime ? phTime : freeCounter) - getLatencySamples(), phHasTime); }
        else lastStampEnd = -1;
        freeCounter += n;
        return;
    }
    const bool filtersNeutral = d == 0.0 && dTarget == 0.0 && ! distSmoothed.isSmoothing() && away == 0.0;

    auto* left  = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (1);
    double* dirL = directOnly.getWritePointer (0);
    double* dirR = directOnly.getWritePointer (1);
    auto* dl = delayLine.getWritePointer (0);
    auto* sd = sideDelay.getWritePointer (0);
    auto* ap = apBuffer.getWritePointer (0);

    const int feedN = juce::jmin (n, scratch.getNumSamples());
    auto* feedL = scratch.getWritePointer (0);
    auto* feedR = scratch.getWritePointer (1);

    const double atkFast = std::exp (-1.0 / (0.0003 * (double) sr));
    const double atkSlow = std::exp (-1.0 / (0.020 * (double) sr));
    const double rel     = std::exp (-1.0 / (0.030 * (double) sr));
    const double gainSmooth = std::exp (-1.0 / (0.002 * (double) sr));
    constexpr double apGain = 0.5;
    const double invN = 1.0 / (double) n;

    double eM = 0.0, eS = 0.0;

    for (int i = 0; i < n; ++i)
    {
        const double inL = left[i];
        const double inR = right[i];
        double mid = stereoIn ? 0.5 * (inL + inR) : inL;
        double side = stereoIn ? 0.5 * (inL - inR) : 0.0;

        // mono widening: decorrelated copy of the mid signal as extra side signal
        const double pa = pseudoAmount.getNextValue();
        {
            double x = mid;
            for (int a = 0; a < numAllpass; ++a)
            {
                double& cell = ap[apOffset[a] + apPos[a]];
                const double y = cell - apGain * x;
                cell = x + apGain * y;
                x = y;
                if (++apPos[a] >= apSize[a]) apPos[a] = 0;
            }
            const double synth = pseudoHp.processSample (0, x);
            if (pa > 0.0)
                side += synth * pa * pseudoMaxSide;
        }
        if (monoBass)
            side = (double) monoBassBq[1].process (monoBassC, monoBassBq[0].process (monoBassC, (double) side));
        {
            double low, rest, mBand, high;
            xLow.processSample (0, side, low, rest);
            xHigh.processSample (0, rest, mBand, high);
            low = xLowAlign.processSample (0, low);
            if (bandsActive)
                side = low * wLow + mBand * wMid + high * wHigh;
        }
        eM += (double) mid * mid;
        eS += (double) side * side;

        dl[delayWrite] = mid;
        sd[sideWrite] = side;

        // Doppler: identical (time-varying) delay on mid and side -> on L and R
        double dopM = 1.0;
        if (dopplerRun)
        {
            if (dopCur != dopTarget)
            {
                dopCur += juce::jlimit (-dopplerMaxRate, dopplerMaxRate, (dopTarget - dopCur) * dopSmooth);
                if (std::abs (dopTarget - dopCur) < 1.0e-4) dopCur = dopTarget;
            }
            const double midD  = Dsp::readSinc (dl, dlMask, delayWrite, dopCur);
            const double sideD = Dsp::readSinc (sd, sdMask, sideWrite, dopCur);
            dopM = dopMix.getNextValue();
            if (dopM >= 1.0) { mid = midD; side = sideD; }
            else { mid += (midD - mid) * dopM; side += (sideD - side) * dopM; }
        }

        const double x = std::abs (mid);
        envFast = x > envFast ? atkFast * envFast + (1.0 - atkFast) * x : rel * envFast + (1.0 - rel) * x;
        envSlow = x > envSlow ? atkSlow * envSlow + (1.0 - atkSlow) * x : rel * envSlow + (1.0 - rel) * x;
        const double maxCut = transientMaxDb.getNextValue();
        if (maxCut > 0.0)
        {
            double target = 1.0;
            if (envFast > envSlow && envSlow > 1.0e-5)
                target = juce::Decibels::decibelsToGain (-juce::jmin (maxCut, 30.0 * std::log10 (envFast / envSlow)));
            transientGain = gainSmooth * transientGain + (1.0 - gainSmooth) * target;
        }
        else
            transientGain = 1.0;

        const double c = gComp.getNextValue();
        const double midC = c == 1.0 ? mid : mid * c;
        const double gs = gSide.getNextValue();
        double outL = midC * gMidL.getNextValue() + side * gs;
        double outR = midC * gMidR.getNextValue() - side * gs;
        if (transientGain != 1.0) { outL *= transientGain; outR *= transientGain; }

        // distance / directivity / air filters (double precision), identical on L and R
        {
            double vL = outL, vR = outR;
            for (int f = 0; f < numDirect; ++f)
            {
                vL = directBq[f][0].process (directC[f], vL);
                vR = directBq[f][1].process (directC[f], vR);
            }
            if (! filtersNeutral) { outL = (double) vL; outR = (double) vR; }
        }

        // height acts on the direct sound only (reflections come from other directions)
        heightFilter.processSample (outL, outR, heightActive);

        // the image meter measures the INSTRUMENT: direct sound before the reflections are added
        dirL[i] = outL;
        dirR[i] = outR;

        const double eg = erGain.getNextValue();
        if (eg > 0.0 && numActive > 0)
        {
            double oL[3] {}, oR[3] {};
            const auto& kurz = Dsp::sincKurz();
            const double frac = (double) i * invN;
            // the Doppler delay moves the reflections too; while Doppler is switched on or off
            // the reflections duck through zero and change their delay base at the midpoint
            const double erOffset = dopplerRun && dopM >= 0.5 ? dopCur : 0.0;
            const double erDuck = dopplerRun && dopM < 1.0 ? std::abs (2.0 * dopM - 1.0) : 1.0;
            if (tapsStatic && erOffset == std::floor (erOffset))
            {
                const int base = delayWrite - (int) erOffset;
                for (int a = 0; a < numActive; ++a)
                {
                    const int t = activeTaps[a];
                    const double v = dl[(base - tapInt[t]) & dlMask];
                    oL[tapOrder[t]] += (double) (v * tapLNow[t]);
                    oR[tapOrder[t]] += (double) (v * tapRNow[t]);
                }
            }
            else
                for (int a = 0; a < numActive; ++a)
                {
                    const int t = activeTaps[a];
                    const double delay = tapDelayPrev[t] + (tapDelayNow[t] - tapDelayPrev[t]) * frac + erOffset;
                    const double v = scharf ? Dsp::readSincMit (kurz, dl, dlMask, delayWrite, juce::jmax (8.0, delay)) : hermiteTaps ? readHermite (dl, dlMask, delayWrite, delay) : readLinear (dl, dlMask, delayWrite, delay);
                    const double gL = tapLPrev[t] + (tapLNow[t] - tapLPrev[t]) * frac;
                    const double gR = tapRPrev[t] + (tapRNow[t] - tapRPrev[t]) * frac;
                    oL[tapOrder[t]] += (double) (v * gL);
                    oR[tapOrder[t]] += (double) (v * gR);
                }
            double eLd = 0.0, eRd = 0.0;
            for (int o = 0; o < 3; ++o)
            {
                // wall colour per hit and air over the path (same filter on L and R)
                double vL = oL[o], vR = oR[o];
                for (int st = 0; st < 3; ++st)
                {
                    vL = erBq[o][st][0].process (erC[o][st], vL);
                    vR = erBq[o][st][1].process (erC[o][st], vR);
                }
                eLd += vL; eRd += vR;
            }
            double eL = (double) eLd, eR = (double) eRd;
            for (int stg = 0; stg < 2; ++stg)
            {
                double* bufL = erDiff.getWritePointer (0) + erDiffOff[stg];
                double* bufR = erDiff.getWritePointer (1) + erDiffOff[stg];
                const int pos = erDiffPos[stg];
                const double yL = bufL[pos] - 0.5 * eL, yR = bufR[pos] - 0.5 * eR;
                bufL[pos] = eL + 0.5 * yL;
                bufR[pos] = eR + 0.5 * yR;
                eL = yL; eR = yR;
                if (++erDiffPos[stg] >= erDiffSize[stg]) erDiffPos[stg] = 0;
            }
            outL += eL * eg * erDuck;
            outR += eR * eg * erDuck;
        }

        const double mg = gMute.getNextValue() * gLevel.getNextValue();
        const double fg = gFeed.getNextValue() * mg;
        if (i < feedN)
        {
            feedL[i] = mid * fg * fl;
            feedR[i] = mid * fg * fr;
        }

        if (mg != 1.0) { outL *= mg; outR *= mg; }
        left[i]  = outL;
        right[i] = outR;
        delayWrite = (delayWrite + 1) & dlMask;
        sideWrite = (sideWrite + 1) & sdMask;
    }
    heightFilter.flushDenormals();
    for (auto& f : directBq) for (auto& b : f) b.flush();
    for (auto& o : erBq) for (auto& st : o) for (auto& b : st) b.flush();
    monoBassBq[0].flush(); monoBassBq[1].flush();
    std::copy (tapDelayNow, tapDelayNow + maxReflections, tapDelayPrev);
    std::copy (tapLNow, tapLNow + maxReflections, tapLPrev);
    std::copy (tapRNow, tapRNow + maxReflections, tapRPrev);

    if (eM + eS > 1.0e-7 * n)
    {
        const double ratio = (double) juce::jmin (4.0, eS / juce::jmax (eM, 1.0e-12));
        sideRatio += (1.0 - std::exp (-(double) n / (0.4 * (double) sr))) * (ratio - sideRatio);
    }

    if (neutral)
        for (int ch = 0; ch < 2; ++ch)
            buffer.copyFrom (ch, 0, dryCopy, ch, 0, n);
    // image of the instrument itself (no room): exactly the output when neutral
    if (! meters) {}
    else if (neutral) outMeter.push (buffer.getReadPointer (0), buffer.getReadPointer (1), n);
    else              outMeter.push (dirL, dirR, n);

    // feed ring: stamped with the host timeline, minus our own latency (Doppler), so the
    // stamp is the time at which the content is heard after delay compensation
    if (feedOn)
    {
        const juce::int64 stamp = (phHasTime ? phTime : freeCounter) - getLatencySamples();
        writeFeed (scratch, feedN, stamp, phHasTime);
    }
    else
        lastStampEnd = -1;
    freeCounter += n;
}

void SpatzelinoStageProcessor::writeFeed (const juce::AudioBuffer<double>& feed, int n, juce::int64 t, bool timeline)
{
    auto* sl = slot();
    if (sl == nullptr)
        return;
    // at most 8192 frames per write: the ring keeps (ringFrames - 8192) valid frames, so a write
    // never touches frames a reader may still use (processBlock splits larger host blocks)
    n = juce::jmin (n, 8192);
    const juce::int64 maske = Shm::ringFramesFor ((int) sr) - 1;
    sl->ringMask.store ((std::int32_t) maske);
    if ((timeline ? 1 : 0) != lastStampWasTimeline || t != lastStampEnd)
    {
        // jump (locate, loop, start/stop): readers must never see an old start with a new end
        sl->ringEpoch.fetch_add (1, std::memory_order_acq_rel);   // odd: resetting
        sl->ringStart.store (t, std::memory_order_release);
        sl->ringEnd.store (t, std::memory_order_release);
        sl->stampTimeline.store (timeline ? 1 : 0);
        sl->ringEpoch.fetch_add (1, std::memory_order_acq_rel);   // even: consistent again
    }
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* dst = Shm::region().ringe[slotIndex.load()].ton[ch];
        const auto* src = feed.getReadPointer (ch);
        for (int i = 0; i < n; ++i)
            dst[(t + i) & maske] = src[i];
    }
    const juce::int64 end = t + n;
    if (end - sl->ringStart.load() > maske + 1 - 8192)
        sl->ringStart.store (end - (maske + 1 - 8192), std::memory_order_release);
    sl->ringEnd.store (end, std::memory_order_release);
    lastStampEnd = end;
    lastStampWasTimeline = timeline ? 1 : 0;
}

//==============================================================================
void SpatzelinoStageProcessor::processRoom (juce::AudioBuffer<double>& buffer)
{
    const int n = buffer.getNumSamples();
    auto& h = Shm::region();
    const int bus = juce::jlimit (0, Shm::numBuses - 1, (int) wert (busParam));
    auto& bi = h.bus[bus];

    // claim the bus (one Hall-Return per bus; a dead owner is replaced)
    std::uint64_t owner = bi.owner.load();
    if (owner != instanceId)
    {
        const bool stale = owner != 0 && juce::Time::getMillisecondCounter() - bi.tick.load() > 1000;
        if (owner == 0 || stale)
            if (bi.owner.compare_exchange_strong (owner, instanceId))
                for (auto& rs : readState) rs = ReadState();
    }
    // a bus change: release the others
    for (int b = 0; b < Shm::numBuses; ++b)
        if (b != bus)
        {
            auto expected = instanceId;
            h.bus[b].owner.compare_exchange_strong (expected, 0);
        }
    const bool active = bi.owner.load() == instanceId;
    roomIsSecondary.store (! active);
    if (active)
    {
        bi.tick.store (juce::Time::getMillisecondCounter());
        bi.roomType.store ((int) wert (roomTypeParam));
        bi.roomW.store (wert (roomWParam));
        bi.roomD.store (wert (roomDParam));
        bi.roomH.store (wert (roomHParam));
        bi.material.store ((int) wert (roomMatParam));
        bi.preNearMs.store (wert (preNearParam));
        bi.preFarMs.store (wert (preFarParam));
        bi.busType.store ((int) wert (busTypeParam));
        bi.distPrePct.store (wert (distPreParam));
        bi.distSendDb.store (wert (distSendParam));
    }

    // pass-through of the normal FX-channel input (Cubase sends), delayed by the reported latency
    // plus the input pre-delay (whole samples: a pure delay, the signal itself stays bit-identical)
    const int lat = getLatencySamples();
    const int inPre = juce::jlimit (0, (int) (0.1 * sr), juce::roundToInt (wert (inputPreParam) * 0.001 * (double) sr));
    const int pdSize = passDelay.getNumSamples();
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* io = buffer.getWritePointer (ch);
        auto* pdb = passDelay.getWritePointer (ch);
        int w = passWrite;
        for (int i = 0; i < n; ++i)
        {
            pdb[w] = io[i];
            int rr = w - lat - inPre;
            while (rr < 0) rr += pdSize;
            io[i] = pdb[rr];
            if (++w >= pdSize) w = 0;
        }
    }
    passWrite = (passWrite + n) % pdSize;
    double eInput = 0.0;   // FX-channel input (Cubase sends) for the doubled-reverb check
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto* io = buffer.getReadPointer (ch);
        for (int i = 0; i < n; ++i) eInput += (double) io[i] * io[i];
    }

    if (! active || isComparing())
    {
        roomConnectedTracks.store (0);
        return;
    }

    const double gain = juce::Decibels::decibelsToGain (wert (roomGainParam));
    const int offset = juce::roundToInt (wert (syncOffsetParam) * 0.001 * (double) sr);
    const double preNear = wert (preNearParam) * 0.001 * (double) sr;
    const double preFar  = wert (preFarParam) * 0.001 * (double) sr;
    const double distPreAmount = wert (distPreParam) / 100.0;
    const double distSendDbBus = wert (distSendParam);
    const bool roomTimeline = phHasTime;
    const juce::int64 roomTime = phTime;
    int connected = 0;
    bool anyTimeline = false, anyFree = false, anyLate = false;

    roomMix.clear (0, n);
    auto* mixL = roomMix.getWritePointer (0);
    auto* mixR = roomMix.getWritePointer (1);
    const double invN = 1.0 / (double) n;

    for (int si = 0; si < Shm::maxSlots; ++si)
    {
        auto& src = h.slots[si];
        auto& rs = readState[si];
        const std::uint64_t srcOwner = src.ownerId.load();
        if (srcOwner == 0 || srcOwner == instanceId || ! Shm::isAlive (src) || src.mode.load() != 0)
        {
            roomSpaet[(size_t) si].store (0, std::memory_order_relaxed);
            continue;
        }
        if (rs.owner != srcOwner) { rs = ReadState(); rs.owner = srcOwner; roomSpaet[(size_t) si].store (0, std::memory_order_relaxed); }

        // distance -> send: dB change proportional to the distance (0 dB = physics: the diffuse
        // reverberant field of a room does not depend on where the source stands)
        const double gBase = src.busGain[bus].load();
        const double g = (distSendDbBus == 0.0 || gBase <= 0.0) ? gBase
                      : gBase * juce::Decibels::decibelsToGain (distSendDbBus * juce::jlimit (0.0, 1.0, (double) src.feedDistance.load()));
        if (g <= 0.0 && rs.gainPrev <= 0.0)
            continue;
        const std::uint32_t epoch = src.ringEpoch.load (std::memory_order_acquire);
        if (epoch & 1u)
            continue;   // the source is resetting its ring right now
        const juce::int64 start = src.ringStart.load (std::memory_order_acquire);
        const juce::int64 end   = src.ringEnd.load (std::memory_order_acquire);
        if (src.ringEpoch.load (std::memory_order_acquire) != epoch || end - start <= 1)
            continue;
        if (src.sampleRate.load() != (int) sr)
            continue;   // another sample rate (other process / host): would be read pitch-shifted
        // a source whose ring no longer advances (bypassed, disabled track): count the blocks
        // (counted in samples: the ring advances once per HOST block, we read per 2.7 ms chunk)
        if (end == rs.lastEnd) rs.frozenSamples += n;
        else { rs.frozenSamples = 0; rs.lastEnd = end; }
        ++connected;

        // per-track pre-delay: near = long gap between sound and reverb, far = short
        // distPre scales how much the distance moves the pre-delay (100 % = near->far curve, 0 % = always "near")
        // Whole samples at rest (an exact copy of the feed, no interpolation loss); a change
        // glides at <= 1 % speed (<= 17 cents in the reverb input) instead of jumping.
        const double fd = juce::jlimit (0.0, 1.0, (double) src.feedDistance.load());
        const double pd = std::round ((double) (preFar + (preNear - preFar) * (1.0 - fd * distPreAmount)));
        if (rs.pdCur < 0.0) rs.pdCur = pd;
        const double pdMax = juce::jmax (pd, rs.pdCur) + 2.0;

        double base; // ring position of sample 0 (before pre-delay)
        if (roomTimeline && src.stampTimeline.load() == 1)
        {
            // the output of this Return is latency-compensated -> it needs the feed from (now - latency)
            const juce::int64 want = roomTime - lat - offset;
            if (want != rs.lastWant + n) rs.lag = 0.0;   // locate / loop / start: sample-accurate again
            rs.lastWant = want;
            if ((double) want - rs.lag + n > (double) end)
            {
                if (rs.frozenSamples > 3 * (juce::int64) maxBlock + chunkSize)
                    continue;   // the source stopped delivering: do not replay its last block
                // not delivered yet: read that much later from now on (a constant lag, continuous;
                // never the same newest piece twice)
                rs.lag = (double) want + n - (double) end;
            }
            base = (double) want - rs.lag;
            if (rs.lag > 0.0) anyLate = true; else anyTimeline = true;
            roomSpaet[(size_t) si].store ((int) rs.lag, std::memory_order_relaxed);
            rs.resync = true;
        }
        else
        {
            juce::int64& pos = rs.readPos;
            // tolerance in HOST blocks: the ring advances per host block (ASIO-Guard up to 4 x), we read per chunk
            const juce::int64 slack = (juce::int64) lat + 4 * (juce::int64) juce::jmax (maxBlock, 1024);
            if (rs.resync || pos < start || pos > end || end - pos > slack)
            {
                if (end - start < lat + (juce::int64) pdMax + 2)
                    continue; // still filling up
                if (! rs.resync) roomDropouts.fetch_add (1);
                pos = end - lat;
                rs.resync = false;
            }
            base = (double) pos;
            pos = juce::jmin (end, pos + n);
            anyFree = true;
        }

        const double* ringL = h.ringe[si].ton[0];
        const double* ringR = h.ringe[si].ton[1];
        const juce::int64 maske = juce::jlimit (0, Shm::ringFrames - 1, src.ringMask.load());
        for (int i = 0; i < n; ++i)
        {
            const double frac = (double) i * invN;
            if (rs.pdCur != pd)
                rs.pdCur += juce::jlimit (-0.01, 0.01, pd - rs.pdCur);
            const double rp = base + i - rs.pdCur;
            const double fl0 = std::floor (rp);
            const juce::int64 i0 = (juce::int64) fl0;
            const double f = (double) (rp - fl0);
            const double gg = (rs.gainPrev + (g - rs.gainPrev) * frac) * gain;
            if (f == 0.0)
            {
                if (i0 < start || i0 >= end)
                    continue;
                const auto a0 = (size_t) (i0 & maske);
                mixL[i] += ringL[a0] * gg;
                mixR[i] += ringR[a0] * gg;
            }
            else
            {
                if (i0 - 1 < start || i0 + 2 >= end)
                    continue;
                const auto am = (size_t) ((i0 - 1) & maske), a0 = (size_t) (i0 & maske),
                           a1 = (size_t) ((i0 + 1) & maske), a2 = (size_t) ((i0 + 2) & maske);
                mixL[i] += Dsp::hermite (ringL[am], ringL[a0], ringL[a1], ringL[a2], f) * gg;
                mixR[i] += Dsp::hermite (ringR[am], ringR[a0], ringR[a1], ringR[a2], f) * gg;
            }
        }
        rs.gainPrev = g;
    }
    roomConnectedTracks.store (connected);
    roomSyncState.store (anyLate ? 3 : anyTimeline ? 1 : anyFree ? 2 : 0);

    // Doubled reverb check: if the FX-channel input (Cubase sends) follows the same loudness
    // curve as the Spatzelino feed, a track probably reaches this reverb twice. Envelopes
    // (60 ms) are compared, not waveforms, so different pre-delays do not matter.
    {
        double eMix = 0.0;
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* mx = roomMix.getReadPointer (ch);
            for (int i = 0; i < n; ++i) eMix += (double) mx[i] * mx[i];
        }
        const double inRms = std::sqrt (eInput / (2.0 * n)), mixRms = std::sqrt (eMix / (2.0 * n));
        const double aEnv = 1.0 - std::exp (-(double) n / (0.06 * sr));
        const double aSlow = 1.0 - std::exp (-(double) n / (3.0 * sr));
        envIn += aEnv * (inRms - envIn);
        envMix += aEnv * (mixRms - envMix);
        dblMeanIn += aSlow * (envIn - dblMeanIn);
        dblMeanMix += aSlow * (envMix - dblMeanMix);
        const double dx = envIn - dblMeanIn, dy = envMix - dblMeanMix;
        dblCov += aSlow * (dx * dy - dblCov);
        dblVarIn += aSlow * (dx * dx - dblVarIn);
        dblVarMix += aSlow * (dy * dy - dblVarMix);
        const bool bothActive = envIn > 1.0e-4 && envMix > 1.0e-4;   // above -80 dBFS
        const double den = std::sqrt (dblVarIn * dblVarMix);
        const double score = (bothActive && den > 1.0e-14) ? juce::jlimit (0.0, 1.0, dblCov / den) : 0.0;
        roomDoubleScore.store ((double) score);
        roomInputLevel.store ((double) envIn);
    }

    const int engine = (int) wert (engineParam);
    if (engine == engineExternal)
    {
        for (int ch = 0; ch < 2; ++ch)
            buffer.addFrom (ch, 0, roomMix, ch, 0, n);
    }
    else
    {
        // built-in convolution reverb: FX input + collected feeds -> 100 % wet
        for (int ch = 0; ch < 2; ++ch)
            buffer.addFrom (ch, 0, roomMix, ch, 0, n);
        // a silent return sleeps once the last reverb tail has ended
        bool stumm = hall.aktiv();
        for (int ch = 0; ch < 2 && stumm; ++ch)
        {
            const auto* x = buffer.getReadPointer (ch);
            for (int i = 0; i < n && stumm; ++i) stumm = x[i] == 0.0;
        }
        stilleSamples = stumm ? juce::jmin (stilleSamples + n, (juce::int64) 1 << 40) : 0;
        const bool schlaeft = stilleSamples > (juce::int64) hall.laenge() + (juce::int64) (0.2 * sr);
        schlaeftJetzt.store (schlaeft);
        if (schlaeft) return;
        // 100 % wet: silence until the first impulse response has arrived
        hall.rechne (buffer.getReadPointer (0), buffer.getReadPointer (1), buffer.getWritePointer (0), buffer.getWritePointer (1), n);
        irActive.store (hall.aktiv());
        irSizeNow.store (hall.aktiv() ? hall.laenge() : 0);
    }
}

void SpatzelinoStageProcessor::processPreview (juce::AudioBuffer<double>& buffer)
{
    const int n = buffer.getNumSamples();
    const double g = wert (crossfeedParam) / 100.0 * juce::Decibels::decibelsToGain (-4.5);
    const double norm = 1.0 / (1.0 + 0.5 * g);
    const double lp = std::exp (-juce::MathConstants<double>::twoPi * 700.0 / (double) sr);
    const double delay = std::round (0.0003 * sr);   // ~ interaural delay of a speaker at 30 degrees (whole samples)
    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    auto* dL = xfDelay.getWritePointer (0);
    auto* dR = xfDelay.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        dL[xfWrite] = l[i];
        dR[xfWrite] = r[i];
        const double fromL = readHermite (dL, xfMask, xfWrite, delay);
        const double fromR = readHermite (dR, xfMask, xfWrite, delay);
        xfLp[0] = (1.0 - lp) * fromR + lp * xfLp[0];
        xfLp[1] = (1.0 - lp) * fromL + lp * xfLp[1];
        l[i] = (l[i] + g * xfLp[0]) * norm;
        r[i] = (r[i] + g * xfLp[1]) * norm;
        xfWrite = (xfWrite + 1) & xfMask;
    }
}

//==============================================================================
void SpatzelinoStageProcessor::analyse (const juce::AudioBuffer<double>& out, int n)
{
    // energies of the output for the mix analysis (smoothed ~0.5 s)
    const auto* l = out.getReadPointer (0);
    const auto* r = out.getReadPointer (1);
    double eL = 0, eR = 0, eLR = 0;
    for (int i = 0; i < n; ++i) { eL += l[i] * l[i]; eR += r[i] * r[i]; eLR += l[i] * r[i]; }
    const double a = 1.0 - std::exp (-(double) n / (0.5 * (double) sr));
    statEL  += a * ((double) (eL / n) - statEL);
    statER  += a * ((double) (eR / n) - statER);
    statELR += a * ((double) (eLR / n) - statELR);
    auto* sl = slot();
    if (sl)
    {
        sl->eL.store (statEL); sl->eR.store (statER); sl->eLR.store (statELR);
        sl->level.store (outputLevel.load()); sl->corr.store (correlation.load());
    }

    if (! metersWanted.load (std::memory_order_relaxed))
        return;   // the spectrum is only shown (overlap display): not computed without a window
    // decimated (~48 kHz) copy for the spectrum: 2048-point FFTs of L and R
    auto* bl = anaBuffer.getWritePointer (0);
    auto* br = anaBuffer.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        anaAccL += l[i]; anaAccR += r[i];
        if (++anaDecimCount < anaDecim)
            continue;
        bl[anaPos] = anaAccL / (double) anaDecim;
        br[anaPos] = anaAccR / (double) anaDecim;
        anaAccL = anaAccR = 0.0;
        anaDecimCount = 0;
        if (++anaPos < 2048)
            continue;
        anaPos = 0;

        const double fs = sr / anaDecim;
        float* wL = anaWork.data();
        float* wR = anaWork.data() + 4096;
        for (int k = 0; k < 2048; ++k)
        {
            wL[k] = (float) (bl[k] * anaWindow[k]); wR[k] = (float) (br[k] * anaWindow[k]);
        }
        std::fill (wL + 2048, wL + 4096, 0.0f);
        std::fill (wR + 2048, wR + 4096, 0.0f);
        anaFft.performRealOnlyForwardTransform (wL, true);
        anaFft.performRealOnlyForwardTransform (wR, true);

        float bandM[3] {}, bandS[3] {}, spec[Shm::numSpecBands] {};
        float magL[specBins], magR[specBins];
        for (int b = 0; b < 1024; ++b)
        {
            const float lr = wL[2 * b], li = wL[2 * b + 1], rr = wR[2 * b], ri = wR[2 * b + 1];
            const float mr = 0.5f * (lr + rr), mi = 0.5f * (li + ri), sr2 = 0.5f * (lr - rr), si = 0.5f * (li - ri);
            const float em = mr * mr + mi * mi, es = sr2 * sr2 + si * si;
            const double f = b * fs / 2048.0;
            const int band3 = f < 150.0 ? 0 : (f < 4000.0 ? 1 : 2);
            bandM[band3] += em; bandS[band3] += es;
            if (f > 22.0)
            {
                const int oct = juce::jlimit (0, Shm::numSpecBands - 1, (int) std::floor (std::log2 (f / 22.0)));
                spec[oct] += em;
            }
            if ((b & 1) == 0) { magL[b / 2] = 0.0f; magR[b / 2] = 0.0f; }
            magL[b / 2] += std::sqrt (lr * lr + li * li);
            magR[b / 2] += std::sqrt (rr * rr + ri * ri);
        }
        {
            const juce::SpinLock::ScopedTryLockType lock (specLock);
            if (lock.isLocked())
            {
                std::copy (magL, magL + specBins, specL);
                std::copy (magR, magR + specBins, specR);
            }
        }
        if (sl)
        {
            constexpr float sm = 0.3f;
            for (int k = 0; k < 3; ++k)
            {
                sl->bandMid[k].store (sl->bandMid[k].load() + sm * (bandM[k] - sl->bandMid[k].load()));
                sl->bandSide[k].store (sl->bandSide[k].load() + sm * (bandS[k] - sl->bandSide[k].load()));
            }
            for (int k = 0; k < Shm::numSpecBands; ++k)
                sl->spectrum[k].store (sl->spectrum[k].load() + sm * (spec[k] - sl->spectrum[k].load()));
            // height cues live above ~4 kHz: share of the energy in the 4, 8 and 16 kHz octaves
            double all = 0.0, hi = 0.0;
            for (int k = 0; k < Shm::numSpecBands; ++k) { all += sl->spectrum[k].load(); if (k >= 7) hi += sl->spectrum[k].load(); }
            sl->hfShare.store (all > 1.0e-12 ? (float) (hi / all) : 0.0f);
        }
    }
}

bool SpatzelinoStageProcessor::copySpectrum (float* magL, float* magR) const
{
    const juce::SpinLock::ScopedLockType lock (specLock);
    std::copy (specL, specL + specBins, magL);
    std::copy (specR, specR + specBins, magR);
    return true;
}

void SpatzelinoStageProcessor::handleMidiInput (const juce::MidiBuffer& midi)
{
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (! msg.isController())
            continue;
        int s1, n1, s2, n2;
        midiFifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 > 0) midiEvents[(size_t) s1] = { msg.getControllerNumber(), msg.getControllerValue() };
        midiFifo.finishedWrite (n1);
    }
}

//==============================================================================
// While morph A -> B is on it decides the position. Moving the source then moves the morph:
// at the ends only that point, in between both by the same amount, so it follows the mouse.
bool SpatzelinoStageProcessor::verschiebeMorph (const juce::String& id, float value)
{
    if (! positionFromMorph()) return false;
    static const char* const ids[morphValues] = { "pan", "distance", "height", "width", "direction", "size" };
    int k = 0;
    while (k < morphValues && id != ids[k]) ++k;
    auto* prm = apvts.getParameter (id);
    if (k == morphValues || prm == nullptr) return false;
    float a[morphValues], b[morphValues];
    if (! getMorphPoint (false, a) || ! getMorphPoint (true, b)) return false;
    const auto& range = prm->getNormalisableRange();
    const float m = juce::jlimit (0.0f, 1.0f, morphParam->load() / 100.0f), jetzt = a[k] + (b[k] - a[k]) * m, d = value - jetzt;
    if (m < 0.999f) a[k] = juce::jlimit (range.start, range.end, m < 0.001f ? value : a[k] + d);
    if (m > 0.001f) b[k] = juce::jlimit (range.start, range.end, m > 0.999f ? value : b[k] + d);
    writeMorphPoint (false, a); writeMorphPoint (true, b);
    return true;
}

void SpatzelinoStageProcessor::setParameterValue (const char* id, float value)
{
    if (auto* prm = apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        prm->endChangeGesture();
    }
}

static double hallPegel (bool neu, bool natuerlich, double rate);
void SpatzelinoStageProcessor::serviceTick()
{
    hall.aufraeumen();   // frees replaced impulse responses (never on the audio thread)
    auto* sl = slot();
    if (sl == nullptr)
    {
        // no slot yet (all taken) or it was taken over after a long stall: claim a new one
        slotIndex.store (Shm::claimSlot (instanceId), std::memory_order_release);
        return;
    }
    sl->heartbeat.store (juce::Time::getMillisecondCounter());
    sl->mode.store (getMode());

    // latency: deferred changes, and a Hall-Return follows the Doppler latency of its tracks
    {
        int floor = 0;
        if (isRoomMode())
        {
            const int bus = juce::jlimit (0, Shm::numBuses - 1, (int) busParam->load());
            for (int i = 0; i < Shm::maxSlots && floor == 0; ++i)
            {
                const auto& o = Shm::region().slots[i];
                if (Shm::isAlive (o) && o.mode.load() == 0 && (o.flags.load() & Shm::flagDoppler) != 0 && o.busGain[bus].load() > 0.0f)
                    floor = juce::roundToInt (dopplerBaseSec * sr) + chunkSize;
            }
        }
        if (floor != dopplerLatencyFloor) { dopplerLatencyFloor = floor; latencyDirty.store (true); }
        if (latencyDirty.exchange (false))
            updateLatency();
    }

    // tail for the host (offline render / freeze must not cut the end): latency + what the
    // plugin itself still produces after the input stops
    {
        const double lat = (double) getLatencySamples() / sr;
        double tail = lat;
        if (isRoomMode())
            tail += 0.101 + (engineParam->load() > 0.5f ? (double) irSizeNow.load() / sr : 0.0);
        else if (isTrackMode())
            tail += 0.2;   // reflections <= 150 ms + diffusion
        else
            tail += 0.005;
        tailSeconds.store (tail);
    }

    // directory of all Spatzelino plugins
    if (verzeichnisPlatz >= 0)
    {
        auto& v = Verzeichnis::kopf().plaetze[verzeichnisPlatz];
        v.herzschlag.store ((std::uint32_t) juce::Time::getMillisecondCounter());
        v.werte[Verzeichnis::stagePan].store (panParam->load());
        v.werte[Verzeichnis::stageMeter].store (meterJetzt.load());
        v.werte[Verzeichnis::stageHoehe].store (heightParam->load());
        v.werte[Verzeichnis::stageBreite].store (widthParam->load());
        v.werte[Verzeichnis::stagePegel].store (levelParam->load());
        v.werte[Verzeichnis::stageArt].store (getIconCategory());
        v.werte[Verzeichnis::stageGruppe].store (getGroup());
    }

    // identity for other instances / processes
    const auto name = getDisplayName();
    if (Shm::readName (*sl) != name)
        Shm::writeName (*sl, name);
    const int icon = getIconCategory();
    iconCache.store (icon);
    sl->colour.store (getTrackColour().getARGB());
    sl->icon.store (icon);
    sl->group.store (getGroup());
    {
        // group name and group settings live in the shared memory while programs run; every
        // member also keeps them in its project state, so they come back after reloading
        const int g = getGroup();
        if (g > 0)
        {
            auto& gi = Shm::region().group[g];
            const juce::String stored = apvts.state.getProperty ("groupName").toString();
            const bool fresh = ! groupRestored;
            groupRestored = true;
            // nobody else plays in this group: what is still in the table is left over from a
            // project that was closed, the values of THIS project count
            const bool verwaist = fresh && ! Shm::groupHasMembers (g, slotIndex.load());
            const bool shmDefault = verwaist || (Shm::groupName (g) == juce::String ("Gruppe ") + juce::String (g)
                                 && gi.levelDb.load() == 0.0f && gi.sendDb.load() == 0.0f && gi.mute.load() == 0 && gi.solo.load() == 0);   // (a colour alone does not make a group "in use")
            if (fresh && shmDefault && (verwaist || stored.isNotEmpty() || (juce::int64) apvts.state.getProperty ("groupColour", 0) != 0))
            {
                Shm::writeGroupName (g, stored);
                gi.levelDb.store ((float) apvts.state.getProperty ("groupLevel", 0.0f));
                gi.sendDb.store ((float) apvts.state.getProperty ("groupSend", 0.0f));
                gi.mute.store ((int) apvts.state.getProperty ("groupMute", 0));
                gi.solo.store (0);
                gi.collapsed.store ((int) apvts.state.getProperty ("groupCollapsed", 0));
                gi.colour.store ((std::uint32_t) (juce::int64) apvts.state.getProperty ("groupColour", 0));
            }
            else
            {
                juce::String now;
                if (Shm::tryGroupName (g, now) && now.isNotEmpty() && now != stored) apvts.state.setProperty ("groupName", now, nullptr);
                if ((float) apvts.state.getProperty ("groupLevel", 0.0f) != gi.levelDb.load()) apvts.state.setProperty ("groupLevel", gi.levelDb.load(), nullptr);
                if ((float) apvts.state.getProperty ("groupSend", 0.0f) != gi.sendDb.load()) apvts.state.setProperty ("groupSend", gi.sendDb.load(), nullptr);
                if ((int) apvts.state.getProperty ("groupMute", 0) != gi.mute.load()) apvts.state.setProperty ("groupMute", gi.mute.load(), nullptr);
                if ((int) apvts.state.getProperty ("groupCollapsed", 0) != gi.collapsed.load()) apvts.state.setProperty ("groupCollapsed", gi.collapsed.load(), nullptr);
                if ((std::uint32_t) (juce::int64) apvts.state.getProperty ("groupColour", 0) != gi.colour.load())
                    apvts.state.setProperty ("groupColour", (juce::int64) gi.colour.load(), nullptr);
            }
        }
    }
    sl->groupMirror.store (getGroupMirror() ? 1 : 0);
    sl->locked.store (isLocked() ? 1 : 0);
    sl->mute.store (muteParam->load() > 0.5f ? 1 : 0);
    sl->pan.store (panParam->load());
    sl->distance.store (distanceParam->load());
    sl->height.store (heightParam->load());
    for (int b = 0; b < Shm::numBuses; ++b)
        sl->sendDb[b].store (sendParam[b]->load());
    sl->width.store (widthParam->load());
    sl->direction.store (directionParam->load());
    sl->size.store (sizeParam->load());
    if (morphOnParam->load() > 0.5f && morphHas[0].load() && morphHas[1].load())
    {
        // the stage shows where the morph puts the source
        const float m = juce::jlimit (0.0f, 1.0f, morphParam->load() / 100.0f);
        auto mix = [this, m] (int k) { const float a = morphPoint[0][k].load(), b = morphPoint[1][k].load(); return a + (b - a) * m; };
        sl->pan.store (mix (0)); sl->distance.store (mix (1)); sl->height.store (mix (2));
        sl->width.store (mix (3)); sl->size.store (mix (5));
        const float a4 = morphPoint[0][4].load(), weg = std::fmod (morphPoint[1][4].load() - a4 + 540.0f, 360.0f) - 180.0f, dir = a4 + weg * m;
        sl->direction.store (dir > 180.0f ? dir - 360.0f : dir < -180.0f ? dir + 360.0f : dir);
    }
    sl->motion.store (motionBits());
    {
        const auto nowMs = juce::Time::getMillisecondCounter();
        const bool viewer = Shm::region().viewerMs.load() != 0 && Shm::msSince (nowMs, Shm::region().viewerMs.load()) < 3000;
        metersWanted.store (viewer || autoWantsImage.load() || Shm::msSince (nowMs, createdMs) < 5000);
    }
    for (auto [res, info] : { std::pair { inMeter.read(), &sl->imgIn }, std::pair { outMeter.read(), &sl->imgOut } })
    {
        info->centre.store (res.centre); info->lo.store (res.lo); info->hi.store (res.hi);
        info->corr.store (res.corr); info->anti.store (res.anti); info->levelDb.store (res.levelDb);
        for (int k = 0; k < Shm::imageBins; ++k) info->hist[k].store (res.hist[(size_t) k]);
        info->valid.store (res.valid ? 1 : 0);
    }

    // shared values: copy what another member set into our parameters (group fader, listener).
    // Not while playing: with write automation on, the host would record the same moves on every
    // track. The shared value acts on all members anyway, the knobs follow when playback stops.
    if (! isPlaying.load())
    {
        const int g = getGroup();
        if (g > 0)
        {
            const auto& gi = Shm::region().group[g];
            syncMirror (mirrorGrpLevel, "grpLevel", gi.levelDb.load());
            syncMirror (mirrorGrpSend, "grpSend", gi.sendDb.load());
            syncMirror (mirrorGrpMute, "grpMute", gi.mute.load() != 0 ? 1.0f : 0.0f);
        }
        syncMirror (mirrorListenerX, "listenerPosX", Shm::region().listenerX.load());
        syncMirror (mirrorListenerY, "listenerPosY", Shm::region().listenerY.load());
    }
    // envelope follower source "other track": resolved by name (slot numbers change between sessions)
    {
        int fs = -1;
        const auto want = getFollowSourceName();
        if (followSrcParam->load() > 0.5f && want.isNotEmpty())
        {
            auto& hh = Shm::region();
            for (int i = 0; i < Shm::maxSlots && fs < 0; ++i)
                if (i != slotIndex.load() && Shm::isAlive (hh.slots[i]) && hh.slots[i].mode.load() == 0
                    && Shm::readName (hh.slots[i]) == want)
                    fs = i;
        }
        followSlot.store (fs);
    }
    sl->spread.store (displaySpread.load());
    {
        // status for the setup check (read by every instance, also in other processes)
        int f = 0;
        if (monoParam->load() > 0.5f)                         f |= Shm::flagMonoCheck;
        if (isComparing())                                    f |= Shm::flagCompare;
        if (phaseGuardParam->load() > 0.5f && (phaseBandFlipped[0].load() || phaseBandFlipped[1].load() || phaseBandFlipped[2].load()))
                                                              f |= Shm::flagPhaseFlipped;
        if (dopplerOnParam->load() > 0.5f)                    f |= Shm::flagDoppler;
        if (levelParam->load() <= levelOffDb)                 f |= Shm::flagLevelOff;
        if (isRoomMode() && roomIsSecondary.load())           f |= Shm::flagSecondary;
        if (routingParam->load() > 0.5f)                      f |= Shm::flagCubaseSends;
        if (reverbOffParam->load() > 0.5f)                    f |= Shm::flagReverbOff;
        if (isRoomMode() && (int) engineParam->load() != engineExternal && ! irActive.load())
                                                              f |= Shm::flagIrMissing;
        if (isTrackMode() && std::abs (heightParam->load()) >= 3.0f && sl->hfShare.load() < 0.08f && outputLevel.load() > 0.003f)
                                                              f |= Shm::flagHeightNoHf;
        if (nanResets.load() > 0)                             f |= Shm::flagNanCaught;
        sl->flags.store (f);
        sl->bus.store ((int) busParam->load());
        sl->connected.store (roomConnectedTracks.load());
        sl->inputLevel.store (roomInputLevel.load());
        sl->doubleScore.store (roomDoubleScore.load());
    }

    // commands from other instances / processes / OSC
    const auto seq = sl->cmdSeq.load();
    if (seq != lastCmdSeq)
    {
        lastCmdSeq = seq;
        const int mask = sl->cmdMask.exchange (0);
        auto setze = [this] (const char* id, float v) { if (! verschiebeMorph (id, v)) setParameterValue (id, v); };
        if ((mask & 1)  && ! isLocked()) setze ("pan", sl->cmdPan.load());
        if ((mask & 2)  && ! isLocked()) setze ("distance", sl->cmdDistance.load());
        if ((mask & 4))  setze ("direction", sl->cmdDirection.load());
        if ((mask & 8))  setParameterValue ("mute", (float) sl->cmdMute.load());
        if ((mask & 16)) setParameterValue ("solo", (float) sl->cmdSolo.load());
        if ((mask & 32)) setLocked (sl->cmdLock.load() != 0);
        if ((mask & 64)) setze ("width", sl->cmdWidth.load());
        if ((mask & 128) && ! isLocked()) setze ("height", sl->cmdHeight.load());
        if ((mask & 256))  setParameterValue ("monoCheck", 0.0f);
        if ((mask & 512))  setParameterValue ("compare", 0.0f);
        if ((mask & 1024)) setParameterValue ("bus", (float) juce::jlimit (0, Shm::numBuses - 1, sl->cmdBus.load()));
        if ((mask & 2048)) setParameterValue ("level", sl->cmdLevel.load());
        const int sendMask = sl->cmdSendMask.exchange (0);
        for (int b = 0; b < Shm::numBuses; ++b)
            if (sendMask & (1 << b))
                setParameterValue (Shm::sendParamIds[b], sl->cmdSend[b].load());
    }

    // MIDI CC -> parameters (or learn)
    int s1, n1, s2, n2;
    midiFifo.prepareToRead (midiFifo.getNumReady(), s1, n1, s2, n2);
    auto handleCc = [this] (std::pair<int, int> ev)
    {
        auto map = apvts.state.getOrCreateChildWithName ("MidiMap", nullptr);
        if (learnParam.isNotEmpty())
        {
            for (int c = map.getNumChildren(); --c >= 0;)
                if (map.getChild (c).getProperty ("param").toString() == learnParam || (int) map.getChild (c).getProperty ("cc") == ev.first)
                    map.removeChild (c, nullptr);
            juce::ValueTree entry ("Map");
            entry.setProperty ("cc", ev.first, nullptr);
            entry.setProperty ("param", learnParam, nullptr);
            map.appendChild (entry, nullptr);
            learnParam.clear();
            return;
        }
        for (int c = 0; c < map.getNumChildren(); ++c)
        {
            const auto entry = map.getChild (c);
            if ((int) entry.getProperty ("cc") != ev.first)
                continue;
            if (auto* prm = apvts.getParameter (entry.getProperty ("param").toString()))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost ((float) ev.second / 127.0f);
                prm->endChangeGesture();
            }
        }
    };
    for (int i = 0; i < n1; ++i) handleCc (midiEvents[(size_t) (s1 + i)]);
    for (int i = 0; i < n2; ++i) handleCc (midiEvents[(size_t) (s2 + i)]);
    midiFifo.finishedRead (n1 + n2);

    if (isRoomMode())
    {
        // room type presets <-> custom dimensions
        const int type = (int) roomTypeParam->load();
        if (type < 4)
        {
            const auto pr = RoomModel::preset (type);
            if (roomWParam->load() != pr.w || roomDParam->load() != pr.d || roomHParam->load() != pr.h
                || (int) roomMatParam->load() != pr.material)
            {
                const auto key = apvts.state.getProperty ("lastRoomType", -1);
                if ((int) key != type)
                {
                    setParameterValue ("roomW", pr.w); setParameterValue ("roomD", pr.d);
                    setParameterValue ("roomH", pr.h); setParameterValue ("roomMaterial", (float) pr.material);
                }
                else
                    setParameterValue ("roomType", 4.0f); // the user edited the dimensions -> custom room
            }
        }
        apvts.state.setProperty ("lastRoomType", (int) roomTypeParam->load(), nullptr);

        // bus type -> physically / musically sensible defaults when the user changes the type
        const int bt = (int) busTypeParam->load();
        const int lastBt = (int) apvts.state.getProperty ("lastBusType", -1);
        if (lastBt >= 0 && lastBt != bt)
        {
            // room / hall: the gap between direct sound and reverb shrinks with the distance
            // (initial time delay gap), the diffuse level stays (0 dB). Plate / effect: no room ->
            // fixed pre-delay, constant send.
            setParameterValue ("distPre", (bt == Shm::busRoom || bt == Shm::busHall) ? 100.0f : 0.0f);
            setParameterValue ("distSend", 0.0f);
        }
        apvts.state.setProperty ("lastBusType", bt, nullptr);
        if (auto* bslot = &Shm::region().bus[juce::jlimit (0, Shm::numBuses - 1, (int) busParam->load())];
            bslot->owner.load() == instanceId && Shm::readBusName (*bslot) != getHostTrackName())
            Shm::writeBusName (*bslot, getHostTrackName());

        const RoomModel::Room room { roomWParam->load(), roomDParam->load(), roomHParam->load(), (int) roomMatParam->load() };
        rt60Mid.store (RoomModel::reverbTime (room).mid);

        // convolution impulse response
        const int engine = (int) engineParam->load();
        if (engine == engineComputed)
        {
            const int hash = (int) juce::DefaultHashFunctions::generateHash (
                juce::String (room.w) + "|" + juce::String (room.d) + "|" + juce::String (room.h) + "|" + juce::String (room.material) + "|" + juce::String (raumklangParam->load()) + "|" + juce::String (sr), 1 << 30);
            // one load at a time; while a room is being changed at most every 0.3 s
            const bool loaderFree = irPool.getNumJobs() == 0 && Shm::msSince (juce::Time::getMillisecondCounter(), lastIrLoadMs) > 300;
            if (loaderFree && (hash != lastIrHash || irDirty.exchange (false)))
            {
                lastIrHash = hash;
                lastIrLoadMs = juce::Time::getMillisecondCounter();
                const double rate = sr;
                irPool.addJob ([this, room, rate, neu = raumklangParam->load() > 0.5f]
                {
                    ladeImpuls (neu ? RoomModel::natuerlicherImpuls (room, rate) : RoomModel::synthesiseImpulse (room, rate), rate, rate, hallPegel (neu, neu, rate));
                });
                irName = juce::String::fromUTF8 ("berechnet aus dem Raum");
            }
        }
        else if (engine == engineFile)
        {
            const juce::File f (apvts.state.getProperty ("irPath").toString());
            const int hash = (int) juce::DefaultHashFunctions::generateHash (f.getFullPathName() + juce::String (sr), 1 << 30);
            const bool loaderFree = Shm::msSince (juce::Time::getMillisecondCounter(), lastIrLoadMs) > 300;
            if (loaderFree && (hash != lastIrHash || irDirty.exchange (false)))
            {
                lastIrHash = hash;
                lastIrLoadMs = juce::Time::getMillisecondCounter();
                irLoaded.store (false);
                if (f.existsAsFile())
                {
                    // read the file on the loader thread (not on the message thread: long files)
                    irPool.addJob ([this, f, ziel = sr, neu = getKlangversion() >= 2]
                    {
                        juce::AudioFormatManager fm;
                        fm.registerBasicFormats();
                        if (std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f)); reader != nullptr)
                        {
                            const auto len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 20.0));
                            juce::AudioBuffer<float> roh ((int) juce::jlimit (1u, 2u, reader->numChannels), juce::jmax (1, len));
                            reader->read (&roh, 0, roh.getNumSamples(), 0, true, true);
                            juce::AudioBuffer<double> ir; ir.makeCopyOf (roh);
                            ladeImpuls (std::move (ir), reader->sampleRate, ziel, hallPegel (neu, false, ziel));
                        }
                    });
                    irName = f.getFileName();
                }
                else
                    irName = "keine Datei";
            }
        }
        else
        {
            lastIrHash = 0;
            irName = {};
        }
    }

    // path for the audio thread
    if (! pathDirty.load())
    {
        const auto tree = apvts.state.getChildWithName ("Path");
        if ((int) tree.getProperty ("rev", 0) != (int) apvts.state.getProperty ("pathRevApplied", -1))
        {
            const auto pts = getPath();
            pathAxesAudio.store (getPathAxes());
            const juce::SpinLock::ScopedLockType lock (pathLock);
            pathShared = pts;
            pathDirty = true;
            apvts.state.setProperty ("pathRevApplied", tree.getProperty ("rev", 0), nullptr);
        }
    }
}

//==============================================================================
std::vector<Motion::PathPoint> SpatzelinoStageProcessor::getPath() const
{
    std::vector<Motion::PathPoint> pts;
    const auto tree = apvts.state.getChildWithName ("Path");
    for (int i = 0; i < tree.getNumChildren(); ++i)
    {
        const auto c = tree.getChild (i);
        pts.push_back ({ (float) c.getProperty ("t"), (float) c.getProperty ("p"), (float) c.getProperty ("d"), (float) c.getProperty ("h", 0.0f) });
    }
    std::sort (pts.begin(), pts.end(), [] (const Motion::PathPoint& a, const Motion::PathPoint& b) { return a.t < b.t; });
    return pts;
}

int SpatzelinoStageProcessor::getPathAxes() const
{
    return (int) apvts.state.getChildWithName ("Path").getProperty ("axes", (int) Motion::axesBird);
}

void SpatzelinoStageProcessor::setPath (const std::vector<Motion::PathPoint>& pts, int axes)
{
    auto tree = apvts.state.getOrCreateChildWithName ("Path", nullptr);
    tree.removeAllChildren (nullptr);
    tree.setProperty ("axes", juce::jlimit (1, 7, axes | Motion::axisPan), nullptr);
    pathAxesAudio.store (juce::jlimit (1, 7, axes | Motion::axisPan));
    for (auto& pt : pts)
    {
        juce::ValueTree c ("P");
        c.setProperty ("t", pt.t, nullptr);
        c.setProperty ("p", pt.pan, nullptr);
        c.setProperty ("d", pt.dist, nullptr);
        c.setProperty ("h", pt.height, nullptr);
        tree.appendChild (c, nullptr);
    }
    tree.setProperty ("rev", (int) tree.getProperty ("rev", 0) + 1, nullptr);
    const juce::SpinLock::ScopedLockType lock (pathLock);
    pathShared = pts;
    std::sort (pathShared.begin(), pathShared.end(), [] (const Motion::PathPoint& a, const Motion::PathPoint& b) { return a.t < b.t; });
    pathDirty = true;
    apvts.state.setProperty ("pathRevApplied", tree.getProperty ("rev"), nullptr);
}

//==============================================================================
int SpatzelinoStageProcessor::getMidiCcFor (const juce::String& paramId) const
{
    const auto map = apvts.state.getChildWithName ("MidiMap");
    for (int c = 0; c < map.getNumChildren(); ++c)
        if (map.getChild (c).getProperty ("param").toString() == paramId)
            return (int) map.getChild (c).getProperty ("cc");
    return -1;
}

void SpatzelinoStageProcessor::clearMidiFor (const juce::String& paramId)
{
    auto map = apvts.state.getChildWithName ("MidiMap");
    for (int c = map.getNumChildren(); --c >= 0;)
        if (map.getChild (c).getProperty ("param").toString() == paramId)
            map.removeChild (c, nullptr);
}

bool SpatzelinoStageProcessor::loadImpulseFile (const juce::File& f)
{
    if (! f.existsAsFile())
        return false;
    apvts.state.setProperty ("irPath", f.getFullPathName(), nullptr);
    setParameterValue ("reverbEngine", (float) engineFile);
    irDirty.store (true);
    return true;
}

juce::String SpatzelinoStageProcessor::getImpulseName() const { return irName; }

//==============================================================================
const char* const SpatzelinoStageProcessor::sceneIds[SpatzelinoStageProcessor::sceneValues] =
    { "pan", "distance", "width", "direction", "size", "height",
      "sendA", "sendB", "sendC", "sendD", "sendE", "sendF", "sendG", "sendH", "level", "reverbTrim" };

bool SpatzelinoStageProcessor::sceneScopeIncludes (int scope, int k)
{
    switch (scope)
    {
        case Shm::scenePosition: return k == 0 || k == 1 || k == 5;   // pan, distance, height
        case Shm::sceneAll:      return k >= 0 && k < sceneValues;
        default:                 return k >= 0 && k < 6;               // position + width, direction, size
    }
}

void SpatzelinoStageProcessor::storeScene (int scene, int scope)
{
    if (scene < 1 || scene > Shm::numScenes)
        return;
    auto tree = apvts.state.getOrCreateChildWithName ("Scenes", nullptr);
    float v[sceneValues];
    getSceneCurrent (v);
    juce::StringArray parts;
    for (float x : v) parts.add (juce::String (x));
    tree.setProperty ("s" + juce::String (scene), parts.joinIntoString (";"), nullptr);
    tree.setProperty ("scope" + juce::String (scene), juce::jlimit (0, Shm::numSceneScopes - 1, scope), nullptr);
}

int SpatzelinoStageProcessor::getSceneScope (int scene) const
{
    const auto tree = apvts.state.getChildWithName ("Scenes");
    // scenes of older versions stored position + shape (6 values)
    return juce::jlimit (0, Shm::numSceneScopes - 1, (int) tree.getProperty ("scope" + juce::String (scene), (int) Shm::scenePositionShape));
}

bool SpatzelinoStageProcessor::getSceneValues (int scene, float out[sceneValues]) const
{
    const auto tree = apvts.state.getChildWithName ("Scenes");
    const auto text = tree.getProperty ("s" + juce::String (scene)).toString();
    if (text.isEmpty())
        return false;
    juce::StringArray parts;
    parts.addTokens (text, ";", {});
    if (parts.size() < 5)                    // scenes of older versions have 5 values (no height)
        return false;
    float cur[sceneValues];
    getSceneCurrent (cur);
    for (int k = 0; k < sceneValues; ++k)    // values an older scene does not have: unchanged
        out[k] = k < parts.size() ? parts[k].getFloatValue() : cur[k];
    return true;
}

void SpatzelinoStageProcessor::getSceneCurrent (float out[sceneValues]) const
{
    for (int k = 0; k < sceneValues; ++k)
        out[k] = apvts.getRawParameterValue (sceneIds[k])->load();
}

void SpatzelinoStageProcessor::setSceneCurrent (const float v[sceneValues], int scope)
{
    for (int k = 0; k < sceneValues; ++k)
    {
        if (! sceneScopeIncludes (scope, k))
            continue;
        if ((k < 2 || k == 5) && isLocked())   // position (pan, distance, height) is locked
            continue;
        if (std::abs (apvts.getRawParameterValue (sceneIds[k])->load() - v[k]) > 0.0f)
            if (auto* prm = apvts.getParameter (sceneIds[k]))
                prm->setValueNotifyingHost (prm->convertTo0to1 (v[k]));
    }
}

//==============================================================================
// automation helpers
void SpatzelinoStageProcessor::auditMirror (SharedMirror& m, float v, std::atomic<float>* shared)
{
    if (std::isnan (m.lastAudio)) { m.lastAudio = v; return; }   // first look: take, never push
    if (v == m.lastAudio) return;
    m.lastAudio = v;
    if (v == m.mirrored.load()) { m.mirrored.store (std::numeric_limits<float>::quiet_NaN()); return; }   // came from the mirror
    if (std::abs (v - shared->load()) < 1.0e-4f) return;
    shared->store (v);
    m.ownChangeMs.store (juce::Time::getMillisecondCounter());
}

void SpatzelinoStageProcessor::auditMirrorInt (SharedMirror& m, float v, std::atomic<std::int32_t>* shared)
{
    if (std::isnan (m.lastAudio)) { m.lastAudio = v; return; }
    if (v == m.lastAudio) return;
    m.lastAudio = v;
    if (v == m.mirrored.load()) { m.mirrored.store (std::numeric_limits<float>::quiet_NaN()); return; }
    shared->store (v > 0.5f ? 1 : 0);
    m.ownChangeMs.store (juce::Time::getMillisecondCounter());
}

void SpatzelinoStageProcessor::syncMirror (SharedMirror& m, const char* id, float sharedValue)
{
    auto* prm = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
    if (prm == nullptr || std::isnan (m.lastAudio)) return;   // the audio thread has not looked yet
    // our own change has not reached the shared value yet (a block later): do not undo it
    if (Shm::msSince (juce::Time::getMillisecondCounter(), m.ownChangeMs.load()) < 250) return;
    if (! std::isnan (m.mirrored.load())) return;   // the last mirrored value has not reached the audio thread yet
    const float cur = apvts.getRawParameterValue (id)->load();
    const auto& range = prm->getNormalisableRange();
    // compare with what the parameter CAN hold (clamped, snapped): no endless re-setting
    const float target = range.snapToLegalValue (juce::jlimit (range.start, range.end, sharedValue));
    const float tol = range.interval >= 1.0f ? 0.5f : juce::jmax (range.interval * 0.5f, 1.0e-4f);
    if (std::abs (cur - target) <= tol) return;
    const float norm = range.convertTo0to1 (target);
    m.mirrored.store (range.convertFrom0to1 (norm));
    prm->setValueNotifyingHost (norm);
}

// Sound version 2: the same loudness at every sample rate. Before, the reverb was 3 dB louder at
// 96 kHz than at 48 kHz; old projects keep that. The natural reverb carries more of its energy in
// the middle (3.6 - 5.8 dB at the same total energy), 4.5 dB make the switch equally loud.
static double hallPegel (bool neu, bool natuerlich, double rate)
{ return (neu ? std::sqrt (48000.0 / rate) : 1.0) * (natuerlich ? 0.5957 : 1.0); }

void SpatzelinoStageProcessor::ladeImpuls (juce::AudioBuffer<double>&& ir, double rate, double zielRate, double pegel)
{
    if (ir.getNumSamples() == 0 || rate <= 0.0) return;
    if (std::abs (rate - zielRate) > 0.01) ir = RoomModel::wandleRate (ir, rate, zielRate);
    // level as in every version so far: 0.125 / sqrt (energy of the louder channel)
    double energie = 0.0;
    for (int ch = 0; ch < ir.getNumChannels(); ++ch)
    {
        double e = 0.0; const auto* x = ir.getReadPointer (ch);
        for (int i = 0; i < ir.getNumSamples(); ++i) e += x[i] * x[i];
        energie = juce::jmax (energie, e);
    }
    if (energie > 1.0e-8) ir.applyGain (pegel * 0.125 / std::sqrt (energie));
    hall.setze (Klangkern::Faltung::Faltung::baue (ir.getReadPointer (0), ir.getReadPointer (ir.getNumChannels() > 1 ? 1 : 0), ir.getNumSamples()));
    irLoaded.store (true);
}

juce::String SpatzelinoStageProcessor::getUndoExtras() const
{
    juce::String e;
    e << apvts.state.getProperty ("morphA").toString() << "\n" << apvts.state.getProperty ("morphB").toString() << "\n"
      << apvts.state.getProperty ("followSourceName").toString();
    const auto scenes = apvts.state.getChildWithName ("Scenes");
    for (int i = 0; i < scenes.getNumProperties(); ++i)
        e << "\n" << scenes.getPropertyName (i).toString() << "=" << scenes.getProperty (scenes.getPropertyName (i)).toString();
    if (const auto m = apvts.state.getProperty ("balanceMarke").toString(); m.isNotEmpty()) e << "\n#marke=" << m;
    return e;
}

void SpatzelinoStageProcessor::setUndoExtras (const juce::String& e)
{
    juce::StringArray lines;
    lines.addLines (e);
    while (lines.size() < 3) lines.add ({});
    auto setOrRemove = [this] (const char* id, const juce::String& v)
    {
        if (v.isEmpty()) apvts.state.removeProperty (id, nullptr); else apvts.state.setProperty (id, v, nullptr);
    };
    setOrRemove ("morphA", lines[0]); setOrRemove ("morphB", lines[1]); setOrRemove ("followSourceName", lines[2]);
    apvts.state.removeProperty ("balanceMarke", nullptr);
    auto scenes = apvts.state.getOrCreateChildWithName ("Scenes", nullptr);
    scenes.removeAllProperties (nullptr);
    for (int i = 3; i < lines.size(); ++i)
        if (lines[i].startsWith ("#marke=")) apvts.state.setProperty ("balanceMarke", lines[i].substring (7), nullptr);
        else if (const int eq = lines[i].indexOfChar ('='); eq > 0)
            scenes.setProperty (lines[i].substring (0, eq), lines[i].substring (eq + 1), nullptr);
    readMorphPoints();
}

bool SpatzelinoStageProcessor::isAutomatedNow() const
{
    const auto t = lastAutomationMs.load();
    return t != 0 && Shm::msSince (juce::Time::getMillisecondCounter(), t) < 1200;
}

int SpatzelinoStageProcessor::motionBits() const
{
    int b = 0;
    if (isAutomatedNow())                                    b |= Shm::motionAutomation;
    if (lfoOnParam->load() > 0.5f)                           b |= Shm::motionLfo;
    if (pathOnParam->load() > 0.5f && ! getPath().empty())   b |= Shm::motionPath;
    if (followOnParam->load() > 0.5f)                        b |= Shm::motionFollow;
    if (morphOnParam->load() > 0.5f && hasMorphPoint (false) && hasMorphPoint (true)) b |= Shm::motionMorph;
    if (throwOnParam->load() > 0.5f)                         b |= Shm::motionThrow;
    return b;
}

namespace { const char* const morphIds[] = { "pan", "distance", "height", "width", "direction", "size" }; }

void SpatzelinoStageProcessor::setMorphPoint (bool pointB)
{
    juce::StringArray parts;
    for (auto* id : morphIds) parts.add (juce::String (apvts.getRawParameterValue (id)->load(), 3));
    apvts.state.setProperty (pointB ? "morphB" : "morphA", parts.joinIntoString (";"), nullptr);
    readMorphPoints();
}

bool SpatzelinoStageProcessor::hasMorphPoint (bool pointB) const { return morphHas[pointB ? 1 : 0].load(); }

bool SpatzelinoStageProcessor::getMorphPoint (bool pointB, float out[morphValues]) const
{
    const int i = pointB ? 1 : 0;
    for (int k = 0; k < morphValues; ++k) out[k] = morphPoint[i][k].load();
    return morphHas[i].load();
}

void SpatzelinoStageProcessor::writeMorphPoint (bool pointB, const float v[morphValues])
{
    juce::StringArray parts;
    for (int k = 0; k < morphValues; ++k) parts.add (juce::String (v[k], 3));
    apvts.state.setProperty (pointB ? "morphB" : "morphA", parts.joinIntoString (";"), nullptr);
    readMorphPoints();
}

void SpatzelinoStageProcessor::recallMorphPoint (bool pointB)
{
    float v[morphValues];
    if (! getMorphPoint (pointB, v)) return;
    for (int k = 0; k < morphValues; ++k) setParameterValue (morphIds[k], v[k]);
}

void SpatzelinoStageProcessor::readMorphPoints()
{
    for (int i = 0; i < 2; ++i)
    {
        juce::StringArray parts;
        parts.addTokens (apvts.state.getProperty (i == 0 ? "morphA" : "morphB").toString(), ";", {});
        const bool ok = parts.size() == morphValues;
        // values first, then the flag (the audio thread reads the flag before the values)
        for (int k = 0; k < morphValues && ok; ++k) morphPoint[i][k].store (parts[k].getFloatValue());
        morphHas[i].store (ok);
    }
}

juce::String SpatzelinoStageProcessor::getFollowSourceName() const { return apvts.state.getProperty ("followSourceName").toString(); }
void SpatzelinoStageProcessor::setFollowSourceName (const juce::String& n) { apvts.state.setProperty ("followSourceName", n, nullptr); }

//==============================================================================
void SpatzelinoStageProcessor::updateTrackProperties (const TrackProperties& properties)
{
    const juce::SpinLock::ScopedLockType lock (trackLock);
    if (properties.name.has_value() && properties.name->isNotEmpty())
        trackName = *properties.name;
    if (properties.colourARGB.has_value())
        trackColour = juce::Colour (*properties.colourARGB);
}

juce::String SpatzelinoStageProcessor::getHostTrackName() const
{
    const juce::SpinLock::ScopedLockType lock (trackLock);
    return trackName;
}

juce::String SpatzelinoStageProcessor::getKanalUid() const
{
    return verzeichnisPlatz >= 0 ? Verzeichnis::kopf().plaetze[verzeichnisPlatz].kanalUid.lies() : juce::String();
}

juce::String SpatzelinoStageProcessor::getDisplayName() const
{
    const auto custom = apvts.state.getProperty ("customName").toString();
    return custom.isNotEmpty() ? custom : getHostTrackName();
}

void SpatzelinoStageProcessor::setCustomName (const juce::String& name)
{
    apvts.state.setProperty ("customName", name.trim() == getHostTrackName() ? juce::String() : name.trim(), nullptr);
}

juce::Colour SpatzelinoStageProcessor::getTrackColour() const
{
    const juce::SpinLock::ScopedLockType lock (trackLock);
    return trackColour;
}

int SpatzelinoStageProcessor::getIconSetting() const { return juce::jlimit (0, 10, (int) apvts.state.getProperty ("icon", 0)); }
void SpatzelinoStageProcessor::setIconSetting (int icon) { apvts.state.setProperty ("icon", juce::jlimit (0, 10, icon), nullptr); }
int SpatzelinoStageProcessor::getIconCategory() const
{
    const int setting = getIconSetting();
    if (setting != 0) return setting;
    const auto name = getDisplayName();   // keyword matching only when the name changes
    if (name != iconCacheName) { iconCacheName = name; iconCacheValue = detectIcon (name); }
    return iconCacheValue;
}
bool SpatzelinoStageProcessor::isLocked() const { return (bool) apvts.state.getProperty ("locked", false); }
void SpatzelinoStageProcessor::setLocked (bool l) { apvts.state.setProperty ("locked", l, nullptr); }
int SpatzelinoStageProcessor::getGroup() const { return juce::jlimit (0, Shm::numGroups, (int) apvts.state.getProperty ("group", 0)); }
void SpatzelinoStageProcessor::setGroup (int g)
{
    g = juce::jlimit (0, Shm::numGroups, g);
    apvts.state.setProperty ("group", g, nullptr);
    if (auto* s = slot()) s->group.store (g);   // the other views see it at once
}
bool SpatzelinoStageProcessor::getGroupMirror() const { return (bool) apvts.state.getProperty ("groupMirror", false); }
void SpatzelinoStageProcessor::setGroupMirror (bool m) { apvts.state.setProperty ("groupMirror", m, nullptr); }

//==============================================================================
namespace
{
    struct PresetValue { const char* id; float value; };
    struct BuiltInPreset { const char* name; std::vector<PresetValue> values; };

    const char* presetParams[] = { "width", "pseudoStereo", "bandWidthOn", "widthLow", "widthMid", "widthHigh",
                                   "xoverLow", "xoverHigh", "monoBassOn", "monoBassFreq", "profile", "keepLoudness",
                                   "erAmount", "erOn", "airOn", "proximityOn", "presenceOn", "transientOn", "narrowOn",
                                   "reverbTrim", "reverbOff", "direction", "size", "radiation", "phaseGuardOn", "panLaw" };

    const std::vector<BuiltInPreset>& builtIns()
    {
        static const std::vector<BuiltInPreset> list {
            { "Neutral (Standard)", {} },
            { "Lead Vocal – trocken vorne", { { "distance", 5 }, { "erAmount", 30 }, { "reverbTrim", -3 } } },
            { "Backing Vocals – breit dahinter", { { "distance", 30 }, { "width", 140 }, { "pseudoStereo", 30 } } },
            { "Doppel-Gitarre – breit", { { "width", 160 }, { "bandWidthOn", 1 }, { "widthLow", 60 }, { "widthMid", 140 },
                                          { "widthHigh", 170 }, { "monoBassOn", 1 }, { "monoBassFreq", 120 } } },
            { "Mono-Gitarre → Stereo", { { "pseudoStereo", 60 }, { "monoBassOn", 1 }, { "monoBassFreq", 150 } } },
            { "Akustikgitarre – natürlich", { { "distance", 20 }, { "pseudoStereo", 25 } } },
            { "Bass – eng & mittig", { { "width", 30 }, { "monoBassOn", 1 }, { "monoBassFreq", 200 }, { "transientOn", 0 } } },
            { "Kick & Snare – fokussiert", { { "width", 60 }, { "monoBassOn", 1 }, { "monoBassFreq", 150 }, { "transientOn", 0 }, { "erAmount", 30 } } },
            { "Drum-Overheads – breit", { { "distance", 45 }, { "width", 130 }, { "bandWidthOn", 1 }, { "widthLow", 70 },
                                          { "widthMid", 120 }, { "widthHigh", 150 }, { "phaseGuardOn", 1 } } },
            { "Klavier – Flügel", { { "distance", 40 }, { "width", 110 }, { "bandWidthOn", 1 }, { "widthLow", 80 },
                                    { "widthMid", 110 }, { "widthHigh", 130 }, { "size", 30 } } },
            { "Pad – weit hinten & breit", { { "distance", 75 }, { "width", 180 }, { "pseudoStereo", 40 }, { "reverbTrim", 3 }, { "size", 60 } } },
            { "Streicher – Saal", { { "distance", 60 }, { "width", 130 }, { "erAmount", 70 }, { "size", 50 } } },
            { "Chor – groß", { { "distance", 45 }, { "width", 130 }, { "size", 80 } } },
            { "Mono-Synth → Stereo", { { "pseudoStereo", 70 }, { "width", 130 }, { "monoBassOn", 1 }, { "monoBassFreq", 180 } } },
            { "Stereo-Aufnahme mit 2 Mikros", { { "phaseGuardOn", 1 }, { "monoBassOn", 1 }, { "monoBassFreq", 100 } } }
        };
        return list;
    }
}

juce::StringArray SpatzelinoStageProcessor::builtInPresetNames()
{
    juce::StringArray names;
    for (auto& pr : builtIns())
        names.add (juce::String::fromUTF8 (pr.name));
    return names;
}

void SpatzelinoStageProcessor::applyBuiltInPreset (int index)
{
    if (index < 0 || index >= (int) builtIns().size())
        return;
    SharedStage::get().commitUndoPoint();
    for (auto* id : presetParams)
        if (auto* prm = apvts.getParameter (id))
            setParameterValue (id, prm->convertFrom0to1 (prm->getDefaultValue()));
    for (auto& v : builtIns()[(size_t) index].values)
        setParameterValue (v.id, v.value);
}

bool SpatzelinoStageProcessor::savePreset (const juce::File& file, bool withPosition)
{
    juce::XmlElement root ("SpatzelinoPreset");
    root.setAttribute ("version", 2);
    root.setAttribute ("withPosition", withPosition);
    for (auto* id : presetParams)
        root.setAttribute (id, (double) apvts.getRawParameterValue (id)->load());
    if (withPosition)
        for (auto* id : { "pan", "distance", "height" })
            root.setAttribute (id, (double) apvts.getRawParameterValue (id)->load());
    return root.writeTo (file);
}

bool SpatzelinoStageProcessor::loadPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("SpatzelinoPreset"))
        return false;
    SharedStage::get().commitUndoPoint();
    for (auto* id : presetParams)
        if (xml->hasAttribute (id))
            setParameterValue (id, (float) xml->getDoubleAttribute (id));
    if (xml->getBoolAttribute ("withPosition", false))
        for (auto* id : { "pan", "distance", "height" })
            if (xml->hasAttribute (id))
                setParameterValue (id, (float) xml->getDoubleAttribute (id));
    return true;
}

//==============================================================================
juce::AudioProcessorEditor* SpatzelinoStageProcessor::createEditor()
{
    return new SpatzelinoStageEditor (*this);
}

void SpatzelinoStageProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("listenerX", Shm::region().listenerX.load(), nullptr);
    state.setProperty ("listenerY", Shm::region().listenerY.load(), nullptr);
    state.removeProperty ("pathRevApplied", nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SpatzelinoStageProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            // projects from before the sound versions keep exactly the reverb they had
            const bool alt = ! tree.hasProperty ("klangversion");
            if (alt) tree.setProperty ("klangversion", 1, nullptr);
            if (tree.hasProperty ("listenerX"))
            {
                Shm::region().listenerX.store ((float) tree.getProperty ("listenerX"));
                Shm::region().listenerY.store ((float) tree.getProperty ("listenerY"));
            }
            apvts.replaceState (tree);
            neuerKlang.store (getKlangversion() >= 2);
            if (alt) if (auto* prm = apvts.getParameter ("reverbSound")) prm->setValueNotifyingHost (0.0f);
            groupRestored = false;     // the saved group name/level/send may be restored again
            stateLoaded.store (true);
            readMorphPoints();
            apvts.state.setProperty ("lastRoomType", (int) roomTypeParam->load(), nullptr); // keep saved custom dimensions
            {
                const auto pts = getPath();
                pathAxesAudio.store (getPathAxes());
                const juce::SpinLock::ScopedLockType lock (pathLock);
                pathShared = pts;
                pathDirty = true;
            }
            irDirty.store (true);
            updateLatency();
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SpatzelinoStageProcessor();
}
