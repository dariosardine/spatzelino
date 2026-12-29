#include "AutoSetup.h"
#include "InstrumentDb.h"
#include "PluginProcessor.h"
#include "SharedStage.h"

namespace
{
    // Auto placement sets ONLY the pan (left/right). Everything else (distance, height, width,
    // reverb sends, groups ...) stays with the user and is never touched.
    constexpr const char* panId = "pan";

    juce::PropertiesFile::Options settingsOptions()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "Spatzelino Stage"; o.filenameSuffix = ".settings";
        o.folderName = "Spatzelino Stage"; o.osxLibrarySubFolder = "Application Support";
        return o;
    }
    int enabledState = -1;   // -1 = not read yet
    int drummerState = -1;
    constexpr float prePannedLimit = 0.03f;   // |measured position| above 3 %: the recording is panned already

    float value (SpatzelinoStageProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }

    bool panAtDefault (SpatzelinoStageProcessor& p)
    {
        auto* prm = p.apvts.getParameter (panId);
        return prm != nullptr && std::abs (prm->getValue() - prm->getDefaultValue()) <= 1.0e-4f;
    }

    juce::String snapshot (SpatzelinoStageProcessor& p) { return juce::String (value (p, panId), 3); }

    bool unchangedSinceAuto (SpatzelinoStageProcessor& p)
    {
        const auto stored = p.apvts.state.getProperty ("autoValues").toString();
        return stored.isNotEmpty() && std::abs (stored.getFloatValue() - value (p, panId)) <= 0.01f;
    }

    float panFor (const InstrumentDb::Placement& pl)
    {
        // InstrumentDb works from the audience; the drummer sees the kit mirrored
        return pl.drumKit && AutoSetup::drummerPerspective() ? -pl.pan : pl.pan;
    }

    void apply (SpatzelinoStageProcessor& p, const InstrumentDb::Placement& pl)
    {
        p.setParameterValue (panId, panFor (pl));
        p.apvts.state.setProperty ("autoState", "auto", nullptr);
        p.apvts.state.setProperty ("autoValues", snapshot (p), nullptr);
    }

    struct Session
    {
        juce::StringArray names;
        std::vector<SpatzelinoStageProcessor*> local;   // same index as names, nullptr = other program
    };

    Session collectSession()
    {
        Session s;
        auto& h = Shm::region();
        for (int i = 0; i < Shm::maxSlots; ++i)
        {
            const auto& sl = h.slots[i];
            if (! Shm::isAlive (sl) || sl.mode.load() != 0) continue;
            auto* p = SharedStage::get().findBySlot (i);
            s.names.add (p != nullptr ? p->getDisplayName() : Shm::readName (sl));
            s.local.push_back (p);
        }
        return s;
    }

    bool run (bool force)   // true = an instance is still waiting for its saved state
    {
        bool pending = false;
        auto s = collectSession();
        const auto placements = InstrumentDb::arrange (s.names);
        bool undoDone = false;
        for (size_t k = 0; k < s.local.size() && k < placements.size(); ++k)
        {
            auto* p = s.local[k];
            if (p == nullptr || ! p->isTrackMode() || p->isLocked()) continue;
            // a new instance in a saved project gets its state from the host shortly after it is
            // created: wait for that (or 3 s) so a restored project is never re-arranged
            if (! force && ! p->stateLoaded.load() && Shm::msSince (juce::Time::getMillisecondCounter(), p->createdMs) < 3000) { pending = true; continue; }
            const auto state = p->apvts.state.getProperty ("autoState").toString();
            if (! force)
            {
                if (state == "manual") continue;
                if (state == "auto" && ! unchangedSinceAuto (*p)) { p->apvts.state.setProperty ("autoState", "manual", nullptr); continue; }
                // restored from a saved project without ever being auto-panned: the user's mix, keep it
                if (state.isEmpty() && p->stateLoaded.load()) { p->apvts.state.setProperty ("autoState", "manual", nullptr); continue; }
                if (state.isEmpty() && ! panAtDefault (*p)) { p->apvts.state.setProperty ("autoState", "manual", nullptr); continue; }
            }
            const auto& pl = placements[k];
            if (! pl.known) continue;
            if (! force && state.isEmpty())
            {
                // a recording that is already panned (e.g. drum stems from the Superior Drummer
                // mixer, orchestra libraries with their seating) must not be panned a second time:
                // wait until the track has played (measurement), then decide once
                const auto in = p->inputImage();
                if (! in.valid) { p->autoWantsImage.store (true); pending = true; continue; }
                p->autoWantsImage.store (false);
                if (std::abs (in.centre) > prePannedLimit)
                {
                    p->apvts.state.setProperty ("autoState", "prepanned", nullptr);
                    p->apvts.state.setProperty ("autoPrePan", in.centre, nullptr);
                    continue;
                }
            }
            if (state == "prepanned") continue;   // also "arrange all now": never pan a panned recording twice
            if (force)
                if (const auto in = p->inputImage(); in.valid && std::abs (in.centre) > prePannedLimit)
                {
                    p->apvts.state.setProperty ("autoState", "prepanned", nullptr);
                    p->apvts.state.setProperty ("autoPrePan", in.centre, nullptr);
                    continue;
                }
            if (state == "auto" && ! force && snapshot (*p) == p->apvts.state.getProperty ("autoValues").toString())
            {
                // already placed: only re-apply when the arrangement of the session moved it
                if (std::abs (value (*p, panId) - panFor (pl)) < 0.05f) continue;
            }
            if (! undoDone) { SharedStage::get().commitUndoPoint(); undoDone = true; }
            apply (*p, pl);
        }
        return pending;
    }
}

namespace AutoSetup
{
bool enabled()
{
    if (enabledState < 0)
    {
        juce::PropertiesFile props (settingsOptions());
        enabledState = props.getBoolValue ("autoPlace", true) ? 1 : 0;
    }
    return enabledState == 1;
}

void setEnabled (bool on)
{
    enabledState = on ? 1 : 0;
    juce::PropertiesFile props (settingsOptions());
    props.setValue ("autoPlace", on);
    props.saveIfNeeded();
}

bool drummerPerspective()
{
    if (drummerState < 0)
    {
        juce::PropertiesFile props (settingsOptions());
        drummerState = props.getBoolValue ("drummerPerspective", true) ? 1 : 0;
    }
    return drummerState == 1;
}

void setDrummerPerspective (bool on)
{
    drummerState = on ? 1 : 0;
    juce::PropertiesFile props (settingsOptions());
    props.setValue ("drummerPerspective", on);
    props.saveIfNeeded();
}

void tick()
{
    if (! enabled()) return;
    static juce::int64 lastHash = 0;
    juce::int64 hsh = 17;
    auto& h = Shm::region();
    for (int i = 0; i < Shm::maxSlots; ++i)
    {
        const auto& sl = h.slots[i];
        if (! Shm::isAlive (sl) || sl.mode.load() != 0) continue;
        auto* p = SharedStage::get().findBySlot (i);
        hsh = hsh * 31 + (p != nullptr ? p->getDisplayName() : Shm::readName (sl)).hashCode64() + i;
    }
    for (int b = 0; b < Shm::numBuses; ++b) hsh = hsh * 31 + (Shm::busAlive (b) ? h.bus[b].busType.load() + 1 : 0);
    // also look again when a local track was changed (it may have become manual)
    SharedStage::get().forEach ([&hsh] (SpatzelinoStageProcessor* p) { if (p->isTrackMode()) hsh = hsh * 31 + snapshot (*p).hashCode64(); });
    if (hsh == lastHash) return;
    lastHash = hsh;
    if (run (false)) lastHash = 0;   // look again next second
}

void arrangeAllNow() { run (true); }

juce::String describe (SpatzelinoStageProcessor& p)
{
    const auto m = InstrumentDb::recognise (p.getDisplayName());
    if (m.profile == nullptr) return {};
    juce::String s = juce::String::fromUTF8 ("Erkannt: ") + juce::String::fromUTF8 (m.profile->display);
    const auto st = p.apvts.state.getProperty ("autoState").toString();
    if (st == "prepanned")
    {
        const float c = (float) p.apvts.state.getProperty ("autoPrePan", 0.0f);
        s << juce::String::fromUTF8 (" · Aufnahme schon gepannt (") << (c < 0.0f ? "L " : "R ") << juce::String (std::abs (c) * 100.0f, 1).replaceCharacter ('.', ',')
          << juce::String::fromUTF8 (" %), nicht nochmal gepannt");
    }
    else
        s << (st == "auto" ? juce::String::fromUTF8 (" · Pan automatisch") : st == "manual" ? juce::String::fromUTF8 (" · Pan von Hand") : juce::String());
    return s;
}
}
