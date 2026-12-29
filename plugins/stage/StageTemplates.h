#pragma once

#include <juce_core/juce_core.h>

class SpatzelinoStageProcessor;

// Stage layouts: built-in templates and saving/loading a whole stage to a file.
namespace StageTemplates
{
    juce::StringArray names();

    struct Result
    {
        int matched = 0;
        juce::StringArray unmatched;
    };

    // Applies a built-in layout to all tracks by matching keywords in their names
    Result apply (int templateIndex);

    // Whole stage <-> XML file (positions, width, direction, lock, icon, listener)
    bool save (const juce::File&);
    Result load (const juce::File&);

    juce::File defaultFolder();

    // Reverb send templates: per instrument category sends to the bus TYPES (Raum, Hall, Plate,
    // Effekt). Each type is resolved to the first living Hall-Return of that type; the sends to
    // all other buses are switched off. Starting points, not rules.
    juce::StringArray busTemplateNames();
    struct BusResult
    {
        int tracks = 0;
        juce::StringArray missingTypes;   // bus types the template uses but no return provides
    };
    BusResult applyBusTemplate (int templateIndex);

    // Undo helpers (message thread)
    void pushUndo();
    bool undo();
    bool redo();

    // Sets a parameter of any instance with a proper host gesture
    void setParam (SpatzelinoStageProcessor&, const char* id, float realValue);
}
