#pragma once
#include "DynProzessor.h"

// Ready-made chains. Thresholds are always distances to the working level, never fixed dBFS values.
namespace Dynamik::Vorlagen
{
struct Eintrag { juce::String name, gruppe, stichworte, satz; bool eigene = false; juce::File datei; int nr = -1; };
std::vector<Eintrag> alle();                                   // built in, then own ones
void lade (Prozessor&, const Eintrag&);
bool speichere (Prozessor&, const juce::String& name, const juce::String& stichworte);
void loesche (const Eintrag&);
bool favorit (const juce::String& name);
void setzeFavorit (const juce::String& name, bool);
juce::File ordner();
}
