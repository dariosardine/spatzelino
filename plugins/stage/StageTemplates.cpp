#include "StageTemplates.h"
#include "PluginProcessor.h"
#include "SharedStage.h"
#include "Keywords.h"

namespace
{
    struct Rule
    {
        std::vector<const char*> keywords;
        float pan, distance;
        bool alternate = false; // 2nd match mirrored to the other side, 3rd back, ...
        float width = -1.0f;    // -1 = keep
        float height = 0.0f;    // elevation in degrees (risers, overheads, ...)
    };

    struct Layout
    {
        const char* name;
        std::vector<Rule> rules;
    };

    const std::vector<Layout>& layouts()
    {
        static const std::vector<Layout> l {
            { "Band", {
                { { "lead gtr", "lead guitar", "lead gitarre", "leadgtr", "leadgitarre", "leadguitar" }, 30, 32 },   // before "lead" (vocal)
                { { "lead", "lead vocal", "hauptgesang" }, 0, 10 },
                { { "backing", "bgv", "chor", "choir", "harmon" }, -45, 32, true },
                { { "vocal", "vox", "gesang", "stimme", "voice" }, 0, 12 },
                { { "overhead", "becken", "cymbal", "crash" }, 0, 55, false, -1.0f, 20.0f },
                { { "hihat", "hi-hat", "hi hat" }, 20, 55, false, -1.0f, 6.0f },
                { { "kick", "bassdrum", "bass drum" }, 0, 55, false, -1.0f, -6.0f },
                { { "snare", "drum", "schlagzeug", "tom" }, 0, 55 },
                { { "bass", "sub", "kontrabass", "double bass" }, 0, 40 },
                { { "gitarre l", "git l", "guitar l", "gtr l", "gitarre 1", "guitar 1" }, -60, 35 },
                { { "gitarre r", "git r", "guitar r", "gtr r", "gitarre 2", "guitar 2" }, 60, 35 },
                { { "gitarre", "guitar", "gtr", "git" }, -55, 35, true },
                { { "piano", "klavier", "keys", "rhodes", "wurli", "orgel", "organ", "flügel" }, 35, 45 },
                { { "synth", "pad", "arp", "pluck" }, -25, 60, true },
                { { "perc", "shaker", "cajon", "conga", "bongo", "tamb", "clap" }, 50, 60, true },
                { { "horn", "trompete", "trumpet", "posaune", "trombone", "sax", "brass", "bläser" }, -50, 55, true },
                { { "string", "streicher", "violin", "geige", "cello", "viola" }, 0, 70 } } },

            { "Orchester / Streicher", {
                { { "violine 1", "violin 1", "vl 1", "vl1", "1st violin", "geige 1" }, -60, 40 },
                { { "violine 2", "violin 2", "vl 2", "vl2", "2nd violin", "geige 2" }, -25, 45 },
                { { "viola", "bratsche" }, 25, 45 },
                { { "cello", "vc" }, 55, 42 },
                { { "kontrabass", "contrabass", "double bass", "bass" }, 75, 55 },
                { { "violin", "violine", "geige" }, -45, 42, true },
                { { "flöte", "flute", "oboe", "klarinette", "clarinet", "fagott", "bassoon", "holz", "woodwind" }, -10, 65, true, -1.0f, 4.0f },
                { { "horn" }, -35, 78, true, -1.0f, 7.0f },
                { { "trompete", "trumpet", "posaune", "trombone", "tuba", "blech", "brass", "flügelhorn" }, 30, 82, true, -1.0f, 8.0f },
                { { "pauke", "timpani", "perc", "schlag" }, 0, 92, false, -1.0f, 9.0f },
                { { "harfe", "harp" }, -75, 62 },
                { { "piano", "klavier", "celesta" }, -40, 60 },
                { { "solo" }, 0, 15 } } },

            { "Chor", {
                { { "sopran", "soprano" }, -55, 35, false, -1.0f, 6.0f },
                { { "alt", "alto" }, -20, 38, false, -1.0f, 6.0f },
                { { "tenor" }, 20, 38, false, -1.0f, 10.0f },
                { { "bass", "bariton" }, 55, 35, false, -1.0f, 10.0f },
                { { "solo", "lead" }, 0, 15 },
                { { "piano", "klavier", "orgel", "organ" }, 60, 45 },
                { { "chor", "choir", "vocal", "stimme" }, -40, 36, true, -1.0f, 8.0f } } },

            { "Akustik-Trio", {
                { { "vocal", "vox", "gesang", "stimme", "voice", "lead" }, 0, 10 },
                { { "gitarre", "guitar", "gtr", "git" }, -35, 25, true },
                { { "piano", "klavier", "keys" }, 35, 30 },
                { { "bass", "kontrabass" }, 10, 45 },
                { { "cajon", "perc", "shaker", "drum" }, -10, 50 } } },

            { "Singer-Songwriter", {
                { { "vocal", "vox", "gesang", "stimme", "voice", "lead" }, 0, 8 },
                { { "gitarre", "guitar", "gtr", "git" }, -20, 15, true },
                { { "piano", "klavier", "keys" }, 25, 20 },
                { { "backing", "bgv", "chor", "harmon" }, -40, 35, true },
                { { "string", "streicher", "pad", "synth" }, 0, 65 },
                { { "bass", "kontrabass" }, 0, 40 },
                { { "drum", "perc", "cajon", "shaker" }, 0, 55 } } }
        };
        return l;
    }

    juce::String lower (const juce::String& s) { return s.toLowerCase(); }
}

namespace StageTemplates
{
juce::StringArray names()
{
    juce::StringArray result;
    for (auto& l : layouts())
        result.add (juce::String::fromUTF8 (l.name));
    return result;
}

void setParam (SpatzelinoStageProcessor& p, const char* id, float value)
{
    if (auto* prm = p.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        prm->endChangeGesture();
    }
}

void pushUndo() { SharedStage::get().commitUndoPoint(); }
bool undo()     { return SharedStage::get().undo(); }
bool redo()     { return SharedStage::get().redo(); }

Result apply (int index)
{
    Result result;
    if (index < 0 || index >= (int) layouts().size())
        return result;
    pushUndo();
    const auto& layout = layouts()[(size_t) index];
    std::vector<int> useCount (layout.rules.size(), 0);

    SharedStage::get().forEach ([&] (SpatzelinoStageProcessor* p)
    {
        if (! p->isTrackMode())
            return;
        // whole-word / prefix matching (Keywords.h): "Bassoon" is no bass, "Chorus" no choir
        const Keywords::Name name (p->getDisplayName());
        for (size_t r = 0; r < layout.rules.size(); ++r)
        {
            const auto& rule = layout.rules[r];
            bool hit = false;
            for (auto* k : rule.keywords)
                if (Keywords::matches (name, k)) { hit = true; break; }
            if (! hit)
                continue;

            float pan = rule.pan;
            if (rule.alternate && (useCount[r] % 2) == 1)
                pan = -pan;
            ++useCount[r];
            if (! p->isLocked())
            {
                setParam (*p, "pan", pan);
                setParam (*p, "distance", rule.distance);
                setParam (*p, "direction", 0.0f);
                setParam (*p, "height", rule.height);
                if (rule.width >= 0.0f)
                    setParam (*p, "width", rule.width);
            }
            ++result.matched;
            return;
        }
        result.unmatched.add (p->getDisplayName());
    });
    return result;
}

juce::File defaultFolder()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Spatzelino Stage");
    dir.createDirectory();
    return dir;
}

bool save (const juce::File& file)
{
    juce::XmlElement root ("SpatzelinoStage");
    root.setAttribute ("version", 2);   // 2: height
    root.setAttribute ("listenerX", (double) Shm::region().listenerX.load());
    root.setAttribute ("listenerY", (double) Shm::region().listenerY.load());
    SharedStage::get().forEach ([&] (SpatzelinoStageProcessor* p)
    {
        if (! p->isTrackMode())
            return;
        auto* t = root.createNewChildElement ("Track");
        t->setAttribute ("name", p->getDisplayName());
        for (auto* id : { "pan", "distance", "height", "width", "direction", "size" })
            t->setAttribute (id, (double) p->apvts.getRawParameterValue (id)->load());
        t->setAttribute ("locked", p->isLocked());
        t->setAttribute ("icon", p->getIconSetting());
        t->setAttribute ("group", p->getGroup());
        t->setAttribute ("groupMirror", p->getGroupMirror());
    });
    return root.writeTo (file);
}

Result load (const juce::File& file)
{
    Result result;
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("SpatzelinoStage"))
        return result;
    pushUndo();

    Shm::region().listenerX.store ((float) xml->getDoubleAttribute ("listenerX", 0.0));
    Shm::region().listenerY.store ((float) xml->getDoubleAttribute ("listenerY", 0.0));

    juce::Array<juce::XmlElement*> unused;
    for (auto* t : xml->getChildWithTagNameIterator ("Track"))
        unused.add (t);

    SharedStage::get().forEach ([&] (SpatzelinoStageProcessor* p)
    {
        if (! p->isTrackMode())
            return;
        const auto display = lower (p->getDisplayName()), host = lower (p->getHostTrackName());
        for (auto* t : unused)
        {
            const auto saved = lower (t->getStringAttribute ("name"));
            if (saved != display && saved != host)
                continue;
            // a track locked in THIS session keeps its position (the lock protects it everywhere)
            if (! p->isLocked())
            {
                for (auto* id : { "pan", "distance", "height", "width", "direction", "size" })
                    if (t->hasAttribute (id))
                        setParam (*p, id, (float) t->getDoubleAttribute (id));
                p->setLocked (t->getBoolAttribute ("locked", false));
            }
            else
                result.unmatched.add (p->getDisplayName() + juce::String::fromUTF8 (" (gesperrt)"));
            p->setIconSetting (t->getIntAttribute ("icon", 0));
            p->setGroup (t->getIntAttribute ("group", 0));
            p->setGroupMirror (t->getBoolAttribute ("groupMirror", false));
            unused.removeFirstMatchingValue (t);
            ++result.matched;
            return;
        }
        result.unmatched.add (p->getDisplayName());
    });
    return result;
}
}

//==============================================================================
namespace
{
    // send levels in dB per bus type (Raum, Hall, Plate, Effekt), off = -60
    struct Sends { float room, hall, plate, effect; };
    constexpr float off = -60.0f;
    // categories as in the processor icons: 0/10 other, 1 vocal, 2 guitar, 3 bass, 4 drums,
    // 5 keys, 6 strings, 7 brass/wind, 8 synth/pad, 9 percussion
    struct BusTemplate { const char* name; Sends perCategory[11]; };

    const std::vector<BusTemplate>& busTemplates()
    {
        static const std::vector<BusTemplate> t {
            { "Pop / Rock", {
                { -14, off, off, off },    // 0 other
                { -14, off, -6, -18 },     // 1 vocal: plate + a little room (+ effect, e.g. delay)
                { -12, -18, off, off },    // 2 guitar
                { off, off, off, off },    // 3 bass: dry
                { -10, off, -16, off },    // 4 drums: room, a touch of plate (snare)
                { -16, -14, off, off },    // 5 keys
                { off, -8, off, off },     // 6 strings: hall
                { -14, -12, off, off },    // 7 brass / wind
                { off, -10, off, -20 },    // 8 synth / pad
                { -12, off, off, off },    // 9 percussion
                { -14, off, off, off } } },// 10 other
            { "Akustisch / Live", {
                { -12, off, off, off },
                { -10, off, -12, off },
                { -10, off, off, off },
                { -24, off, off, off },
                { -12, off, off, off },
                { -10, -18, off, off },
                { -8, -14, off, off },
                { -10, -16, off, off },
                { -12, -14, off, off },
                { -10, off, off, off },
                { -12, off, off, off } } },
            { "Orchester / Film", {
                { off, -10, off, off },
                { -16, -8, -16, off },
                { off, -10, off, off },
                { off, -14, off, off },
                { -14, -10, off, off },
                { off, -10, off, off },
                { off, -6, off, off },
                { off, -8, off, off },
                { off, -8, off, off },
                { off, -8, off, off },
                { off, -10, off, off } } },
            { "Trocken (alle Sends aus)", {
                { off, off, off, off }, { off, off, off, off }, { off, off, off, off }, { off, off, off, off },
                { off, off, off, off }, { off, off, off, off }, { off, off, off, off }, { off, off, off, off },
                { off, off, off, off }, { off, off, off, off }, { off, off, off, off } } }
        };
        return t;
    }
}

namespace StageTemplates
{
juce::StringArray busTemplateNames()
{
    juce::StringArray r;
    for (auto& t : busTemplates()) r.add (juce::String::fromUTF8 (t.name));
    return r;
}

BusResult applyBusTemplate (int index)
{
    BusResult result;
    if (index < 0 || index >= (int) busTemplates().size())
        return result;
    const auto& tpl = busTemplates()[(size_t) index];
    // bus type -> first living return of that type
    int busOfType[Shm::numBusTypes];
    for (auto& b : busOfType) b = -1;
    for (int b = 0; b < Shm::numBuses; ++b)
        if (Shm::busAlive (b))
        {
            const int t = juce::jlimit (0, Shm::numBusTypes - 1, Shm::region().bus[b].busType.load());
            if (busOfType[t] < 0) busOfType[t] = b;
        }
    bool used[Shm::numBusTypes] {};
    for (auto& c : tpl.perCategory)
    {
        if (c.room > off) used[Shm::busRoom] = true;
        if (c.hall > off) used[Shm::busHall] = true;
        if (c.plate > off) used[Shm::busPlate] = true;
        if (c.effect > off) used[Shm::busEffect] = true;
    }
    for (int t = 0; t < Shm::numBusTypes; ++t)
        if (used[t] && busOfType[t] < 0)
            result.missingTypes.add (Shm::busTypeNames()[t]);

    pushUndo();
    SharedStage::get().forEach ([&] (SpatzelinoStageProcessor* p)
    {
        if (! p->isTrackMode())
            return;
        const auto& c = tpl.perCategory[(size_t) juce::jlimit (0, 10, p->getIconCategory())];
        float sends[Shm::numBuses];
        for (auto& v : sends) v = off;
        const float perType[Shm::numBusTypes] = { c.room, c.hall, c.plate, c.effect };
        for (int t = 0; t < Shm::numBusTypes; ++t)
            if (busOfType[t] >= 0)
                sends[busOfType[t]] = perType[t];
        for (int b = 0; b < Shm::numBuses; ++b)
            setParam (*p, Shm::sendParamIds[b], sends[b]);
        setParam (*p, "reverbOff", 0.0f);
        ++result.tracks;
    });
    return result;
}
}
