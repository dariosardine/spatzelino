#pragma once

#include <juce_core/juce_core.h>
#include <vector>

// Instrument database: recognises the instrument behind a DAW track name (also single drum
// microphones) and arranges ALL tracks of a session together in a realistic stage.
// Message thread only (allocates freely).
namespace InstrumentDb
{
    enum class Family { vocal, drums, percussion, bass, guitar, keys, synth, strings, woodwind, brass, orchestralPerc, plucked, world, fx, other };

    struct Profile
    {
        const char* id;          // stable id, e.g. "kick_in", "snare_bottom", "vocal_lead", "violin_1"
        const char* display;     // German display name, e.g. "Kick (innen)"
        Family family;
        int icon;                // plugin icon category: 1 vocal, 2 guitar, 3 bass, 4 drums, 5 keys/piano, 6 strings, 7 brass/wind, 8 synth/pad, 9 percussion, 10 other
        const char* group;       // German group name ("Schlagzeug", "Streicher", ...) or nullptr
        float pan;               // -100..100 (%), base position (LEFT/first instance of a pair uses the left side)
        float distance;          // 0..100 % (0 = very front, 100 = back of the stage)
        float height;            // elevation in degrees -45..45
        float width;             // stereo width % 0..200 (100 = unchanged)
        int radiation;           // 1 omni, 2 broad, 3 cardioid, 4 directional, 5 highly directional
        float size;              // source size % 0..100
        float sendRoom, sendHall, sendPlate, sendEffect;   // dB, -60 = off
        bool monoBass;           // bass-heavy instruments: mono bass on
        bool drumMic;            // individual drum microphone
    };

    struct Match
    {
        const Profile* profile = nullptr;   // nullptr = unknown
        int side = 0;            // -1 left (L, links, left), +1 right (R, rechts, right), 0 none
        int number = 0;          // trailing / embedded number ("Violin 2" -> 2, "Tom 3" -> 3), 0 = none
        float confidence = 0;    // 0..1
    };

    // Context free recognition (a bare "Room" or "Bass" is resolved without session knowledge).
    Match recognise (const juce::String& trackName);
    const std::vector<Profile>& allProfiles();

    struct Placement
    {
        float pan = 0, distance = 0, height = 0, width = 100, direction = 0, size = 0;
        int radiation = 0, icon = 10;
        float sendRoom = -60, sendHall = -60, sendPlate = -60, sendEffect = -60;
        bool monoBass = false, known = false;
        bool drumKit = false;         // a part of the drum kit (pans mirror with the drummer's perspective)
        juce::String group;           // German group name, empty = none
        bool mirrorInGroup = false;   // the right partner of an L/R pair moves mirrored
    };

    // Arranges all tracks of the session together (same order as the input).
    std::vector<Placement> arrange (const juce::StringArray& trackNames);
}
