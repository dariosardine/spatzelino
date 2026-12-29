#pragma once

#include <juce_core/juce_core.h>

class SpatzelinoStageProcessor;

// Automatic placement by track name (message thread, called by SharedStage about once a second).
//
// All track names of the session (every program, via the shared memory) are arranged TOGETHER
// (InstrumentDb::arrange: drum kit, orchestra seating, pairs, ...). ONLY THE PAN (left/right) is
// set; distance, height, width, sends, groups and everything else stay with the user.
// The pan is applied only to tracks of this program whose pan is still untouched:
//   - a brand-new instance (pan at its default, never placed before)
//   - or one that was panned automatically and whose pan has not been changed by hand since
// A track panned by hand becomes "manual" and is never panned again. Existing projects stay as
// they are. Every automatic change is one undo step.
namespace AutoSetup
{
    void tick();                      // cheap when nothing changed (hash of all names)
    void arrangeAllNow();             // menu: arrange every track of this program by name (one undo step)
    bool enabled();
    // drum kit seen from the drummer (hi-hat left, floor tom right; Superior Drummer's default)
    // or from the audience (mirrored). Default: drummer.
    bool drummerPerspective();
    void setDrummerPerspective (bool);
    void setEnabled (bool);
    juce::String describe (SpatzelinoStageProcessor&);   // "Erkannt: Kick (innen) · Pan automatisch" or empty
}
