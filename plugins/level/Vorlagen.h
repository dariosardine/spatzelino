#pragma once
#include <juce_core/juce_core.h>
#include <map>
#include <vector>

// Presets of Spatzelino Level: instrument times genre. A preset only fills in controls, it never
// changes sound by itself and never touches the gain. Values: planning document, start values of
// 28.12.2026, partly corrected with real tracks on 29.12.2026 (docs/LEVEL.md).
namespace Vorlagen
{
    struct Instrument
    {
        const char* id; const char* name; const char* gruppe;
        int messart;                         // 0 average, 1 hits, 2 mixed
        double ziel, spitze, spanne, ride;   // ride: +- dB, 0 = off
        double tempo;                        // ms
        bool stille; double stilleDb, schliessen, oeffnen;
        double staerke, lowcut, slaute;      // lowcut 0 = off
        const char* woerter;                 // recognised in the name of a channel, separated by |
    };
    struct Genre { const char* id; const char* name; double spanne, dynamik, tempo, schliessen; const char* rideAus; bool klassik; };

    const std::vector<Instrument>& instrumente();
    const std::vector<Genre>& genres();
    const Instrument* instrument (const juce::String& id);
    const Genre* genre (const juce::String& id);

    using Werte = std::map<juce::String, double>;            // control id -> value
    Werte werte (const Instrument&, const Genre*);           // genre may be missing
    const Instrument* erkenne (const juce::String& spurname);   // only a suggestion

    // Pairs and microphones that belong together, found by name. Only a suggestion.
    juce::String paarPartner (const juce::String& name, const juce::StringArray& alle);

    // own presets: one small file each in Documents/Spatzelino/Level/Presets
    juce::File ordner();
    struct Eigene { juce::String name; juce::File datei; bool favorit = false; };
    std::vector<Eigene> eigene();
    bool speichere (const juce::String& name, const Werte&, const juce::String& instrument, const juce::String& genre);
    bool lade (const juce::File&, Werte&, juce::String& instrument, juce::String& genre);
    juce::StringArray favoriten();                           // ids of instruments and names of own presets
    void setzeFavorit (const juce::String&, bool);
}
