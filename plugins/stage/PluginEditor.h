#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <set>
#include <map>
#include "PluginProcessor.h"

class CheckPanel;
class VerbundSeite;
class AssistantPanel;

// Bird's-eye stage shared by all instances (also from other processes, via shared memory).
// Sources are identified by their shared-memory slot.
//
// ONE operating model for both views (bird's eye and first person):
//   drag                      the two axes of the view (here: pan + distance, first person: pan + height)
//   mouse wheel, Page Up/Down the third axis (here: height, first person: distance), Shift = fine
//   Ctrl + Shift + drag       the third axis by dragging up/down
//   Alt + drag                turn the instrument (direction)
//   Shift + click             add/remove from selection, drag on empty floor: lasso
//   click a selected source   only this one stays selected
//   double-click              rename (first person: dialog),  right-click: menu (same menu)
//   arrows                    nudge the two axes of the view (Shift = 5x)
//   M / S / L                 mute / solo / lock the selection,  Esc: clear selection
//   Ctrl+Z / Ctrl+Y           undo / redo,  Ctrl+A: select all,  Ctrl while dragging: invert snap
// Locked sources do not move, turn or change height in any view.
class StageView : public juce::Component, private juce::Timer
{
public:
    enum class View { stage, analysis, spectrum, matrix };

    explicit StageView (SpatzelinoStageProcessor&);
    ~StageView() override;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    void selectAll();
    void setSelectionLocked (bool);
    int selectionSize() const { return (int) selected.size(); }
    void setView (View v) { view = v; repaint(); }
    View getView() const { return view; }

    // path editing for the own instance
    void setDrawPath (bool on) { drawingPath = on; drawPoints.clear(); }
    bool isDrawingPath() const { return drawingPath; }
    void setRecordPath (bool on);
    bool isRecordingPath() const { return recordingPath; }

    // mix analysis (also used by the editor's status)
    struct MixStats
    {
        int tracks = 0;
        float correlation = 1.0f, monoLossDb = 0.0f, balanceDb = 0.0f, bassSidePct = 0.0f, sidePct = 0.0f;
        juce::StringArray warnings;
        juce::StringArray topSide;
    };
    MixStats computeMixStats() const;

    // pairs of sources that mask each other (similar spectrum, almost the same place)
    struct Overlap { int slotA, slotB; float score; };
    std::vector<Overlap> computeOverlaps() const;

    friend struct StageViewTestAccess;
    friend class PerspectiveView;

    // the first-person view reports drags of the own source (path recording)
    void setExternalOwnDrag (bool dragging) { externalOwnDrag = dragging; }

    // the editor tells which view is visible (the data of this view also feed the first-person view)
    void setShownByEditor (bool shown) { shownByEditor = shown; }

private:
    struct Src
    {
        int slot = -1;
        std::uint64_t owner = 0;   // instance id: a slot can be reused by another instance
        SpatzelinoStageProcessor* local = nullptr;
        juce::String name;
        juce::Colour colour;
        int icon = 10, group = 0, motion = 0;   // motion: Shm::MotionBits
        bool mirror = false, locked = false, mute = false, solo = false, mutedNow = false;
        float pan = 0, dist = 0, effPan = 0, effDist = 0, direction = 0, spread = 0, level = 0, corr = 1, size = 0;
        float height = 0, effHeight = 0, hfShare = 1;   // elevation (deg) and share of energy above 4 kHz
        // measured stereo image (StereoImage.h), pan scale -1..1 relative to the listener
        struct Img { bool valid = false; float centre = 0, lo = 0, hi = 0, corr = 1, anti = 0, level = -120; std::array<float, Shm::imageBins> hist {}; };
        Img imgIn, imgOut;
    };

    void timerCallback() override;
    void collect();
    juce::Rectangle<float> stageArea() const;
    juce::Point<float> toScreen (float panNorm, float distNorm) const;     // pan -1..1, dist 0..1
    juce::Point<float> listenerPosition() const;
    // to-scale floor plan of the room: metres <-> pixels (the same scale in x and y)
    struct Plan { RoomModel::Room room; float lx = 0, ly = 0, maxD = 1, scale = 1; juce::Point<float> origin; };
    Plan plan() const;
    juce::Point<float> roomToScreen (const Plan&, float xMetres, float yMetres) const;
    void toParams (juce::Point<float> screen, float& panN, float& distN) const;   // inverse of toScreen
    juce::Point<float> grabOffset;
    std::vector<std::pair<int, juce::Rectangle<float>>> groupLabels;   // click targets of the group labels
    void drawGroups (juce::Graphics&);
    void drawImageBand (juce::Graphics&, const Src&, const Src::Img&, bool input) const;
    // the body of a stereo source: a curved oval on the circle around the listener, exactly from
    // the measured left edge to the measured right edge (empty when narrower than the circle)
    juce::Path imageBody (const Src&, juce::Path* centreLine = nullptr) const;
    juce::Point<float> rayPoint (float panN, float distN, float outwardPx) const;   // toScreen, pushed along the ray from the listener
    bool listenerGestureOpen = false;
    void endListenerGesture();
    float sizeScale (const Src&) const;
    juce::Rectangle<float> bounds (const Src&) const;
    bool hits (const Src&, juce::Point<float>) const;
    const Src* sourceAt (juce::Point<float>) const;
    const Src* find (int slot) const;
    void drawFloor (juce::Graphics&, juce::Rectangle<float> area);
    void drawSource (juce::Graphics&, const Src&, bool isOwn);
    void drawAnalysis (juce::Graphics&);
    void drawSpectrum (juce::Graphics&);
    void drawOverlaps (juce::Graphics&);
    void drawPath (juce::Graphics&);
    void showSourceMenu (int slot, juce::Component* target);
    void startRename (int slot);
    void renameInDialog (int slot);
    void moveTo (int slot, float pan, float dist);    // pan -100..100, dist 0..100
    void movePan (int slot, float pan);               // pan only (no distance automation written)
    void moveDist (int slot, float dist);             // distance only
    void setDirection (int slot, float deg);
    void setMuteSolo (int slot, int which, bool value);
    void setHeight (int slot, float degrees);
    void setSend (int slot, int bus, float db);
    float getSend (const Src&, int bus) const;
    void drawMatrix (juce::Graphics&);
    juce::Rectangle<float> matrixCell (int row, int bus) const;
    bool matrixHit (juce::Point<float>, int& row, int& bus) const;
    struct MatrixDrag { int slot = -1, bus = -1; float startDb = 0.0f, startY = 0.0f; };
    MatrixDrag matrixDrag;
    int matrixScroll = 0;

    // ---- shared interaction (both views) ---------------------------------------------------
    struct Mover { int slot; std::uint64_t owner; float pan, dist, height, direction; bool mirrored; };
    // the sources that move with 'seeds': + all members of their groups, without locked ones;
    // 'mirrored' relative to 'reference' (mirrored group members move the other way)
    std::vector<Mover> collectMovers (const std::set<int>& seeds, int reference) const;
    bool stillValid (const Mover&) const;                // the slot still belongs to the same instance
    enum class Axis { pan, distance, height };
    void stepAxis (Axis, float delta, int hitSlot = -1); // keys / wheel: groups, locks, one undo step per burst
    float currentValue (const Src&, Axis) const;
    void beginGestures (const std::vector<Mover>&, std::initializer_list<const char*> ids);
    void endGestures();
    bool handleCommonKey (const juce::KeyPress&);       // M S L, Ctrl+Z/Y/A, Esc
    void ensureFresh();                                  // re-collect if an instance came or went
    void drawInfoBox (juce::Graphics&, const Src&, juce::Rectangle<float> area, float extraDirection = -999.0f) const;
    std::int64_t stateHash() const;
    void setParam (SpatzelinoStageProcessor&, const char* id, float value);   // with a gesture unless one is open

    SpatzelinoStageProcessor& proc;
    std::vector<Src> sources;
    std::set<int> selected;
    View view = View::stage;

    enum class Drag { none, move, rotate, third, lasso, listener, drawPath };
    Drag drag = Drag::none;
    int grabbed = -1, hover = -1, pendingCollapse = -1;
    bool hoverListener = false, shownByEditor = true;
    juce::Point<float> dragStart;
    std::vector<Mover> origins;
    struct OpenGesture { SpatzelinoStageProcessor* proc; std::uint64_t instance; juce::String id; };
    std::vector<OpenGesture> openGestures;
    std::map<int, std::uint64_t> lastOwners;   // slot -> instance at the last collect (selection of reused slots)
    bool sharedGestureOpen = false;
    juce::uint32 lastStepMs = 0;
    std::uint32_t collectedGeneration = 0xffffffffu;
    std::int64_t lastHash = 0;
    struct Pending { float pan, dist, height; juce::uint32 ms; };
    std::map<int, Pending> pending;                      // commands to other processes still in flight
    // cached own path (rebuilt only when it changes)
    std::vector<juce::Point<float>> pathCache;
    int pathCacheRev = -1;
    juce::Rectangle<float> lasso;
    std::unique_ptr<juce::TextEditor> renameBox;
    int renaming = -1;

    bool drawingPath = false, recordingPath = false;
    std::vector<juce::Point<float>> drawPoints;   // normalised pan/dist
    std::vector<Motion::PathPoint> recorded;
    int recordedAxes = Motion::axisPan;
    bool externalOwnDrag = false;
};

//==============================================================================
// First-person view: what the listener sees in front of him, 180 degrees wide.
// Cylindrical projection with equal degrees per pixel in both directions:
//   x = azimuth -90 .. +90 deg (pan -100 .. +100 %), y = elevation (height -45 .. +45 deg,
//   the visible vertical range grows with the window so nothing is distorted).
// The room (walls, floor, ceiling of the Hall-Return's room), the stage, every source with a
// stand / shadow on the floor and its size by distance are drawn in true perspective.
// Edits pan + height directly; distance only finely (mouse wheel / Shift+drag).
// Data, selection and groups are shared with the bird's-eye StageView.
class PerspectiveView : public juce::Component, private juce::Timer
{
public:
    PerspectiveView (SpatzelinoStageProcessor&, StageView& birdsEye);
    ~PerspectiveView() override;

    void paint (juce::Graphics&) override;
    void resized() override { cache = {}; }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void visibilityChanged() override { if (! isVisible()) endDrag(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

    void setDrawPath (bool on) { drawingPath = on; drawPoints.clear(); repaint(); }
    bool isDrawingPath() const { return drawingPath; }

    // projection (public for tests): angles in degrees <-> pixels
    juce::Rectangle<float> viewArea() const;
    float degreesPerPixel() const;
    juce::Point<float> toScreen (float azimuthDeg, float elevationDeg) const;
    juce::Point<float> toAngles (juce::Point<float> screen) const;   // x = azimuth, y = elevation
    float visibleElevation() const;                                   // half of the vertical range (deg)

    // geometry of a source as seen from the listener
    struct Rel { float x, y, z; };   // metres relative to the ear: x right, y forward, z up
    struct Seen
    {
        float az, el, metres, radius, floorEl;       // radius: handle on screen (px)
        float drawMetres, bodyRadius, angularRadius, truePx;   // where it is drawn (m), real size (m, rad, px)
        Rel rel;
        juce::Point<float> centre, floor;
    };
    Seen see (float effPan, float effDist, float effHeight, float sizeAmount) const;
    juce::Point<float> projectRel (float x, float y, float z) const;                 // any point of the room -> screen
    juce::Path sphereOutline (float x, float y, float z, float radius, float minPx) const;   // exact silhouette
    juce::Path floorDisc (float x, float y, float radius) const;                     // a disc lying on the floor

private:
    void timerCallback() override;
    struct RoomGeo { float w, d, h, lx, ly; };
    RoomGeo roomGeometry() const;
    void drawRoom (juce::Graphics&, const RoomGeo&);
    void drawGrid (juce::Graphics&);
    void drawSources (juce::Graphics&);
    void drawPathFp (juce::Graphics&);
    void drawHud (juce::Graphics&);
    int hitTest (juce::Point<float>) const;
    float horizontalDistanceToWall (const RoomGeo&, float azDeg) const;
    void endDrag();

    SpatzelinoStageProcessor& proc;
    StageView& bird;

    enum class Drag { none, move, rotate, third, lasso, drawPath };
    Drag drag = Drag::none;
    juce::Point<float> dragStart;
    std::vector<StageView::Mover> origins;
    juce::Rectangle<float> lasso;
    int grabbed = -1, hover = -1, pendingCollapse = -1;
    bool drawingPath = false;
    std::vector<juce::Point<float>> drawPoints;   // x = pan -1..1, y = height deg
    juce::Image cache;                            // room rendering (rebuilt when the room changes)
    float cacheKey[8] {};
    float pulse = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PerspectiveView)
};

class SpatzelinoStageEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    friend struct EditorTestAccess;
    explicit SpatzelinoStageEditor (SpatzelinoStageProcessor&);
    ~SpatzelinoStageEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

    // pages of the control panel (named, instead of tab-index arithmetic)
    enum class Page { position, group, height, width, distance, motion, morph, follow, reverb, hallFx, extras, verbund,
                      bus, room, engine, sync, returnExtras, preview };
    static bool isProfiMode();
    static void setProfiMode (bool);
    void openCheck();
    void openAssistant();

private:
    void timerCallback() override;
    void updateVisibility();
    std::vector<Page> pagesFor (int mode, bool profi) const;
    juce::StringArray hiddenChangedSettings() const;   // Profi settings away from their default (simple mode)
    void closePanels();
    void showStageMenu (bool scenesOnly = false);
    static const char* categoryOf (Page);
    std::vector<std::pair<juce::String, juce::Rectangle<int>>> tabGroups;   // caption + extent of each tab group
    void showViewMenu();
    void showPresetMenu();
    void showMidiMenu (juce::Slider&, const juce::String& paramId);
    void showResult (const juce::String& title, int matched, const juce::StringArray& unmatched);

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        juce::String paramId;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    struct Toggle
    {
        juce::TextButton button;
        juce::String paramId;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
    };
    struct Choice
    {
        juce::ComboBox box;
        juce::Label label;
        juce::String paramId;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att;
    };

    void setupKnob (Knob&, const char* paramId, const juce::String& name, const juce::String& suffix, double resetValue, const juce::String& tip);
    void setupToggle (Toggle&, const char* paramId, const juce::String& name, const juce::String& tip);
    void setupChoice (Choice&, const char* paramId, const juce::String& name, const juce::String& tip);
    void setupButton (juce::TextButton&, const juce::String& text, const juce::String& tip);

    SpatzelinoStageProcessor& proc;
    StageView stage;
    PerspectiveView perspective { proc, stage };
    enum Layout { layoutBird = 0, layoutFirstPerson, layoutSplit };
    int layout = layoutSplit;
    void setLayout (int);
    juce::TooltipWindow tooltips { this, 500 };

    juce::TextButton stageMenuButton, scenesButton, viewButton, undoButton, redoButton, snapButton, presetButton;
    juce::TextButton drawPathButton, recordPathButton, clearPathButton, loadIrButton;
    juce::TextButton levelButton, checkButton, profiHintButton;
    juce::OwnedArray<juce::TextButton> tabButtons;
    std::vector<Page> pages;
    Page currentPage = Page::position;
    bool lastProfi = false;
    std::unique_ptr<CheckPanel> checkPanel;
    std::unique_ptr<AssistantPanel> assistantPanel;
    int checkCount = 0, checkSeverity = 0;
    juce::Rectangle<int> viewsArea, titleArea;
    int checkTicks = 0, lastBusMask = -1, openSliderGestures = 0;
    juce::Component* lastKeyTarget = nullptr;

    Choice busType, routing, panLaw;
    // group page (values live in the shared group table, not in this track's parameters)
    juce::Slider groupLevel, groupSend;
    juce::Label groupLevelLabel, groupSendLabel, groupInfo;
    juce::TextButton groupMute, groupSolo, groupCollapse, groupRename, groupDissolve;
    juce::OwnedArray<juce::TextButton> groupSwatches;   // 16 fixed colours
    juce::TextButton groupWheel;                         // colour wheel for any colour
    juce::Label groupColourLabel;
    void setGroupColour (juce::Colour);
    int lastOwnGroup = -1;
    void setupGroupPage();
    void updateGroupPage();
    Choice mode, profile, roomType, syncBuffer, radiationChoice, pathLength, pathMode, lfoShape, lfoRate, bus, roomMaterial, engine;
    Knob height, heightAmount, earScale, lfoHeightDepth;
    Knob pan, distance, width, direction, size, reflections, reverbTrim, monoBassFreq,
         roomGain, preNear, preFar, syncOffset, crossfeed,
         pseudo, widthLow, widthMid, widthHigh, xoverLow, xoverHigh,
         sendA, sendB, sendC, sendD, sendE, sendF, sendG, sendH, level, distPre, distSend, inputPre, lfoPanDepth, lfoDistDepth, lfoPhase, dopplerAmount, phaseThreshold,
         roomW, roomD, roomH;
    Toggle mono, keepLoudness, erOn, airOn, proximityOn, presenceOn, transientOn, narrowOn, reverbOff, monoBassOn,
           bandOn, compare, compareMatch, mute, solo, pathOn, lfoOn, dopplerOn, phaseGuard;
    juce::Label status, hint, warning, info;

    // Phase 11: automation page (morph, throw, envelope follower) + LFO / path extras
    Choice lfoFade, lfoStart, followTarget, followSource;
    Knob inputBalance, voxDuck;
    Toggle voxLead;
    Choice throwTarget, reverbSound;
    Toggle msDecode;
    std::unique_ptr<VerbundSeite> verbundSeite;
    juce::Label voxTitle;
    juce::TextButton measureInput;
    Knob lfoSeed, morph, throwAmount, followAmount, followAttack, followRelease, followThreshold;
    Toggle morphOn, followOn;
    juce::TextButton morphSetA, morphSetB, morphLoadA, morphLoadB, throwButton, followPick, pathTemplate, pathGrid;
    juce::Label morphTitle, throwTitle, followTitle;
    bool throwHeld = false;
    void setupAutomationPage();
    void showPathTemplateMenu();
    void showPathGridMenu();
    void showFollowSourceMenu();

    std::vector<Knob*> allKnobs;
    int lastMode = -1;
    juce::Rectangle<int> meterArea, panelArea, heightCurveArea;
    juce::Path heightCurve;
    float heightCurveKey[4] { -999.0f, -999.0f, -999.0f, -999.0f };
    float heightCompDb = 0.0f;
    bool groesseMerken = false;
    bool lastStageDrawing = false, lastFpDrawing = false, lastOverlay = false;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpatzelinoStageEditor)
};
