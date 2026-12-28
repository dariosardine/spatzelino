#pragma once
#include "fundament/Verzeichnis.h"

namespace Bericht
{
    enum class Stand { wartet, ja, teils, nein };
    struct Antwort { juce::String frage, antwort; Stand stand; };

    std::vector<Antwort> antworten (int eigenerPlatz);   // the short verdicts for the window
    juce::String text (int eigenerPlatz);                // the full report of all instances
}
