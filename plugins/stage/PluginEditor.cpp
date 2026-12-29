#include "PluginEditor.h"
#include "SharedStage.h"
#include "StageTemplates.h"
#include "SetupAssistant.h"
#include "oberflaeche/Look.h"
#include "AutoSetup.h"
#include "VerbundSeite.h"

namespace
{
    juce::String T (const char* text) { return juce::String::fromUTF8 (text); }
    // German number format: decimal comma
    juce::String num (double v, int decimals) { return juce::String (v, decimals).replaceCharacter ('.', ','); }

    // palette of the design (Look.h)
    const juce::Colour background  = Look::C::window;
    const juce::Colour panelColour = Look::C::card;
    const juce::Colour stageFloor  = Look::C::control;
    const juce::Colour stageLines  = Look::C::line;
    const juce::Colour textColour  = Look::C::text;
    const juce::Colour accent      = Look::C::accent;
    const juce::Colour warnColour  = Look::C::warn;
    int lookUsers = 0;   // editors open: our look is the default while at least one is open

    constexpr float sourceRadius = 28.0f;
    constexpr float listenerGap  = 24.0f;




    // Small vector icons per instrument category
    void drawIcon (juce::Graphics& g, int cat, juce::Rectangle<float> r, juce::Colour c)
    {
        g.setColour (c);
        const float s = juce::jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (s, s);
        const auto cx = r.getCentreX(), cy = r.getCentreY();
        const float lw = juce::jmax (1.2f, s * 0.09f);
        juce::Path p;
        switch (cat)
        {
            case 1: // vocal: microphone
                g.drawRoundedRectangle (juce::Rectangle<float> (s * 0.34f, s * 0.5f).withCentre ({ cx, cy - s * 0.15f }), s * 0.17f, lw);
                g.drawLine (cx, cy + s * 0.12f, cx, cy + s * 0.38f, lw);
                g.drawLine (cx - s * 0.18f, cy + s * 0.4f, cx + s * 0.18f, cy + s * 0.4f, lw);
                break;
            case 2: // guitar
                g.drawEllipse (juce::Rectangle<float> (s * 0.36f, s * 0.36f).withCentre ({ cx - s * 0.12f, cy + s * 0.14f }), lw);
                g.drawEllipse (juce::Rectangle<float> (s * 0.26f, s * 0.26f).withCentre ({ cx + s * 0.04f, cy - s * 0.02f }), lw);
                g.drawLine (cx + s * 0.1f, cy - s * 0.08f, cx + s * 0.38f, cy - s * 0.38f, lw);
                break;
            case 3: // bass: long neck, single body
                g.drawEllipse (juce::Rectangle<float> (s * 0.4f, s * 0.32f).withCentre ({ cx - s * 0.16f, cy + s * 0.2f }), lw);
                g.drawLine (cx - s * 0.02f, cy + s * 0.08f, cx + s * 0.4f, cy - s * 0.42f, lw * 1.2f);
                break;
            case 4: // drums
                g.drawEllipse (juce::Rectangle<float> (s * 0.7f, s * 0.24f).withCentre ({ cx, cy - s * 0.05f }), lw);
                g.drawLine (cx - s * 0.35f, cy - s * 0.05f, cx - s * 0.35f, cy + s * 0.3f, lw);
                g.drawLine (cx + s * 0.35f, cy - s * 0.05f, cx + s * 0.35f, cy + s * 0.3f, lw);
                g.drawLine (cx - s * 0.35f, cy + s * 0.3f, cx + s * 0.35f, cy + s * 0.3f, lw);
                g.drawLine (cx - s * 0.1f, cy - s * 0.2f, cx - s * 0.35f, cy - s * 0.45f, lw);
                g.drawLine (cx + s * 0.1f, cy - s * 0.2f, cx + s * 0.35f, cy - s * 0.45f, lw);
                break;
            case 5: // keys
            {
                auto k = juce::Rectangle<float> (s * 0.8f, s * 0.5f).withCentre ({ cx, cy });
                g.drawRect (k, lw);
                for (int i = 1; i < 5; ++i)
                    g.drawLine (k.getX() + k.getWidth() * (float) i / 5.0f, k.getY(), k.getX() + k.getWidth() * (float) i / 5.0f, k.getBottom(), lw * 0.7f);
                for (int i : { 1, 2, 4 })
                    g.fillRect (juce::Rectangle<float> (k.getWidth() * 0.09f, k.getHeight() * 0.55f)
                                    .withCentre ({ k.getX() + k.getWidth() * (float) i / 5.0f, k.getY() + k.getHeight() * 0.28f }));
                break;
            }
            case 6: // strings: violin + bow
                g.drawEllipse (juce::Rectangle<float> (s * 0.3f, s * 0.26f).withCentre ({ cx - s * 0.08f, cy - s * 0.08f }), lw);
                g.drawEllipse (juce::Rectangle<float> (s * 0.36f, s * 0.3f).withCentre ({ cx - s * 0.08f, cy + s * 0.2f }), lw);
                g.drawLine (cx - s * 0.08f, cy - s * 0.22f, cx - s * 0.08f, cy - s * 0.45f, lw);
                g.drawLine (cx + s * 0.4f, cy - s * 0.4f, cx - s * 0.4f, cy + s * 0.42f, lw * 0.8f);
                break;
            case 7: // brass: trumpet
                p.startNewSubPath (cx - s * 0.45f, cy);
                p.lineTo (cx + s * 0.15f, cy);
                p.lineTo (cx + s * 0.45f, cy - s * 0.25f);
                p.lineTo (cx + s * 0.45f, cy + s * 0.25f);
                p.lineTo (cx + s * 0.15f, cy);
                g.strokePath (p, juce::PathStrokeType (lw));
                g.drawEllipse (juce::Rectangle<float> (s * 0.3f, s * 0.2f).withCentre ({ cx - s * 0.12f, cy + s * 0.14f }), lw);
                break;
            case 8: // synth / pad: wave
                p.startNewSubPath (cx - s * 0.45f, cy);
                for (int i = 1; i <= 24; ++i)
                {
                    const float t = (float) i / 24.0f;
                    p.lineTo (cx - s * 0.45f + t * s * 0.9f, cy - std::sin (t * juce::MathConstants<float>::twoPi * 1.5f) * s * 0.3f);
                }
                g.strokePath (p, juce::PathStrokeType (lw));
                break;
            case 9: // percussion: shaker with motion lines
                g.drawEllipse (juce::Rectangle<float> (s * 0.42f, s * 0.6f).withCentre ({ cx - s * 0.08f, cy }), lw);
                for (int i = -1; i <= 1; ++i)
                    g.drawLine (cx + s * 0.22f, cy + (float) i * s * 0.18f, cx + s * 0.42f, cy + (float) i * s * 0.22f, lw * 0.8f);
                break;
            default: // other: note
                g.fillEllipse (juce::Rectangle<float> (s * 0.3f, s * 0.22f).withCentre ({ cx - s * 0.12f, cy + s * 0.25f }));
                g.drawLine (cx + s * 0.02f, cy + s * 0.25f, cx + s * 0.02f, cy - s * 0.4f, lw);
                g.drawLine (cx + s * 0.02f, cy - s * 0.4f, cx + s * 0.3f, cy - s * 0.22f, lw);
                break;
        }
    }

    // the room shown in both views: own room (Hall-Return), the room of the primary bus of this
    // track, else the first living Raum/Hall return, else the reference club - the same room the
    // sound of this track uses
    RoomModel::Room displayedRoom (SpatzelinoStageProcessor& p)
    {
        if (p.isRoomMode())
        {
            auto v = [&p] (const char* id) { return p.apvts.getRawParameterValue (id)->load(); };
            return { v ("roomW"), v ("roomD"), v ("roomH"), (int) v ("roomMaterial") };
        }
        int b = p.primaryBusNow.load();
        if (b < 0 || ! Shm::busAlive (b))
        {
            b = -1;
            for (int i = 0; i < Shm::numBuses && b < 0; ++i)
                if (Shm::busAlive (i) && (Shm::region().bus[i].busType.load() == Shm::busRoom || Shm::region().bus[i].busType.load() == Shm::busHall))
                    b = i;
        }
        if (b >= 0)
        {
            const auto& bi = Shm::region().bus[b];
            return { bi.roomW.load(), bi.roomD.load(), bi.roomH.load(), bi.material.load() };
        }
        return RoomModel::preset (1);
    }

    juce::String roomLabel (SpatzelinoStageProcessor& p)
    {
        if (p.isRoomMode())
            return RoomModel::roomTypeNames()[juce::jlimit (0, 4, (int) p.apvts.getRawParameterValue ("roomType")->load())];
        int b = p.primaryBusNow.load();
        if (b >= 0 && Shm::busAlive (b))
            return Shm::busLabel (b) + " (" + RoomModel::roomTypeNames()[juce::jlimit (0, 4, Shm::region().bus[b].roomType.load())] + ")";
        for (int i = 0; i < Shm::numBuses; ++i)
            if (Shm::busAlive (i) && (Shm::region().bus[i].busType.load() == Shm::busRoom || Shm::region().bus[i].busType.load() == Shm::busHall))
                return Shm::busLabel (i) + " (" + RoomModel::roomTypeNames()[juce::jlimit (0, 4, Shm::region().bus[i].roomType.load())] + ")";
        return juce::String::fromUTF8 ("Club (Standard, kein Hall-Return)");
    }

    // every member of a group is drawn in the group's colour (chosen, or from the fixed palette)
    juce::Colour groupColour (int g)
    {
        if (g < 1 || g > Shm::numGroups) return Look::groupPalette (0);
        const auto c = Shm::region().group[g].colour.load();
        return c != 0 ? juce::Colour (c) : Look::groupPalette (g - 1);
    }

    // ---- own stage templates: the placement of every track, matched by track name ----
    const char* const stageIds[] = { "pan", "distance", "height", "width", "direction", "size", "radiation",
                                     "sendA", "sendB", "sendC", "sendD", "sendE", "sendF", "sendG", "sendH" };
    juce::File userStageDir()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Spatzelino Stage").getChildFile ("Buehnen");
    }
    juce::Array<juce::File> userStages()
    {
        auto files = userStageDir().findChildFiles (juce::File::findFiles, false, "*.xml");
        files.sort();
        return files;
    }
    bool saveUserStage (const juce::String& name)
    {
        juce::XmlElement xml ("SpatzelinoBuehne");
        SharedStage::get().forEach ([&xml] (SpatzelinoStageProcessor* p)
        {
            if (! p->isTrackMode()) return;
            auto* t = xml.createNewChildElement ("Spur");
            t->setAttribute ("name", p->getDisplayName());
            for (auto* id : stageIds) t->setAttribute (id, (double) p->apvts.getRawParameterValue (id)->load());
        });
        const auto dir = userStageDir();
        dir.createDirectory();
        return xml.writeTo (dir.getChildFile (juce::File::createLegalFileName (name.trim()) + ".xml"));
    }
    // returns { applied, tracks without an entry }
    std::pair<int, int> loadUserStage (const juce::File& f)
    {
        const auto xml = juce::parseXML (f);
        if (xml == nullptr || ! xml->hasTagName ("SpatzelinoBuehne")) return { 0, 0 };
        SharedStage::get().commitUndoPoint();
        int applied = 0, missing = 0;
        SharedStage::get().forEach ([&] (SpatzelinoStageProcessor* p)
        {
            if (! p->isTrackMode()) return;
            const juce::XmlElement* hit = nullptr;
            for (auto* t : xml->getChildWithTagNameIterator ("Spur"))
                if (t->getStringAttribute ("name").equalsIgnoreCase (p->getDisplayName())) { hit = t; break; }
            if (hit == nullptr) { ++missing; return; }
            for (auto* id : stageIds)
            {
                const bool position = juce::String (id) == "pan" || juce::String (id) == "distance" || juce::String (id) == "height";
                if (hit->hasAttribute (id) && ! (position && p->isLocked()))
                    p->setParameterValue (id, (float) hit->getDoubleAttribute (id));
            }
            p->apvts.state.setProperty ("autoState", "manual", nullptr);   // a loaded stage is the user's choice
            ++applied;
        });
        return { applied, missing };
    }

    // ---- diagnosis: what really happens in the host (text, also for "copy report") ----
    juce::String diagnosisReport (SpatzelinoStageProcessor& proc)
    {
        auto& h = Shm::region();
        juce::String r;
        r << "Spatzelino Stage - Diagnose\n";
        r << "Samplerate: " << proc.getSampleRate() << " Hz\n";
        r << "Cubase-Automation im Audio-Thread gesehen (diese Spur): " << (proc.automationEverSeen() ? "ja" : "noch nicht") << "\n";
        r << "Anzeigen-Messung aktiv: " << (proc.metersWanted.load() ? "ja" : "nein (kein Fenster offen)") << "\n\n";
        float total = 0.0f; int count = 0;
        juce::StringArray lines;
        for (int i = 0; i < Shm::maxSlots; ++i)
        {
            const auto& sl = h.slots[i];
            if (! Shm::isAlive (sl)) continue;
            const float cpu = sl.cpu.load() * 100.0f;
            total += cpu; ++count;
            const int mode = sl.mode.load();
            juce::String line;
            line << juce::String (cpu, 1).paddedLeft (' ', 5) << " %  Block " << juce::String (sl.blockSize.load()).paddedLeft (' ', 4)
                 << "  " << (mode == 0 ? "Spur  " : mode == 1 ? "Return" : "Vorsch") << "  " << Shm::readName (sl);
            if (mode == 0)
            {
                if (sl.motion.load() & Shm::motionAutomation) line << "  [Automation]";
                if (sl.lead.load() != 0) line << "  [Lead-Stimme]";
                if (sl.sending.load() == 0) line << "  (sendet nicht in einen Hall)";
            }
            else if (mode == 1)
                line << "  Spuren verbunden: " << sl.connected.load() << (sl.flags.load() != 0 ? "  Status-Flags: " + juce::String (sl.flags.load()) : juce::String());
            lines.add (line);
        }
        r << "Instanzen: " << count << "   Rechenlast zusammen: " << juce::String (total, 1) << " % eines Kerns\n";
        r << lines.joinIntoString ("\n") << "\n\nHall-Returns:\n";
        static const char* types[] = { "Raum", "Hall", "Plate", "Effekt/Delay" };
        bool any = false;
        for (int b = 0; b < Shm::numBuses; ++b)
            if (Shm::busAlive (b))
            {
                any = true;
                r << "  " << juce::String::charToString ((juce::juce_wchar) ('A' + b)) << ": " << Shm::readBusName (h.bus[b]) << " (" << types[juce::jlimit (0, 3, h.bus[b].busType.load())] << ")\n";
            }
        if (! any) r << "  keiner aktiv\n";
        return r;
    }

    class DiagnosisView : public juce::Component, private juce::Timer
    {
    public:
        explicit DiagnosisView (SpatzelinoStageProcessor& p) : proc (p)
        {
            text.setMultiLine (true); text.setReadOnly (true); text.setScrollbarsShown (true);
            text.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain));
            addAndMakeVisible (text);
            copy.setButtonText (juce::String::fromUTF8 ("Bericht kopieren"));
            copy.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (diagnosisReport (proc)); copy.setButtonText ("Kopiert"); };
            addAndMakeVisible (copy);
            setSize (640, 420);
            timerCallback();
            startTimer (1000);
        }
        void resized() override { auto r = getLocalBounds().reduced (8); copy.setBounds (r.removeFromBottom (30).removeFromRight (160)); r.removeFromBottom (6); text.setBounds (r); }
    private:
        SpatzelinoStageProcessor& proc;
        juce::TextEditor text;
        juce::TextButton copy;
        void timerCallback() override
        {
            Shm::region().viewerMs.store (juce::jmax<juce::uint32> (1u, juce::Time::getMillisecondCounter()));
            text.setText (diagnosisReport (proc), false);
        }
    };

    // colour wheel: angle = hue, distance from the centre = saturation, slider = brightness
    class ColourWheel : public juce::Component
    {
    public:
        std::function<void (juce::Colour)> onChange;
        explicit ColourWheel (juce::Colour start) : colour (start)
        {
            colour.getHSB (hue, sat, bri);
            setSize (250, 210);
        }
        void paint (juce::Graphics& g) override
        {
            const auto disc = discArea();
            if (wheel.isNull() || std::abs (wheelBri - bri) > 1.0e-3f || wheel.getWidth() != (int) disc.getWidth())
            {
                const int n = (int) disc.getWidth();
                wheel = juce::Image (juce::Image::ARGB, n, n, true);
                juce::Image::BitmapData px (wheel, juce::Image::BitmapData::writeOnly);
                const float c = 0.5f * (float) (n - 1);
                for (int y = 0; y < n; ++y)
                    for (int x = 0; x < n; ++x)
                    {
                        const float dx = (float) x - c, dy = (float) y - c, r = std::sqrt (dx * dx + dy * dy) / c;
                        if (r > 1.0f) continue;
                        const float h = std::fmod (std::atan2 (dy, dx) / juce::MathConstants<float>::twoPi + 1.0f, 1.0f);
                        const float a = juce::jlimit (0.0f, 1.0f, (1.0f - r) * c);   // anti-aliased edge
                        px.setPixelColour (x, y, juce::Colour::fromHSV (h, r, bri, a));
                    }
                wheelBri = bri;
            }
            g.drawImageAt (wheel, (int) disc.getX(), (int) disc.getY());
            // marker
            const auto c = disc.getCentre();
            const float rad = 0.5f * disc.getWidth();
            const float ang = hue * juce::MathConstants<float>::twoPi;
            const juce::Point<float> m (c.x + std::cos (ang) * sat * rad, c.y + std::sin (ang) * sat * rad);
            g.setColour (juce::Colours::black); g.drawEllipse (juce::Rectangle<float> (12, 12).withCentre (m), 2.5f);
            g.setColour (juce::Colours::white); g.drawEllipse (juce::Rectangle<float> (12, 12).withCentre (m), 1.2f);
            // brightness bar
            const auto bar = barArea();
            g.setGradientFill (juce::ColourGradient (juce::Colour::fromHSV (hue, sat, 1.0f, 1.0f), bar.getX(), bar.getY(), juce::Colours::black, bar.getX(), bar.getBottom(), false));
            g.fillRoundedRectangle (bar, 4.0f);
            const float y = bar.getY() + (1.0f - bri) * bar.getHeight();
            g.setColour (juce::Colours::white); g.drawRect (juce::Rectangle<float> (bar.getX() - 3, y - 2, bar.getWidth() + 6, 4), 1.5f);
            // result
            g.setColour (colour); g.fillRoundedRectangle (getLocalBounds().toFloat().removeFromBottom (18).reduced (4, 2), 4.0f);
            g.setColour (colour.getPerceivedBrightness() > 0.55f ? juce::Colours::black : juce::Colours::white);
            g.setFont (Look::font (11.0f, 1));
            g.drawText ("#" + colour.toDisplayString (false), getLocalBounds().removeFromBottom (18), juce::Justification::centred);
        }
        void mouseDown (const juce::MouseEvent& e) override { onBar = barArea().expanded (6).contains (e.position); mouseDrag (e); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (onBar)
            {
                const auto bar = barArea();
                bri = juce::jlimit (0.0f, 1.0f, 1.0f - (e.position.y - bar.getY()) / bar.getHeight());
            }
            else
            {
                const auto disc = discArea();
                const auto d = e.position - disc.getCentre();
                const float rad = 0.5f * disc.getWidth();
                sat = juce::jlimit (0.0f, 1.0f, d.getDistanceFromOrigin() / rad);
                hue = std::fmod (std::atan2 (d.y, d.x) / juce::MathConstants<float>::twoPi + 1.0f, 1.0f);
            }
            colour = juce::Colour::fromHSV (hue, sat, bri, 1.0f);
            repaint();
            if (onChange) onChange (colour);
        }
    private:
        juce::Colour colour;
        float hue = 0, sat = 0, bri = 1, wheelBri = -1;
        bool onBar = false;
        juce::Image wheel;
        juce::Rectangle<float> discArea() const { return juce::Rectangle<float> (6, 6, 180, 180); }
        juce::Rectangle<float> barArea() const { return juce::Rectangle<float> (204, 8, 22, 176); }
    };

    void drawLock (juce::Graphics& g, juce::Point<float> c, juce::Colour col)
    {
        g.setColour (col);
        g.fillRoundedRectangle (juce::Rectangle<float> (10.0f, 8.0f).withCentre (c.translated (0.0f, 2.0f)), 1.5f);
        juce::Path shackle;
        shackle.addCentredArc (c.x, c.y - 2.0f, 3.2f, 3.6f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
        g.strokePath (shackle, juce::PathStrokeType (1.6f));
    }
}


//==============================================================================
StageView::StageView (SpatzelinoStageProcessor& p) : proc (p)
{
    setWantsKeyboardFocus (true);
    setTitle ("Bühne von oben");
    setDescription (juce::String::fromUTF8 ("Vogelperspektive aller Spuren: ziehen = Pan und Entfernung, Mausrad = Höhe"));
    startTimerHz (30);
}

StageView::~StageView()
{
    stopTimer();
    endGestures();   // a view closed in the middle of a drag must not leave host gestures open
    endListenerGesture();
}

void StageView::collect()
{
    Shm::region().viewerMs.store (juce::jmax<juce::uint32> (1u, juce::Time::getMillisecondCounter()));   // a window is showing the stage
    collectedGeneration = SharedStage::get().generation();
    sources.clear();
    auto& h = Shm::region();
    for (int i = 0; i < Shm::maxSlots; ++i)
    {
        const auto& sl = h.slots[i];
        if (! Shm::isAlive (sl) || sl.mode.load() != 0)
            continue;
        Src s;
        s.slot = i;
        s.owner = sl.ownerId.load();
        s.local = SharedStage::get().findBySlot (i);
        if (s.local != nullptr)
        {
            auto& pr = *s.local;
            s.name = pr.getDisplayName();
            s.colour = pr.getTrackColour();
            s.icon = pr.iconCache.load();
            s.group = pr.getGroup();
            s.mirror = pr.getGroupMirror();
            s.locked = pr.isLocked();
            s.pan = pr.apvts.getRawParameterValue ("pan")->load() / 100.0f;
            s.dist = pr.apvts.getRawParameterValue ("distance")->load() / 100.0f;
            s.direction = pr.apvts.getRawParameterValue ("direction")->load();
            s.size = pr.apvts.getRawParameterValue ("size")->load() / 100.0f;
            s.mute = pr.apvts.getRawParameterValue ("mute")->load() > 0.5f;
            s.solo = pr.apvts.getRawParameterValue ("solo")->load() > 0.5f;
            s.mutedNow = pr.isMutedNow.load();
            s.effPan = pr.effectivePan.load();
            s.effDist = pr.effectiveDistance.load();
            s.height = pr.apvts.getRawParameterValue ("height")->load();
            s.effHeight = pr.effectiveHeight.load();
            s.hfShare = sl.hfShare.load();
            s.motion = pr.motionBits();
            if ((s.motion & Shm::motionMorph) != 0)
            {
                // the morph puts the source between A and B (the parameters do not move)
                s.pan = sl.pan.load() / 100.0f; s.dist = sl.distance.load() / 100.0f; s.height = sl.height.load();
                s.size = sl.size.load() / 100.0f; s.direction = sl.direction.load();
            }
            // without path / LFO / follower / morph the effective position IS the parameter position:
            // show it at once (also when the host does not call the audio processing, e.g. a silent track)
            if ((s.motion & (Shm::motionLfo | Shm::motionPath | Shm::motionFollow | Shm::motionMorph)) == 0)
            {
                s.effPan = s.pan;
                s.effDist = s.dist;
                s.effHeight = s.height;
            }
            s.spread = pr.displaySpread.load();
            s.level = pr.outputLevel.load();
            s.corr = pr.correlation.load();
        }
        else
        {
            s.name = Shm::readName (sl);
            s.colour = juce::Colour (sl.colour.load());
            s.icon = sl.icon.load();
            s.group = sl.group.load();
            s.mirror = sl.groupMirror.load() != 0;
            s.locked = sl.locked.load() != 0;
            s.motion = sl.motion.load();
            s.pan = sl.pan.load() / 100.0f;
            s.dist = sl.distance.load() / 100.0f;
            s.direction = sl.direction.load();
            s.size = sl.size.load() / 100.0f;
            s.mute = sl.mute.load() != 0;
            s.solo = sl.solo.load() != 0;
            s.mutedNow = s.mute;
            s.effPan = sl.effPan.load();
            s.effDist = sl.effDist.load();
            s.height = sl.height.load();
            s.effHeight = sl.effHeight.load();
            s.hfShare = sl.hfShare.load();
            s.spread = sl.spread.load();
            s.level = sl.level.load();
            s.corr = sl.corr.load();
        }
        auto readImg = [] (const Shm::ImageInfo& i, Src::Img& o)
        {
            o.valid = i.valid.load() != 0;
            o.centre = i.centre.load(); o.lo = i.lo.load(); o.hi = i.hi.load();
            o.corr = i.corr.load(); o.anti = i.anti.load(); o.level = i.levelDb.load();
            for (int k = 0; k < Shm::imageBins; ++k) o.hist[(size_t) k] = i.hist[k].load();
        };
        if (s.group > 0) s.colour = groupColour (s.group);   // groups: one colour for all members
        readImg (sl.imgIn, s.imgIn);
        readImg (sl.imgOut, s.imgOut);
        sources.push_back (s);
    }
    // own instance last = drawn on top
    std::stable_sort (sources.begin(), sources.end(), [this] (const Src& a, const Src& b)
                      { return (a.local != &proc) && (b.local == &proc); });
    // a slot that now belongs to ANOTHER instance (reused) leaves the selection
    for (auto it = selected.begin(); it != selected.end();)
    {
        const auto* s = find (*it);
        const auto prev = lastOwners.find (*it);
        const bool reused = s != nullptr && prev != lastOwners.end() && prev->second != s->owner;
        it = (s != nullptr && ! reused) ? std::next (it) : selected.erase (it);
    }
    lastOwners.clear();
    for (auto& s : sources) lastOwners[s.slot] = s.owner;
}

void StageView::timerCallback()
{
    // the data are always collected (the first-person view draws from them), painted only
    // when visible and something changed
    collect();
    {
        const auto now = juce::Time::getMillisecondCounter();
        for (auto it = pending.begin(); it != pending.end();)
            it = Shm::msSince (now, it->second.ms) > 400 ? pending.erase (it) : std::next (it);
    }

    // live movement recording into the path (while the transport runs and the own circle is dragged)
    const bool ownDragHere = drag == Drag::move && grabbed == proc.getSlotIndex();
    if (recordingPath && proc.isPlaying.load() && (ownDragHere || externalOwnDrag))
    {
        recordedAxes |= ownDragHere ? Motion::axesBird : Motion::axesFirstPerson;
        const double len = Motion::pathLengthBeats ((int) proc.apvts.getRawParameterValue ("pathLength")->load(), proc.beatsPerBarNow.load());
        const double beats = proc.currentBarBeats.load();   // the same position the playback uses
        const float t = (float) (beats / len - std::floor (beats / len));
        const float pn = proc.apvts.getRawParameterValue ("pan")->load() / 100.0f;
        const float dn = proc.apvts.getRawParameterValue ("distance")->load() / 100.0f;
        const float hn = proc.apvts.getRawParameterValue ("height")->load();
        // a new lap overwrites what was recorded at the same time before
        recorded.erase (std::remove_if (recorded.begin(), recorded.end(), [t] (const Motion::PathPoint& q)
                                        { return std::abs (q.t - t) < 0.004f; }), recorded.end());
        recorded.push_back ({ t, pn, dn, hn });
    }
    if (! isShowing())
        return;
    const auto hsh = stateHash();
    if (hsh != lastHash || recordingPath || drag != Drag::none || view != View::stage)
    {
        lastHash = hsh;
        repaint();
    }
}

std::int64_t StageView::stateHash() const
{
    // FNV-1a over everything that is drawn (positions, levels in 0.5 dB steps, flags)
    std::uint64_t hsh = 1469598103934665603ull;
    auto mix = [&hsh] (std::int64_t v) { hsh ^= (std::uint64_t) v; hsh *= 1099511628211ull; };
    for (auto& s : sources)
    {
        mix (s.slot); mix ((std::int64_t) s.owner);
        for (float v : { s.effPan, s.effDist, s.effHeight, s.direction, s.spread, s.size, s.hfShare })
            mix ((std::int64_t) std::lround (v * 2000.0f));
        mix ((std::int64_t) std::lround (juce::Decibels::gainToDecibels (s.level, -90.0f) * 2.0f));
        mix ((std::int64_t) std::lround (s.corr * 50.0f));
        for (auto* im : { &s.imgIn, &s.imgOut })
        {
            mix (im->valid ? 1 : 0);
            for (float v : { im->centre, im->lo, im->hi }) mix ((std::int64_t) std::lround (v * 4000.0f));   // 0.05 % steps
            for (float v : im->hist) mix ((std::int64_t) std::lround (v * 64.0f));
        }
        mix ((s.locked ? 1 : 0) | (s.mute ? 2 : 0) | (s.solo ? 4 : 0) | (s.mutedNow ? 8 : 0) | (s.mirror ? 16 : 0) | (s.motion << 5));
        mix (s.group); mix (s.icon); mix ((std::int64_t) s.colour.getARGB()); mix (s.name.hashCode64());
    }
    for (int sl : selected) mix (1000 + sl);
    mix (hover); mix (hoverListener ? 1 : 0); mix ((int) view);
    mix ((std::int64_t) std::lround (Shm::region().listenerX.load() * 1000.0f));
    mix ((std::int64_t) std::lround (Shm::region().listenerY.load() * 1000.0f));
    mix (SharedStage::get().snapToGrid.load() ? 1 : 0); mix (SharedStage::get().showOverlap.load() ? 1 : 0);
    mix (drawingPath ? 1 : 0);
    mix ((int) proc.apvts.getRawParameterValue ("pathOn")->load());
    mix ((int) proc.apvts.state.getChildWithName ("Path").getProperty ("rev", 0));
    for (int b = 0; b < Shm::numBuses; ++b) mix (Shm::busAlive (b) ? b + 1 : 0);
    return (std::int64_t) hsh;
}

void StageView::ensureFresh()
{
    if (SharedStage::get().generation() != collectedGeneration)
        collect();
}

void StageView::setRecordPath (bool on)
{
    if (recordingPath && ! on && ! recorded.empty())
    {
        std::sort (recorded.begin(), recorded.end(), [] (const Motion::PathPoint& a, const Motion::PathPoint& b) { return a.t < b.t; });
        proc.setPath (recorded, recordedAxes);
        proc.setParameterValue ("pathOn", 1.0f);
    }
    if (on && ! recordingPath)
    {
        recorded.clear();
        recordedAxes = Motion::axisPan;
    }
    recordingPath = on;
    recorded.clear();
}

void StageView::drawGroups (juce::Graphics&)
{
    // groups are shown by their common colour only (no outline, no label)
    groupLabels.clear();
}

float StageView::sizeScale (const Src& s) const
{
    // members of a collapsed group shrink to dots inside the group outline
    return s.group > 0 && s.group <= Shm::numGroups && Shm::region().group[s.group].collapsed.load() != 0 ? 0.45f : 1.0f;
}

bool StageView::hits (const Src& s, juce::Point<float> pt) const
{
    const auto b = bounds (s).expanded (2.0f);
    const auto c = b.getCentre();
    const float dx = (pt.x - c.x) / (b.getWidth() * 0.5f), dy = (pt.y - c.y) / (b.getHeight() * 0.5f);
    return dx * dx + dy * dy <= 1.0f;
}

const StageView::Src* StageView::sourceAt (juce::Point<float> pt) const
{
    for (auto it = sources.rbegin(); it != sources.rend(); ++it)   // topmost first
        if (hits (*it, pt))
            return &*it;
    // not on a circle: the stereo ovals (they can overlap other sources, so they come second)
    for (auto it = sources.rbegin(); it != sources.rend(); ++it)
        if (const auto body = imageBody (*it); ! body.isEmpty() && body.contains (pt))
            return &*it;
    return nullptr;
}

const StageView::Src* StageView::find (int slot) const
{
    for (auto& s : sources)
        if (s.slot == slot)
            return &s;
    return nullptr;
}

void StageView::setParam (SpatzelinoStageProcessor& p, const char* id, float value)
{
    if (p.verschiebeMorph (id, value)) return;   // morph A -> B is on: the drag moves its points
    bool inGesture = false;
    for (auto& g : openGestures)
        if (g.proc == &p && g.id == id) { inGesture = true; break; }
    if (inGesture)
    {
        if (auto* prm = p.apvts.getParameter (id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (value));
    }
    else
        p.setParameterValue (id, value);   // a single change with its own host gesture (automation "touch")
}

void StageView::moveTo (int slot, float panPct, float distPct)
{
    panPct = juce::jlimit (-100.0f, 100.0f, panPct);
    distPct = juce::jlimit (0.0f, 100.0f, distPct);
    if (auto* local = SharedStage::get().findBySlot (slot))
    {
        if (local->isLocked()) return;
        setParam (*local, "pan", panPct);
        setParam (*local, "distance", distPct);
        return;
    }
    auto& sl = Shm::region().slots[slot];
    if (sl.locked.load() != 0) return;
    sl.cmdPan.store (panPct);
    sl.cmdDistance.store (distPct);
    sl.cmdMask.fetch_or (3);
    sl.cmdSeq.fetch_add (1);
    auto& pd = pending[slot];
    if (const auto* s = find (slot); s != nullptr && pd.ms == 0) pd.height = s->height;
    pd.pan = panPct / 100.0f; pd.dist = distPct / 100.0f; pd.ms = juce::Time::getMillisecondCounter();
}

void StageView::movePan (int slot, float panPct)
{
    panPct = juce::jlimit (-100.0f, 100.0f, panPct);
    if (auto* local = SharedStage::get().findBySlot (slot))
    {
        if (local->isLocked()) return;
        setParam (*local, "pan", panPct);
        return;
    }
    auto& sl = Shm::region().slots[slot];
    if (sl.locked.load() != 0) return;
    sl.cmdPan.store (panPct);
    sl.cmdMask.fetch_or (1);
    sl.cmdSeq.fetch_add (1);
    if (const auto* s = find (slot))
    {
        auto& pd = pending[slot];
        if (pd.ms == 0) { pd.dist = s->dist; pd.height = s->height; }
        pd.pan = panPct / 100.0f; pd.ms = juce::Time::getMillisecondCounter();
    }
}

void StageView::moveDist (int slot, float distPct)
{
    distPct = juce::jlimit (0.0f, 100.0f, distPct);
    if (auto* local = SharedStage::get().findBySlot (slot))
    {
        if (local->isLocked()) return;
        setParam (*local, "distance", distPct);
        return;
    }
    auto& sl = Shm::region().slots[slot];
    if (sl.locked.load() != 0) return;
    sl.cmdDistance.store (distPct);
    sl.cmdMask.fetch_or (2);
    sl.cmdSeq.fetch_add (1);
    if (const auto* s = find (slot))
    {
        auto& pd = pending[slot];
        if (pd.ms == 0) { pd.pan = s->pan; pd.height = s->height; }
        pd.dist = distPct / 100.0f; pd.ms = juce::Time::getMillisecondCounter();
    }
}

void StageView::setDirection (int slot, float deg)
{
    while (deg > 180.0f) deg -= 360.0f;
    while (deg < -180.0f) deg += 360.0f;
    if (auto* local = SharedStage::get().findBySlot (slot))
    {
        if (local->isLocked()) return;   // the lock protects the direction too
        setParam (*local, "direction", deg);
        return;
    }
    auto& sl = Shm::region().slots[slot];
    if (sl.locked.load() != 0) return;
    sl.cmdDirection.store (deg);
    sl.cmdMask.fetch_or (4);
    sl.cmdSeq.fetch_add (1);
}

void StageView::setMuteSolo (int slot, int which, bool value)
{
    if (auto* local = SharedStage::get().findBySlot (slot))
    {
        local->setParameterValue (which == 0 ? "mute" : "solo", value ? 1.0f : 0.0f);
        return;
    }
    auto& sl = Shm::region().slots[slot];
    if (which == 0) sl.cmdMute.store (value ? 1 : 0); else sl.cmdSolo.store (value ? 1 : 0);
    sl.cmdMask.fetch_or (which == 0 ? 8 : 16);
    sl.cmdSeq.fetch_add (1);
}

void StageView::setHeight (int slot, float degrees)
{
    degrees = juce::jlimit (HeightModel::minDeg, HeightModel::maxDeg, degrees);
    if (auto* local = SharedStage::get().findBySlot (slot))
    {
        if (local->isLocked()) return;
        setParam (*local, "height", degrees);
        return;
    }
    auto& sl = Shm::region().slots[slot];
    if (sl.locked.load() != 0) return;
    sl.cmdHeight.store (degrees);
    sl.cmdMask.fetch_or (128);
    sl.cmdSeq.fetch_add (1);
    if (const auto* s = find (slot))
    {
        auto& pd = pending[slot];
        if (pd.ms == 0) { pd.pan = s->pan; pd.dist = s->dist; }
        pd.height = degrees; pd.ms = juce::Time::getMillisecondCounter();
    }
}

void StageView::setSend (int slot, int bus, float db)
{
    const auto& ids = Shm::sendParamIds;
    bus = juce::jlimit (0, Shm::numBuses - 1, bus);
    db = juce::jlimit (-60.0f, 6.0f, db);
    if (auto* local = SharedStage::get().findBySlot (slot))
    {
        setParam (*local, ids[bus], db);
        return;
    }
    auto& sl = Shm::region().slots[slot];
    sl.cmdSend[bus].store (db);
    sl.cmdSendMask.fetch_or (1 << bus);
    sl.cmdSeq.fetch_add (1);
}

float StageView::getSend (const Src& s, int bus) const
{
    const auto& ids = Shm::sendParamIds;
    if (s.local != nullptr)
        return s.local->apvts.getRawParameterValue (ids[bus])->load();
    return Shm::region().slots[s.slot].sendDb[bus].load();
}

juce::Rectangle<float> StageView::matrixCell (int row, int bus) const
{
    const auto panel = getLocalBounds().toFloat().reduced (14.0f);
    const float nameW = juce::jlimit (90.0f, 180.0f, panel.getWidth() * 0.22f);
    const float cellW = juce::jmax (18.0f, (panel.getWidth() - nameW - 70.0f) / (float) Shm::numBuses);
    return { panel.getX() + nameW + (float) bus * cellW, panel.getY() + 58.0f + (float) (row - matrixScroll) * 24.0f, juce::jmax (8.0f, cellW - 4.0f), 20.0f };
}

bool StageView::matrixHit (juce::Point<float> pt, int& row, int& bus) const
{
    const auto panel = getLocalBounds().toFloat().reduced (6.0f);
    for (int r = matrixScroll; r < (int) sources.size(); ++r)
    {
        if (matrixCell (r, 0).getBottom() > panel.getBottom() - 6.0f) break;   // rows that are not drawn
        for (int b = 0; b < Shm::numBuses; ++b)
            if (matrixCell (r, b).contains (pt)) { row = r; bus = b; return true; }
    }
    return false;
}

void StageView::drawMatrix (juce::Graphics& g)
{
    const auto panel = getLocalBounds().toFloat().reduced (6.0f);
    g.setColour (background.withAlpha (0.94f));
    g.fillRoundedRectangle (panel, 8.0f);
    g.setColour (stageLines);
    g.drawRoundedRectangle (panel, 8.0f, 1.0f);
    g.setColour (textColour);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText (T ("Hall-Matrix – alle Spuren × alle Busse"), panel.reduced (10.0f, 8.0f).removeFromTop (18.0f), juce::Justification::centredLeft);
    g.setFont (juce::FontOptions (11.0f));
    g.setColour (textColour.withAlpha (0.6f));
    g.drawText (T ("Ziehen = Pegel, Doppelklick = an/aus, Mausrad = blättern"), panel.reduced (10.0f, 8.0f).removeFromTop (18.0f), juce::Justification::centredRight);

    // header: bus names and types
    for (int b = 0; b < Shm::numBuses; ++b)
    {
        auto hc = matrixCell (matrixScroll, b).withY (panel.getY() + 30.0f).withHeight (22.0f);
        g.setColour (Shm::busAlive (b) ? textColour : textColour.withAlpha (0.35f));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawFittedText (Shm::busLabel (b), hc.toNearestInt(), juce::Justification::centred, 2, 0.6f);
    }
    g.setColour (textColour.withAlpha (0.6f));
    g.drawText ("Weg", matrixCell (matrixScroll, Shm::numBuses - 1).translated (matrixCell (0, 1).getX() - matrixCell (0, 0).getX(), 0.0f)
                    .withY (panel.getY() + 30.0f).withHeight (22.0f).withWidth (64.0f), juce::Justification::centred);

    for (int r = matrixScroll; r < (int) sources.size(); ++r)
    {
        const auto& s = sources[(size_t) r];
        const auto first = matrixCell (r, 0);
        if (first.getBottom() > panel.getBottom() - 6.0f) break;
        auto nameR = juce::Rectangle<float> (panel.getX() + 10.0f, first.getY(), first.getX() - panel.getX() - 16.0f, first.getHeight());
        g.setColour (s.colour);
        g.fillRoundedRectangle (nameR.removeFromLeft (5.0f), 2.0f);
        g.setColour (s.local == &proc ? juce::Colours::white : textColour.withAlpha (0.9f));
        g.setFont (juce::FontOptions (12.0f, s.local == &proc ? juce::Font::bold : juce::Font::plain));
        g.drawFittedText (s.name, nameR.reduced (6.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
        const bool cubase = s.local != nullptr ? s.local->apvts.getRawParameterValue ("reverbRouting")->load() > 0.5f
                                               : Shm::region().slots[s.slot].routing.load() != 0;
        for (int b = 0; b < Shm::numBuses; ++b)
        {
            const auto cell = matrixCell (r, b);
            const float db = getSend (s, b);
            const bool on = db > -60.0f;
            g.setColour (stageFloor.brighter (0.05f));
            g.fillRoundedRectangle (cell, 3.0f);
            if (on)
            {
                const float frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
                g.setColour (accent.withAlpha (cubase ? 0.25f : (Shm::busAlive (b) ? 0.6f : 0.3f)));
                g.fillRoundedRectangle (cell.withWidth (cell.getWidth() * frac), 3.0f);
            }
            g.setColour (on ? textColour : textColour.withAlpha (0.3f));
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (on ? juce::String (db, 1) : T ("–"), cell, juce::Justification::centred);
            if (matrixDrag.slot == s.slot && matrixDrag.bus == b)
            {
                g.setColour (juce::Colours::white);
                g.drawRoundedRectangle (cell, 3.0f, 1.2f);
            }
        }
        const auto wr = matrixCell (r, Shm::numBuses - 1).translated (matrixCell (0, 1).getX() - matrixCell (0, 0).getX(), 0.0f).withWidth (64.0f);
        g.setColour (cubase ? juce::Colour (0xffe0a040) : textColour.withAlpha (0.6f));
        g.setFont (juce::FontOptions (10.5f));
        g.drawText (cubase ? "Cubase" : "Spatzelino", wr, juce::Justification::centred);
    }
}

void StageView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (std::abs (w.deltaY) < 1.0e-4f)
        return;   // horizontal scrolling: nothing
    const float dir = (w.deltaY > 0.0f ? 1.0f : -1.0f) * (w.isReversed ? -1.0f : 1.0f);
    if (view == View::matrix)
    {
        matrixScroll = juce::jlimit (0, juce::jmax (0, (int) sources.size() - 1), matrixScroll - (int) dir);
        repaint();
        return;
    }
    if (view != View::stage) return;
    // third axis of this view: height (over a source or the selection)
    ensureFresh();
    const auto* hit = sourceAt (e.position);
    if (hit == nullptr && selected.empty()) return;
    stepAxis (Axis::height, dir * (e.mods.isShiftDown() ? 0.5f : 2.0f), hit != nullptr ? hit->slot : -1);
}

//==============================================================================
// shared interaction (bird's eye + first person)
std::vector<StageView::Mover> StageView::collectMovers (const std::set<int>& seeds, int reference) const
{
    std::set<int> moving (seeds.begin(), seeds.end());
    for (int sel : seeds)
        if (auto* ss = find (sel))
            if (ss->group > 0)
                for (auto& s : sources)
                    if (s.group == ss->group)
                        moving.insert (s.slot);
    const auto* ref = find (reference);
    std::vector<Mover> out;
    for (int sl : moving)
        if (auto* s = find (sl))
            if (! s->locked)
            {
                // values that were just sent to another process count, not the stale published ones
                float pan = s->pan, dist = s->dist, height = s->height;
                if (s->local == nullptr)
                    if (auto it = pending.find (sl); it != pending.end())
                    { pan = it->second.pan; dist = it->second.dist; height = it->second.height; }
                out.push_back ({ sl, s->owner, pan, dist, height, s->direction,
                                 ref != nullptr && s->group > 0 && s->group == ref->group && s->mirror != ref->mirror });
            }
    return out;
}

bool StageView::stillValid (const Mover& m) const
{
    return m.slot >= 0 && m.slot < Shm::maxSlots && Shm::region().slots[m.slot].ownerId.load() == m.owner;
}

float StageView::currentValue (const Src& s, Axis a) const
{
    if (s.local != nullptr)   // the parameter itself (up to date even between two collects)
    {
        const char* id = a == Axis::pan ? "pan" : a == Axis::distance ? "distance" : "height";
        const float v = s.local->apvts.getRawParameterValue (id)->load();
        return a == Axis::height ? v : v / 100.0f;
    }
    if (auto it = pending.find (s.slot); it != pending.end())
        return a == Axis::pan ? it->second.pan : a == Axis::distance ? it->second.dist : it->second.height;
    return a == Axis::pan ? s.pan : a == Axis::distance ? s.dist : s.height;
}

void StageView::stepAxis (Axis axis, float delta, int hitSlot)
{
    ensureFresh();
    std::set<int> seeds;
    if (hitSlot >= 0 && selected.count (hitSlot) == 0) seeds.insert (hitSlot);
    else seeds = selected;
    if (seeds.empty() && proc.isTrackMode() && find (proc.getSlotIndex()) != nullptr) seeds.insert (proc.getSlotIndex());
    if (seeds.empty()) return;
    // one undo step per burst of key presses / wheel clicks
    const auto now = juce::Time::getMillisecondCounter();
    if (lastStepMs == 0 || Shm::msSince (now, lastStepMs) > 600)
        SharedStage::get().commitUndoPoint();
    lastStepMs = now;
    for (auto& m : collectMovers (seeds, *seeds.begin()))
        if (auto* s = find (m.slot))
        {
            const float d = (m.mirrored && axis == Axis::pan) ? -delta : delta;
            const float v = currentValue (*s, axis);
            if (axis == Axis::pan)           movePan (m.slot, (v + d / 100.0f) * 100.0f);
            else if (axis == Axis::distance) moveDist (m.slot, (v + d / 100.0f) * 100.0f);
            else                             setHeight (m.slot, v + d);
        }
    repaint();
}

void StageView::beginGestures (const std::vector<Mover>& movers, std::initializer_list<const char*> ids)
{
    endGestures();
    SharedStage::get().beginGesture();
    sharedGestureOpen = true;
    for (auto& m : movers)
        if (auto* local = SharedStage::get().findBySlot (m.slot))
            for (auto* id : ids)
                if (auto* prm = local->apvts.getParameter (id))
                {
                    prm->beginChangeGesture();
                    openGestures.push_back ({ local, local->getInstanceId(), juce::String (id) });
                }
}

void StageView::endGestures()
{
    for (auto& g : openGestures)
        // the instance may have been removed meanwhile (and another created at the same address)
        if (SharedStage::get().isMember (g.proc) && g.proc->getInstanceId() == g.instance)
            if (auto* prm = g.proc->apvts.getParameter (g.id))
                prm->endChangeGesture();
    openGestures.clear();
    if (sharedGestureOpen)
        SharedStage::get().endGesture();
    sharedGestureOpen = false;
}

bool StageView::handleCommonKey (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const int code = key.getKeyCode();
    if (mods.isCommandDown() && code == 'Z') { if (mods.isShiftDown()) SharedStage::get().redo(); else SharedStage::get().undo(); return true; }
    if (mods.isCommandDown() && code == 'Y') { SharedStage::get().redo(); return true; }
    if (mods.isCommandDown() && code == 'A') { selectAll(); repaint(); return true; }
    if (key == juce::KeyPress::escapeKey)
    {
        selected.clear(); drawingPath = false; drawPoints.clear(); view = View::stage; repaint();
        return true;
    }
    if (! mods.isAnyModifierKeyDown() && (code == 'M' || code == 'S' || code == 'L'))
    {
        ensureFresh();
        std::set<int> targets = selected;
        if (targets.empty() && proc.isTrackMode() && find (proc.getSlotIndex()) != nullptr) targets.insert (proc.getSlotIndex());
        if (targets.empty()) return true;   // nothing selected (e.g. in a Hall-Return): nothing to do
        const auto* ref = find (*targets.begin());
        if (ref == nullptr) return true;
        SharedStage::get().commitUndoPoint();
        if (code == 'L')
        {
            const bool lock = ! ref->locked;
            selected = targets;
            setSelectionLocked (lock);
        }
        else
        {
            const int which = code == 'M' ? 0 : 1;
            const bool value = ! (which == 0 ? ref->mute : ref->solo);
            for (int t : targets) setMuteSolo (t, which, value);
        }
        repaint();
        return true;
    }
    return false;
}

void StageView::drawInfoBox (juce::Graphics& g, const Src& s, juce::Rectangle<float> a, float extraDirection) const
{
    // the same hover / drag info in both views
    auto num = [] (float v, int dec) { return juce::String (v, dec).replaceCharacter ('.', ','); };
    juce::StringArray lines;
    lines.add (s.name);
    lines.add ("Pan " + num (s.pan * 100.0f, 1) + T (" %   Entfernung ") + num (s.dist * 100.0f, 1) + " %");
    lines.add (T ("Höhe ") + (s.height > 0 ? "+" : "") + num (s.height, 1) + T ("°   Ausrichtung ")
               + num (extraDirection > -900.0f ? extraDirection : s.direction, 0) + T ("°"));
    if (s.group > 0) lines.add ("Gruppe " + juce::String (s.group) + (s.mirror ? T (" (gespiegelt)") : juce::String()));
    if (std::abs (s.height) >= 3.0f && s.hfShare < 0.08f) lines.add (T ("~ wenig Höhen im Klang: Höhe kaum hörbar"));
    if (s.locked) lines.add (T ("gesperrt (L)"));
    {
        auto pn = [&num] (float p)
        {
            const float v = std::abs (p) * 100.0f;
            return v < 0.05f ? T ("Mitte") : (p < 0.0f ? "L " : "R ") + num (v, 1) + " %";
        };
        for (auto [im, name] : { std::pair { &s.imgOut, "Gemessen" }, std::pair { &s.imgIn, "Aufnahme" } })
            if (im->valid)
                lines.add (T (name) + ": " + pn (im->centre) + T ("  Breite ") + pn (im->lo) + T (" … ") + pn (im->hi)
                           + (im->anti > 0.15f ? T ("  gegenphasig ") + num (im->anti * 100.0f, 0) + " %" : juce::String()));
    }
    {
        juce::StringArray m;
        if (s.motion & Shm::motionAutomation) m.add ("Cubase-Automation");
        if (s.motion & Shm::motionLfo)        m.add ("LFO");
        if (s.motion & Shm::motionPath)       m.add ("Pfad");
        if (s.motion & Shm::motionFollow)     m.add (T ("Hüllkurve"));
        if (s.motion & Shm::motionMorph)      m.add ("Morph A-B");
        if (s.motion & Shm::motionThrow)      m.add ("Hall-Throw");
        if (! m.isEmpty()) lines.add (T ("bewegt durch: ") + m.joinIntoString (", "));
    }
    if (s.local == nullptr) lines.add (T ("in einem anderen Programm"));
    const float w = 330.0f, h = 16.0f * (float) lines.size() + 10.0f;
    auto box = juce::Rectangle<float> (w, h).withPosition (a.getRight() - w - 8.0f, a.getY() + 8.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (box, 6.0f);
    g.setColour (s.colour.withAlpha (0.8f));
    g.drawRoundedRectangle (box, 6.0f, 1.0f);
    for (int i = 0; i < lines.size(); ++i)
    {
        g.setColour (i == 0 ? juce::Colours::white : textColour.withAlpha (0.85f));
        g.setFont (juce::FontOptions (12.0f, i == 0 ? juce::Font::bold : juce::Font::plain));
        g.drawFittedText (lines[i], box.reduced (8.0f, 5.0f).withHeight (16.0f).translated (0.0f, 16.0f * (float) i).toNearestInt(),
                          juce::Justification::centredLeft, 1, 0.75f);
    }
}

//==============================================================================
// floor plan of the real room, to scale (metres), with the 180 degree stage
juce::Rectangle<float> StageView::stageArea() const
{
    return getLocalBounds().toFloat().reduced (10.0f).withTrimmedTop (34.0f).withTrimmedBottom (34.0f).withTrimmedLeft (26.0f).withTrimmedRight (26.0f);
}

StageView::Plan StageView::plan() const
{
    Plan p;
    p.room = displayedRoom (proc);
    const auto& h = Shm::region();
    p.lx = juce::jlimit (0.5f, p.room.w - 0.5f, p.room.w * 0.5f + h.listenerX.load() * p.room.w * 0.35f);
    p.ly = juce::jlimit (0.5f, p.room.d - 1.0f, RoomModel::listenerFromBackWall + h.listenerY.load() * p.room.d * 0.4f);
    p.maxD = RoomModel::maxSourceDistance (p.room);
    const auto a = stageArea();
    p.scale = juce::jmax (1.0f, juce::jmin (a.getWidth() / p.room.w, a.getHeight() / p.room.d));   // px per metre, the same in x and y
    const float wPx = p.room.w * p.scale, dPx = p.room.d * p.scale;
    p.origin = { a.getCentreX() - wPx * 0.5f, a.getCentreY() + dPx * 0.5f };   // screen point of the left / rear corner
    return p;
}

juce::Point<float> StageView::roomToScreen (const Plan& p, float xm, float ym) const
{
    return { p.origin.x + xm * p.scale, p.origin.y - ym * p.scale };
}

juce::Point<float> StageView::toScreen (float panN, float distN) const
{
    // the same polar geometry as the sound: pan = azimuth +/-90 deg, distance = metres from the listener
    const auto p = plan();
    const auto& h = Shm::region();
    const float az = juce::jlimit (-1.0f, 1.0f, panN - h.listenerX.load()) * juce::MathConstants<float>::halfPi;
    const float m = RoomModel::metresAt (p.room, juce::jlimit (0.0f, 1.0f, distN - h.listenerY.load()));
    // inside the walls by shortening along the ray: the ANGLE stays exact (pan = azimuth)
    const float sx = std::sin (az), cy = std::cos (az);
    float mm = m;
    if (sx > 1.0e-6f)  mm = juce::jmin (mm, (p.room.w - 0.3f - p.lx) / sx);
    if (sx < -1.0e-6f) mm = juce::jmin (mm, (0.3f - p.lx) / sx);
    if (cy > 1.0e-6f)  mm = juce::jmin (mm, (p.room.d - 0.3f - p.ly) / cy);
    mm = juce::jmax (0.0f, mm);
    return roomToScreen (p, p.lx + mm * sx, p.ly + mm * cy);
}

juce::Point<float> StageView::rayPoint (float panN, float distN, float outwardPx) const
{
    const auto lp = listenerPosition();
    const auto pt = toScreen (panN, distN);
    const auto d = pt - lp;
    const float len = d.getDistanceFromOrigin();
    if (len < 1.0e-3f) return pt;
    return pt + d * (outwardPx / len);
}

juce::Path StageView::imageBody (const Src& s, juce::Path* centreLine) const
{
    juce::Path body;
    const auto& im = s.imgOut;
    if (! im.valid || ! SharedStage::get().showImages.load()) return body;
    const float r = bounds (s).getHeight() * 0.5f / (1.0f + 0.6f * s.size);   // the circle radius
    const float lx = Shm::region().listenerX.load();
    auto at = [&] (float panRel) { return toScreen (juce::jlimit (-1.0f, 1.0f, panRel + lx), s.effDist); };
    const float lo = juce::jlimit (-1.0f, 1.0f, im.lo + lx) - lx, hi = juce::jlimit (-1.0f, 1.0f, im.hi + lx) - lx;
    // the rounded ends lie INSIDE the edges: the centre line ends one radius (measured on the
    // screen, also where a wall bends the circle) before each edge
    auto inset = [&] (float from, float towards)
    {
        const auto p0 = at (from);
        float x0 = from, x1 = towards;
        if (p0.getDistanceFrom (at (towards)) < r) return towards;
        for (int it = 0; it < 30; ++it)   // bisection: |at (x) - at (edge)| = r
        {
            const float m = 0.5f * (x0 + x1);
            (p0.getDistanceFrom (at (m)) < r ? x0 : x1) = m;
        }
        return 0.5f * (x0 + x1);
    };
    const float mid = 0.5f * (lo + hi);
    const float a = inset (lo, mid), b = inset (hi, mid);
    if (b <= a) return body;   // narrower than the circle: the circle alone is the source
    juce::Path line;
    const int steps = juce::jmax (2, (int) std::ceil ((b - a) * 80.0f));
    for (int i = 0; i <= steps; ++i)
    {
        const auto q = at (a + (b - a) * (float) i / (float) steps);
        i == 0 ? line.startNewSubPath (q) : line.lineTo (q);
    }
    juce::PathStrokeType (2.0f * r, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (body, line);
    if (centreLine != nullptr) *centreLine = line;
    return body;
}

void StageView::drawImageBand (juce::Graphics& g, const Src& s, const Src::Img& im, bool input) const
{
    // the MEASURED image on the same circle as the source: angle = pan (exactly as the sound),
    // energy distribution shaded, edges (5 % / 95 % of the energy) and the centre marked
    if (! im.valid) return;
    const float lx = Shm::region().listenerX.load();
    const float off = input ? -12.0f : 0.0f;   // the recording (input) slightly in front
    auto at = [&] (float panRel) { return rayPoint (juce::jlimit (-1.0f, 1.0f, panRel + lx), s.effDist, off); };
    const auto col = input ? textColour : s.colour;
    if (! input)
        for (int k = 0; k < Shm::imageBins; ++k)
        {
            const float v = im.hist[(size_t) k];
            if (v <= 0.002f) continue;
            const float p0 = -1.0f + 2.0f * (float) k / (float) Shm::imageBins, p1 = -1.0f + 2.0f * (float) (k + 1) / (float) Shm::imageBins;
            juce::Path seg;
            const int steps = 4;
            for (int i = 0; i <= steps; ++i) { const auto q = at (p0 + (p1 - p0) * (float) i / (float) steps); i == 0 ? seg.startNewSubPath (q) : seg.lineTo (q); }
            g.setColour (col.withAlpha (0.10f + 0.55f * v));
            g.strokePath (seg, juce::PathStrokeType (9.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
        }
    // edges: the arc between the 5 % and 95 % points
    juce::Path arc;
    const int steps = juce::jmax (2, (int) std::ceil ((im.hi - im.lo) * 60.0f));
    for (int i = 0; i <= steps; ++i) { const auto q = at (im.lo + (im.hi - im.lo) * (float) i / (float) steps); i == 0 ? arc.startNewSubPath (q) : arc.lineTo (q); }
    if (input)
    {
        juce::Path dashed;
        const float dash[] = { 4.0f, 3.0f };
        juce::PathStrokeType (1.4f).createDashedStroke (dashed, arc, dash, 2);
        g.setColour (col.withAlpha (0.7f));
        g.fillPath (dashed);
    }
    else
    {
        g.setColour (col.withAlpha (0.9f));
        g.strokePath (arc, juce::PathStrokeType (1.6f));
    }
    for (float e : { im.lo, im.hi })   // edge ticks across the band
    {
        const auto a = rayPoint (juce::jlimit (-1.0f, 1.0f, e + lx), s.effDist, off - 6.0f), b = rayPoint (juce::jlimit (-1.0f, 1.0f, e + lx), s.effDist, off + 6.0f);
        g.drawLine ({ a, b }, 1.4f);
    }
    // centre (position of the energy) as a small diamond
    const auto c = at (im.centre);
    juce::Path dia;
    dia.addQuadrilateral (c.x, c.y - 5.0f, c.x + 5.0f, c.y, c.x, c.y + 5.0f, c.x - 5.0f, c.y);
    g.setColour (input ? background : col.brighter (0.5f));
    g.fillPath (dia);
    g.setColour (col);
    g.strokePath (dia, juce::PathStrokeType (1.2f));
}

void StageView::toParams (juce::Point<float> pt, float& panN, float& distN) const
{
    const auto p = plan();
    const auto& h = Shm::region();
    const float dx = (pt.x - p.origin.x) / p.scale - p.lx, dy = (p.origin.y - pt.y) / p.scale - p.ly;
    float az = std::atan2 (dx, juce::jmax (0.0f, dy));   // behind the listener: hard left / right
    if (dy <= 0.0f) az = dx < 0.0f ? -juce::MathConstants<float>::halfPi : juce::MathConstants<float>::halfPi;
    const float m = std::sqrt (dx * dx + juce::jmax (0.0f, dy) * juce::jmax (0.0f, dy));
    panN = juce::jlimit (-1.0f, 1.0f, az / juce::MathConstants<float>::halfPi + h.listenerX.load());
    distN = juce::jlimit (0.0f, 1.0f, (float) RoomModel::distance01At (p.room, m) + h.listenerY.load());
}

juce::Point<float> StageView::listenerPosition() const
{
    const auto p = plan();
    return roomToScreen (p, p.lx, p.ly);
}

juce::Rectangle<float> StageView::bounds (const Src& s) const
{
    const auto p = plan();
    const float r = juce::jlimit (16.0f, sourceRadius, 0.55f * p.scale + 12.0f) * sizeScale (s);   // big rooms: smaller circles
    // the circle is the handle (position); the WIDTH is drawn exactly as the measured image band
    const float depth = 1.0f + 0.6f * s.size;                       // big sources (choir) are also deeper
    return juce::Rectangle<float> (r * 2.0f, r * 2.0f * depth).withCentre (toScreen (s.effPan, s.effDist));
}

void StageView::drawFloor (juce::Graphics& g, juce::Rectangle<float>)
{
    const auto p = plan();
    const auto full = getLocalBounds().toFloat().reduced (2.0f);
    // card background
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff15161c), full.getCentreX(), full.getY(), juce::Colour (0xff0e0f13), full.getCentreX(), full.getBottom(), false));
    g.fillRoundedRectangle (full, 10.0f);

    const auto tl = roomToScreen (p, 0.0f, p.room.d), br = roomToScreen (p, p.room.w, 0.0f);
    const juce::Rectangle<float> roomR (tl, br);
    // floor by material, scaled with the room (plank / tile size in metres)
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (roomR.toNearestInt());
        const int mat = p.room.material;
        juce::Colour base = mat == RoomModel::stone || mat == RoomModel::church ? juce::Colour (0xff34363b)
                          : mat == RoomModel::curtain ? juce::Colour (0xff2b2326)
                          : mat == RoomModel::glass ? juce::Colour (0xff23292e)
                          : juce::Colour (0xff3a2b1f);   // wooden stage floor (as in the first-person view)
        g.setColour (base); g.fillRect (roomR);
        const bool planks = ! (mat == RoomModel::stone || mat == RoomModel::church || mat == RoomModel::curtain || mat == RoomModel::glass);
        const float cell = (planks ? 0.25f : 1.0f) * p.scale;   // 25 cm planks, 1 m tiles
        g.setColour (base.brighter (0.08f).withAlpha (0.6f));
        if (cell > 3.0f)
        {
            if (planks) for (float y = roomR.getBottom(); y > roomR.getY(); y -= cell) g.drawHorizontalLine ((int) y, roomR.getX(), roomR.getRight());
            else
            {
                for (float x = roomR.getX(); x < roomR.getRight(); x += cell) g.drawVerticalLine ((int) x, roomR.getY(), roomR.getBottom());
                for (float y = roomR.getBottom(); y > roomR.getY(); y -= cell) g.drawHorizontalLine ((int) y, roomR.getX(), roomR.getRight());
            }
        }
        // soft light from the stage, vignette towards the walls
        {
            // the truss lights: a warm pool on the stage, falling off with the distance
            const auto pool = roomToScreen (p, p.lx, p.ly + p.maxD * 0.45f);
            juce::ColourGradient lg (juce::Colour (0xffffdfb0).withAlpha (0.20f), pool, juce::Colours::black.withAlpha (0.30f), pool.translated (p.maxD * p.scale * 1.25f, 0.0f), true);
            lg.addColour (0.55, juce::Colour (0xffffdfb0).withAlpha (0.04f));
            g.setGradientFill (lg);
            g.fillRect (roomR);
            // the walls keep the light away from the floor next to them (soft dark edge, 0.8 m)
            const float w = juce::jmax (6.0f, 0.8f * p.scale);
            const auto dark = juce::Colours::black.withAlpha (0.42f), none = juce::Colours::transparentBlack;
            g.setGradientFill (juce::ColourGradient (dark, roomR.getX(), 0.0f, none, roomR.getX() + w, 0.0f, false));           g.fillRect (roomR.withWidth (w));
            g.setGradientFill (juce::ColourGradient (dark, roomR.getRight(), 0.0f, none, roomR.getRight() - w, 0.0f, false));   g.fillRect (roomR.withLeft (roomR.getRight() - w));
            g.setGradientFill (juce::ColourGradient (dark, 0.0f, roomR.getY(), none, 0.0f, roomR.getY() + w, false));           g.fillRect (roomR.withHeight (w));
            g.setGradientFill (juce::ColourGradient (dark, 0.0f, roomR.getBottom(), none, 0.0f, roomR.getBottom() - w, false)); g.fillRect (roomR.withTop (roomR.getBottom() - w));
        }
        // the 180 degree stage: half disc around the listener (radius = farthest distance), distance rings
        const auto L = roomToScreen (p, p.lx, p.ly);
        juce::Path fan;
        const float R = p.maxD * p.scale;
        fan.addPieSegment (juce::Rectangle<float> (2.0f * R, 2.0f * R).withCentre (L), -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, 1.0f * p.scale / R);
        g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.13f), L, accent.withAlpha (0.03f), L.translated (0.0f, -R), true));
        g.fillPath (fan);
        g.setColour (accent.withAlpha (0.35f));
        g.strokePath (fan, juce::PathStrokeType (1.0f));
        // rings every 1 / 2 / 5 m (depending on the scale), labelled in metres
        const float step = p.scale > 40.0f ? 1.0f : p.scale > 18.0f ? 2.0f : 5.0f;
        g.setFont (juce::FontOptions (10.0f));
        for (float m = step; m < p.maxD + 0.01f; m += step)
        {
            juce::Path ring;
            ring.addCentredArc (L.x, L.y, m * p.scale, m * p.scale, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
            g.setColour (textColour.withAlpha (0.10f));
            juce::Path dashed;
            const float dash[] = { 3.0f, 4.0f };
            juce::PathStrokeType (0.8f).createDashedStroke (dashed, ring, dash, 2);
            g.fillPath (dashed);
            g.setColour (textColour.withAlpha (0.38f));
            g.drawText (num (m, 0) + " m", juce::Rectangle<float> (34.0f, 12.0f).withCentre (L.translated (0.0f, -m * p.scale - 7.0f)), juce::Justification::centred);
        }
        // direction rays (pan) at 0, +/-45, +/-90 degrees
        for (int deg : { -90, -45, 0, 45, 90 })
        {
            const float a = juce::degreesToRadians ((float) deg);
            const auto end = L + juce::Point<float> (std::sin (a), -std::cos (a)) * R;
            g.setColour (textColour.withAlpha (deg == 0 ? 0.16f : 0.09f));
            g.drawLine ({ L, end }, 0.8f);
        }
    }
    // walls with thickness, inner shadow
    g.setColour (juce::Colour (0xff6b6f7d));
    g.drawRect (roomR.expanded (3.0f), 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawRect (roomR, 2.0f);

    // dimensions: width on top, depth on the right, height + room name as a badge
    g.setColour (textColour.withAlpha (0.65f));
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    auto dimLine = [&g] (juce::Point<float> a, juce::Point<float> b)
    {
        g.drawLine ({ a, b }, 1.0f);
        const auto dir = (b - a) / juce::jmax (1.0f, a.getDistanceFrom (b));
        const juce::Point<float> nrm (-dir.y, dir.x);
        g.drawLine ({ a - nrm * 4.0f, a + nrm * 4.0f }, 1.0f);
        g.drawLine ({ b - nrm * 4.0f, b + nrm * 4.0f }, 1.0f);
    };
    const float topY = roomR.getY() - 14.0f;
    dimLine ({ roomR.getX(), topY }, { roomR.getRight(), topY });
    g.drawText (num (p.room.w, 1) + " m", juce::Rectangle<float> (70.0f, 13.0f).withCentre ({ roomR.getCentreX(), topY - 8.0f }), juce::Justification::centred);
    const float rx = roomR.getRight() + 14.0f;
    dimLine ({ rx, roomR.getY() }, { rx, roomR.getBottom() });
    {
        juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, rx + 9.0f, roomR.getCentreY()));
        g.drawText (num (p.room.d, 1) + " m", juce::Rectangle<float> (70.0f, 13.0f).withCentre ({ rx + 9.0f, roomR.getCentreY() }), juce::Justification::centred);
    }
    // badge: room type, height, reverb time
    {
        const auto rt = RoomModel::reverbTime (p.room);
        const juce::String txt = roomLabel (proc) + T ("  ·  Höhe ") + num (p.room.h, 1) + T (" m  ·  RT60 ") + num (rt.mid, 1) + " s";
        g.setFont (juce::FontOptions (11.0f));
        const float w = juce::jmin (full.getWidth() - 20.0f, juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), txt) + 20.0f);
        auto badge = juce::Rectangle<float> (w, 20.0f).withPosition (full.getX() + 8.0f, full.getY() + 6.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (badge, 10.0f);
        g.setColour (textColour.withAlpha (0.8f));
        g.drawFittedText (txt, badge.reduced (10.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
    }
}

void StageView::drawSource (juce::Graphics& g, const Src& s, bool isOwn)
{
    const auto shape = bounds (s);
    const bool isSelected = selected.count (s.slot) > 0;
    const float db = juce::Decibels::gainToDecibels (s.level, -60.0f);
    const float level = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    const float dim = s.mutedNow ? 0.35f : 1.0f;

    // measured stereo image: recording (input, dashed) and result (output, shaded band)
    if (SharedStage::get().showImages.load())
    {
        // the recording (before the plugin) only for the selected / own track: less clutter
        if (isSelected || isOwn) drawImageBand (g, s, s.imgIn, true);
        // stereo body: as long as the signal is wide right now (measured, 100 ms)
        juce::Path line;
        const auto body = imageBody (s, &line);
        if (! body.isEmpty())
        {
            const float db0 = juce::Decibels::gainToDecibels (s.level, -60.0f);
            const float lev = juce::jlimit (0.0f, 1.0f, (db0 + 60.0f) / 60.0f);
            const float dimB = s.mutedNow ? 0.35f : 1.0f;
            g.setColour (s.colour.withAlpha ((0.14f + 0.22f * lev) * dimB));
            g.fillPath (body);
            {
                // inside: where the energy is (brighter = more)
                juce::Graphics::ScopedSaveState save (g);
                g.reduceClipRegion (body);
                const float lx = Shm::region().listenerX.load();
                const float thick = bounds (s).getHeight();
                for (int k = 0; k < Shm::imageBins; ++k)
                {
                    const float v = s.imgOut.hist[(size_t) k];
                    if (v <= 0.002f) continue;
                    const float p0 = -1.0f + 2.0f * (float) k / (float) Shm::imageBins, p1 = p0 + 2.0f / (float) Shm::imageBins;
                    juce::Path seg;
                    for (int i = 0; i <= 3; ++i)
                    {
                        const auto q = toScreen (juce::jlimit (-1.0f, 1.0f, p0 + (p1 - p0) * (float) i / 3.0f + lx), s.effDist);
                        i == 0 ? seg.startNewSubPath (q) : seg.lineTo (q);
                    }
                    g.setColour (s.colour.withAlpha (0.45f * v * dimB));
                    g.strokePath (seg, juce::PathStrokeType (thick, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
                }
            }
            g.setColour ((isSelected ? accent.brighter (0.4f) : s.colour).withAlpha (0.9f * dimB));
            g.strokePath (body, juce::PathStrokeType (isSelected ? 2.2f : 1.5f));
        }
        // position of the energy (the measured centre)
        if (s.imgOut.valid)
        {
            const auto c = toScreen (juce::jlimit (-1.0f, 1.0f, s.imgOut.centre + Shm::region().listenerX.load()), s.effDist);
            juce::Path dia;
            dia.addQuadrilateral (c.x, c.y - 4.0f, c.x + 4.0f, c.y, c.x, c.y + 4.0f, c.x - 4.0f, c.y);
            g.setColour (s.colour.brighter (0.6f));
            g.fillPath (dia);
        }
    }
    // ghost at the parameter position when a path / LFO moves the source away from it
    const auto basePt = toScreen (s.pan, s.dist);
    if (basePt.getDistanceFrom (shape.getCentre()) > 3.0f)
    {
        g.setColour (s.colour.withAlpha (0.35f));
        g.drawEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre (basePt), 1.2f);
        g.drawLine ({ basePt, shape.getCentre() }, 0.6f);
    }

    {
        // shadow on the floor: the light stands a little to the upper left, so the shadow moves
        // away and gets softer with the real height of the body above the floor (to scale)
        const auto pl = plan();
        const auto cc = shape.getCentre();
        const float horiz = cc.getDistanceFrom (listenerPosition()) / juce::jmax (1.0f, pl.scale);
        const float z = juce::jlimit (0.3f, juce::jmax (0.3f, pl.room.h - 0.3f), 1.2f + horiz * std::tan (juce::degreesToRadians (s.effHeight)));
        const float off = z * 0.22f * pl.scale;
        for (int layer = 0; layer < 3; ++layer)
        {
            const float grow = (layer == 0 ? 1.0f + 0.10f * z : layer == 1 ? 1.0f : 0.8f);
            g.setColour (juce::Colours::black.withAlpha ((layer == 0 ? 0.16f : 0.2f) * dim / (1.0f + 0.25f * z)));
            g.fillEllipse (shape.withSizeKeepingCentre (shape.getWidth() * grow, shape.getHeight() * grow).translated (off, off));
        }
        // level: the body glows
        const float gr = shape.getWidth() * (0.62f + 0.16f * level);
        g.setGradientFill (juce::ColourGradient (s.colour.withAlpha ((0.08f + 0.4f * level) * dim), cc, s.colour.withAlpha (0.0f), cc.translated (gr, 0.0f), true));
        g.fillEllipse (juce::Rectangle<float> (2.0f * gr, 2.0f * gr * shape.getHeight() / shape.getWidth()).withCentre (cc));
        // the body seen from above, lit from the upper left
        const auto core = s.colour.interpolatedWith (juce::Colours::black, 0.38f);
        const float a = (isOwn ? 0.96f : 0.9f) * dim;
        juce::ColourGradient cg (core.brighter (0.9f).withAlpha (a), cc.x - shape.getWidth() * 0.16f, cc.y - shape.getHeight() * 0.2f,
                                 core.darker (1.2f).withAlpha (a), cc.x + shape.getWidth() * 0.55f, cc.y + shape.getHeight() * 0.62f, true);
        cg.addColour (0.45, core.withAlpha (a));
        g.setGradientFill (cg);
        g.fillEllipse (shape);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.28f * dim), cc.x - shape.getWidth() * 0.16f, cc.y - shape.getHeight() * 0.24f,
                                                 juce::Colours::white.withAlpha (0.0f), cc.x - shape.getWidth() * 0.16f + shape.getWidth() * 0.22f, cc.y - shape.getHeight() * 0.24f, true));
        g.fillEllipse (juce::Rectangle<float> (shape.getWidth() * 0.44f, shape.getHeight() * 0.3f).withCentre ({ cc.x - shape.getWidth() * 0.16f, cc.y - shape.getHeight() * 0.24f }));
    }
    const bool monoProblem = s.corr < -0.05f && level > 0.1f;
    juce::Colour border = monoProblem ? warnColour : (isSelected ? accent.brighter (0.4f) : (isOwn ? juce::Colours::white : s.colour));
    g.setColour (border.withMultipliedAlpha (dim));
    g.drawEllipse (shape, isSelected || monoProblem ? 3.0f : (isOwn ? 2.5f : 1.8f));
    if (isSelected)
    {
        g.setColour (accent.withAlpha (0.35f));
        g.drawEllipse (shape.expanded (4.0f), 1.5f);
    }

    const float dir = juce::degreesToRadians (s.direction);
    const auto c = shape.getCentre();
    if (std::abs (dir) > 0.03f)
    {
        const float rx = shape.getWidth() * 0.5f, ry = shape.getHeight() * 0.5f;
        const juce::Point<float> edge { c.x + std::sin (dir) * rx, c.y + std::cos (dir) * ry };
        const juce::Point<float> tip  { c.x + std::sin (dir) * (rx + 9.0f), c.y + std::cos (dir) * (ry + 9.0f) };
        const juce::Point<float> side { std::cos (dir) * 5.0f, -std::sin (dir) * 5.0f };
        juce::Path tri;
        tri.addTriangle (edge + side, edge - side, tip);
        g.setColour (border.withAlpha (0.95f * dim));
        g.fillPath (tri);
    }

    // height (elevation): "drone" display - shadow on the floor and a small stalk + angle badge
    if (std::abs (s.effHeight) >= 0.5f)
    {
        const auto tag = juce::Rectangle<float> (40.0f, 14.0f).withCentre ({ shape.getRight() - 4.0f, shape.getBottom() - 2.0f });
        g.setColour ((s.effHeight > 0 ? juce::Colour (0xff7fc8ff) : juce::Colour (0xffd89a5a)).withAlpha (0.9f * dim));
        g.fillRoundedRectangle (tag, 4.0f);
        g.setColour (juce::Colours::black);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText ((s.effHeight > 0 ? T ("▲ ") : T ("▼ ")) + juce::String (juce::roundToInt (std::abs (s.effHeight))) + T ("°"), tag, juce::Justification::centred);
    }

    const float iconSize = juce::jmin (18.0f, shape.getHeight() * 0.42f);
    drawIcon (g, s.icon, juce::Rectangle<float> (iconSize, iconSize).withCentre ({ c.x, shape.getY() + shape.getHeight() * 0.32f }),
              textColour.withAlpha ((isOwn ? 0.95f : 0.75f) * dim));
    g.setColour (textColour.withAlpha ((isOwn ? 1.0f : 0.85f) * dim));
    g.setFont (juce::FontOptions (12.0f, isOwn ? juce::Font::bold : juce::Font::plain));
    g.drawFittedText (s.name, shape.withTrimmedTop (shape.getHeight() * 0.5f).reduced (6.0f, 0.0f).toNearestInt(), juce::Justification::centredTop, 1, 0.7f);

    if (s.locked)
        drawLock (g, { shape.getRight() - 6.0f, shape.getY() + 6.0f }, textColour);
    auto badge = [&] (const char* txt, juce::Colour col, float xOff)
    {
        auto r = juce::Rectangle<float> (15.0f, 13.0f).withCentre ({ shape.getX() + xOff, shape.getBottom() - 4.0f });
        g.setColour (col); g.fillRoundedRectangle (r, 3.0f);
        g.setColour (juce::Colours::black); g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (txt, r, juce::Justification::centred);
    };
    if (s.mute) badge ("M", juce::Colour (0xffe0a040), 8.0f);
    if (s.solo) badge ("S", juce::Colour (0xffe8d84a), s.mute ? 25.0f : 8.0f);
    // what moves this source (automation, LFO, path, follower, morph, throw): small tags on the right
    {
        struct Tag { int bit; const char* txt; juce::uint32 col; };
        static const Tag tags[] = { { Shm::motionAutomation, "A", 0xffe0a040 }, { Shm::motionLfo, "L", 0xff6fd6c8 },
                                    { Shm::motionPath, "P", 0xff6fd6c8 }, { Shm::motionFollow, "F", 0xffb48cdc },
                                    { Shm::motionMorph, "AB", 0xffb48cdc }, { Shm::motionThrow, "T", 0xffe0565b } };
        float x = shape.getRight() - 8.0f;
        for (auto& t : tags)
            if ((s.motion & t.bit) != 0)
            {
                const float w = t.bit == Shm::motionMorph ? 20.0f : 15.0f;
                auto r = juce::Rectangle<float> (w, 13.0f).withCentre ({ x - w * 0.5f + 7.5f, shape.getBottom() - 4.0f });
                g.setColour (juce::Colour (t.col)); g.fillRoundedRectangle (r, 3.0f);
                g.setColour (juce::Colours::black); g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
                g.drawText (t.txt, r, juce::Justification::centred);
                x -= w + 2.0f;
            }
    }
    if (monoProblem)
    {
        g.setColour (warnColour);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText ("!", juce::Rectangle<float> (14.0f, 14.0f).withCentre ({ shape.getX() + 6.0f, shape.getY() + 6.0f }), juce::Justification::centred);
    }
}

std::vector<StageView::Overlap> StageView::computeOverlaps() const
{
    // two sources with a similar spectrum at almost the same place mask each other
    std::vector<Overlap> result;
    auto& h = Shm::region();
    for (size_t a = 0; a < sources.size(); ++a)
        for (size_t b = a + 1; b < sources.size(); ++b)
        {
            const auto& A = sources[a];
            const auto& B = sources[b];
            if (A.mutedNow || B.mutedNow || A.level < 0.003f || B.level < 0.003f)
                continue;
            // height separates a little (the height illusion is weak): 45 deg apart counts like 10 % distance
            const float dx = (A.effPan - B.effPan) * 0.5f, dy = A.effDist - B.effDist, dz = (A.effHeight - B.effHeight) / 45.0f * 0.1f;
            const float proximity = 1.0f - std::sqrt (dx * dx + dy * dy + dz * dz) / 0.2f;
            if (proximity <= 0.0f)
                continue;
            double dot = 0, na = 0, nb = 0;
            for (int k = 0; k < Shm::numSpecBands; ++k)
            {
                const double x = std::sqrt (juce::jmax (0.0f, h.slots[A.slot].spectrum[k].load()));
                const double y = std::sqrt (juce::jmax (0.0f, h.slots[B.slot].spectrum[k].load()));
                dot += x * y; na += x * x; nb += y * y;
            }
            const float similarity = (na > 0 && nb > 0) ? (float) (dot / std::sqrt (na * nb)) : 0.0f;
            const float score = similarity * proximity;
            if (score >= 0.55f)
                result.push_back ({ A.slot, B.slot, score });
        }
    return result;
}

void StageView::drawOverlaps (juce::Graphics& g)
{
    for (const auto& o : computeOverlaps())
    {
        const auto* A = find (o.slotA);
        const auto* B = find (o.slotB);
        if (A == nullptr || B == nullptr)
            continue;
        const auto pa = toScreen (A->effPan, A->effDist), pb = toScreen (B->effPan, B->effDist);
        juce::Path line;
        line.startNewSubPath (pa);
        line.lineTo (pb);
        const float dashes[] = { 5.0f, 4.0f };
        juce::Path dashed;
        juce::PathStrokeType (2.0f).createDashedStroke (dashed, line, dashes, 2);
        g.setColour (juce::Colour (0xffffa040).withAlpha (juce::jlimit (0.4f, 1.0f, o.score)));
        g.fillPath (dashed);
        const auto mid = (pa + pb) * 0.5f;
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (T ("Überdeckung"), juce::Rectangle<float> (90.0f, 14.0f).withCentre (mid.translated (0.0f, -10.0f)), juce::Justification::centred);
    }
}

void StageView::drawPath (juce::Graphics& g)
{
    auto drawPts = [&] (const std::vector<juce::Point<float>>& pts, juce::Colour col, float thick)
    {
        if (pts.size() < 2) return;
        juce::Path p;
        p.startNewSubPath (toScreen (pts[0].x, pts[0].y));
        for (size_t i = 1; i < pts.size(); ++i) p.lineTo (toScreen (pts[i].x, pts[i].y));
        g.setColour (col);
        g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    if (proc.isTrackMode())
    {
        // the stored path is parsed only when it changed (not 30 times per second)
        const int rev = (int) proc.apvts.state.getChildWithName ("Path").getProperty ("rev", 0);
        if (rev != pathCacheRev)
        {
            pathCacheRev = rev;
            pathCache.clear();
            for (auto& q : proc.getPath()) pathCache.push_back ({ q.pan, q.dist });
        }
        const bool on = proc.apvts.getRawParameterValue ("pathOn")->load() > 0.5f;
        drawPts (pathCache, accent.withAlpha (on ? 0.8f : 0.3f), 2.0f);
        if (! pathCache.empty())
        {
            g.setColour (accent);
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (toScreen (pathCache.front().x, pathCache.front().y)));
        }
    }
    if (drawingPath)
        drawPts (drawPoints, juce::Colours::white.withAlpha (0.9f), 2.5f);
    if (recordingPath)
    {
        std::vector<juce::Point<float>> pts;
        auto sorted = recorded;
        std::sort (sorted.begin(), sorted.end(), [] (const Motion::PathPoint& a, const Motion::PathPoint& b) { return a.t < b.t; });
        for (auto& q : sorted) pts.push_back ({ q.pan, q.dist });
        drawPts (pts, warnColour.withAlpha (0.9f), 2.5f);
        g.setColour (warnColour);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (proc.isPlaying.load() ? T ("● AUFNAHME – eigenen Kreis bewegen") : T ("● Aufnahme bereit – Wiedergabe starten"),
                    getLocalBounds().reduced (14, 8).removeFromTop (18), juce::Justification::topRight);
    }
}

StageView::MixStats StageView::computeMixStats() const
{
    MixStats m;
    auto& h = Shm::region();
    double eL = 0, eR = 0, eLR = 0, bassM = 0, bassS = 0, totM = 0, totS = 0;
    std::vector<std::pair<float, juce::String>> sideShare;
    for (auto& s : sources)
    {
        if (s.mutedNow) continue;
        const auto& sl = h.slots[s.slot];
        ++m.tracks;
        eL += sl.eL.load(); eR += sl.eR.load(); eLR += sl.eLR.load();
        bassM += sl.bandMid[0].load(); bassS += sl.bandSide[0].load();
        double tm = 0, ts = 0;
        for (int k = 0; k < 3; ++k) { tm += sl.bandMid[k].load(); ts += sl.bandSide[k].load(); }
        totM += tm; totS += ts;
        sideShare.push_back ({ (float) ts, s.name });
        if (s.corr < -0.05f && s.level > 0.003f)
            m.warnings.add (s.name + T (": gegenphasige Anteile (Korrelation ") + juce::String (s.corr, 2) + T (") – Phasen-Schutz prüfen"));
        if (sl.bandSide[0].load() > 0.25f * juce::jmax (1.0e-12f, sl.bandMid[0].load()) && sl.bandMid[0].load() > 1.0e-6f)
            m.warnings.add (s.name + T (": breiter Bass – Mono-Bass erwägen"));
    }
    if (m.tracks == 0)
        return m;
    // tracks are assumed uncorrelated with each other (independent sources)
    m.correlation = (eL > 0 && eR > 0) ? (float) (eLR / std::sqrt (eL * eR)) : 1.0f;
    const double stereoPower = 0.5 * (eL + eR), monoPower = 0.25 * (eL + eR + 2.0 * eLR);
    m.monoLossDb = stereoPower > 0 ? (float) (10.0 * std::log10 (juce::jmax (1.0e-12, monoPower / stereoPower))) : 0.0f;
    m.balanceDb = (eL > 0 && eR > 0) ? (float) (10.0 * std::log10 (eL / eR)) : 0.0f;
    m.bassSidePct = bassM + bassS > 0 ? (float) (100.0 * bassS / (bassM + bassS)) : 0.0f;
    m.sidePct = totM + totS > 0 ? (float) (100.0 * totS / (totM + totS)) : 0.0f;
    if (std::abs (m.balanceDb) > 1.5f)
        m.warnings.add (T ("Mix ist ") + (m.balanceDb > 0 ? "links" : "rechts") + T ("-lastig (") + juce::String (std::abs (m.balanceDb), 1) + " dB)");
    if (m.monoLossDb < -4.0f)
        m.warnings.add (T ("Mono-Summe verliert ") + juce::String (-m.monoLossDb, 1) + T (" dB – Breite/Widener reduzieren"));
    if (m.bassSidePct > 15.0f)
        m.warnings.add (T ("Zu viel Seitenanteil im Bass (") + juce::String (juce::roundToInt (m.bassSidePct)) + T (" %) – Mono-Bass auf Bass/Kick"));
    std::sort (sideShare.begin(), sideShare.end(), [] (auto& a, auto& b) { return a.first > b.first; });
    const double total = juce::jmax (1.0e-12, totS);
    for (size_t i = 0; i < sideShare.size() && i < 3; ++i)
        if (sideShare[i].first > 0.0f)
            m.topSide.add (sideShare[i].second + " (" + juce::String (juce::roundToInt (100.0 * sideShare[i].first / total)) + " %)");
    return m;
}

void StageView::drawAnalysis (juce::Graphics& g)
{
    const auto m = computeMixStats();
    auto r = getLocalBounds().toFloat().reduced (40.0f, 40.0f);
    g.setColour (background.withAlpha (0.88f));
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (stageLines);
    g.drawRoundedRectangle (r, 10.0f, 1.0f);
    auto area = r.reduced (18.0f);
    g.setColour (textColour);
    g.setFont (juce::FontOptions (17.0f, juce::Font::bold));
    g.drawText ("Mix-Analyse (" + juce::String (m.tracks) + " Spuren)", area.removeFromTop (26.0f), juce::Justification::centredLeft);
    area.removeFromTop (6.0f);

    auto bar = [&] (const juce::String& label, float value, float lo, float hi, float goodLo, float goodHi, const juce::String& text)
    {
        auto row = area.removeFromTop (26.0f);
        g.setColour (textColour.withAlpha (0.85f));
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (label, row.removeFromLeft (210.0f), juce::Justification::centredLeft);
        auto valueBox = row.removeFromRight (120.0f);
        auto track = row.reduced (4.0f, 8.0f);
        g.setColour (stageFloor); g.fillRoundedRectangle (track, 4.0f);
        const auto toX = [&] (float v) { return track.getX() + (juce::jlimit (lo, hi, v) - lo) / (hi - lo) * track.getWidth(); };
        g.setColour (juce::Colour (0xff5ccf7a).withAlpha (0.25f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (toX (goodLo), track.getY(), toX (goodHi), track.getBottom()));
        const bool ok = value >= goodLo && value <= goodHi;
        g.setColour (ok ? juce::Colour (0xff5ccf7a) : juce::Colour (0xffffa040));
        g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ toX (value), track.getCentreY() }));
        g.setColour (textColour);
        g.drawText (text, valueBox, juce::Justification::centredRight);
    };
    bar ("Korrelation des Mixes", m.correlation, -1.0f, 1.0f, 0.2f, 1.0f, juce::String (m.correlation, 2));
    bar (T ("Mono-Verträglichkeit"), m.monoLossDb, -12.0f, 0.0f, -3.0f, 0.0f, juce::String (m.monoLossDb, 1) + " dB");
    bar ("Balance links/rechts", m.balanceDb, -6.0f, 6.0f, -1.5f, 1.5f, juce::String (m.balanceDb, 1) + " dB");
    bar ("Seitenanteil gesamt", m.sidePct, 0.0f, 60.0f, 5.0f, 35.0f, juce::String (juce::roundToInt (m.sidePct)) + " %");
    bar ("Seitenanteil im Bass (<150 Hz)", m.bassSidePct, 0.0f, 50.0f, 0.0f, 15.0f, juce::String (juce::roundToInt (m.bassSidePct)) + " %");
    area.removeFromTop (10.0f);
    g.setFont (juce::FontOptions (13.0f));
    g.setColour (textColour.withAlpha (0.8f));
    g.drawText (T ("Breiteste Spuren: ") + (m.topSide.isEmpty() ? juce::String ("–") : m.topSide.joinIntoString (", ")),
                area.removeFromTop (20.0f), juce::Justification::centredLeft);
    area.removeFromTop (8.0f);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.setColour (m.warnings.isEmpty() ? juce::Colour (0xff5ccf7a) : juce::Colour (0xffffa040));
    g.drawText (m.warnings.isEmpty() ? T ("Keine Auffälligkeiten.") : T ("Hinweise:"), area.removeFromTop (20.0f), juce::Justification::centredLeft);
    g.setFont (juce::FontOptions (13.0f));
    for (auto& w : m.warnings)
    {
        if (area.getHeight() < 18.0f) break;
        g.drawText (juce::String::fromUTF8 ("• ") + w, area.removeFromTop (18.0f), juce::Justification::centredLeft);
    }
    g.setColour (textColour.withAlpha (0.5f));
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (T ("Schätzung aus den Spur-Statistiken (Spuren als unabhängig angenommen). Grüner Bereich = üblich für Pop-Mixe."),
                r.reduced (18.0f).removeFromBottom (14.0f), juce::Justification::centredLeft);
}

void StageView::drawSpectrum (juce::Graphics& g)
{
    // frequency (vertical, log) vs. pan (horizontal) of this track's output: each FFT bin is a point
    float magL[SpatzelinoStageProcessor::specBins], magR[SpatzelinoStageProcessor::specBins];
    proc.copySpectrum (magL, magR);
    auto r = getLocalBounds().toFloat().reduced (20.0f, 20.0f);
    g.setColour (background.withAlpha (0.9f));
    g.fillRoundedRectangle (r, 10.0f);
    auto plot = r.reduced (40.0f, 26.0f);
    g.setColour (stageLines);
    g.drawRect (plot, 1.0f);
    g.drawLine (plot.getCentreX(), plot.getY(), plot.getCentreX(), plot.getBottom(), 1.0f);
    const double fs = 48000.0 * 1.0; // the analysis runs at ~48 kHz
    const double fMin = 20.0, fMax = 20000.0;
    auto yOf = [&] (double f) { return plot.getBottom() - (float) (std::log (f / fMin) / std::log (fMax / fMin)) * plot.getHeight(); };
    g.setFont (juce::FontOptions (11.0f));
    for (double f : { 50.0, 100.0, 250.0, 500.0, 1000.0, 2500.0, 5000.0, 10000.0 })
    {
        const float y = yOf (f);
        g.setColour (stageLines.withAlpha (0.6f));
        g.drawLine (plot.getX(), y, plot.getRight(), y, 0.5f);
        g.setColour (textColour.withAlpha (0.6f));
        g.drawText (f >= 1000.0 ? juce::String (f / 1000.0, f >= 10000.0 ? 0 : 1) + "k" : juce::String ((int) f), juce::Rectangle<float> (36.0f, 12.0f).withRightX (plot.getX() - 4.0f).withCentre ({ plot.getX() - 20.0f, y }), juce::Justification::centredRight);
    }
    g.setColour (textColour.withAlpha (0.7f));
    g.drawText ("L", juce::Rectangle<float> (20.0f, 16.0f).withCentre ({ plot.getX(), plot.getY() - 12.0f }), juce::Justification::centred);
    g.drawText ("R", juce::Rectangle<float> (20.0f, 16.0f).withCentre ({ plot.getRight(), plot.getY() - 12.0f }), juce::Justification::centred);
    g.drawText ("Spektrum / Panorama: " + proc.getDisplayName(), r.reduced (10.0f).removeFromTop (16.0f), juce::Justification::centredLeft);

    float maxMag = 1.0e-9f;
    for (int b = 1; b < SpatzelinoStageProcessor::specBins; ++b) maxMag = juce::jmax (maxMag, magL[b], magR[b]);
    const auto col = proc.getTrackColour();
    for (int b = 1; b < SpatzelinoStageProcessor::specBins; ++b)
    {
        const double f = (b * 2 + 1) * fs / 2048.0;
        if (f < fMin || f > fMax) continue;
        const float total = magL[b] + magR[b];
        if (total <= 0.0f) continue;
        const float db = juce::Decibels::gainToDecibels (total / (2.0f * maxMag), -80.0f);
        const float bright = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        if (bright <= 0.02f) continue;
        const float panEst = (magR[b] - magL[b]) / total; // -1 left .. +1 right
        const float x = plot.getCentreX() + panEst * plot.getWidth() * 0.5f;
        g.setColour (col.brighter (0.3f).withAlpha (bright));
        g.fillEllipse (juce::Rectangle<float> (3.0f + 4.0f * bright, 3.0f + 4.0f * bright).withCentre ({ x, yOf (f) }));
    }
}

void StageView::paint (juce::Graphics& g)
{
    ensureFresh();   // an instance removed since the last collect must not be drawn (stale pointer)
    const auto area = stageArea();
    drawFloor (g, area);
    const auto listener = listenerPosition();
    {
        // pan labels at the ends of the semicircle, hint line
        const auto p = plan();
        const float R = p.maxD * p.scale;
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.setColour (textColour.withAlpha (0.5f));
        // where hard-panned sources really end up: on the semicircle or at the side wall
        const float leftX = juce::jmax (listener.x - R, roomToScreen (p, 0.3f, 0.0f).x), rightX = juce::jmin (listener.x + R, roomToScreen (p, p.room.w - 0.3f, 0.0f).x);
        g.drawText ("L 100 %", juce::Rectangle<float> (56.0f, 12.0f).withPosition (leftX + 4.0f, listener.y - 16.0f), juce::Justification::centredLeft);
        g.drawText ("R 100 %", juce::Rectangle<float> (56.0f, 12.0f).withPosition (rightX - 60.0f, listener.y - 16.0f), juce::Justification::centredRight);
        g.setFont (juce::FontOptions (10.5f));
        g.setColour (textColour.withAlpha (0.32f));
        g.drawText (T ("Ziehen: Pan + Entfernung · Mausrad, Bild auf/ab: Höhe · Alt: drehen"), getLocalBounds().reduced (12, 6).removeFromBottom (14), juce::Justification::bottomRight);
        if (! Shm::isTrulyShared())
            g.drawText (T ("nur dieses Programm"), getLocalBounds().reduced (12, 6).removeFromBottom (14), juce::Justification::bottomLeft);
    }

    if (hoverListener || drag == Drag::listener)
    {
        g.setColour (accent.withAlpha (0.35f));
        g.drawEllipse (juce::Rectangle<float> (40.0f, 40.0f).withCentre (listener), 1.5f);
        g.setColour (textColour.withAlpha (0.7f));
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (T ("Hörer (ziehen, Doppelklick = Mitte)"), juce::Rectangle<float> (220.0f, 14.0f).withCentre (listener.translated (0.0f, -30.0f)), juce::Justification::centred);
    }
    g.setColour (textColour.withAlpha (drag == Drag::listener ? 1.0f : 0.8f));
    g.fillEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre (listener));
    g.fillEllipse (juce::Rectangle<float> (6.0f, 9.0f).withCentre (listener.translated (-10.0f, 0.0f)));
    g.fillEllipse (juce::Rectangle<float> (6.0f, 9.0f).withCentre (listener.translated (10.0f, 0.0f)));
    juce::Path nose;
    nose.addTriangle (listener.x - 4.0f, listener.y - 8.0f, listener.x + 4.0f, listener.y - 8.0f, listener.x, listener.y - 14.0f);
    g.fillPath (nose);

    drawPath (g);
    // morph A -> B of this track: the line the "Morph" fader moves the source along
    {
        float a[SpatzelinoStageProcessor::morphValues], b[SpatzelinoStageProcessor::morphValues];
        if (proc.isTrackMode() && proc.getMorphPoint (false, a) && proc.getMorphPoint (true, b))
        {
            const auto pa = toScreen (a[0] / 100.0f, a[1] / 100.0f), pb = toScreen (b[0] / 100.0f, b[1] / 100.0f);
            const bool on = proc.positionFromMorph();
            juce::Path line; line.startNewSubPath (pa); line.lineTo (pb);
            juce::Path dashed;
            const float dash[] = { 6.0f, 4.0f };
            juce::PathStrokeType (1.6f).createDashedStroke (dashed, line, dash, 2);
            g.setColour (accent.withAlpha (on ? 0.9f : 0.45f));
            g.fillPath (dashed);
            for (auto [pt, txt] : { std::pair { pa, "A" }, std::pair { pb, "B" } })
            {
                auto r = juce::Rectangle<float> (16.0f, 16.0f).withCentre (pt);
                g.setColour (background.withAlpha (0.9f)); g.fillEllipse (r);
                g.setColour (accent.withAlpha (on ? 1.0f : 0.6f)); g.drawEllipse (r, 1.4f);
                g.setFont (Look::font (10.0f, 2)); g.drawText (txt, r, juce::Justification::centred);
            }
        }
    }
    drawGroups (g);
    if (SharedStage::get().showOverlap.load())
        drawOverlaps (g);
    for (auto& s : sources)
        drawSource (g, s, s.local == &proc);

    if (drag == Drag::lasso)
    {
        g.setColour (accent.withAlpha (0.15f));
        g.fillRect (lasso);
        g.setColour (accent);
        g.drawRect (lasso, 1.0f);
    }
    if (drawingPath)
    {
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (T ("Pfad zeichnen: mit gedrückter Maus über die Bühne ziehen"), getLocalBounds().reduced (14, 8).removeFromTop (18), juce::Justification::topRight);
    }
    else if (view == View::stage && ! recordingPath)
        if (const auto* s = find (grabbed >= 0 ? grabbed : hover))
            drawInfoBox (g, *s, getLocalBounds().toFloat().withTrimmedTop (20.0f));
    if (view == View::analysis) drawAnalysis (g);
    if (view == View::spectrum) drawSpectrum (g);
    if (view == View::matrix) drawMatrix (g);
}

void StageView::mouseMove (const juce::MouseEvent& e)
{
    if (view != View::stage) return;
    const auto* hit = sourceAt (e.position);
    const int h = hit != nullptr ? hit->slot : -1;
    const bool lis = hit == nullptr && listenerPosition().getDistanceFrom (e.position) < 22.0f;
    if (h != hover || lis != hoverListener) { hover = h; hoverListener = lis; repaint(); }
    setMouseCursor (lis || h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void StageView::mouseExit (const juce::MouseEvent&)
{
    if (hover >= 0 || hoverListener) { hover = -1; hoverListener = false; repaint(); }
}

void StageView::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    ensureFresh();
    if (renameBox != nullptr && renameBox->onFocusLost)
        renameBox->onFocusLost();
    if (view == View::matrix)
    {
        int row = -1, b = -1;
        if (matrixHit (e.position, row, b))
        {
            const auto& src = sources[(size_t) row];
            SharedStage::get().commitUndoPoint();
            matrixDrag = { src.slot, b, getSend (src, b), e.position.y };
            beginGestures ({ { src.slot, src.owner, 0, 0, 0, 0, false } }, { Shm::sendParamIds[b] });
            repaint();
            return;
        }
        if (! getLocalBounds().toFloat().reduced (6.0f).contains (e.position))
            view = View::stage;
        return;
    }
    if (view != View::stage)
    {
        view = View::stage; // click closes the overlay
        return;
    }
    const auto pos = e.position;
    const auto area = stageArea();
    pendingCollapse = -1;

    if (drawingPath && proc.isTrackMode())
    {
        drag = Drag::drawPath;
        float pn, dn;
        toParams (pos, pn, dn);
        drawPoints = { { pn, dn } };
        return;
    }

    // group label: click = select the whole group, click on the +/- sign = collapse / expand
    for (auto& [gid, r] : groupLabels)
        if (r.contains (pos))
        {
            if (pos.x < r.getX() + 18.0f)
            {
                auto& c = Shm::region().group[gid].collapsed;
                c.store (c.load() != 0 ? 0 : 1);
            }
            else
            {
                if (! e.mods.isShiftDown()) selected.clear();
                for (auto& s : sources) if (s.group == gid) selected.insert (s.slot);
            }
            repaint();
            return;
        }
    const auto* hit = sourceAt (pos);
    if (e.mods.isPopupMenu())
    {
        if (hit != nullptr) showSourceMenu (hit->slot, this);
        return;
    }
    if (hit == nullptr && listenerPosition().getDistanceFrom (pos) < 22.0f)
    {
        drag = Drag::listener;
        endListenerGesture();
        SharedStage::get().beginGesture();
        for (auto* id : { "listenerPosX", "listenerPosY" })
            if (auto* prm = proc.apvts.getParameter (id)) prm->beginChangeGesture();
        listenerGestureOpen = true;
        return;
    }
    if (hit == nullptr)
    {
        if (! e.mods.isShiftDown()) selected.clear();
        drag = Drag::lasso;
        dragStart = pos;
        lasso = {};
        return;
    }
    if (e.mods.isShiftDown() && ! e.mods.isCommandDown())
    {
        if (selected.count (hit->slot) > 0) selected.erase (hit->slot); else selected.insert (hit->slot);
        drag = Drag::none;
        repaint();
        return;
    }
    if (selected.count (hit->slot) == 0) { selected.clear(); selected.insert (hit->slot); }
    else if (selected.size() > 1) pendingCollapse = hit->slot;   // a click without dragging keeps only this one

    grabbed = hit->slot;
    dragStart = pos;
    grabOffset = pos - toScreen (hit->effPan, hit->effDist);
    SharedStage::get().commitUndoPoint();
    origins = collectMovers (selected, grabbed);
    if (e.mods.isAltDown())
    {
        drag = Drag::rotate;
        beginGestures (origins, { "direction" });
        return;
    }
    if (e.mods.isCommandDown() && e.mods.isShiftDown())
    {
        drag = Drag::third;   // up / down = height
        beginGestures (origins, { "height" });
        return;
    }
    drag = Drag::move;
    beginGestures (origins, { "pan", "distance" });
}

void StageView::mouseDrag (const juce::MouseEvent& e)
{
    if (view == View::matrix)
    {
        if (matrixDrag.slot >= 0)
        {
            // 4 px = 1 dB, Shift = fine; dragging below -60 switches the send off
            const float perPx = e.mods.isShiftDown() ? 0.05f : 0.25f;
            float db = (matrixDrag.startDb <= -60.0f ? -30.0f : matrixDrag.startDb) + (matrixDrag.startY - e.position.y) * perPx;
            if (std::abs (db) < 0.3f) db = 0.0f;   // catch 0 dB
            setSend (matrixDrag.slot, matrixDrag.bus, db);
            repaint();
        }
        return;
    }
    if (e.getDistanceFromDragStart() > 3) pendingCollapse = -1;
    const auto area = stageArea();
    auto& h = Shm::region();
    const bool snap = SharedStage::get().snapToGrid.load() != e.mods.isCommandDown();
    switch (drag)
    {
        case Drag::move:
        {
            // the grabbed source follows the mouse in the polar plan; the others keep their offsets
            float tp, td;
            toParams (e.position - grabOffset, tp, td);
            float gp = tp, gd = td;
            for (auto& o : origins) if (o.slot == grabbed) { gp = o.pan; gd = o.dist; }
            const float dx = tp - gp, dy = td - gd;
            for (auto& o : origins)
            {
                if (! stillValid (o)) continue;   // the instance is gone (slot reused): never move another track
                float x = juce::jlimit (-1.0f, 1.0f, o.pan + (o.mirrored ? -dx : dx));
                float y = juce::jlimit (0.0f, 1.0f, o.dist + dy);
                if (snap) { x = std::round (x * 20.0f) / 20.0f; y = std::round (y * 20.0f) / 20.0f; }
                moveTo (o.slot, x * 100.0f, y * 100.0f);
            }
            break;
        }
        case Drag::rotate:
            if (auto* s = find (grabbed))
            {
                const auto c = toScreen (s->effPan, s->effDist);
                float deg = juce::radiansToDegrees (std::atan2 (e.position.x - c.x, e.position.y - c.y));
                if (snap) deg = std::round (deg / 15.0f) * 15.0f;
                float grabbedOrigin = s->direction;
                for (auto& o : origins) if (o.slot == grabbed) grabbedOrigin = o.direction;
                const float delta = deg - grabbedOrigin;   // accumulated since the mouse went down
                for (auto& o : origins)
                    if (stillValid (o))
                        setDirection (o.slot, o.slot == grabbed ? deg : o.direction + (o.mirrored ? -delta : delta));
            }
            break;
        case Drag::third:
        {
            const float dHeight = (dragStart.y - e.position.y) * 0.25f;   // 4 px = 1 degree
            for (auto& o : origins)
                if (stillValid (o))
                {
                    float hh = o.height + dHeight;
                    if (snap) hh = std::round (hh / 5.0f) * 5.0f;
                    setHeight (o.slot, hh);
                }
            break;
        }
        case Drag::lasso:
            lasso = juce::Rectangle<float> (dragStart, e.position);
            if (! e.mods.isShiftDown()) selected.clear();
            for (auto& s : sources)
                if (lasso.intersects (bounds (s)))
                    selected.insert (s.slot);
            break;
        case Drag::listener:
        {
            // the listener in metres inside the room (the same placement as the room model)
            const auto p = plan();
            const float xm = (e.position.x - p.origin.x) / p.scale, ym = (p.origin.y - e.position.y) / p.scale;
            const float lx = juce::jlimit (-1.0f, 1.0f, (xm - p.room.w * 0.5f) / (p.room.w * 0.35f));
            const float ly = juce::jlimit (0.0f, 0.5f, (ym - RoomModel::listenerFromBackWall) / (p.room.d * 0.4f));
            h.listenerX.store (lx);
            h.listenerY.store (ly);
            // also the automatable parameters of this instance (writes automation while dragging)
            for (auto [id, v] : { std::pair { "listenerPosX", lx }, std::pair { "listenerPosY", ly } })
                if (auto* prm = proc.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
            break;
        }
        case Drag::drawPath:
        {
            float pn, dn;
            toParams (e.position, pn, dn);
            drawPoints.push_back ({ pn, dn });
            break;
        }
        case Drag::none:
            break;
    }
    repaint();
}

void StageView::endListenerGesture()
{
    if (! listenerGestureOpen) return;
    listenerGestureOpen = false;
    for (auto* id : { "listenerPosX", "listenerPosY" })
        if (auto* prm = proc.apvts.getParameter (id)) prm->endChangeGesture();
    SharedStage::get().endGesture();
}

void StageView::mouseUp (const juce::MouseEvent&)
{
    endListenerGesture();
    if (matrixDrag.slot >= 0)
    {
        endGestures();
        matrixDrag = {};
        repaint();
        return;
    }
    endGestures();
    if (pendingCollapse >= 0 && drag == Drag::move)
    {
        selected.clear();
        selected.insert (pendingCollapse);
    }
    pendingCollapse = -1;
    if (drag == Drag::drawPath && drawPoints.size() > 1)
    {
        // constant speed along the drawn line: t = arc length fraction
        std::vector<float> len { 0.0f };
        for (size_t i = 1; i < drawPoints.size(); ++i)
            len.push_back (len.back() + drawPoints[i].getDistanceFrom (drawPoints[i - 1]));
        const float total = juce::jmax (1.0e-6f, len.back());
        std::vector<Motion::PathPoint> pts;
        for (size_t i = 0; i < drawPoints.size(); ++i)
            if (i == 0 || len[i] - len[i - 1] > 0.002f || i + 1 == drawPoints.size())
                pts.push_back ({ len[i] / total, drawPoints[i].x, drawPoints[i].y, proc.apvts.getRawParameterValue ("height")->load() });
        SharedStage::get().commitUndoPoint();
        proc.setPath (pts, Motion::axesBird);
        proc.setParameterValue ("pathOn", 1.0f);
        drawingPath = false;
        drawPoints.clear();
    }
    origins.clear();
    grabbed = -1;
    drag = Drag::none;
    repaint();
}

void StageView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (view == View::matrix)
    {
        int row = -1, b = -1;
        if (matrixHit (e.position, row, b))
        {
            SharedStage::get().commitUndoPoint();
            setSend (sources[(size_t) row].slot, b, getSend (sources[(size_t) row], b) > -60.0f ? -60.0f : 0.0f);
        }
        return;
    }
    if (auto* hit = sourceAt (e.position))
    {
        startRename (hit->slot);
        return;
    }
    if (listenerPosition().getDistanceFrom (e.position) < 22.0f)
    {
        Shm::region().listenerX.store (0.0f);
        Shm::region().listenerY.store (0.0f);
    }
}

void StageView::startRename (int slot)
{
    auto* local = SharedStage::get().findBySlot (slot);
    const auto* s = find (slot);
    if (local == nullptr || s == nullptr)
    {
        if (s != nullptr)
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, T ("Umbenennen"),
                                                    T ("„") + s->name + T ("“ läuft in einem anderen Programm – dort umbenennen."));
        return;
    }
    if (! isShowing()) { renameInDialog (slot); return; }   // e.g. only the first-person view is visible
    renaming = slot;
    renameBox = std::make_unique<juce::TextEditor>();
    addAndMakeVisible (*renameBox);
    renameBox->setText (local->getDisplayName(), false);
    renameBox->setJustification (juce::Justification::centred);
    renameBox->setBounds (bounds (*s).withSizeKeepingCentre (juce::jmax (140.0f, bounds (*s).getWidth()), 26.0f).toNearestInt());
    renameBox->selectAll();
    renameBox->grabKeyboardFocus();

    juce::Component::SafePointer<StageView> safeThis (this);
    auto finish = [safeThis] (bool commit)
    {
        auto* self = safeThis.getComponent();
        if (self == nullptr || self->renameBox == nullptr || self->renaming < 0)
            return;   // already finished (Return, then focus lost)
        if (commit)
            if (auto* l = SharedStage::get().findBySlot (self->renaming))
                l->setCustomName (self->renameBox->getText());
        self->renaming = -1;
        juce::MessageManager::callAsync ([safeThis] { if (auto* v = safeThis.getComponent()) v->renameBox.reset(); });
    };
    renameBox->onReturnKey = [finish] { finish (true); };
    renameBox->onEscapeKey = [finish] { finish (false); };
    renameBox->onFocusLost = [finish] { finish (true); };
}

void StageView::renameInDialog (int slot)
{
    auto* local = SharedStage::get().findBySlot (slot);
    if (local == nullptr) { startRename (slot); return; }
    if (juce::Desktop::getInstance().getDisplays().displays.isEmpty()) return;   // no screen (offline tests)
    auto* w = new juce::AlertWindow (T ("Umbenennen"), T ("Neuer Name (leer = Cubase-Name):"), juce::MessageBoxIconType::QuestionIcon);
    w->addTextEditor ("name", local->getDisplayName());
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Abbrechen", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    const auto owner = Shm::region().slots[slot].ownerId.load();
    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, slot, owner] (int res)
    {
        if (res == 1 && Shm::region().slots[slot].ownerId.load() == owner)
            if (auto* l = SharedStage::get().findBySlot (slot))
                l->setCustomName (w->getTextEditorContents ("name").trim());
    }), true);
}

void StageView::showSourceMenu (int slot, juce::Component* target)
{
    ensureFresh();
    const auto* s = find (slot);
    if (s == nullptr)
        return;
    if (selected.count (slot) == 0) { selected.clear(); selected.insert (slot); }
    auto* local = SharedStage::get().findBySlot (slot);
    const int n = (int) selected.size();
    const bool multi = n > 1;

    juce::PopupMenu icons, groups;
    const auto& names = SpatzelinoStageProcessor::iconNames();
    for (int i = 0; i < names.size(); ++i)
        icons.addItem (100 + i, names[i], local != nullptr, ! multi && local != nullptr && local->getIconSetting() == i);
    groups.addItem (240, T ("Neue Gruppe aus der Auswahl…"), local != nullptr);
    groups.addItem (200, "Keine Gruppe", local != nullptr, ! multi && s->group == 0);
    groups.addSeparator();
    for (int gIdx = 1; gIdx <= Shm::numGroups; ++gIdx)
        if (Shm::groupHasMembers (gIdx) || gIdx == s->group)
            groups.addItem (200 + gIdx, Shm::groupName (gIdx), local != nullptr, ! multi && s->group == gIdx);
    groups.addSeparator();
    groups.addItem (241, T ("Gruppe umbenennen…"), s->group > 0);
    groups.addItem (220, T ("Gespiegelt bewegen (z. B. Gitarre L/R)"), local != nullptr, s->mirror);

    juce::PopupMenu m;
    m.addSectionHeader (multi ? juce::String (n) + T (" Spuren ausgewählt") : s->name + (local == nullptr ? T (" (anderes Programm)") : juce::String()));
    m.addItem (1, T ("Umbenennen…"), ! multi && local != nullptr);
    m.addItem (2, "Cubase-Namen verwenden", local != nullptr && (multi || local->getDisplayName() != local->getHostTrackName()));
    m.addSubMenu ("Symbol", icons, local != nullptr);
    m.addSubMenu ("Gruppe", groups, local != nullptr);
    m.addSeparator();
    m.addItem (7, "Stumm (M)", true, s->mute);
    m.addItem (8, "Solo (S)", true, s->solo);
    m.addItem (3, s->locked ? "Entsperren (L)" : "Sperren (L)");
    m.addSeparator();
    m.addItem (4, T ("Position zurücksetzen (Mitte vorne, Ohrhöhe)"));
    m.addItem (9, T ("Höhe zurücksetzen (Ohrhöhe 0°)"), std::abs (s->height) > 0.0f || multi);
    m.addItem (5, T ("Ausrichtung zurücksetzen"));
    m.addItem (6, T ("Breite zurücksetzen (100 %)"), local != nullptr);
    if (multi) m.addItem (10, T ("Nur diese Spur auswählen"));

    juce::Component::SafePointer<StageView> safeThis (this);
    const auto owner = s->owner;
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target != nullptr ? target : this).withMousePosition(),
                     [safeThis, slot, owner] (int result)
    {
        auto* self = safeThis.getComponent();
        if (self == nullptr || result == 0) return;
        self->ensureFresh();
        const auto* src = self->find (slot);
        if (src == nullptr || src->owner != owner) return;   // the track was removed meanwhile
        if (result == 1) { self->startRename (slot); return; }
        if (result == 240 || result == 241)
        {
            // name dialog: a new group for the whole selection, or rename the group of this source
            const int existing = result == 241 ? src->group : 0;
            const int g = existing > 0 ? existing : Shm::freeGroup();
            if (g == 0) return;
            if (juce::Desktop::getInstance().getDisplays().displays.isEmpty()) return;
            auto* w = new juce::AlertWindow (existing > 0 ? T ("Gruppe umbenennen") : T ("Neue Gruppe"), T ("Name der Gruppe (z. B. Schlagzeug, Streicher):"), juce::MessageBoxIconType::QuestionIcon);
            w->addTextEditor ("name", existing > 0 ? Shm::groupName (g) : juce::String());
            w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Abbrechen", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            const std::vector<int> sel (self->selected.begin(), self->selected.end());
            w->enterModalState (true, juce::ModalCallbackFunction::create ([w, g, existing, sel] (int res)
            {
                if (res != 1) return;
                const auto name = w->getTextEditorContents ("name").trim();
                Shm::writeGroupName (g, name.isNotEmpty() ? name : juce::String ("Gruppe ") + juce::String (g));
                if (existing == 0)
                {
                    auto& gi = Shm::region().group[g];
                    gi.levelDb.store (0.0f); gi.sendDb.store (0.0f); gi.mute.store (0); gi.solo.store (0); gi.collapsed.store (0);
                    for (int t : sel) if (auto* l = SharedStage::get().findBySlot (t)) l->setGroup (g);
                }
            }), true);
            return;
        }
        if (result == 10) { self->selected = { slot }; self->repaint(); return; }
        const std::vector<int> targets (self->selected.begin(), self->selected.end());
        // identity settings: for every selected instance of this program
        if (result == 2 || (result >= 100 && result <= 220))
        {
            const bool mirror = ! src->mirror;
            for (int t : targets)
                if (auto* l = SharedStage::get().findBySlot (t))
                {
                    if (result == 2) l->setCustomName ({});
                    else if (result >= 100 && result < 200) l->setIconSetting (result - 100);
                    else if (result >= 200 && result <= 200 + Shm::numGroups) l->setGroup (result - 200);
                    else if (result == 220) l->setGroupMirror (mirror);
                }
            return;
        }
        SharedStage::get().commitUndoPoint();
        const bool lock = ! src->locked, mute = ! src->mute, solo = ! src->solo;
        if (result == 3) { self->setSelectionLocked (lock); return; }
        for (int t : targets)
        {
            if (result == 4) { self->moveTo (t, 0.0f, 0.0f); self->setHeight (t, 0.0f); }
            if (result == 9) self->setHeight (t, 0.0f);
            if (result == 5) self->setDirection (t, 0.0f);
            if (result == 6) if (auto* lt = SharedStage::get().findBySlot (t)) if (! lt->isLocked()) lt->setParameterValue ("width", 100.0f);
            if (result == 7) self->setMuteSolo (t, 0, mute);
            if (result == 8) self->setMuteSolo (t, 1, solo);
        }
    });
}

void StageView::selectAll()
{
    ensureFresh();
    selected.clear();
    for (auto& s : sources) selected.insert (s.slot);
}

void StageView::setSelectionLocked (bool lock)
{
    for (int t : selected)
    {
        if (auto* l = SharedStage::get().findBySlot (t)) l->setLocked (lock);
        else { auto& sl = Shm::region().slots[t]; sl.cmdLock.store (lock ? 1 : 0); sl.cmdMask.fetch_or (32); sl.cmdSeq.fetch_add (1); }
    }
}

bool StageView::keyPressed (const juce::KeyPress& key)
{
    if (handleCommonKey (key)) return true;
    const auto mods = key.getModifiers();
    const float f = mods.isShiftDown() ? 5.0f : 1.0f;
    const int code = key.getKeyCode();
    // arrows = the two axes of this view, Page Up/Down = the third one (height)
    if (code == juce::KeyPress::leftKey)     { stepAxis (Axis::pan, -2.0f * f); return true; }
    if (code == juce::KeyPress::rightKey)    { stepAxis (Axis::pan, 2.0f * f); return true; }
    if (code == juce::KeyPress::upKey)       { stepAxis (Axis::distance, 1.0f * f); return true; }
    if (code == juce::KeyPress::downKey)     { stepAxis (Axis::distance, -1.0f * f); return true; }
    if (code == juce::KeyPress::pageUpKey)   { stepAxis (Axis::height, 1.0f * f); return true; }
    if (code == juce::KeyPress::pageDownKey) { stepAxis (Axis::height, -1.0f * f); return true; }
    return false;
}

//==============================================================================
SpatzelinoStageEditor::SpatzelinoStageEditor (SpatzelinoStageProcessor& p)
    : AudioProcessorEditor (&p), proc (p), stage (p)
{
    if (lookUsers++ == 0) juce::LookAndFeel::setDefaultLookAndFeel (&Look::shared());
    setLookAndFeel (&Look::shared());
    addAndMakeVisible (stage);
    addAndMakeVisible (perspective);
    layout = juce::jlimit (0, 2, (int) proc.apvts.state.getProperty ("viewLayout", (int) layoutSplit));

    setupButton (stageMenuButton, T ("Bühne ▾"), T ("Aufstellung (Vorlagen, eigene Bühnen), automatisch pannen, Auswahl, Werkzeuge"));
    setupButton (viewButton, T ("Ansicht ▾"), T ("Bühne, Mix-Analyse, Spektrum dieser Spur, Überdeckungen"));
    setupButton (undoButton, T ("↶"), T ("Rückgängig (Strg+Z) – alle Regler aller Spuren"));
    setupButton (redoButton, T ("↷"), T ("Wiederholen (Strg+Y)"));
    setupButton (snapButton, "Raster", T ("Einrasten in 5-%-Schritten (Strg beim Ziehen kehrt es um)"));
    setupButton (presetButton, T ("Preset ▾"), T ("Klang-Presets für diese Spur"));
    setupButton (drawPathButton, "Pfad zeichnen", T ("Danach mit gedrückter Maus einen Weg ziehen: von oben = links/rechts + Entfernung, Ich-Perspektive = links/rechts + Höhe"));
    setupButton (recordPathButton, T ("● Aufnehmen"), T ("Aufnahme scharf schalten, Wiedergabe starten und den eigenen Kreis bewegen. Nochmal drücken = fertig."));
    setupButton (clearPathButton, T ("Pfad löschen"), T ("Pfad dieser Spur entfernen"));
    setupButton (loadIrButton, T ("IR laden…"), T ("Impulsantwort (WAV/AIFF) eines echten Raums laden"));
    setupButton (levelButton, "Profi", T ("Einfach: nur das Wichtigste (Position, Hall). Profi: alle Einstellungen. Gilt für alle Spatzelino-Fenster auf diesem Computer."));
    setupButton (checkButton, T ("Prüfen"), T ("Einrichtung prüfen: Mono-Abhören an, A/B an, doppelte Hall-Returns, Sends ins Leere, doppelter Hall … mit Beheben-Knöpfen"));
    setupButton (profiHintButton, {}, T ("Diese Einstellungen sind nur unter „Profi“ zu sehen – klicken zeigt sie an"));
    levelButton.setClickingTogglesState (true);
    levelButton.onClick = [this] { setProfiMode (levelButton.getToggleState()); updateVisibility(); };
    checkButton.onClick = [this] { if (checkPanel != nullptr) closePanels(); else openCheck(); };
    profiHintButton.onClick = [this] { setProfiMode (true); updateVisibility(); };
    profiHintButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3020));
    profiHintButton.setVisible (false);
    stage.addMouseListener (this, true);
    perspective.addMouseListener (this, true);
    setWantsKeyboardFocus (true);
    snapButton.setClickingTogglesState (true);
    snapButton.setToggleState (SharedStage::get().snapToGrid.load(), juce::dontSendNotification);
    snapButton.onClick = [this] { SharedStage::get().snapToGrid.store (snapButton.getToggleState()); };
    recordPathButton.setClickingTogglesState (true);
    stageMenuButton.onClick = [this] { showStageMenu(); };
    setupButton (scenesButton, T ("Szenen ▾"), T ("Die ganze Aufstellung je Songteil speichern und abrufen (16 Szenen), Überblendung, Umfang"));
    scenesButton.onClick = [this] { showStageMenu (true); };
    viewButton.onClick = [this] { showViewMenu(); };
    presetButton.onClick = [this] { showPresetMenu(); };
    undoButton.onClick = [] { SharedStage::get().undo(); };
    redoButton.onClick = [] { SharedStage::get().redo(); };
    drawPathButton.onClick = [this]
    {
        // the path is drawn in whichever view the mouse goes down first
        const bool on = ! (stage.isDrawingPath() || perspective.isDrawingPath());
        stage.setDrawPath (on && layout != layoutFirstPerson);
        perspective.setDrawPath (on && layout != layoutBird);
    };
    recordPathButton.onClick = [this] { stage.setRecordPath (recordPathButton.getToggleState()); };
    clearPathButton.onClick = [this] { SharedStage::get().commitUndoPoint(); proc.setPath ({}); proc.setParameterValue ("pathOn", 0.0f); };
    loadIrButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Impulsantwort laden"), juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult().existsAsFile())
                proc.loadImpulseFile (fc.getResult());
        });
    };

    setupChoice (mode, "mode", "Modus", T ("Spur = auf jede Instrumentenspur. Hall-Return = erster Insert auf einer Hall-FX-Spur. Kopfhörer-Vorschau = nur zum Abhören (Control Room)."));
    setupChoice (profile, "profile", "Profil", T ("Wie stark Entfernung wirkt"));
    setupChoice (roomType, "roomType", "Raumtyp", T ("Vorgabe für Größe und Material. Eigene Maße ändern = „Eigener Raum“"));
    setupChoice (syncBuffer, "syncBuffer", "Sync-Puffer", T ("Sicherheitspuffer, Cubase gleicht ihn aus"));
    setupChoice (radiationChoice, "radiation", "Abstrahlung", T ("Wie gerichtet das Instrument abstrahlt (wirkt beim Drehen). Automatisch = nach Instrument"));
    setupChoice (pathLength, "pathLength", T ("Pfad-Länge"), T ("Dauer eines Pfad-Durchlaufs im Songtempo"));
    setupChoice (pathMode, "pathMode", "Pfad-Modus", T ("Schleife, hin und her oder einmal"));
    setupChoice (lfoShape, "lfoShape", "LFO-Form", T ("Kreis = Pan mit Sinus, Entfernung mit Cosinus"));
    setupChoice (lfoRate, "lfoRate", "LFO-Tempo", T ("Im Songtempo (bei gestoppter Wiedergabe frei laufend)"));
    setupChoice (bus, "bus", "Return-Bus", T ("Welcher Bus (A–H) dieser Return ist. Der Name des FX-Kanals erscheint auf jeder Spur"));
    setupChoice (busType, "busType", "Bus-Typ", T ("Raum/Hall: Pre-Delay folgt dem Abstand, Reflexionen aus diesem Raum. Plate/Effekt: fester Pre-Delay, kein Raum"));
    setupChoice (routing, "reverbRouting", "Hall-Weg", T ("Spatzelino: Pre-Delay nach Abstand, Pegel über den Spatzelino-Pegel. Cubase-Sends: normale Sends (nach Fader, Mute wirkt), kein Pre-Delay pro Spur. Tipp für Fader-Fahrten in Cubase: Spatzelino in einen Post-Fader-Insert ziehen (unter der Trennlinie im Insert-Rack), dann folgt auch der Hall dem Fader."));
    setupChoice (roomMaterial, "roomMaterial", "Material", T ("Wandmaterial: bestimmt Nachhallzeit und Klang der Reflexionen"));
    setupChoice (engine, "reverbEngine", "Hall-Engine", T ("Externer Hall = Valhalla & Co danach. Faltung = eingebauter Hall (100 % Wet)"));
    setupChoice (panLaw, "panLaw", "Pan-Gesetz", T ("0 dB Mitte: Mitte bit-perfekt, außen +3 dB (konstante Leistung). −3 dB Mitte: wie ein Mischpult, außen 0 dB"));

    setupKnob (pan, "pan", "Pan", " %", 0.0, T ("±100 % = komplett auf einer Seite"));
    setupKnob (distance, "distance", "Entfernung", " %", 0.0, T ("0 % = ganz vorne (1 m), 100 % = ganz hinten (16 m bei „Realistisch“)"));
    setupKnob (width, "width", "Breite", " %", 100.0, T ("0 % Mono, 100 % Original, bis 200 % phasenfreier Widener"));
    setupKnob (direction, "direction", "Ausrichtung", T ("°"), 0.0, T ("0° = zum Hörer, 180° = abgewandt. Auch Alt + Ziehen"));
    setupKnob (height, "height", T ("Höhe"), T ("°"), 0.0, T ("0° = Ohrhöhe (Klang unverändert, bit-perfekt). + = oben, − = unten. Wirkt über die Klangfarbe (Ohrmuschel-Filter), monosicher"));
    setupKnob (heightAmount, "heightAmount", T ("Höhen-Stärke"), " %", 100.0, T ("Wie deutlich die Höhe wirkt. 100 % = Modell, 200 % = übertrieben, 0 % = aus"));
    setupKnob (earScale, "earScale", "Ohr-Anpassung", " %", 100.0, T ("Größere Ohren = tiefere Ohrmuschel-Kerben. Wenn oben/unten verwechselt wird: hier anpassen"));
    setupKnob (lfoHeightDepth, "lfoHeightDepth", T ("LFO Höhe"), " %", 0.0, T ("Wie weit der LFO nach oben/unten bewegt (Kreis = Pan + Höhe)"));
    setupKnob (size, "size", T ("Größe"), " %", 0.0, T ("Ausdehnung der Quelle (Chor, Streicher): breiter, Reflexionen von mehr Seiten"));
    setupKnob (reflections, "erAmount", "Reflexionen", " %", 50.0, T ("Stärke der frühen Reflexionen"));
    setupKnob (reverbTrim, "reverbTrim", "Hall-Anteil", " dB", 0.0, T ("Feinjustierung aller Hall-Sends dieser Spur"));
    setupKnob (sendA, "sendA", "Hall A", " dB", 0.0, T ("Send an Hall-Return A (ganz links = aus)"));
    setupKnob (sendB, "sendB", "Hall B", " dB", -60.0, T ("Send an Hall-Return B (ganz links = aus)"));
    setupKnob (sendC, "sendC", "Hall C", " dB", -60.0, T ("Send an Hall-Return C (ganz links = aus)"));
    setupKnob (sendD, "sendD", "Hall D", " dB", -60.0, T ("Send an Hall-Return D (ganz links = aus)"));
    setupKnob (sendE, "sendE", "Hall E", " dB", -60.0, T ("Send an Hall-Return E (ganz links = aus)"));
    setupKnob (sendF, "sendF", "Hall F", " dB", -60.0, T ("Send an Hall-Return F (ganz links = aus)"));
    setupKnob (sendG, "sendG", "Hall G", " dB", -60.0, T ("Send an Hall-Return G (ganz links = aus)"));
    setupKnob (sendH, "sendH", "Hall H", " dB", -60.0, T ("Send an Hall-Return H (ganz links = aus)"));
    setupKnob (level, "level", "Pegel", " dB", 0.0, T ("Spatzelino-Fader: Direktsignal, Reflexionen UND Hall-Feed gemeinsam. Statt des Cubase-Faders benutzen, wenn der Hall mitgehen soll (ganz links = aus)"));
    setupKnob (distPre, "distPre", T ("Pre-Delay-Kurve"), " %", 100.0, T ("100 % = nahe Instrumente bekommen das lange, ferne das kurze Pre-Delay (wie im echten Raum). 0 % = immer das nahe Pre-Delay (Plate)"));
    setupKnob (distSend, "distSend", T ("Send-Kurve"), " dB", 0.0, T ("Send-Änderung bei 100 % Abstand. 0 dB = Physik: der diffuse Hall ist überall im Raum gleich laut. + = ferne Instrumente mehr in diesen Hall"));
    setupKnob (inputPre, "inputPreDelay", "Pre-Delay Sends", " ms", 0.0, T ("Pre-Delay für normale Cubase-Sends auf diesen FX-Kanal (Spuren im Modus „Cubase-Sends“)"));
    setupKnob (monoBassFreq, "monoBassFreq", "Mono-Bass bis", " Hz", 120.0, T ("Unterhalb dieser Frequenz wird alles mittig"));
    setupKnob (phaseThreshold, "phaseGuardThreshold", "Schwelle", "", -0.3, T ("Ab welcher negativen Korrelation ein Band umgepolt wird"));
    setupKnob (roomGain, "roomGain", "Feed gesamt", " dB", 0.0, T ("Gesamtpegel aller Spuren in diesen Hall"));
    setupKnob (preNear, "preDelayNear", "Pre-Delay nah", " ms", 30.0, T ("Abstand Ton → Hall für Instrumente vorne"));
    setupKnob (preFar, "preDelayFar", "Pre-Delay fern", " ms", 0.0, T ("Abstand Ton → Hall für Instrumente hinten"));
    setupKnob (roomW, "roomW", "Raumbreite", " m", 15.0, T ("Raumbreite"));
    setupKnob (roomD, "roomD", "Raumtiefe", " m", 12.0, T ("Raumtiefe"));
    setupKnob (roomH, "roomH", T ("Raumhöhe"), " m", 5.0, T ("Raumhöhe"));
    setupKnob (syncOffset, "syncOffset", "Feinkorrektur", " ms", 0.0, T ("Nur falls nötig: + = Hall später"));
    setupKnob (crossfeed, "crossfeed", "Crossfeed", " %", 60.0, T ("Wie stark jedes Ohr die andere Box hört"));
    setupKnob (pseudo, "pseudoStereo", "Mono-Verbreiterung", " %", 0.0, T ("Mono-Signale breiter, Mono-Summe bleibt exakt gleich (pro Kanal max. ±2 dB Färbung)"));
    setupKnob (widthLow, "widthLow", "Breite Tief", " %", 100.0, T ("Breite der Tiefen"));
    setupKnob (widthMid, "widthMid", "Breite Mitte", " %", 100.0, T ("Breite der Mitten"));
    setupKnob (widthHigh, "widthHigh", "Breite Hoch", " %", 100.0, T ("Breite der Höhen"));
    setupKnob (xoverLow, "xoverLow", "Trennung tief", " Hz", 250.0, T ("Übergang Tief/Mitte (auch für den Phasen-Schutz)"));
    setupKnob (xoverHigh, "xoverHigh", "Trennung hoch", " Hz", 4000.0, T ("Übergang Mitte/Hoch (auch für den Phasen-Schutz)"));
    setupKnob (lfoPanDepth, "lfoPanDepth", "LFO Pan", " %", 50.0, T ("Wie weit der LFO nach links/rechts bewegt"));
    setupKnob (lfoDistDepth, "lfoDistDepth", "LFO Entfernung", " %", 0.0, T ("Wie weit der LFO nach vorne/hinten bewegt"));
    setupKnob (lfoPhase, "lfoPhase", "LFO Phase", T ("°"), 0.0, T ("Versatz, z. B. 180° für eine zweite Spur in Gegenrichtung"));
    setupKnob (dopplerAmount, "dopplerAmount", T ("Doppler-Stärke"), " %", 50.0, T ("Tonhöhen-Effekt bei schneller Bewegung"));

    setupToggle (mono, "monoCheck", "Mono", T ("Ausgang in Mono abhören"));
    setupToggle (mute, "mute", "M", T ("Stumm (auch der Hall-Feed)"));
    setupToggle (solo, "solo", "S", T ("Solo: alle anderen Spatzelino-Spuren werden stumm"));
    setupToggle (keepLoudness, "keepLoudness", "Lautheit halten", T ("Entfernung ohne Pegelverlust"));
    setupToggle (erOn, "erOn", "Reflexionen", T ("Frühe Reflexionen aus dem Raummodell"));
    setupToggle (airOn, "airOn", "Luft", T ("Luftdämpfung nach ISO 9613-1 (20 °C, 50 % Luftfeuchte): physikalisch, also dezent – 16 m kosten bei 8 kHz etwa 1,6 dB"));
    setupToggle (proximityOn, "proximityOn", T ("Nähe-Wärme"), T ("Fern weniger Wärme"));
    setupToggle (presenceOn, "presenceOn", T ("Präsenzverlust"), T ("Fern weniger Präsenz um 3 kHz und etwas weniger Höhen – eine Mix-Konvention für Tiefe, keine Physik"));
    setupToggle (transientOn, "transientOn", "Transienten", T ("Fern weichere Anschläge"));
    setupToggle (narrowOn, "narrowOn", "Schmaler fern", T ("Fern schmaleres Stereobild"));
    setupToggle (reverbOff, "reverbOff", "Kein Hall", T ("Diese Spur schickt nichts an die Hall-Returns"));
    setupToggle (monoBassOn, "monoBassOn", "Mono-Bass", T ("Bass unter der Frequenz mittig (monosicher)"));
    setupToggle (bandOn, "bandWidthOn", "Breite pro Band", T ("Eigene Breite für Tiefen, Mitten, Höhen (monosicher)"));
    setupToggle (compare, "compare", "A/B", T ("Original anhören"));
    setupToggle (compareMatch, "compareMatch", "Pegel angl.", T ("Original auf die Lautheit des bearbeiteten Signals angleichen"));
    setupToggle (pathOn, "pathOn", "Pfad", T ("Spur folgt dem gezeichneten/aufgenommenen Pfad im Songtempo"));
    setupToggle (lfoOn, "lfoOn", "LFO", T ("Automatische Bewegung (Auto-Pan, Kreisen)"));
    setupToggle (dopplerOn, "dopplerOn", "Doppler", T ("Tonhöhe ändert sich bei schneller Bewegung. Monosicher. Echte Laufzeit, kein Zurückgleiten. Fügt 50 ms Latenz hinzu (Cubase gleicht aus)."));
    setupToggle (phaseGuard, "phaseGuardOn", T ("Phasen-Schutz"), T ("Erkennt gegenphasige Bänder im Eingang und polt sie um, damit sie in Mono nicht verschwinden"));

    for (auto* l : { &status, &hint, &warning, &info })
    {
        l->setColour (juce::Label::textColourId, textColour.withAlpha (0.75f));
        l->setFont (juce::FontOptions (13.0f));
        l->setJustificationType (juce::Justification::topLeft);
        l->setMinimumHorizontalScale (0.8f);
        addAndMakeVisible (*l);
    }
    warning.setColour (juce::Label::textColourId, juce::Colours::white);
    warning.setColour (juce::Label::backgroundColourId, warnColour.darker (0.3f));
    warning.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    warning.setJustificationType (juce::Justification::centredLeft);
    warning.setBorderSize ({ 10, 12, 10, 12 });
    warning.setText (T ("NUR ZUM ABHÖREN: nicht monosicher, nicht mit exportieren. Am besten im Control Room von Cubase einfügen."), juce::dontSendNotification);

    setupGroupPage();
    setupAutomationPage();
    setResizable (true, true);
    // the size is remembered per project; the first time it fits the screen (laptops: Windows task bar
    // and Cubase's own bar above the plugin take about 130 points)
    const int mb = juce::jlimit (1060, 2200, (int) proc.apvts.state.getProperty ("fensterB", 1100));
    int mh = (int) proc.apvts.state.getProperty ("fensterH", 0);
    if (mh <= 0)
    {
        mh = 820;
        if (const auto* schirm = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            mh = juce::jmin (mh, schirm->userBounds.toNearestInt().getHeight() - 90);
    }
    setResizeLimits (1060, 660, 2200, 1500);   // the widest page (9 send knobs) fits without clipping
    setSize (mb, juce::jlimit (660, 1500, mh));
    groesseMerken = true;
    updateVisibility();
    timerCallback();
    startTimerHz (20);
}

SpatzelinoStageEditor::~SpatzelinoStageEditor()
{
    stopTimer();
    while (openSliderGestures > 0) { --openSliderGestures; SharedStage::get().endGesture(); }   // closed mid-drag
    if (throwHeld)   // closed while THROW was held: release it (no endless throw, no open gesture)
        if (auto* prm = proc.apvts.getParameter ("throwOn")) { prm->setValueNotifyingHost (0.0f); prm->endChangeGesture(); throwHeld = false; }
    for (auto* k : allKnobs) k->slider.removeMouseListener (this);
    stage.removeMouseListener (this);
    perspective.removeMouseListener (this);
    setLookAndFeel (nullptr);
    if (--lookUsers == 0) juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}

void SpatzelinoStageEditor::openCheck()
{
    assistantPanel.reset();
    juce::Component::SafePointer<SpatzelinoStageEditor> safe (this);
    checkPanel = std::make_unique<CheckPanel> (proc,
        [safe] { juce::MessageManager::callAsync ([safe] { if (auto* e = safe.getComponent()) e->openAssistant(); }); },
        [safe] { juce::MessageManager::callAsync ([safe] { if (auto* e = safe.getComponent()) e->closePanels(); }); });
    addAndMakeVisible (*checkPanel);
    resized();
    grabKeyboardFocus();   // Esc closes, the views below get no keys
}

void SpatzelinoStageEditor::openAssistant()
{
    checkPanel.reset();
    juce::Component::SafePointer<SpatzelinoStageEditor> safe (this);
    assistantPanel = std::make_unique<AssistantPanel> (proc,
        [safe] { juce::MessageManager::callAsync ([safe] { if (auto* e = safe.getComponent()) e->openCheck(); }); },
        [safe] { juce::MessageManager::callAsync ([safe] { if (auto* e = safe.getComponent()) e->closePanels(); }); });
    addAndMakeVisible (*assistantPanel);
    resized();
    grabKeyboardFocus();
}

void SpatzelinoStageEditor::closePanels()
{
    checkPanel.reset();
    assistantPanel.reset();
    resized();
    repaint();
}

bool SpatzelinoStageEditor::keyPressed (const juce::KeyPress& key)
{
    // keys typed while a button or knob was clicked last still reach the view that was used last
    if (checkPanel != nullptr || assistantPanel != nullptr)
    {
        if (key == juce::KeyPress::escapeKey) closePanels();
        return true;   // no stage edits under an open panel
    }
    if (lastKeyTarget == &perspective && perspective.isShowing()) return perspective.keyPressed (key);
    if (stage.isShowing()) return stage.keyPressed (key);
    if (perspective.isShowing()) return perspective.keyPressed (key);
    return false;
}

void SpatzelinoStageEditor::setupButton (juce::TextButton& b, const juce::String& text, const juce::String& tip)
{
    b.setButtonText (text);
    b.setTooltip (tip);
    b.setTitle (text.isNotEmpty() ? text : tip);
    b.setMouseClickGrabsKeyboardFocus (false);
    b.setColour (juce::TextButton::buttonColourId, stageFloor);
    b.setColour (juce::TextButton::buttonOnColourId, accent.darker (0.2f));
    addAndMakeVisible (b);
}

void SpatzelinoStageEditor::setupKnob (Knob& k, const char* id, const juce::String& name, const juce::String& suffix, double resetValue, const juce::String& tip)
{
    k.paramId = id;
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 20);
    k.slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    // the arc starts at 0 for values around a centre (left/right, up/down, turn, offsets)
    static const juce::StringArray bipolarIds { "pan", "height", "direction", "distSend", "syncOffset", "reverbTrim", "lfoPhase", "followAmount", "inputBalance" };
    k.slider.getProperties().set ("bipolar", bipolarIds.contains (id));
    k.slider.setTooltip (tip + T ("  (Rechtsklick: MIDI lernen)"));
    k.slider.onDragStart = [this] { SharedStage::get().commitUndoPoint(); SharedStage::get().beginGesture(); ++openSliderGestures; };
    k.slider.onDragEnd = [this] { if (openSliderGestures > 0) { --openSliderGestures; SharedStage::get().endGesture(); } };
    k.slider.addMouseListener (this, false);
    addAndMakeVisible (k.slider);
    k.label.setText (name, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setColour (juce::Label::textColourId, Look::C::muted);
    k.label.setFont (Look::font (12.0f, 1));
    k.label.setMinimumHorizontalScale (0.6f);
    addAndMakeVisible (k.label);
    k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider);
    const juce::String pid (id);
    const bool kannAus = pid == "level" || (pid.startsWith ("send") && pid.length() == 5);   // lowest position = off
    if (! kannAus) k.slider.setTextValueSuffix (suffix);
    k.slider.setDoubleClickReturnValue (true, resetValue);
    // German number format (decimal comma); typing accepts comma or point
    auto* sl = &k.slider;
    k.slider.textFromValueFunction = [sl, kannAus, suffix] (double v)
    {
        if (kannAus) return v <= sl->getMinimum() + 0.05 ? juce::String ("Aus") : juce::String (v, 1).replaceCharacter ('.', ',') + suffix;
        const int dec = sl->getNumDecimalPlacesToDisplay();
        return (dec > 0 ? juce::String (v, dec) : juce::String (juce::roundToInt (v))).replaceCharacter ('.', ',');
    };
    k.slider.valueFromTextFunction = [sl] (const juce::String& t)
    {
        if (t.trim().equalsIgnoreCase ("aus")) return sl->getMinimum();
        return t.replaceCharacter (',', '.').retainCharacters ("-0123456789.").getDoubleValue();
    };
    k.slider.updateText();
    k.slider.setMouseClickGrabsKeyboardFocus (false);
    k.slider.setTitle (name);
    k.slider.setHelpText (tip);
    allKnobs.push_back (&k);
}

void SpatzelinoStageEditor::setupToggle (Toggle& t, const char* id, const juce::String& name, const juce::String& tip)
{
    t.button.setButtonText (name);
    t.button.setTooltip (tip);
    t.paramId = id;
    t.button.setTitle (name);
    t.button.setHelpText (tip);
    t.button.setMouseClickGrabsKeyboardFocus (false);
    t.button.setClickingTogglesState (true);
    t.button.setColour (juce::TextButton::buttonOnColourId, accent.darker (0.2f));
    t.button.setColour (juce::TextButton::buttonColourId, stageFloor);
    addAndMakeVisible (t.button);
    t.att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, t.button);
}

void SpatzelinoStageEditor::setupChoice (Choice& c, const char* id, const juce::String& name, const juce::String& tip)
{
    if (auto* choiceParam = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id)))
        c.box.addItemList (choiceParam->choices, 1);
    c.box.setTooltip (tip);
    c.paramId = id;
    c.box.setTitle (name);
    c.box.setHelpText (tip);
    c.box.setMouseClickGrabsKeyboardFocus (false);
    addAndMakeVisible (c.box);
    c.label.setText (name, juce::dontSendNotification);
    c.label.setColour (juce::Label::textColourId, textColour.withAlpha (0.7f));
    c.label.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (c.label);
    c.att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id, c.box);
}

void SpatzelinoStageEditor::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent == &stage || stage.isParentOf (e.eventComponent)) lastKeyTarget = &stage;
    if (e.eventComponent == &perspective) lastKeyTarget = &perspective;
    if (! e.mods.isPopupMenu())
        return;
    for (auto* k : allKnobs)
        if (e.eventComponent == &k->slider)
        {
            showMidiMenu (k->slider, k->paramId);
            return;
        }
}

void SpatzelinoStageEditor::showMidiMenu (juce::Slider& s, const juce::String& paramId)
{
    juce::PopupMenu m;
    const int cc = proc.getMidiCcFor (paramId);
    m.addSectionHeader ("MIDI-Fernsteuerung");
    m.addItem (1, proc.getMidiLearnParam() == paramId ? T ("Warte auf MIDI-Regler… (abbrechen)") : T ("MIDI lernen (Regler am Controller bewegen)"));
    m.addItem (2, cc >= 0 ? "Zuordnung CC " + juce::String (cc) + T (" löschen") : T ("Keine Zuordnung"), cc >= 0);
    m.addSeparator();
    m.addItem (3, T ("Hinweis: In Cubase eine MIDI-Spur auf den MIDI-Eingang dieses Plugins routen"), false);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&s), [safe = juce::Component::SafePointer<SpatzelinoStageEditor> (this), this, paramId] (int r)
    {
        if (safe == nullptr || r == 0) return;   // editor closed while the menu was open
        if (r == 1)
        {
            if (proc.getMidiLearnParam() == paramId) proc.cancelMidiLearn();
            else proc.startMidiLearn (paramId);
        }
        if (r == 2) proc.clearMidiFor (paramId);
    });
}

void SpatzelinoStageEditor::setupGroupPage()
{
    for (auto [sl, lb, name, lo, hi] : { std::tuple { &groupLevel, &groupLevelLabel, "Gruppen-Pegel", -80.0, 12.0 },
                                         std::tuple { &groupSend, &groupSendLabel, "Gruppen-Hall", -24.0, 12.0 } })
    {
        sl->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        sl->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 20);
        sl->setRange (lo, hi, 0.1);
        sl->setSkewFactorFromMidPoint (lo < -60.0 ? -12.0 : -6.0);
        sl->setDoubleClickReturnValue (true, 0.0);
        sl->textFromValueFunction = [lo] (double v) { return v <= lo + 0.05 && lo < -60.0 ? juce::String ("Aus") : num (v, 1) + " dB"; };
        sl->valueFromTextFunction = [lo] (const juce::String& t) { return t.trim().equalsIgnoreCase ("aus") ? lo : t.replaceCharacter (',', '.').retainCharacters ("-0123456789.").getDoubleValue(); };
        sl->updateText();
        sl->setColour (juce::Slider::rotarySliderFillColourId, accent);
        sl->setColour (juce::Slider::textBoxOutlineColourId, stageLines);
        sl->setTitle (T (name));
        sl->setMouseClickGrabsKeyboardFocus (false);
        lb->setText (T (name), juce::dontSendNotification);
        lb->setJustificationType (juce::Justification::centred);
        lb->setFont (juce::FontOptions (12.5f));
        addChildComponent (*sl);
        addChildComponent (*lb);
    }
    groupLevel.setTooltip (T ("Pegel der ganzen Gruppe (Direktsignal, Reflexionen und Hall aller Mitglieder)"));
    groupSend.setTooltip (T ("Alle Hall-Sends der Mitglieder gemeinsam lauter / leiser. Ein Send auf „Aus“ bleibt aus."));
    // the group fader is also a parameter of every member ("Group Level" / "Group Reverb Send"):
    // moving it here writes automation on THIS track (Touch/Latch/Write), the others follow
    auto groupParam = [this] (juce::Slider& sl, const char* id, bool level)
    {
        sl.onDragStart = [this, id] { if (auto* prm = proc.apvts.getParameter (id)) prm->beginChangeGesture(); };
        sl.onDragEnd = [this, id] { if (auto* prm = proc.apvts.getParameter (id)) prm->endChangeGesture(); };
        sl.onValueChange = [this, &sl, id, level]
        {
            const int g = proc.getGroup();
            if (g <= 0) return;
            const float v = (float) sl.getValue();
            if (level) Shm::region().group[g].levelDb.store (v); else Shm::region().group[g].sendDb.store (v);
            if (auto* prm = proc.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
        };
    };
    groupParam (groupLevel, "grpLevel", true);
    groupParam (groupSend, "grpSend", false);
    groupInfo.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    groupInfo.setColour (juce::Label::textColourId, textColour);
    groupInfo.setJustificationType (juce::Justification::topLeft);
    addChildComponent (groupInfo);
    auto setupB = [this] (juce::TextButton& b, const char* text, const char* tip)
    {
        setupButton (b, T (text), T (tip));
        b.setVisible (false);
    };
    setupB (groupMute, "M", "Ganze Gruppe stumm");
    setupB (groupSolo, "S", "Ganze Gruppe solo");
    setupB (groupCollapse, "Einklappen", "Gruppe in beiden Ansichten als ein Objekt zeigen");
    setupB (groupRename, "Umbenennen…", "Namen der Gruppe ändern");
    setupB (groupDissolve, "Auflösen", "Alle Mitglieder verlassen die Gruppe (Positionen bleiben)");
    for (auto* b : { &groupMute, &groupSolo, &groupCollapse }) b->setClickingTogglesState (true);
    groupMute.onClick = [this]
    {
        if (proc.getGroup() <= 0) return;
        Shm::region().group[proc.getGroup()].mute.store (groupMute.getToggleState() ? 1 : 0);
        proc.setParameterValue ("grpMute", groupMute.getToggleState() ? 1.0f : 0.0f);
    };
    groupSolo.onClick = [this] { if (proc.getGroup() > 0) Shm::region().group[proc.getGroup()].solo.store (groupSolo.getToggleState() ? 1 : 0); };
    groupCollapse.onClick = [this] { if (proc.getGroup() > 0) Shm::region().group[proc.getGroup()].collapsed.store (groupCollapse.getToggleState() ? 1 : 0); };
    groupRename.onClick = [this]
    {
        const int g = proc.getGroup();
        if (g <= 0) return;
        auto* w = new juce::AlertWindow (T ("Gruppe umbenennen"), T ("Name der Gruppe:"), juce::MessageBoxIconType::QuestionIcon);
        w->addTextEditor ("name", Shm::groupName (g));
        w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Abbrechen", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([w, g] (int res)
        {
            if (res == 1 && w->getTextEditorContents ("name").trim().isNotEmpty()) Shm::writeGroupName (g, w->getTextEditorContents ("name").trim());
        }), true);
    };
    for (int i = 0; i < Look::numGroupColours; ++i)
    {
        auto* b = groupSwatches.add (new juce::TextButton());
        b->setColour (juce::TextButton::buttonColourId, Look::groupPalette (i));
        b->setTooltip (T ("Farbe für alle Spuren dieser Gruppe"));
        b->setTitle (T ("Gruppenfarbe ") + juce::String (i + 1));
        b->setMouseClickGrabsKeyboardFocus (false);
        b->getProperties().set ("swatch", true);
        b->onClick = [this, i] { setGroupColour (Look::groupPalette (i)); };
        addChildComponent (b);
    }
    setupB (groupWheel, "Farbrad…", "Jede beliebige Farbe genau wählen");
    groupWheel.onClick = [this]
    {
        const int g = proc.getGroup();
        if (g <= 0) return;
        auto wheelComp = std::make_unique<ColourWheel> (groupColour (g));
        juce::Component::SafePointer<SpatzelinoStageEditor> safe (this);   // (MSVC: no 'this' in a nested init-capture)
        wheelComp->onChange = [safe] (juce::Colour c) { if (safe != nullptr) safe->setGroupColour (c); };
        juce::CallOutBox::launchAsynchronously (std::move (wheelComp), groupWheel.getScreenBounds(), nullptr);
    };
    groupColourLabel.setText (T ("Farbe der Gruppe"), juce::dontSendNotification);
    groupColourLabel.setFont (Look::font (12.0f, 1));
    groupColourLabel.setColour (juce::Label::textColourId, Look::C::muted);
    addChildComponent (groupColourLabel);
    groupDissolve.onClick = [this]
    {
        const int g = proc.getGroup();
        if (g <= 0) return;
        SharedStage::get().forEach ([g] (SpatzelinoStageProcessor* p) { if (p->getGroup() == g) p->setGroup (0); });
        auto& gi = Shm::region().group[g];
        gi.levelDb.store (0.0f); gi.sendDb.store (0.0f); gi.mute.store (0); gi.solo.store (0); gi.collapsed.store (0); gi.colour.store (0);
        Shm::writeGroupName (g, {});
        updateVisibility();
    };
}

void SpatzelinoStageEditor::setGroupColour (juce::Colour c)
{
    const int g = proc.getGroup();
    if (g <= 0) return;
    Shm::region().group[g].colour.store (c.withAlpha (1.0f).getARGB());   // all members, all programs
    stage.repaint();
    perspective.repaint();
    updateGroupPage();
}

void SpatzelinoStageEditor::updateGroupPage()
{
    const int g = proc.getGroup();
    if (g <= 0) return;
    const auto& gi = Shm::region().group[g];
    int members = 0;
    for (auto& s : Shm::region().slots) if (Shm::isAlive (s) && s.mode.load() == 0 && s.group.load() == g) ++members;
    const auto txt = Shm::groupName (g) + "\n" + juce::String (members) + T (members == 1 ? " Mitglied" : " Mitglieder");
    if (groupInfo.getText() != txt) groupInfo.setText (txt, juce::dontSendNotification);
    groupInfo.setColour (juce::Label::textColourId, groupColour (g));
    for (int i = 0; i < groupSwatches.size(); ++i)
        groupSwatches[i]->setToggleState (groupColour (g) == Look::groupPalette (i), juce::dontSendNotification);
    if (! groupLevel.isMouseButtonDown()) groupLevel.setValue (gi.levelDb.load(), juce::dontSendNotification);
    if (! groupSend.isMouseButtonDown())  groupSend.setValue (gi.sendDb.load(), juce::dontSendNotification);
    groupMute.setToggleState (gi.mute.load() != 0, juce::dontSendNotification);
    groupSolo.setToggleState (gi.solo.load() != 0, juce::dontSendNotification);
    groupCollapse.setToggleState (gi.collapsed.load() != 0, juce::dontSendNotification);
}

void SpatzelinoStageEditor::setupAutomationPage()
{
    setupChoice (lfoFade, "lfoFade", "LFO einblenden", T ("Die LFO-Tiefe wächst nach dem Start langsam an (nach Wiedergabe-Start oder LFO an; ein Zyklus-Sprung blendet nicht neu ein)"));
    setupChoice (lfoStart, "lfoStart", "LFO-Start", T ("Songposition: der LFO steht an jeder Stelle des Songs gleich. Wiedergabe-Start: beginnt bei jedem Start von vorne."));
    setupKnob (lfoSeed, "lfoSeed", "Zufall-Nr.", "", 0.0, T ("Nur Form „Zufall“: 0 = je Spur verschieden, 1–99 = fester Verlauf (in jeder Sitzung gleich, auch zwischen Spuren teilbar)"));
    setupToggle (morphOn, "morphOn", "Morph an", T ("Position kommt aus A und B, gesteuert vom Regler „Morph“ (eine Automationsspur statt fünf)"));
    setupKnob (morph, "morph", T ("A → B"), " %", 0.0, T ("0 % = Position A, 100 % = Position B. In Cubase automatisieren: z. B. Strophe hinten, Refrain vorne."));
    setupKnob (throwAmount, "throwAmount", T ("Throw-Stärke"), " dB", 12.0, T ("So viel lauter gehen die Hall-Sends beim Throw (höchstens +6 dB)"));
    setupToggle (followOn, "followOn", T ("Hüllkurve an"), T ("Die Lautstärke bewegt die Spur: laute Stellen nach vorne/hinten, zur Seite, höher oder breiter"));
    setupChoice (followTarget, "followTarget", T ("Bewegt"), T ("Was die Hüllkurve bewegt"));
    setupChoice (followSource, "followSource", "Quelle", T ("Diese Spur oder eine andere Spatzelino-Spur (z. B. Pad atmet mit der Kick)"));
    setupKnob (followAmount, "followAmount", T ("Stärke"), " %", -30.0, T ("Wie weit laute Stellen die Spur bewegen. Negativ bei Entfernung = laut kommt näher."));
    setupKnob (followAttack, "followAttack", "Anstieg", " ms", 10.0, T ("Wie schnell die Hüllkurve auf lauter reagiert"));
    setupKnob (followRelease, "followRelease", T ("Rückkehr"), " ms", 250.0, T ("Wie schnell die Spur danach zurückkehrt"));
    setupKnob (followThreshold, "followThreshold", "Schwelle", " dB", -40.0, T ("Unterhalb dieser Lautstärke bleibt die Spur an ihrem Platz"));

    setupKnob (inputBalance, "inputBalance", T ("Aufnahme-Pan"), " %", 0.0,
               T ("Wo die Aufnahme schon gepannt ist: wird ausgeglichen (Drehung des Stereobilds, energieerhaltend), dann zeigt „Pan“ die echte Position. 0 = aus (bit-perfekt)."));
    setupButton (measureInput, T ("Aufnahme einmessen"),
                 T ("Misst, wo die Aufnahme im Stereobild liegt, gleicht es aus und setzt Pan auf genau diese Stelle: der Klang bleibt gleich, die Anzeige stimmt, Pan bewegt ab jetzt von der echten Position aus."));
    measureInput.onClick = [this]
    {
        const auto im = proc.inputImage();
        if (! im.valid) { status.setText (T ("Aufnahme einmessen: erst abspielen (das Plugin muss Signal hören)."), juce::dontSendNotification); return; }
        const float q = std::round (im.centre * 1000.0f) / 10.0f;   // 0.1 % steps (the parameter resolution)
        SharedStage::get().commitUndoPoint();
        proc.setParameterValue ("inputBalance", q);
        proc.setParameterValue ("pan", q);
    };
    setupToggle (msDecode, "msDecode", "M/S-Aufnahme", T ("Die Aufnahme kommt von einem Mitte/Seite-Mikrofon (links = Mitte, rechts = Seite) und wird in links/rechts umgerechnet. Die Breite von 0 bis 200 % stellt „Breite“ ein."));
    setupChoice (reverbSound, "reverbSound", "Klang", T ("Nur „Faltung (berechnet)“. Natürlich: Hall, der sich wie ein echter Raum aufbaut und ausklingt. Klassisch: Klang der Versionen bis November 2026."));
    verbundSeite = std::make_unique<VerbundSeite> (proc);
    verbundSeite->melde = [this] (const juce::String& s) { status.setText (s, juce::dontSendNotification); };
    addChildComponent (*verbundSeite);
    setupToggle (voxLead, "voxLead", T ("Lead-Stimme"), T ("Diese Spur ist die Hauptstimme: Spuren mit „Platz für Gesang“ nehmen Hall und Reflexionen zurück, solange sie klingt"));
    setupKnob (voxDuck, "voxDuck", T ("Platz für Gesang"), " dB", 0.0, T ("So viel leiser werden Hall-Sends und Reflexionen DIESER Spur, solange eine Lead-Stimme klingt (30 ms rein, 400 ms zurück). 0 = aus."));
    setupChoice (throwTarget, "throwTarget", "Throw-Ziel", T ("Worauf der Throw geht: alle aktiven Sends oder nur der erste Hall-Return eines Typs (z. B. Effekt/Delay für ein Echo auf ein Wort)"));
    voxTitle.setText (T ("PLATZ FÜR GESANG"), juce::dontSendNotification);
    voxTitle.setFont (Look::font (12.0f, 2));
    voxTitle.setColour (juce::Label::textColourId, Look::C::accent);
    addAndMakeVisible (voxTitle);
    setupButton (morphSetA, T ("Jetzt = A"), T ("Die aktuelle Position (Pan, Entfernung, Höhe, Breite, Ausrichtung, Größe) als A speichern"));
    setupButton (morphSetB, T ("Jetzt = B"), T ("Die aktuelle Position als B speichern"));
    setupButton (morphLoadA, "Lade A", T ("Position A in die Regler laden (zum Nachbearbeiten: Morph aus, ändern, „Jetzt → A“)"));
    setupButton (morphLoadB, "Lade B", T ("Position B in die Regler laden"));
    setupButton (throwButton, "THROW", T ("Gedrückt halten: Hall-Sends lauter (z. B. Echo auf ein Wort). Schreibt in Cubase den Parameter „Reverb Throw“ (Touch/Latch/Write)."));
    setupButton (followPick, T ("Quelle wählen…"), T ("Welche andere Spur die Hüllkurve liefert"));
    setupButton (pathTemplate, T ("Vorlage…"), T ("Fertige Bewegungen: Kreis, Pendel, Vorbeiflug, Anflug, Acht, Spirale, Zickzack"));
    setupButton (pathGrid, T ("Raster…"), T ("Pfad auf Noten-Raster setzen: Eckpunkte genau auf 1/16, 1/8, 1/4 oder Takte (gleitend oder in Stufen)"));
    for (auto* l : { &morphTitle, &throwTitle, &followTitle })
    {
        l->setFont (Look::font (12.0f, 2));
        l->setColour (juce::Label::textColourId, Look::C::accent);
        addAndMakeVisible (*l);
    }
    morphTitle.setText (T ("MORPH A → B"), juce::dontSendNotification);
    throwTitle.setText ("HALL-THROW", juce::dontSendNotification);
    followTitle.setText (T ("HÜLLKURVE"), juce::dontSendNotification);

    morphSetA.onClick = [this] { SharedStage::get().commitUndoPoint(); proc.setMorphPoint (false); stage.repaint(); };
    morphSetB.onClick = [this] { SharedStage::get().commitUndoPoint(); proc.setMorphPoint (true); stage.repaint(); };
    morphLoadA.onClick = [this] { SharedStage::get().commitUndoPoint(); proc.setParameterValue ("morphOn", 0.0f); proc.recallMorphPoint (false); };
    morphLoadB.onClick = [this] { SharedStage::get().commitUndoPoint(); proc.setParameterValue ("morphOn", 0.0f); proc.recallMorphPoint (true); };
    // momentary: down = throw on, up = off, as ONE gesture (Cubase records exactly the held time)
    throwButton.onStateChange = [this]
    {
        auto* prm = proc.apvts.getParameter ("throwOn");
        if (prm == nullptr) return;
        const bool down = throwButton.isDown();
        if (down && ! throwHeld) { throwHeld = true; prm->beginChangeGesture(); prm->setValueNotifyingHost (1.0f); }
        else if (! down && throwHeld) { throwHeld = false; prm->setValueNotifyingHost (0.0f); prm->endChangeGesture(); }
    };
    followPick.onClick = [this] { showFollowSourceMenu(); };
    pathTemplate.onClick = [this] { showPathTemplateMenu(); };
    pathGrid.onClick = [this] { showPathGridMenu(); };
}

void SpatzelinoStageEditor::showFollowSourceMenu()
{
    juce::PopupMenu m;
    juce::StringArray names;
    auto& h = Shm::region();
    for (int i = 0; i < Shm::maxSlots; ++i)
        if (i != proc.getSlotIndex() && Shm::isAlive (h.slots[i]) && h.slots[i].mode.load() == 0)
            names.addIfNotAlreadyThere (Shm::readName (h.slots[i]));
    names.sort (true);
    const auto current = proc.getFollowSourceName();
    m.addSectionHeader (T ("Hüllkurve kommt von…"));
    for (int i = 0; i < names.size(); ++i) m.addItem (1 + i, names[i], true, names[i] == current);
    if (names.isEmpty()) m.addItem (999, T ("(keine andere Spatzelino-Spur aktiv)"), false);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&followPick), [safe = juce::Component::SafePointer<SpatzelinoStageEditor> (this), names] (int r)
    {
        if (safe == nullptr || r < 1 || r > names.size()) return;
        safe->proc.setFollowSourceName (names[r - 1]);
        safe->proc.setParameterValue ("followSource", 1.0f);
        safe->proc.setParameterValue ("followOn", 1.0f);
    });
}

void SpatzelinoStageEditor::showPathTemplateMenu()
{
    juce::PopupMenu m;
    const auto names = Motion::templateNames();
    for (int i = 0; i < names.size(); ++i) m.addItem (1 + i, names[i]);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&pathTemplate), [safe = juce::Component::SafePointer<SpatzelinoStageEditor> (this)] (int r)
    {
        if (safe == nullptr || r < 1) return;
        auto& pr = safe->proc;
        const int which = r - 1;
        SharedStage::get().commitUndoPoint();
        pr.setPath (Motion::makeTemplate (which, pr.apvts.getRawParameterValue ("pan")->load() / 100.0f,
                                          pr.apvts.getRawParameterValue ("distance")->load() / 100.0f), Motion::templateAxes (which));
        pr.setParameterValue ("pathMode", Motion::templatePlaysOnce (which) ? 2.0f : 0.0f);
        pr.setParameterValue ("pathOn", 1.0f);
        safe->stage.repaint();
    });
}

void SpatzelinoStageEditor::showPathGridMenu()
{
    juce::PopupMenu m;
    const bool has = ! proc.getPath().empty();
    struct G { const char* name; double beats; };
    static const G grids[] = { { "1/16", 0.25 }, { "1/8", 0.5 }, { "1/4", 1.0 }, { "1/2", 2.0 }, { "1 Takt", -1.0 } };
    m.addSectionHeader (T ("Eckpunkte genau auf das Raster (gleitend)"));
    for (int i = 0; i < 5; ++i) m.addItem (1 + i, grids[i].name, has);
    m.addSectionHeader (T ("In Stufen (springt auf jedem Rasterpunkt)"));
    for (int i = 0; i < 5; ++i) m.addItem (11 + i, juce::String (grids[i].name) + T (" Stufen"), has);
    if (! has) m.addItem (99, T ("(erst einen Pfad zeichnen, aufnehmen oder eine Vorlage wählen)"), false);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&pathGrid), [safe = juce::Component::SafePointer<SpatzelinoStageEditor> (this)] (int r)
    {
        if (safe == nullptr || r < 1 || r == 99) return;
        auto& pr = safe->proc;
        const bool held = r >= 11;
        const int i = juce::jlimit (0, 4, (held ? r - 11 : r - 1));
        const double bpb = juce::jmax (1.0, pr.beatsPerBarNow.load());
        const double gridBeats = juce::jmax (1.0e-3, grids[i].beats < 0.0 ? bpb : grids[i].beats);
        const double lenBeats = Motion::pathLengthBeats ((int) pr.apvts.getRawParameterValue ("pathLength")->load(), bpb);
        const int steps = juce::jlimit (1, 512, (int) std::round (lenBeats / gridBeats));
        SharedStage::get().commitUndoPoint();
        pr.setPath (Motion::quantisePath (pr.getPath(), steps, held), pr.getPathAxes());
        safe->stage.repaint();
    });
}

bool SpatzelinoStageEditor::isProfiMode() { return SharedStage::get().profiMode(); }
void SpatzelinoStageEditor::setProfiMode (bool on) { SharedStage::get().setProfiMode (on); }

const char* SpatzelinoStageEditor::categoryOf (Page pg)
{
    switch (pg)
    {
        case Page::position: case Page::height: case Page::distance: return "ORT";
        case Page::width: case Page::extras:                         return "KLANG";
        case Page::motion: case Page::morph: case Page::follow:      return "BEWEGUNG";
        case Page::reverb: case Page::hallFx:                        return "HALL";
        case Page::group:                                            return "GRUPPE";
        case Page::verbund:                                          return "SONG";
        case Page::bus: case Page::sync: case Page::returnExtras:    return "KANAL";
        case Page::room: case Page::engine:                          return "RAUM";
        case Page::preview:                                          break;
    }
    return "";
}

std::vector<SpatzelinoStageEditor::Page> SpatzelinoStageEditor::pagesFor (int m, bool profi) const
{
    if (m == SpatzelinoStageProcessor::modeTrack)
    {
        // grouped like folders: ORT | KLANG | BEWEGUNG | HALL | GRUPPE (see categoryOf)
        auto v = profi ? std::vector<Page> { Page::position, Page::height, Page::distance, Page::width, Page::extras,
                                             Page::motion, Page::morph, Page::follow, Page::reverb, Page::hallFx, Page::verbund }
                       : std::vector<Page> { Page::position, Page::reverb, Page::verbund };
        if (proc.getGroup() > 0) v.push_back (Page::group);   // only for tracks in a group
        return v;
    }
    if (m == SpatzelinoStageProcessor::modeRoom)
        return profi ? std::vector<Page> { Page::bus, Page::sync, Page::returnExtras, Page::room, Page::engine }
                     : std::vector<Page> { Page::bus, Page::engine };
    return { Page::preview };
}

juce::StringArray SpatzelinoStageEditor::hiddenChangedSettings() const
{
    // settings that only the Profi pages show: which of them are away from their default?
    juce::StringArray out;
    if (isProfiMode()) return out;
    static const std::vector<std::pair<const char*, const char*>> trackIds {
        { "direction", "Ausrichtung" }, { "size", "Größe" }, { "radiation", "Abstrahlung" }, { "heightAmount", "Höhen-Stärke" },
        { "earScale", "Ohr-Anpassung" }, { "pseudoStereo", "Mono-Verbreiterung" }, { "bandWidthOn", "Breite pro Band" },
        { "profile", "Profil" }, { "keepLoudness", "Lautheit halten" }, { "erAmount", "Reflexionen" }, { "erOn", "Reflexionen" },
        { "airOn", "Luft" }, { "proximityOn", "Nähe-Wärme" }, { "presenceOn", "Präsenzverlust" }, { "transientOn", "Transienten" },
        { "narrowOn", "Schmaler fern" }, { "pathOn", "Pfad" }, { "lfoOn", "LFO" }, { "dopplerOn", "Doppler" },
        { "reverbTrim", "Hall-Anteil" }, { "reverbRouting", "Hall-Weg" }, { "monoBassOn", "Mono-Bass" }, { "phaseGuardOn", "Phasen-Schutz" },
        { "panLaw", "Pan-Gesetz" }, { "msDecode", "M/S-Aufnahme" } };
    static const std::vector<std::pair<const char*, const char*>> roomIds {
        { "roomMaterial", "Material" }, { "roomW", "Raumbreite" }, { "roomD", "Raumtiefe" }, { "roomH", "Raumhöhe" },
        { "distPre", "Pre-Delay-Kurve" }, { "distSend", "Send-Kurve" }, { "inputPreDelay", "Pre-Delay Sends" },
        { "syncBuffer", "Sync-Puffer" }, { "syncOffset", "Feinkorrektur" }, { "monoBassOn", "Mono-Bass" } };
    const auto& ids = proc.isTrackMode() ? trackIds : roomIds;
    if (! proc.isTrackMode() && ! proc.isRoomMode()) return out;
    for (auto& [id, name] : ids)
        if (auto* prm = proc.apvts.getParameter (id))
        {
            if (! proc.isTrackMode() && (juce::String (id).startsWith ("room")) && (int) proc.apvts.getRawParameterValue ("roomType")->load() != 4)
                continue;   // the room type sets them: only a custom room counts as changed
            if (std::abs (prm->getValue() - prm->getDefaultValue()) > 1.0e-4f)
                out.addIfNotAlreadyThere (T (name));
        }
    return out;
}

void SpatzelinoStageEditor::updateVisibility()
{
    const int m = proc.getMode();
    const bool track = m == SpatzelinoStageProcessor::modeTrack;
    const bool room = m == SpatzelinoStageProcessor::modeRoom;
    const bool preview = m == SpatzelinoStageProcessor::modePreview;
    const bool profi = isProfiMode();
    if (m != lastMode || profi != lastProfi || proc.getGroup() != lastOwnGroup)
    {
        lastOwnGroup = proc.getGroup();
        const auto keep = currentPage;
        lastMode = m;
        lastProfi = profi;
        pages = pagesFor (m, profi);
        currentPage = std::find (pages.begin(), pages.end(), keep) != pages.end() ? keep : pages.front();
        tabButtons.clear();
        for (auto pg : pages)
        {
            juce::String name;
            switch (pg)
            {
                case Page::position:     name = "Position"; break;
                case Page::group:        name = "Gruppe"; break;
                case Page::height:       name = T ("Höhe"); break;
                case Page::width:        name = "Breite"; break;
                case Page::distance:     name = "Entfernung"; break;
                case Page::motion:       name = "LFO & Pfad"; break;
                case Page::morph:        name = T ("Morph A → B"); break;
                case Page::follow:       name = T ("Hüllkurve"); break;
                case Page::reverb:       name = profi ? "Sends" : "Hall"; break;
                case Page::hallFx:       name = "Throw & Gesang"; break;
                case Page::verbund:      name = "Verbund"; break;
                case Page::extras:       name = "Mono & Phase"; break;
                case Page::bus:          name = profi ? "Bus" : T ("Bus & Raum"); break;
                case Page::room:         name = "Raum"; break;
                case Page::engine:       name = "Hall-Engine"; break;
                case Page::sync:         name = "Sync"; break;
                case Page::returnExtras: name = "Mono-Bass"; break;
                case Page::preview:      name = "Vorschau"; break;
            }
            auto* b = tabButtons.add (new juce::TextButton (name));
            b->setRadioGroupId (77);
            b->setClickingTogglesState (true);
            b->setColour (juce::TextButton::buttonColourId, background);
            b->setColour (juce::TextButton::buttonOnColourId, panelColour.brighter (0.15f));
            b->setToggleState (pg == currentPage, juce::dontSendNotification);
            b->setMouseClickGrabsKeyboardFocus (false);
            b->setTitle (T ("Seite ") + name);
            b->onClick = [this, pg] { currentPage = pg; updateVisibility(); };
            addAndMakeVisible (b);
        }
    }

    // hide everything in the panel, then show the current page
    for (auto* k : allKnobs) { k->slider.setVisible (false); k->label.setVisible (false); }
    for (auto* t : { &keepLoudness, &erOn, &airOn, &proximityOn, &presenceOn, &transientOn, &narrowOn, &reverbOff, &monoBassOn,
                     &bandOn, &mute, &solo, &pathOn, &lfoOn, &dopplerOn, &phaseGuard, &morphOn, &followOn, &voxLead, &msDecode })
        t->button.setVisible (false);
    for (auto* c : { &profile, &roomType, &syncBuffer, &radiationChoice, &pathLength, &pathMode, &lfoShape, &lfoRate, &bus, &roomMaterial, &engine, &busType, &routing, &panLaw,
                     &lfoFade, &lfoStart, &followTarget, &followSource, &throwTarget, &reverbSound })
    { c->box.setVisible (false); c->label.setVisible (false); }
    for (auto* b : { &drawPathButton, &recordPathButton, &clearPathButton, &loadIrButton, &morphSetA, &morphSetB, &morphLoadA, &morphLoadB,
                     &throwButton, &followPick, &pathTemplate, &pathGrid, &measureInput })
        b->setVisible (false);
    for (auto* l : { &morphTitle, &followTitle }) l->setVisible (false);   // these have their own page now
    for (auto* l : { &throwTitle, &voxTitle }) l->setVisible (currentPage == Page::hallFx);
    for (auto* c : std::initializer_list<juce::Component*> { &groupLevel, &groupSend, &groupLevelLabel, &groupSendLabel, &groupInfo,
                                                              &groupMute, &groupSolo, &groupCollapse, &groupRename, &groupDissolve, &groupWheel, &groupColourLabel })
        c->setVisible (currentPage == Page::group);
    verbundSeite->setVisible (currentPage == Page::verbund);
    for (auto* b : groupSwatches) b->setVisible (currentPage == Page::group);
    hint.setVisible (false);
    info.setVisible (false);
    warning.setVisible (false);

    auto showK = [] (std::initializer_list<Knob*> ks) { for (auto* k : ks) { k->slider.setVisible (true); k->label.setVisible (true); } };
    auto showT = [] (std::initializer_list<Toggle*> ts) { for (auto* t : ts) t->button.setVisible (true); };
    auto showC = [] (std::initializer_list<Choice*> cs) { for (auto* c : cs) { c->box.setVisible (true); c->label.setVisible (true); } };
    juce::String hintText;

    switch (currentPage)
    {
        case Page::position:
            if (profi) { showK ({ &pan, &distance, &height, &width, &direction, &size, &level }); showC ({ &radiationChoice }); }
            else       showK ({ &pan, &distance, &height, &width, &level });
            showT ({ &mute, &solo });
            if (! profi)
                hintText = T ("Einfach: Position, Breite und Pegel. Alles Weitere (Ausrichtung, Entfernungs-Feinheiten, Bewegung, Extras) unter „Profi“.");
            break;
        case Page::group:
            updateGroupPage();
            hintText = T ("Gruppe: Pegel, Mute/Solo und Hall-Sends gelten für alle Mitglieder (auch in anderen Programmen). "
                          "Bewegen und Drehen eines Mitglieds bewegt die ganze Gruppe. Alle Mitglieder haben die Farbe der Gruppe.");
            break;
        case Page::height:
            showK ({ &height, &heightAmount, &earScale });
            hintText = T ("Höhe wirkt über die Klangfarbe, wie die Ohrmuschel sie formt (Kerbe ~6–10 kHz, „Oben“-Band 8 kHz): "
                          "identisch auf L und R, monosicher, Lautheit bleibt gleich. Am besten bei hellen Klängen (Becken, Gesang, Streicher) – "
                          "Bass und dumpfe Klänge kann man kaum hochstellen (Markierung ~). In der Ich-Perspektive direkt ziehen.");
            break;
        case Page::width:    showK ({ &pseudo, &widthLow, &widthMid, &widthHigh, &xoverLow, &xoverHigh, &inputBalance }); showT ({ &bandOn });
                             measureInput.setVisible (true); break;
        case Page::distance: showC ({ &profile }); showK ({ &reflections });
                             showT ({ &keepLoudness, &erOn, &airOn, &proximityOn, &presenceOn, &transientOn, &narrowOn }); break;
        case Page::motion:
            showT ({ &pathOn, &lfoOn, &dopplerOn }); showC ({ &pathLength, &pathMode, &lfoShape, &lfoRate });
            showK ({ &lfoPanDepth, &lfoDistDepth, &lfoHeightDepth, &lfoPhase, &dopplerAmount, &lfoSeed });
            showC ({ &lfoFade, &lfoStart });
            for (auto* b : { &drawPathButton, &recordPathButton, &clearPathButton, &pathTemplate, &pathGrid }) b->setVisible (true);
            break;
        case Page::morph:
            showT ({ &morphOn }); showK ({ &morph });
            for (auto* b : { &morphSetA, &morphSetB, &morphLoadA, &morphLoadB }) b->setVisible (true);
            hintText = T ("Zwei Positionen, ein Regler: 1. Spur hinstellen, „Jetzt = A“. 2. Woanders hinstellen, „Jetzt = B“. 3. „Morph an“ – der Regler „A → B“ "
                          "fährt zwischen beiden (Pan, Entfernung, Höhe, Breite, Ausrichtung, Größe). In Cubase nur diesen einen Regler automatisieren, "
                          "z. B. Strophe hinten, Refrain vorne. Zum Ändern: „Lade A/B“, verschieben, wieder „Jetzt = A/B“.");
            break;
        case Page::follow:
            showT ({ &followOn }); showK ({ &followAmount, &followAttack, &followRelease, &followThreshold });
            showC ({ &followTarget, &followSource });
            followPick.setVisible (true);
            hintText = T ("Die Lautstärke bewegt die Spur: laute Stellen rücken näher (Stärke negativ bei „Entfernung“), zur Seite, höher oder machen breiter. "
                          "Quelle „Andere Spur“: z. B. ein Pad, das mit der Kick atmet. Unter der Schwelle bleibt die Spur an ihrem Platz.");
            break;
        case Page::hallFx:
            showT ({ &voxLead }); showK ({ &throwAmount, &voxDuck }); showC ({ &throwTarget });
            throwButton.setVisible (true);
            hintText = T ("Throw: gedrückt halten = Hall-Echo auf ein Wort (in Cubase mit Touch/Latch aufnehmen). Ziel „Effekt / Delay“ schickt nur in den Delay-Return. "
                          "Platz für Gesang: Gesangsspur als „Lead-Stimme“ markieren; auf den anderen Spuren einstellen, um wie viel dB ihr Hall und ihre "
                          "Reflexionen zurückgehen, solange die Stimme klingt.");
            break;
        case Page::reverb:
            if (profi) { showK ({ &sendA, &sendB, &sendC, &sendD, &sendE, &sendF, &sendG, &sendH, &reverbTrim }); showC ({ &routing }); }
            else
            {
                Knob* sends[] = { &sendA, &sendB, &sendC, &sendD, &sendE, &sendF, &sendG, &sendH };
                int alive = 0;
                for (int b = 0; b < Shm::numBuses; ++b)
                    if (Shm::busAlive (b)) { sends[b]->slider.setVisible (true); sends[b]->label.setVisible (true); ++alive; }
                if (alive == 0)
                    hintText = T ("Noch kein Hall-Return aktiv. „Prüfen“ › „Assistent starten“ erklärt, wie du in Cubase einen Hall-Kanal anlegst.");
            }
            showT ({ &reverbOff });
            break;
        case Page::verbund: break;
        case Page::extras:
            showT ({ &monoBassOn, &phaseGuard, &msDecode }); showK ({ &monoBassFreq, &phaseThreshold }); showC ({ &panLaw });
            hintText = T ("Mono-Bass: Tiefen mittig, Mono-Summe bleibt. Phasen-Schutz: polt gegenphasige Bänder um. Pan-Gesetz: „0 dB Mitte“ = bit-perfekt.");
            break;
        case Page::bus:
            showC ({ &bus, &busType });
            if (profi) showK ({ &distPre, &distSend, &preNear, &preFar, &inputPre, &roomGain });
            else       { showC ({ &roomType }); showK ({ &preNear, &preFar, &roomGain }); }
            info.setVisible (true);
            break;
        case Page::room:
            showC ({ &roomType, &roomMaterial }); showK ({ &roomW, &roomD, &roomH }); info.setVisible (true);
            hintText = T ("Raum für die frühen Reflexionen aller Spuren, die hierhin senden (nur bei Bus-Typ Raum oder Hall), "
                          "für die Ich-Perspektive (Bus A) und für die berechnete Faltung.");
            break;
        case Page::engine:
            showC ({ &engine, &reverbSound }); loadIrButton.setVisible (true); info.setVisible (true);
            hintText = T ("Externer Hall: danach deinen Hall (z. B. Valhalla, 100 % Wet, Pre-Delay 0). Faltung (berechnet): eingebauter Hall aus Raumgröße und "
                          "Material (Eyring-Formel, Luftdämpfung nach ISO 9613-1). Faltung (IR-Datei): gemessener echter Raum, z. B. aus der freien OpenAIR-Bibliothek.");
            break;
        case Page::sync:
            showC ({ &syncBuffer }); showK ({ &syncOffset });
            hintText = T ("Der Hall folgt der Song-Position sample-genau, wenn Cubase die Spuren zuerst berechnet. Dafür in Cubase auf einer der Spuren einen Send auf diesen Kanal anlegen und ausgeschaltet lassen, das genügt. "
                          "Die Latenz ist mindestens ein Audio-Block.");
            break;
        case Page::returnExtras:
            showT ({ &monoBassOn }); showK ({ &monoBassFreq });
            hintText = T ("Mono-Bass auf dem Hall: Hall-Tiefen mittig, sauberer Bass im Mix.");
            break;
        case Page::preview:
            showK ({ &crossfeed });
            warning.setVisible (true);
            break;
    }
    hint.setText (hintText, juce::dontSendNotification);
    hint.setVisible (hintText.isNotEmpty());

    for (auto* b : { &stageMenuButton, &scenesButton, &undoButton, &redoButton, &snapButton, &viewButton })
        b->setVisible (! preview);
    presetButton.setVisible (track && profi);
    compareMatch.button.setVisible (track);
    levelButton.setVisible (! preview);
    levelButton.setToggleState (profi, juce::dontSendNotification);
    levelButton.setButtonText (profi ? "Profi" : "Einfach");
    levelButton.setTitle (profi ? "Ansicht: Profi" : "Ansicht: Einfach");
    (void) room;
    resized();
    repaint();
}

void SpatzelinoStageEditor::showResult (const juce::String& title, int matched, const juce::StringArray& unmatched)
{
    juce::String text = juce::String (matched) + T (" Spur(en) platziert.");
    if (! unmatched.isEmpty())
        text << T ("\n\nNicht zugeordnet (unverändert): ") << unmatched.joinIntoString (", ");
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, title, text);
}

void SpatzelinoStageEditor::setLayout (int l)
{
    layout = juce::jlimit (0, 2, l);
    proc.apvts.state.setProperty ("viewLayout", layout, nullptr);
    if (stage.getView() != StageView::View::stage) stage.setView (StageView::View::stage);
    resized();
    repaint();
}

void SpatzelinoStageEditor::showViewMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Perspektive");
    m.addItem (11, T ("Geteilt: von oben + Ich-Perspektive"), true, layout == layoutSplit && stage.getView() == StageView::View::stage);
    m.addItem (12, T ("Von oben (Vogelperspektive)"), true, layout == layoutBird && stage.getView() == StageView::View::stage);
    m.addItem (13, T ("Ich-Perspektive (180°, Höhe)"), true, layout == layoutFirstPerson && stage.getView() == StageView::View::stage);
    m.addSeparator();
    m.addSectionHeader ("Analyse");
    m.addItem (1, T ("Bühne"), true, stage.getView() == StageView::View::stage);
    m.addItem (2, "Mix-Analyse", true, stage.getView() == StageView::View::analysis);
    m.addItem (3, "Spektrum / Panorama dieser Spur", proc.isTrackMode(), stage.getView() == StageView::View::spectrum);
    m.addItem (5, T ("Hall-Matrix (alle Spuren × Busse)"), true, stage.getView() == StageView::View::matrix);
    m.addSeparator();
    m.addItem (4, T ("Überdeckungen anzeigen"), true, SharedStage::get().showOverlap.load());
    m.addItem (6, T ("Gemessenes Stereobild anzeigen (Aufnahme gestrichelt, Ergebnis als Band)"), true, SharedStage::get().showImages.load());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&viewButton), [safe = juce::Component::SafePointer<SpatzelinoStageEditor> (this), this] (int r)
    {
        if (safe == nullptr || r == 0) return;   // editor closed while the menu was open
        if (r >= 11 && r <= 13) { setLayout (r == 11 ? layoutSplit : r == 12 ? layoutBird : layoutFirstPerson); return; }
        if (r == 1) stage.setView (StageView::View::stage);
        if (r == 2) stage.setView (StageView::View::analysis);
        if (r == 3) stage.setView (StageView::View::spectrum);
        if (r == 5) stage.setView (StageView::View::matrix);
        resized();
        if (r == 4) SharedStage::get().showOverlap.store (! SharedStage::get().showOverlap.load());
        if (r == 6) { SharedStage::get().showImages.store (! SharedStage::get().showImages.load()); stage.repaint(); perspective.repaint(); }
    });
}

void SpatzelinoStageEditor::showStageMenu (bool scenesOnly)
{
    juce::PopupMenu templates, saveScene, recallScene, morph, oscMenu;
    const auto names = StageTemplates::names();
    for (int i = 0; i < names.size(); ++i)
        templates.addItem (100 + i, names[i]);
    for (int sIdx = 1; sIdx <= Shm::numScenes; ++sIdx)
    {
        saveScene.addItem (300 + sIdx, "Szene " + juce::String (sIdx) + (SharedStage::get().sceneHasData (sIdx) ? T (" (überschreiben)") : juce::String()));
        recallScene.addItem (400 + sIdx, "Szene " + juce::String (sIdx), SharedStage::get().sceneHasData (sIdx), Shm::region().activeScene.load() == sIdx);
    }
    const float morphMs = Shm::region().sceneMorphMs.load();
    const float morphBars = Shm::region().sceneMorphBars.load();
    int idx = 0;
    for (float t : { 0.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 8000.0f })
        morph.addItem (500 + idx++, t < 1.0f ? T ("Sofort") : (t < 1000.0f ? juce::String (t / 1000.0f, 2) : juce::String (juce::roundToInt (t / 1000.0f))) + " s", true, morphBars <= 0.0f && std::abs (morphMs - t) < 1.0f);
    morph.addSeparator();
    morph.addSectionHeader (T ("Im Songtempo"));
    idx = 0;
    for (float b : { 0.5f, 1.0f, 2.0f, 4.0f, 8.0f })
        morph.addItem (520 + idx++, b < 1.0f ? T ("½ Takt") : juce::String (juce::roundToInt (b)) + (b < 1.5f ? " Takt" : " Takte"), true, std::abs (morphBars - b) < 0.01f);
    morph.addSeparator();
    morph.addSectionHeader ("Verlauf");
    {
        const int curve = Shm::region().sceneMorphCurve.load();
        const char* curves[] = { "Weich (S-Kurve)", "Linear", "Schnell los, sanft an", "Sanft los, schnell an" };
        for (int c = 0; c < 4; ++c) morph.addItem (530 + c, T (curves[c]), true, curve == c);
    }
    juce::PopupMenu scope;
    {
        const int sc = Shm::region().sceneSaveScope.load();
        const char* scopes[] = { "Nur Position (Pan, Entfernung, Höhe)", "Position + Form (Breite, Ausrichtung, Größe)", "Alles (+ Hall-Sends, Pegel, Hall-Anteil)" };
        for (int c = 0; c < 3; ++c) scope.addItem (540 + c, T (scopes[c]), true, sc == c);
        scope.addSeparator();
        scope.addItem (549, T ("Gilt für das nächste Speichern; jede Szene merkt sich ihren Umfang"), false);
    }
    oscMenu.addItem (601, "OSC-Empfang", true, SharedStage::get().oscEnabled());
    oscMenu.addItem (602, "Port: " + juce::String (SharedStage::get().oscPortNumber()) + T (" ändern…"));
    oscMenu.addItem (603, "Status: " + SharedStage::get().oscStatus(), false);
    oscMenu.addItem (604, T ("Adressen: /spatzelino/<Spurname>/pan|distance|height|width|direction|mute|solo, /spatzelino/scene <1–8>"), false);

    juce::PopupMenu m;
    if (scenesOnly)
    {
        m.addSectionHeader ("Szenen (ganze Aufstellung je Songteil)");
        m.addSubMenu ("Speichern", saveScene);
        m.addSubMenu ("Abrufen", recallScene);
        m.addSeparator();
        m.addSectionHeader ("Einstellungen");
        m.addSubMenu (T ("Überblendung"), morph);
        m.addSubMenu (T ("Umfang beim Speichern"), scope);
        m.addSeparator();
        m.addItem (9, T ("Automation: Parameter „Scene“ einer Spur in Cubase automatisieren"), false);
    }
    else
    {
        juce::PopupMenu own, busTpl, files, drums, tools;
        own.addItem (820, T ("Aktuelle Bühne als Vorlage speichern…"));
        const auto stageFiles = userStages();
        if (! stageFiles.isEmpty()) own.addSectionHeader (T ("Laden (Spuren mit gleichem Namen; Strg+Z macht es rückgängig)"));
        for (int i = 0; i < stageFiles.size() && i < 60; ++i) own.addItem (830 + i, stageFiles[i].getFileNameWithoutExtension());
        const auto busNamesList = StageTemplates::busTemplateNames();
        for (int i = 0; i < busNamesList.size(); ++i)
            busTpl.addItem (700 + i, busNamesList[i]);
        busTpl.addSeparator();
        busTpl.addItem (799, T ("Ordnet nach Bus-Typ zu (Raum/Hall/Plate/Effekt) – Startwerte, keine Regeln"), false);
        files.addItem (1, T ("Bühne in Datei speichern…"));
        files.addItem (2, T ("Bühne aus Datei laden…"));
        drums.addItem (812, T ("Sicht des Schlagzeugers (Hi-Hat links, wie Superior Drummer)"), true, AutoSetup::drummerPerspective());
        drums.addItem (813, T ("Sicht des Publikums (Hi-Hat rechts)"), true, ! AutoSetup::drummerPerspective());
        tools.addItem (900, T ("Diagnose (Rechenlast, Automation, Hall-Returns)…"));
        tools.addSubMenu ("OSC-Fernsteuerung", oscMenu);
        {
            int alt = 0;
            SharedStage::get().forEach ([&alt] (SpatzelinoStageProcessor* p) { if (p->getKlangversion() < SpatzelinoStageProcessor::neuesteKlangversion) ++alt; });
            tools.addSeparator();
            tools.addItem (905, alt > 0 ? T ("Eingebauten Hall auf den neuen Klang umstellen (") + juce::String (alt) + T (" Fenster mit altem Klang)") : T ("Klangversion: überall die neueste"), alt > 0);
        }

        m.addSectionHeader ("Aufstellung");
        m.addSubMenu ("Vorlage anwenden", templates);
        m.addSubMenu (T ("Eigene Bühnen"), own);
        m.addSubMenu (T ("Hall-Vorlage (alle Spuren)"), busTpl);
        m.addSubMenu ("Datei", files);
        m.addSeparator();
        m.addSectionHeader ("Automatisch pannen");
        m.addItem (810, T ("Neue Spuren nach Namen pannen (nur links/rechts)"), true, AutoSetup::enabled());
        m.addItem (811, T ("Jetzt alle nach Namen pannen"));
        m.addSubMenu ("Schlagzeug-Perspektive", drums);
        m.addSeparator();
        m.addSectionHeader ("Auswahl");
        m.addItem (3, T ("Alle auswählen (Strg+A)"));
        m.addItem (4, "Auswahl sperren", stage.selectionSize() > 0);
        m.addItem (5, "Auswahl entsperren", stage.selectionSize() > 0);
        m.addItem (6, T ("Hörer zurücksetzen"));
        m.addSeparator();
        m.addSectionHeader ("Bearbeiten");
        m.addItem (7, T ("Rückgängig (Strg+Z)"), ! SharedStage::get().undoStack.empty());
        m.addItem (8, "Wiederholen (Strg+Y)", ! SharedStage::get().redoStack.empty());
        m.addSeparator();
        m.addSubMenu ("Werkzeuge", tools);
    }

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (scenesOnly ? &scenesButton : &stageMenuButton), [safe = juce::Component::SafePointer<SpatzelinoStageEditor> (this), this] (int r)
    {
        if (safe == nullptr || r == 0) return;   // editor closed while the menu was open
        if (r == 810) { AutoSetup::setEnabled (! AutoSetup::enabled()); if (AutoSetup::enabled()) AutoSetup::tick(); return; }
        if (r == 811) { AutoSetup::arrangeAllNow(); stage.repaint(); return; }
        if (r == 812 || r == 813) { AutoSetup::setDrummerPerspective (r == 812); return; }
        if (r == 900)
        {
            juce::CallOutBox::launchAsynchronously (std::make_unique<DiagnosisView> (safe->proc), safe->getScreenBounds().withSizeKeepingCentre (10, 10), nullptr);
            return;
        }
        if (r == 905)
        {
            SharedStage::get().commitUndoPoint();
            SharedStage::get().forEach ([] (SpatzelinoStageProcessor* p) { p->setKlangversion (SpatzelinoStageProcessor::neuesteKlangversion); });
            safe->status.setText (T ("Neuer Hallklang ist an. Zurück: Seite „Hall-Engine“, Klang „Klassisch“."), juce::dontSendNotification);
            return;
        }
        if (r == 820)
        {
            auto* w = new juce::AlertWindow (T ("Bühne speichern"), T ("Name der Vorlage (z. B. D∆RIO Ballade):"), juce::MessageBoxIconType::QuestionIcon);
            w->addTextEditor ("name", {});
            w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Abbrechen", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([w, safe] (int res)
            {
                const auto name = w->getTextEditorContents ("name").trim();
                if (res != 1 || name.isEmpty()) return;
                const bool ok = saveUserStage (name);
                if (safe != nullptr) safe->status.setText (ok ? T ("Bühne gespeichert: ") + name : T ("Bühne konnte nicht gespeichert werden."), juce::dontSendNotification);
            }), true);
            return;
        }
        if (r >= 830 && r < 890)
        {
            const auto files = userStages();
            if (r - 830 < files.size())
            {
                const auto res = loadUserStage (files[r - 830]);
                safe->status.setText (T ("Bühne geladen: ") + juce::String (res.first) + T (" Spuren gesetzt, ") + juce::String (res.second) + T (" ohne Eintrag (unverändert)."), juce::dontSendNotification);
                safe->stage.repaint();
            }
            return;
        }
        if (r >= 100 && r < 200)
        {
            const auto res = StageTemplates::apply (r - 100);
            showResult ("Vorlage: " + StageTemplates::names()[r - 100], res.matched, res.unmatched);
        }
        else if (r >= 700 && r < 790)
        {
            const auto res = StageTemplates::applyBusTemplate (r - 700);
            juce::String text = juce::String (res.tracks) + T (" Spur(en) eingestellt.");
            if (! res.missingTypes.isEmpty())
                text << T ("\n\nKein Hall-Return vom Typ: ") << res.missingTypes.joinIntoString (", ")
                     << T (" – diese Sends wurden ausgelassen. Bus-Typ im Hall-Return (Tab „Bus“) einstellen.");
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, T ("Hall-Vorlage: ") + StageTemplates::busTemplateNames()[r - 700], text);
        }
        else if (r > 300 && r <= 300 + Shm::numScenes) SharedStage::get().saveScene (r - 300);
        else if (r > 400 && r <= 400 + Shm::numScenes) SharedStage::get().recallScene (r - 400);
        else if (r >= 500 && r < 507)
        {
            const float times[] = { 0.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 8000.0f };
            Shm::region().sceneMorphMs.store (times[r - 500]);
            Shm::region().sceneMorphBars.store (0.0f);
        }
        else if (r >= 520 && r < 525)
        {
            const float bars[] = { 0.5f, 1.0f, 2.0f, 4.0f, 8.0f };
            Shm::region().sceneMorphBars.store (bars[r - 520]);
        }
        else if (r >= 530 && r < 534) Shm::region().sceneMorphCurve.store (r - 530);
        else if (r >= 540 && r < 543) Shm::region().sceneSaveScope.store (r - 540);
        else if (r == 601) SharedStage::get().setOsc (! SharedStage::get().oscEnabled(), SharedStage::get().oscPortNumber());
        else if (r == 602)
        {
            auto* w = new juce::AlertWindow ("OSC-Port", T ("UDP-Port für OSC-Nachrichten (1024–65535):"), juce::MessageBoxIconType::QuestionIcon);
            w->addTextEditor ("port", juce::String (SharedStage::get().oscPortNumber()));
            w->addButton ("OK", 1);
            w->addButton ("Abbrechen", 0);
            w->enterModalState (true, juce::ModalCallbackFunction::create ([w] (int res)
            {
                if (res == 1)
                    SharedStage::get().setOsc (SharedStage::get().oscEnabled(), w->getTextEditorContents ("port").getIntValue());
            }), true);
        }
        else if (r == 1)
        {
            chooser = std::make_unique<juce::FileChooser> (T ("Bühne speichern"), StageTemplates::defaultFolder().getChildFile ("Meine Bühne.spzstage"), "*.spzstage");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                [] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) StageTemplates::save (fc.getResult().withFileExtension ("spzstage")); });
        }
        else if (r == 2)
        {
            chooser = std::make_unique<juce::FileChooser> (T ("Bühne laden"), StageTemplates::defaultFolder(), "*.spzstage");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
            {
                if (fc.getResult().existsAsFile())
                {
                    const auto res = StageTemplates::load (fc.getResult());
                    showResult (T ("Bühne geladen: ") + fc.getResult().getFileNameWithoutExtension(), res.matched, res.unmatched);
                }
            });
        }
        else if (r == 3) stage.selectAll();
        else if (r == 4) stage.setSelectionLocked (true);
        else if (r == 5) stage.setSelectionLocked (false);
        else if (r == 6) { Shm::region().listenerX.store (0.0f); Shm::region().listenerY.store (0.0f); }
        else if (r == 7) SharedStage::get().undo();
        else if (r == 8) SharedStage::get().redo();
    });
}

void SpatzelinoStageEditor::showPresetMenu()
{
    juce::PopupMenu m;
    const auto names = SpatzelinoStageProcessor::builtInPresetNames();
    m.addSectionHeader ("Klang-Presets (Position bleibt)");
    for (int i = 0; i < names.size(); ++i)
        m.addItem (100 + i, names[i]);
    m.addSeparator();
    m.addItem (1, T ("Preset speichern…"));
    m.addItem (2, T ("Preset mit Position speichern…"));
    m.addItem (3, T ("Preset laden…"));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetButton), [safe = juce::Component::SafePointer<SpatzelinoStageEditor> (this), this] (int r)
    {
        if (safe == nullptr || r == 0) return;   // editor closed while the menu was open
        auto folder = StageTemplates::defaultFolder().getChildFile ("Presets");
        folder.createDirectory();
        if (r >= 100) proc.applyBuiltInPreset (r - 100);
        else if (r == 1 || r == 2)
        {
            const bool withPos = r == 2;
            chooser = std::make_unique<juce::FileChooser> (T ("Preset speichern"), folder.getChildFile (juce::File::createLegalFileName (proc.getDisplayName()) + ".spzpreset"), "*.spzpreset");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                [this, withPos] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) proc.savePreset (fc.getResult().withFileExtension ("spzpreset"), withPos); });
        }
        else if (r == 3)
        {
            chooser = std::make_unique<juce::FileChooser> (T ("Preset laden"), folder, "*.spzpreset");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
            {
                if (fc.getResult().existsAsFile() && ! proc.loadPreset (fc.getResult()))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Preset", T ("Die Datei ist kein Spatzelino-Preset."));
            });
        }
    });
}

void SpatzelinoStageEditor::timerCallback()
{
    if (proc.getMode() != lastMode || isProfiMode() != lastProfi)
    {
        const bool toRoom = proc.isRoomMode() && lastMode != SpatzelinoStageProcessor::modeRoom && lastMode >= 0;
        updateVisibility();
        // first switch to Hall-Return: the assistant opens by itself (once per instance)
        if (toRoom && ! (bool) proc.apvts.state.getProperty ("assistantShown", false))
        {
            proc.apvts.state.setProperty ("assistantShown", true, nullptr);   // automatically only once
            openAssistant();
        }
    }
    stage.setShownByEditor (stage.isVisible());
    if (proc.getGroup() != lastOwnGroup) updateVisibility();
    if (currentPage == Page::group) updateGroupPage();
    // setup check: count + colour of the button (4x per second is enough)
    {
        int mask = 0;
        for (int b = 0; b < Shm::numBuses; ++b) if (Shm::busAlive (b)) mask |= 1 << b;
        if (mask != lastBusMask) { lastBusMask = mask; if (currentPage == Page::reverb || currentPage == Page::bus) updateVisibility(); }
    }
    if (checkTicks++ % 20 == 0)   // the setup check once per second (and at once)
    {
        const auto issues = SetupCheck::run (proc, {});
        const int n = SetupCheck::countAtLeast (issues, SetupCheck::warning);
        const int sev = n == 0 ? 0 : SetupCheck::countAtLeast (issues, SetupCheck::problem) > 0 ? 2 : 1;
        if (n != checkCount || sev != checkSeverity)
        {
            checkCount = n; checkSeverity = sev;
            checkButton.setButtonText (n > 0 ? T ("Prüfen (") + juce::String (n) + ")" : T ("Prüfen: OK"));
            checkButton.setColour (juce::TextButton::buttonColourId, sev == 2 ? warnColour.darker (0.2f) : sev == 1 ? juce::Colour (0xff8a6420) : stageFloor);
        }
        // simple mode: hidden Profi settings that are active are named under the tabs
        const auto changed = hiddenChangedSettings();
        const auto txt = changed.isEmpty() ? juce::String() : T ("Profi-Einstellungen aktiv: ") + changed.joinIntoString (", ") + T ("  (anzeigen)");
        if (txt != profiHintButton.getButtonText()) profiHintButton.setButtonText (txt);
        profiHintButton.setVisible (txt.isNotEmpty());
    }
    {
        // overlay of the bird's-eye view opened / closed by a click -> new layout
        const bool overlay = stage.getView() != StageView::View::stage;
        if (overlay != lastOverlay) { lastOverlay = overlay; resized(); }
        // a path finished in one view ends the drawing mode in the other one as well
        const bool sd = stage.isDrawingPath(), fd = perspective.isDrawingPath();
        if (lastStageDrawing && lastFpDrawing && (sd != fd)) { stage.setDrawPath (false); perspective.setDrawPath (false); }
        lastStageDrawing = stage.isDrawingPath();
        lastFpDrawing = perspective.isDrawingPath();
        if (! heightCurveArea.isEmpty()) repaint (heightCurveArea.expanded (4));
    }
    for (auto* k : { &widthLow, &widthMid, &widthHigh })
        k->slider.setEnabled (proc.apvts.getRawParameterValue ("bandWidthOn")->load() > 0.5f);
    undoButton.setEnabled (! SharedStage::get().undoStack.empty());
    redoButton.setEnabled (! SharedStage::get().redoStack.empty());
    snapButton.setToggleState (SharedStage::get().snapToGrid.load(), juce::dontSendNotification);
    drawPathButton.setToggleState (stage.isDrawingPath() || perspective.isDrawingPath(), juce::dontSendNotification);
    recordPathButton.setToggleState (stage.isRecordingPath(), juce::dontSendNotification);

    // send knobs carry the names of the returns ("C · Vocal Plate"); missing returns are dimmed
    {
        Knob* sends[] = { &sendA, &sendB, &sendC, &sendD, &sendE, &sendF, &sendG, &sendH };
        for (int b = 0; b < Shm::numBuses; ++b)
        {
            const auto label = Shm::busLabel (b);
            if (sends[b]->label.getText() != label)
                sends[b]->label.setText (label, juce::dontSendNotification);
            sends[b]->label.setAlpha (Shm::busAlive (b) ? 1.0f : 0.45f);
            sends[b]->slider.setAlpha (Shm::busAlive (b) ? 1.0f : 0.55f);
        }
    }

    // MIDI-learn feedback in the knob labels
    for (auto* k : allKnobs)
    {
        const bool learning = proc.getMidiLearnParam() == k->paramId;
        k->label.setColour (juce::Label::textColourId, learning ? juce::Colour (0xffffa040) : (proc.getMidiCcFor (k->paramId) >= 0 ? accent.brighter (0.3f) : textColour));
    }

    juce::String text;
    const int rate = proc.currentSampleRate.load();
    const juce::String rateText = rate > 0 ? " | " + num (rate / 1000.0, rate % 1000 == 0 ? 0 : 1) + " kHz" : juce::String();
    if (proc.isRoomMode())
    {
        const char* busNames[] = { "A", "B", "C", "D", "E", "F", "G", "H" };
        const int b = juce::jlimit (0, Shm::numBuses - 1, (int) proc.apvts.getRawParameterValue ("bus")->load());
        if (proc.roomIsSecondary.load())
            text = T ("Achtung: Bus ") + busNames[b] + T (" hat schon einen aktiven Hall-Return. Diesen hier auf einen anderen Bus stellen.");
        else
        {
            static const char* syncText[] = { "wartet auf Signal", "sample-genau", "frei laufend (gestoppt)", "Ausweichmodus" };
            text = T ("Hall-Return ") + Shm::busLabel (b) + T (" – ") + juce::String (proc.roomConnectedTracks.load()) + T (" Spur(en) | Sync: ")
                 + (proc.roomSyncState.load() == 3 ? T ("Hall ") + num (1000.0 * proc.groessteVerspaetung() / juce::jmax (1, rate), 1) + T (" ms zu spät, siehe „Prüfen“")
                                                   : T (syncText[juce::jlimit (0, 3, proc.roomSyncState.load())])) + " | Latenz " + juce::String (proc.roomLatencyMs.load()) + " ms";
        }
        {
            // physics of the room: reverberation time (Sabine) and critical distance r_H = 0.057 sqrt(V / T)
            const float V = proc.apvts.getRawParameterValue ("roomW")->load() * proc.apvts.getRawParameterValue ("roomD")->load()
                          * proc.apvts.getRawParameterValue ("roomH")->load();
            const float T60 = juce::jmax (0.05f, proc.getRt60Mid());
            const float rH = 0.057f * std::sqrt (V / T60);
            juce::String infoText;
            if (currentPage == Page::bus)
                infoText = T ("Hallradius ") + num (rH, 1) + T (" m (Direkt = Hall)");
            else
                infoText = T ("Nachhallzeit (Eyring, 1 kHz): ") + num (proc.getRt60Mid(), 2) + T (" s | Hallradius: ") + num (rH, 1)
                         + T (" m | Impulsantwort: ") + (proc.getImpulseName().isEmpty() ? juce::String ("–") : proc.getImpulseName());
            info.setText (infoText, juce::dontSendNotification);
        }
    }
    else if (proc.isTrackMode())
    {
        if (proc.apvts.getRawParameterValue ("reverbOff")->load() > 0.5f) text = T ("Hall für diese Spur aus.");
        else if (proc.apvts.getRawParameterValue ("reverbRouting")->load() > 0.5f)
            text = T ("Hall über Cubase-Sends (nach Fader, Mute wirkt). Spatzelino schickt nichts zusätzlich.");
        else if (proc.sendingToRoom.load()) text = T ("Mit Hall-Return verbunden (Sends vor dem Cubase-Fader: Pegel hier fahren oder Plugin in einen Post-Fader-Insert ziehen).");
        else text = T ("Kein passender Hall-Return aktiv – nur Direktsignal und Reflexionen.");
        if (const auto rec = AutoSetup::describe (proc); rec.isNotEmpty()) text = rec + " | " + text;
        if (proc.isAutomatedNow())
            text = T ("Cubase-Automation bewegt diese Spur – zum Überschreiben in Cubase Touch, Latch oder Write wählen | ") + text;
        else if (proc.positionFromMorph())
            text = T ("Morph aktiv: Position kommt aus A/B (Regler „Morph“) – zum Verschieben „A/B laden“ | ") + text;
        if (proc.isMutedNow.load()) text << T (" | STUMM");
        if (proc.apvts.getRawParameterValue ("phaseGuardOn")->load() > 0.5f)
        {
            text << T (" | Phasen-Schutz:");
            const char* bandNames[] = { " Tief ", " Mitte ", " Hoch " };
            for (int bnd = 0; bnd < 3; ++bnd)
                text << bandNames[bnd] << num (proc.phaseBandCorr[bnd].load(), 2) << (proc.phaseBandFlipped[bnd].load() ? T (" (umgepolt)") : juce::String());
        }
    }
    else
        text = T ("Kopfhörer-Vorschau aktiv.");
    if (proc.isComparing())
    {
        const float gdb = proc.compareGainDb.load();
        text = T ("A/B: ORIGINAL") + (std::abs (gdb) > 0.05f ? T (" (Pegel angeglichen: ") + num (gdb, 1) + " dB)" : juce::String());
    }
    else if (proc.isTrackMode() && proc.isNeutral.load())
        text << T (" | Neutralstellung: bit-perfekt");
    if (proc.getMidiLearnParam().isNotEmpty())
        text = T ("MIDI lernen: Regler am Controller bewegen…");
    status.setText (text + rateText, juce::dontSendNotification);
    repaint (meterArea.expanded (30, 20));
}

void SpatzelinoStageEditor::paintOverChildren (juce::Graphics& g)
{
    // captions of the tab groups, with a fine line that spans the group
    g.setFont (Look::font (10.0f, 2));
    for (auto& grp : tabGroups)
    {
        if (grp.first.isEmpty()) continue;
        const auto r = grp.second.toFloat();
        const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), grp.first) + 8.0f;
        g.setColour (Look::C::muted);
        g.drawText (grp.first, r.withWidth (tw + 4.0f), juce::Justification::centredLeft);
        g.setColour (Look::C::line);
        if (r.getWidth() > tw + 10.0f) g.fillRect (r.getX() + tw, r.getCentreY(), r.getWidth() - tw, 1.0f);
    }
}

void SpatzelinoStageEditor::paint (juce::Graphics& g)
{
    // window: deep background with a faint violet glow at the top
    g.fillAll (background);
    g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.07f), (float) getWidth() * 0.3f, 0.0f, juce::Colours::transparentBlack,
                                             (float) getWidth() * 0.3f, (float) getHeight() * 0.45f, true));
    g.fillAll();
    // logo: word mark + mode
    {
        auto t = titleArea.withHeight (30).withY (9).toFloat();
        static const char* modeNames[] = { "STAGE", "HALL-RETURN", "VORSCHAU" };
        const juce::Font f1 (Look::font (19.0f, 2)), f2 (Look::font (12.0f, 1));
        juce::GlyphArrangement ga;
        g.setFont (f1);
        g.setColour (textColour);
        const juce::String word = "SPATZELINO";
        const float w1 = juce::GlyphArrangement::getStringWidth (f1, word) + 1.5f * (float) word.length();
        juce::AttributedString as;
        as.append (word, f1, textColour);
        g.drawFittedText (word, t.withWidth (juce::jmin (w1 + 10.0f, t.getWidth())).toNearestInt(), juce::Justification::centredLeft, 1, 0.55f);   // small windows: narrower, never under the buttons
        g.setFont (f2);
        g.setColour (accent);
        if (t.getWidth() > w1 + 60.0f) g.drawText (modeNames[juce::jlimit (0, 2, proc.getMode())], t.withTrimmedLeft (w1 + 4.0f), juce::Justification::centredLeft);
    }
    // cards: the views and the control panel
    Look::card (g, panelArea.toFloat(), 12.0f);

    const float c = proc.correlation.load();
    auto m = meterArea.toFloat();
    g.setColour (stageFloor);
    g.fillRoundedRectangle (m, 4.0f);
    const float cx = m.getCentreX();
    const float x = m.getX() + (c + 1.0f) * 0.5f * m.getWidth();
    g.setColour (c >= 0.0f ? juce::Colour (0xff5ccf7a) : warnColour);
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (std::min (cx, x), m.getY() + 3.0f, std::max (cx, x), m.getBottom() - 3.0f));
    g.setColour (textColour.withAlpha (0.6f));
    g.setFont (11.0f);
    g.drawText ("-1", meterArea.withWidth (20).translated (-22, 0), juce::Justification::centredRight);
    g.drawText ("+1", meterArea.withX (meterArea.getRight() + 2).withWidth (20), juce::Justification::centredLeft);
    g.drawText ("Korrelation", meterArea.translated (0, -15).withHeight (14), juce::Justification::centred);

    // height tab: the relative pinna filter of the current height (what is added to the sound)
    if (! heightCurveArea.isEmpty())
    {
        const auto r = heightCurveArea.toFloat();
        g.setColour (stageFloor);
        g.fillRoundedRectangle (r, 5.0f);
        const double sr = proc.currentSampleRate.load() > 0 ? (double) proc.currentSampleRate.load() : 48000.0;
        const float e = proc.effectiveHeight.load();
        auto plot = r.reduced (8.0f, 16.0f).withTrimmedBottom (4.0f);
        const float rangeDb = 15.0f;
        auto xOf = [&] (double f) { return plot.getX() + plot.getWidth() * (float) (std::log (f / 500.0) / std::log (20000.0 / 500.0)); };
        auto yOf = [&] (double db) { return plot.getCentreY() - plot.getHeight() * 0.5f * (float) juce::jlimit (-1.0, 1.0, db / rangeDb); };
        // the curve is designed only when height, strength, ear size, rate or size changed
        const float key[4] = { e, proc.apvts.getRawParameterValue ("heightAmount")->load() + 1000.0f * proc.apvts.getRawParameterValue ("earScale")->load(),
                               (float) sr, plot.getWidth() * 10000.0f + plot.getHeight() };
        if (! std::equal (key, key + 4, heightCurveKey))
        {
            std::copy (key, key + 4, heightCurveKey);
            HeightModel::Coeffs hc[HeightModel::numStages];
            HeightModel::makeStages (HeightModel::design (e, proc.apvts.getRawParameterValue ("heightAmount")->load() / 100.0f,
                                                          proc.apvts.getRawParameterValue ("earScale")->load() / 100.0f), sr, hc);
            HeightModel::CompGrid grid;
            HeightModel::makeGrid (grid, sr);
            const double comp = std::abs (e) < 1.0e-6f ? 1.0 : HeightModel::compensationGain (hc, grid);
            const double compDb = 20.0 * std::log10 (comp);
            heightCurve.clear();
            for (int i = 0; i <= 200; ++i)
            {
                const double f = 500.0 * std::pow (40.0, i / 200.0);
                if (f > 0.45 * sr) break;
                const auto pt = juce::Point<float> (xOf (f), yOf (HeightModel::magnitudeDb (hc, sr, f) + compDb));
                if (i == 0) heightCurve.startNewSubPath (pt); else heightCurve.lineTo (pt);
            }
        }
        g.setColour (stageLines);
        g.drawLine (plot.getX(), plot.getCentreY(), plot.getRight(), plot.getCentreY(), 0.8f);
        g.setFont (juce::FontOptions (10.0f));
        for (double f : { 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
        {
            g.setColour (stageLines.withAlpha (0.6f));
            g.drawLine (xOf (f), plot.getY(), xOf (f), plot.getBottom(), 0.5f);
            g.setColour (textColour.withAlpha (0.5f));
            g.drawText (f >= 1000 ? juce::String (juce::roundToInt (f / 1000.0)) + "k" : juce::String (juce::roundToInt (f)),
                        juce::Rectangle<float> (30.0f, 12.0f).withCentre ({ xOf (f), plot.getBottom() + 8.0f }), juce::Justification::centred);
        }
        const auto& curve = heightCurve;
        g.setColour ((e > 0.0f ? juce::Colour (0xff7fc8ff) : e < 0.0f ? juce::Colour (0xffd89a5a) : textColour).withAlpha (0.95f));
        g.strokePath (curve, juce::PathStrokeType (2.0f));
        g.setColour (textColour.withAlpha (0.7f));
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (T ("Klangfarbe durch Höhe ") + (e > 0 ? "+" : "") + juce::String (e, 1).replaceCharacter ('.', ',') + T ("°  (±15 dB)"),
                    r.reduced (8.0f, 2.0f).withHeight (14.0f), juce::Justification::centredLeft);
    }
}

void SpatzelinoStageEditor::resized()
{
    if (groesseMerken)
    {
        proc.apvts.state.setProperty ("fensterB", getWidth(), nullptr);
        proc.apvts.state.setProperty ("fensterH", getHeight(), nullptr);
    }
    auto area = getLocalBounds().reduced (10);
    auto top = area.removeFromTop (44);
    auto placeChoice = [] (Choice& c, juce::Rectangle<int> r)
    {
        c.label.setBounds (r.removeFromTop (14));
        c.box.setBounds (r.removeFromTop (24));
    };
    placeChoice (mode, top.removeFromRight (180).withTrimmedTop (2));
    top.removeFromRight (10);
    auto buttons = top.withTrimmedTop (16);
    checkButton.setBounds (buttons.removeFromRight (96));
    buttons.removeFromRight (4);
    levelButton.setBounds (buttons.removeFromRight (72));
    buttons.removeFromRight (10);
    snapButton.setBounds (buttons.removeFromRight (60));
    buttons.removeFromRight (4);
    redoButton.setBounds (buttons.removeFromRight (30));
    buttons.removeFromRight (4);
    undoButton.setBounds (buttons.removeFromRight (30));
    buttons.removeFromRight (6);
    viewButton.setBounds (buttons.removeFromRight (86));
    buttons.removeFromRight (6);
    scenesButton.setBounds (buttons.removeFromRight (84));
    buttons.removeFromRight (6);
    stageMenuButton.setBounds (buttons.removeFromRight (80));
    buttons.removeFromRight (6);
    if (presetButton.isVisible()) { presetButton.setBounds (buttons.removeFromRight (80)); buttons.removeFromRight (6); }
    titleArea = top.withRight (buttons.getRight()).withTrimmedLeft (6);

    status.setBounds (area.removeFromBottom (22));
    const bool preview = proc.getMode() == SpatzelinoStageProcessor::modePreview;
    auto panel = area.removeFromBottom (preview ? 150 : 200);
    auto tabs = area.removeFromBottom (46);
    area.removeFromBottom (4);
    heightCurveArea = {};
    viewsArea = area;
    {
        // views: bird's eye, first person (180 deg) or both side by side; the analysis and
        // spectrum overlays of the bird's-eye view always get the full width
        const bool overlay = stage.getView() != StageView::View::stage;
        const int lay = (preview || overlay) ? layoutBird : layout;
        if (lay == layoutSplit)
        {
            auto left = area.removeFromLeft (juce::roundToInt ((float) area.getWidth() * 0.42f));
            area.removeFromLeft (6);
            stage.setBounds (left);
            perspective.setBounds (area);
        }
        else if (lay == layoutFirstPerson)
            perspective.setBounds (area);
        else
            stage.setBounds (area);
        stage.setVisible (lay != layoutFirstPerson);
        perspective.setVisible (lay != layoutBird);
    }
    for (auto* pnl : { (juce::Component*) checkPanel.get(), (juce::Component*) assistantPanel.get() })
        if (pnl != nullptr)
            pnl->setBounds (viewsArea.withSizeKeepingCentre (juce::jmin (760, viewsArea.getWidth()), juce::jmin (viewsArea.getHeight(), 420)));
    {
        // up to 9 tabs (Profi with a group): narrower so the amber Profi hint still fits
        // tabs in groups ("folders") with a caption above each group: ORT | KLANG | BEWEGUNG | HALL | GRUPPE
        tabGroups.clear();
        auto captions = tabs.removeFromTop (14);
        int groups = 0;
        for (int i = 0; i < tabButtons.size() && i < (int) pages.size(); ++i)
            if (i == 0 || juce::String (categoryOf (pages[(size_t) i])) != categoryOf (pages[(size_t) i - 1])) ++groups;
        const int gap = 14;
        const int tabW = juce::jmin (112, (tabs.getWidth() - (profiHintButton.isVisible() ? 200 : 0) - gap * juce::jmax (0, groups - 1)) / juce::jmax (1, tabButtons.size()));
        for (int i = 0; i < tabButtons.size() && i < (int) pages.size(); ++i)
        {
            const juce::String cat (categoryOf (pages[(size_t) i]));
            const bool newGroup = i == 0 || cat != categoryOf (pages[(size_t) i - 1]);
            if (newGroup && i > 0) tabs.removeFromLeft (gap);
            const auto r = tabs.removeFromLeft (tabW).withTrimmedRight (4).withTrimmedTop (2);
            tabButtons[i]->setBounds (r);
            if (newGroup) tabGroups.push_back ({ cat, juce::Rectangle<int> (r.getX(), captions.getY(), r.getWidth(), captions.getHeight()) });
            else          tabGroups.back().second.setRight (r.getRight());
        }
    }
    profiHintButton.setBounds (tabs.withTrimmedTop (4).withTrimmedLeft (6));

    panelArea = panel;
    panel = panel.reduced (12, 10);
    // right column: mono check, A/B original, correlation meter (the same for every page)
    auto right = panel.removeFromRight (150);
    mono.button.setBounds (right.removeFromTop (28).reduced (6, 0));
    right.removeFromTop (6);
    {
        auto ab = right.removeFromTop (28).reduced (6, 0);
        if (compareMatch.button.isVisible())
        {
            compare.button.setBounds (ab.removeFromLeft (52));
            ab.removeFromLeft (4);
            compareMatch.button.setBounds (ab);
        }
        else
            compare.button.setBounds (ab);
    }
    right.removeFromTop (30);
    meterArea = right.removeFromTop (18).reduced (22, 0);

    auto knobRowV = [] (juce::Rectangle<int>& r, const std::vector<Knob*>& knobs, int w = 92, int hgt = 108)
    {
        for (auto* k : knobs)
        {
            auto b = r.removeFromLeft (w);
            k->label.setBounds (b.removeFromTop (18));
            k->slider.setBounds (b.removeFromTop (hgt));
        }
    };
    auto knobRow = [&knobRowV] (juce::Rectangle<int>& r, std::initializer_list<Knob*> knobs, int w = 92, int hgt = 108)
    {
        knobRowV (r, std::vector<Knob*> (knobs), w, hgt);
    };
    auto toggleGrid = [] (juce::Rectangle<int> r, std::initializer_list<Toggle*> toggles, int perRow)
    {
        int i = 0;
        const int w = r.getWidth() / perRow;
        for (auto* t : toggles)
        {
            t->button.setBounds (r.getX() + (i % perRow) * w + 3, r.getY() + (i / perRow) * 38, w - 6, 30);
            ++i;
        }
    };
    const bool profi = isProfiMode();
    auto content = panel;
    switch (currentPage)
    {
        case Page::group:
        {
            auto col = content.removeFromLeft (220);
            groupInfo.setBounds (col.removeFromTop (44));
            col.removeFromTop (6);
            auto row = col.removeFromTop (30);
            groupMute.setBounds (row.removeFromLeft (52)); row.removeFromLeft (6);
            groupSolo.setBounds (row.removeFromLeft (52)); row.removeFromLeft (6);
            groupCollapse.setBounds (row);
            col.removeFromTop (8);
            auto row2 = col.removeFromTop (30);
            groupRename.setBounds (row2.removeFromLeft (105)); row2.removeFromLeft (6);
            groupDissolve.setBounds (row2);
            content.removeFromLeft (14);
            for (auto [sl, lb] : { std::pair { &groupLevel, &groupLevelLabel }, std::pair { &groupSend, &groupSendLabel } })
            {
                auto b = content.removeFromLeft (100);
                lb->setBounds (b.removeFromTop (18));
                sl->setBounds (b.removeFromTop (108));
            }
            content.removeFromLeft (16);
            {
                // colour: 16 fixed colours (2 rows of 8) + the colour wheel
                auto cc = content.removeFromLeft (8 * 30 + 4);
                groupColourLabel.setBounds (cc.removeFromTop (18));
                for (int r = 0; r < 2; ++r)
                {
                    auto rowC = cc.removeFromTop (30);
                    for (int i = 0; i < 8; ++i) groupSwatches[r * 8 + i]->setBounds (rowC.removeFromLeft (30).reduced (2));
                }
                cc.removeFromTop (6);
                groupWheel.setBounds (cc.removeFromTop (28).withWidth (120));
            }
            content.removeFromLeft (10);
            hint.setBounds (content.reduced (4, 6));
            break;
        }
        case Page::height:
        {
            knobRow (content, { &height, &heightAmount, &earScale }, 96);
            content.removeFromLeft (10);
            heightCurveArea = content.removeFromRight (juce::jmin (330, content.getWidth() / 2)).reduced (4, 6);
            hint.setBounds (content.reduced (4, 6));
            break;
        }
        case Page::position:
        {
            if (profi) knobRow (content, { &pan, &distance, &height, &width, &direction, &size, &level }, 84);
            else       knobRow (content, { &pan, &distance, &height, &width, &level }, 92);
            content.removeFromLeft (10);
            auto col = content.removeFromLeft (170);
            if (profi) placeChoice (radiationChoice, col.removeFromTop (44).withTrimmedTop (4));
            else       col.removeFromTop (44);
            col.removeFromTop (14);
            auto ms = col.removeFromTop (32);
            mute.button.setBounds (ms.removeFromLeft (60));
            ms.removeFromLeft (8);
            solo.button.setBounds (ms.removeFromLeft (60));
            if (! profi) hint.setBounds (content.reduced (4, 6));
            break;
        }
        case Page::width:
        {
            knobRow (content, { &pseudo });
            content.removeFromLeft (6);
            auto bandCol = content.removeFromLeft (118);
            bandOn.button.setBounds (bandCol.withSizeKeepingCentre (114, 30).translated (0, -30));
            knobRow (content, { &widthLow, &widthMid, &widthHigh, &xoverLow, &xoverHigh }, 80);
            content.removeFromLeft (8);
            knobRow (content, { &inputBalance }, 84);
            measureInput.setBounds (content.removeFromLeft (128).withSizeKeepingCentre (124, 30).translated (0, -30));
            break;
        }
        case Page::distance:
        {
            auto left = content.removeFromLeft (170);
            placeChoice (profile, left.removeFromTop (44).withTrimmedTop (4));
            reflections.label.setBounds (left.removeFromTop (16));
            reflections.slider.setBounds (left.reduced (20, 0));
            content.removeFromLeft (10);
            toggleGrid (content.withTrimmedTop (8), { &keepLoudness, &erOn, &airOn, &proximityOn, &presenceOn, &transientOn, &narrowOn }, 4);
            break;
        }
        case Page::motion:
        {
            auto row1 = content.removeFromTop (44);
            pathOn.button.setBounds (row1.removeFromLeft (70).withTrimmedTop (14));
            row1.removeFromLeft (6);
            placeChoice (pathLength, row1.removeFromLeft (100));
            row1.removeFromLeft (6);
            placeChoice (pathMode, row1.removeFromLeft (110));
            row1.removeFromLeft (8);
            for (auto [b, w] : { std::pair { &drawPathButton, 96 }, std::pair { &recordPathButton, 96 }, std::pair { &clearPathButton, 76 },
                                 std::pair { &pathTemplate, 84 }, std::pair { &pathGrid, 74 } })
            {
                b->setBounds (row1.removeFromLeft (w).withTrimmedTop (14));
                row1.removeFromLeft (4);
            }
            content.removeFromTop (8);
            auto row2 = content;
            auto lfoCol = row2.removeFromLeft (118);
            lfoOn.button.setBounds (lfoCol.removeFromTop (28).reduced (4, 0));
            lfoCol.removeFromTop (2);
            placeChoice (lfoShape, lfoCol.removeFromTop (40));
            placeChoice (lfoRate, lfoCol.removeFromTop (40));
            auto lfoCol2 = row2.removeFromLeft (128);
            lfoCol2.removeFromTop (2);
            placeChoice (lfoFade, lfoCol2.removeFromTop (40));
            placeChoice (lfoStart, lfoCol2.removeFromTop (40));
            knobRow (row2, { &lfoPanDepth, &lfoDistDepth, &lfoHeightDepth, &lfoPhase, &lfoSeed }, 74, 90);
            row2.removeFromLeft (8);
            auto dopCol = row2.removeFromLeft (100);
            dopplerOn.button.setBounds (dopCol.removeFromTop (28).reduced (4, 0));
            dopplerAmount.label.setBounds (dopCol.removeFromTop (16));
            dopplerAmount.slider.setBounds (dopCol.removeFromTop (80));
            break;
        }
        case Page::morph:
        {
            auto mLeft = content.removeFromLeft (110);
            morphOn.button.setBounds (mLeft.removeFromTop (30).reduced (2, 0));
            mLeft.removeFromTop (4);
            morph.label.setBounds (mLeft.removeFromTop (16));
            morph.slider.setBounds (mLeft.removeFromTop (96));
            content.removeFromLeft (10);
            auto btns = content.removeFromLeft (236).reduced (0, 6);
            for (auto pair : { std::pair { &morphSetA, &morphSetB }, std::pair { &morphLoadA, &morphLoadB } })
            {
                auto row = btns.removeFromTop (32);
                pair.first->setBounds (row.removeFromLeft (114));
                row.removeFromLeft (8);
                pair.second->setBounds (row);
                btns.removeFromTop (8);
            }
            content.removeFromLeft (20);
            hint.setBounds (content.reduced (4, 6));
            break;
        }
        case Page::follow:
        {
            auto fLeft = content.removeFromLeft (160);
            followOn.button.setBounds (fLeft.removeFromTop (30).reduced (2, 0));
            placeChoice (followTarget, fLeft.removeFromTop (40));
            placeChoice (followSource, fLeft.removeFromTop (40));
            followPick.setBounds (fLeft.removeFromTop (28).reduced (2, 1));
            content.removeFromLeft (10);
            knobRow (content, { &followAmount, &followAttack, &followRelease, &followThreshold }, 86);
            content.removeFromLeft (16);
            hint.setBounds (content.reduced (4, 6));
            break;
        }
        case Page::hallFx:
        {
            auto tBlock = content.removeFromLeft (150);
            throwTitle.setBounds (tBlock.removeFromTop (18));
            throwButton.setBounds (tBlock.removeFromTop (32).reduced (2, 1));
            placeChoice (throwTarget, tBlock.removeFromTop (40));
            content.removeFromLeft (4);
            auto tKnob = content.removeFromLeft (96);
            tKnob.removeFromTop (18);
            throwAmount.label.setBounds (tKnob.removeFromTop (16));
            throwAmount.slider.setBounds (tKnob.removeFromTop (96));
            content.removeFromLeft (28);
            auto vBlock = content.removeFromLeft (140);
            voxTitle.setBounds (vBlock.removeFromTop (18));
            voxLead.button.setBounds (vBlock.removeFromTop (32).reduced (2, 1));
            content.removeFromLeft (4);
            auto vKnob = content.removeFromLeft (100);
            vKnob.removeFromTop (18);
            voxDuck.label.setBounds (vKnob.removeFromTop (16));
            voxDuck.slider.setBounds (vKnob.removeFromTop (96));
            content.removeFromLeft (20);
            hint.setBounds (content.reduced (4, 6));
            break;
        }
        case Page::reverb:
        {
            auto col = content.removeFromRight (170);
            if (profi) placeChoice (routing, col.removeFromTop (44).withTrimmedTop (2));
            else       col.removeFromTop (44);
            col.removeFromTop (10);
            reverbOff.button.setBounds (col.removeFromTop (30).reduced (2, 0));
            std::vector<Knob*> visible;
            for (auto* k : { &sendA, &sendB, &sendC, &sendD, &sendE, &sendF, &sendG, &sendH, &reverbTrim })
                if (k->slider.isVisible()) visible.push_back (k);
            if (visible.empty()) hint.setBounds (content.reduced (4, 6));
            else knobRowV (content, visible, juce::jmin (profi ? 78 : 92, content.getWidth() / juce::jmax (1, (int) visible.size())), 100);
            break;
        }
        case Page::verbund: verbundSeite->setBounds (content); break;
        case Page::extras:
        {
            auto c1 = content.removeFromLeft (120);
            monoBassOn.button.setBounds (c1.withSizeKeepingCentre (110, 30).translated (0, -30));
            knobRow (content, { &monoBassFreq });
            content.removeFromLeft (10);
            auto c2 = content.removeFromLeft (130);
            phaseGuard.button.setBounds (c2.withSizeKeepingCentre (120, 30).translated (0, -30));
            knobRow (content, { &phaseThreshold });
            content.removeFromLeft (10);
            auto c3 = content.removeFromLeft (190);
            placeChoice (panLaw, c3.removeFromTop (44).withTrimmedTop (4));
            c3.removeFromTop (12);
            msDecode.button.setBounds (c3.removeFromTop (30).withWidth (130));
            content.removeFromLeft (6);
            hint.setBounds (content.reduced (4, 6));
            break;
        }
        case Page::bus:
        {
            auto col = content.removeFromLeft (150);
            placeChoice (bus, col.removeFromTop (44).withTrimmedTop (2));
            placeChoice (busType, col.removeFromTop (44));
            if (! profi) { placeChoice (roomType, col.removeFromTop (44)); }
            info.setBounds (col.reduced (0, 2));
            content.removeFromLeft (10);
            if (profi) knobRow (content, { &distPre, &distSend, &preNear, &preFar, &inputPre, &roomGain }, 92);
            else       knobRow (content, { &preNear, &preFar, &roomGain }, 96);
            break;
        }
        case Page::room:
        {
            auto col = content.removeFromLeft (190);
            placeChoice (roomType, col.removeFromTop (44).withTrimmedTop (2));
            placeChoice (roomMaterial, col.removeFromTop (44));
            content.removeFromLeft (10);
            knobRow (content, { &roomW, &roomD, &roomH }, 86);
            content.removeFromLeft (10);
            info.setBounds (content.removeFromTop (40).reduced (4, 2));
            hint.setBounds (content.reduced (4, 2));
            break;
        }
        case Page::engine:
        {
            auto col = content.removeFromLeft (200);
            placeChoice (engine, col.removeFromTop (44).withTrimmedTop (2));
            placeChoice (reverbSound, col.removeFromTop (44));
            col.removeFromTop (8);
            loadIrButton.setBounds (col.removeFromTop (30).withWidth (120));
            content.removeFromLeft (10);
            info.setBounds (content.removeFromTop (40).reduced (4, 2));
            hint.setBounds (content.reduced (4, 2));
            break;
        }
        case Page::sync:
        {
            auto col = content.removeFromLeft (170);
            placeChoice (syncBuffer, col.removeFromTop (44).withTrimmedTop (4));
            knobRow (content, { &syncOffset });
            content.removeFromLeft (10);
            hint.setBounds (content.reduced (4, 6));
            break;
        }
        case Page::returnExtras:
        {
            auto c1 = content.removeFromLeft (120);
            monoBassOn.button.setBounds (c1.withSizeKeepingCentre (110, 30).translated (0, -30));
            knobRow (content, { &monoBassFreq });
            content.removeFromLeft (10);
            hint.setBounds (content.reduced (4, 6));
            break;
        }
        case Page::preview:
        {
            knobRow (content, { &crossfeed });
            content.removeFromLeft (10);
            warning.setBounds (content.reduced (4, 10));
            break;
        }
    }
}

//==============================================================================
// PerspectiveView (first person, 180 degrees)
//==============================================================================
namespace
{
    constexpr float bodyRadiusMetres = 0.30f;  // a source is a sphere of this radius (bigger with "Größe")
    constexpr float minHandlePx = 9.0f;        // far sources stay large enough to grab
    constexpr float eyeHeight = 1.2f;          // ear height above the floor (m), as in the room model
    constexpr float stageFrontMetres = 1.0f;   // distance 0 % = 1 m in front of the listener
    const juce::Colour ceilingTop   { 0xff07080d };
    const juce::Colour ceilingLow   { 0xff11121b };
    const juce::Colour wallTop      { 0xff1b1a24 };
    const juce::Colour wallLow      { 0xff2a2530 };
    const juce::Colour floorFar     { 0xff2b2119 };
    const juce::Colour floorNear    { 0xff47331f };
    const juce::Colour stageTint    { 0xff5a4128 };
    const juce::Colour heightUp     { 0xff7fc8ff };
    const juce::Colour heightDown   { 0xffd89a5a };
}

PerspectiveView::PerspectiveView (SpatzelinoStageProcessor& p, StageView& b) : proc (p), bird (b)
{
    setWantsKeyboardFocus (true);
    setRepaintsOnMouseActivity (false);
    startTimerHz (30);
}

PerspectiveView::~PerspectiveView()
{
    stopTimer();
    endDrag();
}

void PerspectiveView::timerCallback()
{
    if (! isShowing())
        return;   // nothing is drawn while the view is hidden (layout "von oben")
    pulse += 0.06f;
    if (pulse > juce::MathConstants<float>::twoPi) pulse -= juce::MathConstants<float>::twoPi;
    repaint();    // the glow pulses with the level: a moving picture by design
}

juce::Rectangle<float> PerspectiveView::viewArea() const
{
    return getLocalBounds().toFloat().withTrimmedLeft (38.0f).withTrimmedRight (10.0f).withTrimmedTop (6.0f).withTrimmedBottom (24.0f);
}

float PerspectiveView::degreesPerPixel() const
{
    return 180.0f / juce::jmax (1.0f, viewArea().getWidth());
}

float PerspectiveView::visibleElevation() const
{
    // equal degrees per pixel in both directions where possible; at least the full +-45 deg
    // height range is visible, at most +-55 deg (tall windows stretch the height a little so
    // the sources stay large and easy to move up and down)
    return juce::jlimit (45.0f, 55.0f, viewArea().getHeight() * 0.5f * degreesPerPixel());
}

juce::Point<float> PerspectiveView::toScreen (float az, float el) const
{
    const auto a = viewArea();
    const float dppV = visibleElevation() / juce::jmax (1.0f, a.getHeight() * 0.5f);
    return { a.getCentreX() + az / degreesPerPixel(), a.getCentreY() - el / dppV };
}

juce::Point<float> PerspectiveView::toAngles (juce::Point<float> pt) const
{
    const auto a = viewArea();
    const float dppV = visibleElevation() / juce::jmax (1.0f, a.getHeight() * 0.5f);
    return { (pt.x - a.getCentreX()) * degreesPerPixel(), (a.getCentreY() - pt.y) * dppV };
}

PerspectiveView::RoomGeo PerspectiveView::roomGeometry() const
{
    // the room of the reverb return on bus A (or the reference club) - same placement as the
    // room model: listener 1.5 m in front of the back wall, moved by the listener position
    const auto room = displayedRoom (proc);   // the same room as from above and as the sound
    const auto& h = Shm::region();
    RoomGeo g;
    g.w = room.w; g.d = room.d; g.h = room.h;
    g.lx = juce::jlimit (0.5f, g.w - 0.5f, g.w * 0.5f + h.listenerX.load() * g.w * 0.35f);
    g.ly = juce::jlimit (0.5f, g.d - 1.0f, RoomModel::listenerFromBackWall + h.listenerY.load() * g.d * 0.4f);
    return g;
}

float PerspectiveView::horizontalDistanceToWall (const RoomGeo& r, float azDeg) const
{
    const float a = juce::degreesToRadians (azDeg);
    const float dx = std::sin (a), dy = std::cos (a);
    float t = 1.0e9f;
    if (dx > 1.0e-6f)  t = juce::jmin (t, (r.w - r.lx) / dx);
    if (dx < -1.0e-6f) t = juce::jmin (t, -r.lx / dx);
    if (dy > 1.0e-6f)  t = juce::jmin (t, (r.d - r.ly) / dy);
    if (dy < -1.0e-6f) t = juce::jmin (t, -r.ly / dy);
    return juce::jmax (0.3f, t);
}

PerspectiveView::Seen PerspectiveView::see (float effPan, float effDist, float effHeight, float sizeAmount) const
{
    // The source is a sphere of real size in the real room, seen from the listener's ear:
    //   direction = (pan, height) exactly as the sound; distance = the metres the sound uses.
    //   A sphere cannot be inside the floor, the ceiling or a wall: where the ray would leave the
    //   room, it rests against that surface (the direction stays exact).
    //   The size on screen is the true angular size: asin (radius / distance).
    const auto r = roomGeometry();
    const auto& h = Shm::region();
    Seen s;
    s.az = juce::jlimit (-90.0f, 90.0f, (effPan - h.listenerX.load()) * 90.0f);
    s.el = juce::jlimit (HeightModel::minDeg, HeightModel::maxDeg, effHeight);
    const float rel = juce::jlimit (0.0f, 1.0f, effDist - h.listenerY.load());
    s.metres = RoomModel::metresAt ({ r.w, r.d, r.h, 0 }, rel);   // the same metres the sound uses
    s.bodyRadius = bodyRadiusMetres * (1.0f + 0.8f * juce::jlimit (0.0f, 1.0f, sizeAmount));
    const float azR = juce::degreesToRadians (s.az), elR = juce::degreesToRadians (s.el);
    const float ce = std::cos (elR), se = std::sin (elR);
    float t = s.metres;
    if (se < -1.0e-4f) t = juce::jmin (t, (eyeHeight - s.bodyRadius) / -se);            // rests on the floor
    if (se > 1.0e-4f)  t = juce::jmin (t, (r.h - eyeHeight - s.bodyRadius) / se);       // under the ceiling
    t = juce::jmin (t, (horizontalDistanceToWall (r, s.az) - s.bodyRadius) / juce::jmax (0.05f, ce));   // in front of the wall
    t = juce::jmax (s.bodyRadius * 1.15f, t);
    s.drawMetres = t;
    s.rel = { t * ce * std::sin (azR), t * ce * std::cos (azR), t * se };
    const float horiz = juce::jmax (0.05f, t * ce);
    s.floorEl = -juce::radiansToDegrees (std::atan (eyeHeight / horiz));
    s.angularRadius = std::asin (juce::jmin (0.95f, s.bodyRadius / t));
    s.truePx = juce::radiansToDegrees (s.angularRadius) / degreesPerPixel();
    s.radius = juce::jmax (minHandlePx, s.truePx);   // far sources keep a handle that can be grabbed
    s.centre = toScreen (s.az, s.el);
    s.floor = toScreen (s.az, s.floorEl);
    return s;
}

juce::Point<float> PerspectiveView::projectRel (float x, float y, float z) const
{
    const float horiz = std::sqrt (x * x + y * y);
    return toScreen (juce::radiansToDegrees (std::atan2 (x, juce::jmax (1.0e-4f, y))), juce::radiansToDegrees (std::atan2 (z, juce::jmax (1.0e-4f, horiz))));
}

juce::Path PerspectiveView::sphereOutline (float cx, float cy, float cz, float radius, float minPx) const
{
    // exact silhouette: the cone of directions that touch the sphere, through the projection
    juce::Path p;
    const float d = std::sqrt (cx * cx + cy * cy + cz * cz);
    if (d < 1.0e-3f) return p;
    const float rho = std::asin (juce::jmin (0.95f, radius / d));
    const auto centre = projectRel (cx, cy, cz);
    if (juce::radiansToDegrees (rho) / degreesPerPixel() < minPx)
    {
        p.addEllipse (juce::Rectangle<float> (2.0f * minPx, 2.0f * minPx).withCentre (centre));
        return p;
    }
    const float ax = cx / d, ay = cy / d, az = cz / d;
    // two unit vectors perpendicular to the axis
    float ux = -ay, uy = ax, uz = 0.0f;
    float ul = std::sqrt (ux * ux + uy * uy);
    if (ul < 1.0e-4f) { ux = 1.0f; uy = 0.0f; ul = 1.0f; }
    ux /= ul; uy /= ul;
    const float vx = ay * uz - az * uy, vy = az * ux - ax * uz, vz = ax * uy - ay * ux;
    const float cr = std::cos (rho), sr = std::sin (rho);
    const int n = 48;
    for (int i = 0; i < n; ++i)
    {
        const float f = juce::MathConstants<float>::twoPi * (float) i / (float) n;
        const float cf = std::cos (f), sf = std::sin (f);
        const auto q = projectRel (cr * ax + sr * (cf * ux + sf * vx), cr * ay + sr * (cf * uy + sf * vy), cr * az + sr * (cf * uz + sf * vz));
        i == 0 ? p.startNewSubPath (q) : p.lineTo (q);
    }
    p.closeSubPath();
    return p;
}

juce::Path PerspectiveView::floorDisc (float x, float y, float radius) const
{
    juce::Path p;
    const int n = 32;
    for (int i = 0; i < n; ++i)
    {
        const float f = juce::MathConstants<float>::twoPi * (float) i / (float) n;
        const auto q = projectRel (x + radius * std::sin (f), y + radius * std::cos (f), -eyeHeight);
        i == 0 ? p.startNewSubPath (q) : p.lineTo (q);
    }
    p.closeSubPath();
    return p;
}

//==============================================================================
void PerspectiveView::drawRoom (juce::Graphics& g, const RoomGeo& r)
{
    const auto a = viewArea();
    const float visEl = visibleElevation();
    auto proj = [this, &r] (float x, float y, float z, bool& visible)
    {
        const float dx = x - r.lx, dy = y - r.ly, dz = z - eyeHeight;
        const float hd = std::sqrt (dx * dx + dy * dy);
        const float az = juce::radiansToDegrees (std::atan2 (dx, dy));
        const float el = juce::radiansToDegrees (std::atan2 (dz, juce::jmax (0.05f, hd)));
        visible = std::abs (az) <= 90.5f;
        return toScreen (juce::jlimit (-90.0f, 90.0f, az), el);
    };

    // 1. ceiling (dark, the whole background)
    g.setGradientFill (juce::ColourGradient (ceilingTop, a.getCentreX(), a.getY(), ceilingLow, a.getCentreX(), toScreen (0, 0).y, false));
    g.fillRect (a);

    // 2. wall band and floor: per azimuth the ray hits a wall at distance D
    //    floor edge at -atan(eye/D), ceiling edge at +atan((h-eye)/D)
    juce::Path wallBand, floorPoly;
    std::vector<juce::Point<float>> floorEdge, ceilEdge;
    for (int i = 0; i <= 180; ++i)
    {
        const float az = -90.0f + (float) i;
        const float D = horizontalDistanceToWall (r, az);
        floorEdge.push_back (toScreen (az, -juce::radiansToDegrees (std::atan (eyeHeight / D))));
        ceilEdge.push_back (toScreen (az, juce::radiansToDegrees (std::atan ((r.h - eyeHeight) / D))));
    }
    wallBand.startNewSubPath (ceilEdge.front());
    for (auto& p : ceilEdge) wallBand.lineTo (p);
    for (auto it = floorEdge.rbegin(); it != floorEdge.rend(); ++it) wallBand.lineTo (*it);
    wallBand.closeSubPath();
    g.setGradientFill (juce::ColourGradient (wallTop, a.getCentreX(), ceilEdge[90].y, wallLow, a.getCentreX(), floorEdge[90].y, false));
    g.fillPath (wallBand);

    floorPoly.startNewSubPath (floorEdge.front());
    for (auto& p : floorEdge) floorPoly.lineTo (p);
    floorPoly.lineTo (a.getRight(), a.getBottom() + 2.0f);
    floorPoly.lineTo (a.getX(), a.getBottom() + 2.0f);
    floorPoly.closeSubPath();
    g.setGradientFill (juce::ColourGradient (floorFar, a.getCentreX(), floorEdge[90].y, floorNear, a.getCentreX(), a.getBottom(), false));
    g.fillPath (floorPoly);

    // 3. stage area on the floor (from 1 m in front of the listener to the front wall), lit
    {
        const float y0 = juce::jmin (r.d - 0.3f, r.ly + stageFrontMetres);
        const float x0 = juce::jmax (0.2f, r.lx - r.w * 0.42f), x1 = juce::jmin (r.w - 0.2f, r.lx + r.w * 0.42f);
        juce::Path stagePoly;
        bool vis = true, first = true;
        auto add = [&] (float x, float y) { const auto p = proj (x, y, 0.0f, vis); if (first) { stagePoly.startNewSubPath (p); first = false; } else stagePoly.lineTo (p); };
        // the front edge passes close to the listener: equal steps in angle, not in metres
        const float vorn = juce::jmax (0.2f, y0 - r.ly), w0 = std::atan ((x0 - r.lx) / vorn), w1 = std::atan ((x1 - r.lx) / vorn);
        auto kante = [&] (int i, int n) { return r.lx + vorn * std::tan (w0 + (w1 - w0) * (float) i / (float) n); };
        for (int i = 0; i <= 120; ++i) add (kante (i, 120), y0);                              // front edge
        for (int i = 0; i <= 20; ++i) add (x1, y0 + (r.d - 0.05f - y0) * (float) i / 20.0f);  // right side
        for (int i = 0; i <= 40; ++i) add (x1 - (x1 - x0) * (float) i / 40.0f, r.d - 0.05f);  // back
        for (int i = 0; i <= 20; ++i) add (x0, r.d - 0.05f - (r.d - 0.05f - y0) * (float) i / 20.0f);
        stagePoly.closeSubPath();
        g.setColour (stageTint.withAlpha (0.55f));
        g.fillPath (stagePoly);
        // front edge highlight
        juce::Path edge;
        first = true;
        for (int i = 0; i <= 120; ++i)
        {
            const auto p = proj (kante (i, 120), y0, 0.0f, vis);
            if (first) { edge.startNewSubPath (p); first = false; } else edge.lineTo (p);
        }
        g.setColour (juce::Colour (0xffc89a62).withAlpha (0.55f));
        g.strokePath (edge, juce::PathStrokeType (1.6f));
    }

    // 4. floor boards: lines along the depth converge to the horizon (true perspective curves)
    {
        g.setColour (juce::Colours::black.withAlpha (0.22f));
        for (float x = 0.0f; x <= r.w + 0.01f; x += 0.5f)
        {
            juce::Path line;
            bool first = true, vis = true;
            for (int i = 0; i <= 40; ++i)
            {
                const float y = r.ly + 0.25f + (r.d - r.ly - 0.25f) * std::pow ((float) i / 40.0f, 1.6f);
                const auto p = proj (x, y, 0.0f, vis);
                if (! vis) { first = true; continue; }
                if (first) { line.startNewSubPath (p); first = false; } else line.lineTo (p);
            }
            g.strokePath (line, juce::PathStrokeType (0.7f));
        }
        // distance rings every metre (where the floor is visible)
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        for (float D = 1.0f; D < 60.0f; D += 1.0f)
        {
            const float el = -juce::radiansToDegrees (std::atan (eyeHeight / D));
            if (el > -1.0f) break;
            juce::Path ring;
            bool first = true;
            for (int i = 0; i <= 90; ++i)
            {
                const float az = -90.0f + 2.0f * (float) i;
                if (D > horizontalDistanceToWall (r, az)) { first = true; continue; }
                const auto p = toScreen (az, el);
                if (first) { ring.startNewSubPath (p); first = false; } else ring.lineTo (p);
            }
            g.strokePath (ring, juce::PathStrokeType (0.6f));
        }
    }

    // 5. wall panels and corners (vertical lines on the walls)
    {
        auto vertical = [&] (float x, float y, float alpha, float thick)
        {
            bool v1 = true, v2 = true;
            const auto p0 = proj (x, y, 0.0f, v1), p1 = proj (x, y, r.h, v2);
            if (! v1 || ! v2) return;
            g.setColour (juce::Colours::white.withAlpha (alpha));
            g.drawLine ({ p0, p1 }, thick);
        };
        for (float x = 1.0f; x < r.w; x += 1.5f) vertical (x, r.d, 0.035f, 0.8f);
        for (float y = r.ly + 1.0f; y < r.d; y += 1.5f) { vertical (0.0f, y, 0.03f, 0.8f); vertical (r.w, y, 0.03f, 0.8f); }
        vertical (0.0f, r.d, 0.16f, 1.4f);
        vertical (r.w, r.d, 0.16f, 1.4f);
        // floor and ceiling edges as soft lines
        juce::Path fe, ce;
        fe.startNewSubPath (floorEdge.front()); ce.startNewSubPath (ceilEdge.front());
        for (size_t i = 1; i < floorEdge.size(); ++i) { fe.lineTo (floorEdge[i]); ce.lineTo (ceilEdge[i]); }
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.strokePath (fe, juce::PathStrokeType (1.0f));
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.strokePath (ce, juce::PathStrokeType (1.0f));
    }

    // 6. lighting truss above the stage with spot lights and soft light cones
    {
        // lights hang at most 6 m high (in tall halls on lowered trusses)
        const float ty = r.ly + (r.d - r.ly) * 0.38f, tz = juce::jlimit (eyeHeight + 1.0f, 6.0f, r.h - 0.6f);
        const float x0 = juce::jmax (0.4f, r.lx - r.w * 0.38f), x1 = juce::jmin (r.w - 0.4f, r.lx + r.w * 0.38f);
        juce::Path truss;
        bool first = true, vis = true;
        for (int i = 0; i <= 40; ++i)
        {
            const auto p = proj (x0 + (x1 - x0) * (float) i / 40.0f, ty, tz, vis);
            if (first) { truss.startNewSubPath (p); first = false; } else truss.lineTo (p);
        }
        g.setColour (juce::Colour (0xff3a3a44));
        g.strokePath (truss, juce::PathStrokeType (2.2f));
        const int spots = juce::jlimit (3, 9, (int) ((x1 - x0) / 1.8f));
        for (int k = 0; k <= spots; ++k)
        {
            const float x = x0 + (x1 - x0) * (float) k / (float) spots;
            const auto lamp = proj (x, ty, tz, vis);
            if (! vis || lamp.y < viewArea().getY() - 4.0f) continue;
            const auto onStage = proj (x + (r.lx - x) * 0.15f, ty + 1.6f, 0.0f, vis);
            const juce::Colour warm = (k % 3 == 1) ? juce::Colour (0xff9fb4ff) : juce::Colour (0xffffd9a0);
            // light cone
            juce::Path cone;
            const float spreadPx = juce::jmax (18.0f, std::abs (onStage.y - lamp.y) * 0.35f);
            cone.addTriangle (lamp, onStage.translated (-spreadPx, 0.0f), onStage.translated (spreadPx, 0.0f));
            g.setGradientFill (juce::ColourGradient (warm.withAlpha (0.055f), lamp.x, lamp.y, warm.withAlpha (0.0f), onStage.x, onStage.y, false));
            g.fillPath (cone);
            // pool of light on the floor
            g.setGradientFill (juce::ColourGradient (warm.withAlpha (0.10f), onStage.x, onStage.y, warm.withAlpha (0.0f), onStage.x + spreadPx * 1.3f, onStage.y, true));
            g.fillEllipse (juce::Rectangle<float> (spreadPx * 2.6f, spreadPx * 0.7f).withCentre (onStage));
            // lamp glow
            g.setGradientFill (juce::ColourGradient (warm.withAlpha (0.9f), lamp.x, lamp.y, warm.withAlpha (0.0f), lamp.x + 9.0f, lamp.y, true));
            g.fillEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre (lamp));
        }
    }

    // 7. haze around the horizon (depth) and a vignette (lens)
    {
        const auto hz = toScreen (0, 0);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff8070a0).withAlpha (0.0f), a.getCentreX(), hz.y - a.getHeight() * 0.15f,
                                                 juce::Colour (0xff8070a0).withAlpha (0.07f), a.getCentreX(), hz.y, false));
        g.fillRect (a.withBottom (hz.y));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff8070a0).withAlpha (0.07f), a.getCentreX(), hz.y,
                                                 juce::Colour (0xff8070a0).withAlpha (0.0f), a.getCentreX(), hz.y + a.getHeight() * 0.15f, false));
        g.fillRect (a.withTop (hz.y));
        juce::ColourGradient vig (juce::Colours::transparentBlack, a.getCentreX(), a.getCentreY(),
                                  juce::Colours::black.withAlpha (0.55f), a.getX(), a.getY(), true);
        vig.addColour (0.55, juce::Colours::transparentBlack);
        g.setGradientFill (vig);
        g.fillRect (a);
    }
    juce::ignoreUnused (visEl);
}

void PerspectiveView::drawGrid (juce::Graphics& g)
{
    const auto a = viewArea();
    const float visEl = visibleElevation();
    const bool snap = SharedStage::get().snapToGrid.load();

    // ear height (horizon) = height 0
    const auto hz = toScreen (0, 0);
    {
        juce::Path line;
        line.startNewSubPath (a.getX(), hz.y);
        line.lineTo (a.getRight(), hz.y);
        const float dashes[] = { 8.0f, 5.0f };
        juce::Path dashed;
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, line, dashes, 2);
        g.setColour (juce::Colours::white.withAlpha (0.28f));
        g.fillPath (dashed);
        g.setFont (juce::FontOptions (11.0f));
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.drawText (T ("Ohrhöhe"), juce::Rectangle<float> (70.0f, 14.0f).withPosition (a.getX() + 6.0f, hz.y - 15.0f), juce::Justification::centredLeft);
    }
    // elevation lines
    for (int el = -45; el <= 45; el += snap ? 5 : 15)
    {
        if (el == 0) continue;
        const float y = toScreen (0, (float) el).y;
        const bool major = el % 15 == 0;
        g.setColour (juce::Colours::white.withAlpha (major ? 0.07f : 0.035f));
        g.drawLine (a.getX(), y, a.getRight(), y, major ? 0.7f : 0.5f);
        if (major)
        {
            g.setColour (textColour.withAlpha (0.55f));
            g.setFont (juce::FontOptions (10.5f));
            g.drawText ((el > 0 ? "+" : "") + juce::String (el) + T ("°"), juce::Rectangle<float> (34.0f, 14.0f).withCentre ({ a.getX() - 19.0f, y }), juce::Justification::centredRight);
        }
    }
    g.setColour (textColour.withAlpha (0.55f));
    g.setFont (juce::FontOptions (10.5f));
    g.drawText (T ("0°"), juce::Rectangle<float> (34.0f, 14.0f).withCentre ({ a.getX() - 19.0f, hz.y }), juce::Justification::centredRight);
    // limits of the height range when more is visible
    if (visEl > 46.0f)
        for (float el : { -45.0f, 45.0f })
        {
            const float y = toScreen (0, el).y;
            juce::Path line;
            line.startNewSubPath (a.getX(), y);
            line.lineTo (a.getRight(), y);
            const float dashes[] = { 3.0f, 6.0f };
            juce::Path dashed;
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, line, dashes, 2);
            g.setColour ((el > 0 ? heightUp : heightDown).withAlpha (0.35f));
            g.fillPath (dashed);
        }
    // azimuth lines
    for (int az = -90; az <= 90; az += snap ? 9 : 15)
    {
        const float x = toScreen ((float) az, 0).x;
        const bool major = az % 45 == 0;
        g.setColour (juce::Colours::white.withAlpha (major ? 0.06f : 0.03f));
        g.drawLine (x, a.getY(), x, a.getBottom(), major ? 0.7f : 0.5f);
    }
    g.setColour (textColour.withAlpha (0.6f));
    g.setFont (juce::FontOptions (11.0f));
    const struct { int az; const char* text; } labels[] = { { -90, "L 100 %" }, { -45, "L 50 %" }, { 0, "Mitte" }, { 45, "R 50 %" }, { 90, "R 100 %" } };
    for (auto& l : labels)
    {
        const float x = toScreen ((float) l.az, 0).x;
        const auto just = l.az == -90 ? juce::Justification::centredLeft : l.az == 90 ? juce::Justification::centredRight : juce::Justification::centred;
        auto r = juce::Rectangle<float> (64.0f, 16.0f).withCentre ({ x, a.getBottom() + 12.0f });
        if (l.az == -90) r.setX (x);
        if (l.az == 90) r.setX (x - r.getWidth());
        g.drawText (T (l.text), r, just);
    }
    // view direction marker
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.drawLine (hz.x - 6.0f, hz.y, hz.x + 6.0f, hz.y, 1.2f);
    g.drawLine (hz.x, hz.y - 6.0f, hz.x, hz.y + 6.0f, 1.2f);
}

void PerspectiveView::drawPathFp (juce::Graphics& g)
{
    if (! proc.isTrackMode())
        return;
    const auto pts = proc.getPath();
    const bool pathOn = proc.apvts.getRawParameterValue ("pathOn")->load() > 0.5f;
    if (pts.size() > 1 && pathOn)
    {
        const int axes = proc.getPathAxes();
        const float h0 = proc.apvts.getRawParameterValue ("height")->load();
        const float lx = Shm::region().listenerX.load();
        juce::Path p;
        for (size_t i = 0; i < pts.size(); ++i)
        {
            const auto sp = toScreen (juce::jlimit (-90.0f, 90.0f, (pts[i].pan - lx) * 90.0f), (axes & Motion::axisHeight) ? pts[i].height : h0);
            if (i == 0) p.startNewSubPath (sp); else p.lineTo (sp);
        }
        const float dashes[] = { 6.0f, 4.0f };
        juce::Path dashed;
        juce::PathStrokeType (2.0f).createDashedStroke (dashed, p, dashes, 2);
        g.setColour (accent.withAlpha (0.7f));
        g.fillPath (dashed);
    }
    if (drag == Drag::drawPath && drawPoints.size() > 1)
    {
        const float lx = Shm::region().listenerX.load();
        juce::Path p;
        for (size_t i = 0; i < drawPoints.size(); ++i)
        {
            const auto sp = toScreen ((drawPoints[i].x - lx) * 90.0f, drawPoints[i].y);
            if (i == 0) p.startNewSubPath (sp); else p.lineTo (sp);
        }
        g.setColour (juce::Colours::white);
        g.strokePath (p, juce::PathStrokeType (2.0f));
    }
}

void PerspectiveView::drawSources (juce::Graphics& g)
{
    struct Item { const StageView::Src* s; Seen v; };
    std::vector<Item> items;
    for (auto& s : bird.sources)
        items.push_back ({ &s, see (s.effPan, s.effDist, s.effHeight, s.size) });
    // far ones first (painter's algorithm), the own instance on top at equal distance
    std::stable_sort (items.begin(), items.end(), [this] (const Item& x, const Item& y)
    {
        if (std::abs (x.v.drawMetres - y.v.drawMetres) > 0.01f) return x.v.drawMetres > y.v.drawMetres;
        return x.s->local != &proc && y.s->local == &proc;
    });
    const bool images = SharedStage::get().showImages.load();
    const juce::Colour haze (0xff2a2733);          // the colour of the air far away
    const juce::Colour floorBounce (0xffc89a5a);   // light the wooden floor throws back
    auto panX = [this] (float p) { return toScreen (juce::jlimit (-1.0f, 1.0f, p) * 90.0f, 0.0f).x; };

    // ---- pass 1: what lies ON the floor (shadows, reflections) - below every body --------------
    for (auto& it : items)
    {
        const auto& s = *it.s;
        const auto& v = it.v;
        const float dim = s.mutedNow ? 0.35f : 1.0f;
        const float zAbove = juce::jmax (0.0f, v.rel.z + eyeHeight - v.bodyRadius);   // gap between body and floor (m)
        // light from the truss straight above: the shadow is a disc under the body; the higher
        // the body, the softer and lighter (penumbra of a wide light source)
        const float soft = 1.0f + 0.3f * juce::jmin (3.0f, zAbove);
        const float dark = 0.62f / (1.0f + 0.55f * zAbove) * dim;
        bool wide = false;
        float lo = 0, hi = 0;
        if (images && s.imgOut.valid)
        {
            lo = s.imgOut.lo * 90.0f; hi = s.imgOut.hi * 90.0f;
            wide = panX (s.imgOut.hi) - panX (s.imgOut.lo) > 2.0f * v.radius;
        }
        const float horiz = std::sqrt (v.rel.x * v.rel.x + v.rel.y * v.rel.y);
        for (int layer = 0; layer < 3; ++layer)
        {
            const float k = layer == 0 ? soft * 1.3f : (layer == 1 ? soft : 0.75f);
            juce::Path sh;
            if (wide)
            {
                // a wide body throws a wide shadow: the strip under its arc
                const int n = juce::jmax (4, (int) ((hi - lo) / 3.0f));
                const float rr = v.bodyRadius * k;
                for (int i = 0; i <= n; ++i)
                {
                    const float a = juce::degreesToRadians (lo + (hi - lo) * (float) i / (float) n);
                    const auto q = projectRel ((horiz + rr) * std::sin (a), (horiz + rr) * std::cos (a), -eyeHeight);
                    i == 0 ? sh.startNewSubPath (q) : sh.lineTo (q);
                }
                for (int i = n; i >= 0; --i)
                {
                    const float a = juce::degreesToRadians (lo + (hi - lo) * (float) i / (float) n);
                    sh.lineTo (projectRel (juce::jmax (0.05f, horiz - rr) * std::sin (a), juce::jmax (0.05f, horiz - rr) * std::cos (a), -eyeHeight));
                }
                sh.closeSubPath();
            }
            else
                sh = floorDisc (v.rel.x, v.rel.y, v.bodyRadius * k);
            g.setColour (juce::Colours::black.withAlpha (dark * (wide ? 0.6f : 1.0f) * (layer == 0 ? 0.22f : (layer == 1 ? 0.35f : 0.45f))));
            g.fillPath (sh);
        }
        // the polished floor mirrors the body: the same sphere at -height, dimmed by the floor
        if (! wide)
        {
            const auto mirror = sphereOutline (v.rel.x, v.rel.y, -(v.rel.z + 2.0f * eyeHeight), v.bodyRadius, 0.0f);
            const auto mb = mirror.getBounds();
            if (! mb.isEmpty())
            {
                const float fog = juce::jlimit (0.3f, 1.0f, 1.0f - 0.04f * (v.drawMetres - 1.0f));
                g.setGradientFill (juce::ColourGradient (s.colour.withAlpha (0.15f * dim * fog), mb.getCentreX(), mb.getY(),
                                                         s.colour.withAlpha (0.03f * dim * fog), mb.getCentreX(), mb.getBottom(), false));
                g.fillPath (mirror);
            }
        }
    }

    // ---- pass 2: the bodies, far to near ------------------------------------------------------
    for (auto& it : items)
    {
        const auto& s = *it.s;
        const auto& v = it.v;
        const bool isOwn = s.local == &proc;
        const bool isSelected = bird.selected.count (s.slot) > 0;
        const float dim = s.mutedNow ? 0.35f : 1.0f;
        const float fog = juce::jlimit (0.3f, 1.0f, 1.0f - 0.04f * (v.drawMetres - 1.0f));   // far = hazier
        const float db = juce::Decibels::gainToDecibels (s.level, -60.0f);
        const float level = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        const float rad = v.radius;
        const auto c = v.centre;
        const auto base = s.colour.interpolatedWith (haze, 1.0f - fog);   // air between: colours fade into the haze
        const bool monoProblem = s.corr < -0.05f && level > 0.1f;
        const juce::Colour border = monoProblem ? warnColour : (isSelected ? accent.brighter (0.4f) : (isOwn ? juce::Colours::white : base.brighter (0.4f)));

        // ghost at the parameter position (path / LFO move the source away from it)
        const auto basePt = see (s.pan, s.dist, s.height, s.size).centre;
        if (basePt.getDistanceFrom (c) > 3.0f)
        {
            g.setColour (s.colour.withAlpha (0.35f));
            g.drawEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (basePt), 1.2f);
            g.drawLine ({ basePt, c }, 0.6f);
        }

        // stand from the floor to the body (a vertical line stays vertical in this projection)
        if (v.floor.y > c.y + rad)
        {
            const float w = juce::jmax (1.2f, v.truePx * 0.07f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff9a9aa6).withAlpha (0.75f * dim * fog), c.x - w, 0.0f,
                                                     juce::Colour (0xff2a2a30).withAlpha (0.75f * dim * fog), c.x + w, 0.0f, false));
            g.fillRect (juce::Rectangle<float> (w, v.floor.y - (c.y + rad)).withCentre ({ c.x, 0.5f * (c.y + rad + v.floor.y) }));
        }

        // the body: a sphere, or - for a wide stereo source - a rounded bar from edge to edge
        juce::Path body;
        bool wide = false;
        if (images && s.imgOut.valid)
        {
            const float xl = panX (s.imgOut.lo), xh = panX (s.imgOut.hi);
            if (xh - xl > 2.0f * rad)
            {
                wide = true;
                body.addRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (xl, c.y - rad, xh, c.y + rad), rad);
            }
        }
        if (! wide)
            body = sphereOutline (v.rel.x, v.rel.y, v.rel.z, v.bodyRadius, minHandlePx);
        const auto bb = body.getBounds();

        // light the instrument gives off with its level (glow in the haze)
        {
            const float gr = juce::jmax (bb.getWidth(), bb.getHeight()) * 0.5f * (1.25f + 0.3f * level + 0.04f * std::sin (pulse + (float) s.slot));
            g.setGradientFill (juce::ColourGradient (base.withAlpha ((0.10f + 0.38f * level) * dim), bb.getCentreX(), bb.getCentreY(),
                                                     base.withAlpha (0.0f), bb.getCentreX() + gr, bb.getCentreY(), true));
            g.fillEllipse (juce::Rectangle<float> (gr * 2.0f + (wide ? bb.getWidth() - bb.getHeight() : 0.0f), gr * 2.0f).withCentre (bb.getCentre()));
        }
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (body);
            const float a = (wide ? 0.82f : 0.96f) * dim;
            if (wide)
            {
                // a bar lit from above: bright on top, dark underneath
                juce::ColourGradient cg (base.brighter (0.7f).withAlpha (a), 0.0f, bb.getY(), base.darker (1.4f).withAlpha (a), 0.0f, bb.getBottom(), false);
                cg.addColour (0.35, base.withAlpha (a));
                g.setGradientFill (cg);
                g.fillRect (bb);
                // where the energy sits inside the width (brighter = more)
                for (int k = 0; k < Shm::imageBins; ++k)
                    if (const float hv = s.imgOut.hist[(size_t) k]; hv > 0.002f)
                    {
                        const float x0 = panX (-1.0f + 2.0f * (float) k / (float) Shm::imageBins), x1 = panX (-1.0f + 2.0f * (float) (k + 1) / (float) Shm::imageBins);
                        g.setColour (juce::Colours::white.withAlpha (0.16f * hv * dim * fog));
                        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x0, bb.getY(), x1, bb.getBottom()));
                    }
            }
            else
            {
                // a sphere under the truss lights: light from above and slightly in front
                const float r2 = 0.5f * juce::jmax (bb.getWidth(), bb.getHeight());
                juce::ColourGradient cg (base.brighter (1.1f).withAlpha (a), bb.getCentreX() - 0.28f * r2, bb.getCentreY() - 0.45f * r2,
                                         base.darker (1.7f).withAlpha (a), bb.getCentreX() + 0.9f * r2, bb.getCentreY() + 1.25f * r2, true);
                cg.addColour (0.38, base.withAlpha (a));
                cg.addColour (0.75, base.darker (0.9f).withAlpha (a));
                g.setGradientFill (cg);
                g.fillRect (bb);
            }
            // light thrown back by the floor: a warm rim underneath
            g.setGradientFill (juce::ColourGradient (floorBounce.withAlpha (0.0f), 0.0f, bb.getCentreY() + 0.25f * bb.getHeight(),
                                                     floorBounce.withAlpha (0.30f * dim * fog), 0.0f, bb.getBottom(), false));
            g.fillRect (bb);
            // the lamp mirrored on the surface
            const float hr = 0.5f * bb.getHeight();
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.55f * dim * fog), bb.getCentreX() - 0.28f * hr, bb.getCentreY() - 0.5f * hr,
                                                     juce::Colours::white.withAlpha (0.0f), bb.getCentreX() - 0.28f * hr + 0.42f * hr, bb.getCentreY() - 0.5f * hr, true));
            g.fillEllipse (juce::Rectangle<float> (0.84f * hr * (wide ? 2.5f : 1.0f), 0.5f * hr).withCentre ({ bb.getCentreX() - 0.28f * hr, bb.getCentreY() - 0.5f * hr }));
        }
        g.setColour (border.withMultipliedAlpha (dim));
        g.strokePath (body, juce::PathStrokeType (isSelected || monoProblem ? 3.0f : (isOwn ? 2.4f : 1.2f)));
        if (isSelected)
        {
            g.setColour (accent.withAlpha (0.4f));
            g.drawRoundedRectangle (bb.expanded (4.0f), 0.5f * bb.getHeight() + 4.0f, 1.5f);
        }
        if (wide)
        {
            // the measured position of the energy
            const float xc = panX (s.imgOut.centre);
            juce::Path dia;
            dia.addQuadrilateral (xc, c.y + rad - 9.0f, xc + 4.0f, c.y + rad - 5.0f, xc, c.y + rad - 1.0f, xc - 4.0f, c.y + rad - 5.0f);
            g.setColour (juce::Colours::white.withAlpha (0.85f * dim));
            g.fillPath (dia);
        }
        if (images && s.imgIn.valid && (isSelected || isOwn))
        {
            // the recording before the plugin: dashed line with edges and centre
            const float y = c.y + rad + 7.0f, xl = panX (s.imgIn.lo), xh = panX (s.imgIn.hi), xc = panX (s.imgIn.centre);
            g.setColour (textColour.withAlpha (0.7f * dim));
            for (float xx = xl; xx < xh; xx += 7.0f) g.drawLine (xx, y, juce::jmin (xh, xx + 4.0f), y, 1.4f);
            g.drawLine (xl, y - 4.0f, xl, y + 4.0f, 1.4f);
            g.drawLine (xh, y - 4.0f, xh, y + 4.0f, 1.4f);
            juce::Path dia;
            dia.addQuadrilateral (xc, y - 4.0f, xc + 4.0f, y, xc, y + 4.0f, xc - 4.0f, y);
            g.setColour (background);
            g.fillPath (dia);
            g.setColour (textColour);
            g.strokePath (dia, juce::PathStrokeType (1.2f));
        }

        // icon + name
        const float iconSize = juce::jlimit (9.0f, 64.0f, rad * 0.95f);
        drawIcon (g, s.icon, juce::Rectangle<float> (iconSize, iconSize).withCentre (c), juce::Colours::white.withAlpha ((isOwn ? 0.95f : 0.85f) * dim));
        const auto handle = juce::Rectangle<float> (2.0f * rad, 2.0f * rad).withCentre (c);
        if (s.locked)
            drawLock (g, { handle.getX() + rad * 0.3f - 6.0f, handle.getY() + rad * 0.3f - 6.0f }, textColour);
        auto badge = [&] (const char* txt, juce::Colour col, float xOff)
        {
            auto r = juce::Rectangle<float> (15.0f, 13.0f).withCentre ({ c.x - rad * 0.72f + xOff, c.y + rad * 0.72f + 2.0f });
            g.setColour (col); g.fillRoundedRectangle (r, 3.0f);
            g.setColour (juce::Colours::black); g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText (txt, r, juce::Justification::centred);
        };
        if (s.mute) badge ("M", juce::Colour (0xffe0a040), 0.0f);
        if (s.solo) badge ("S", juce::Colour (0xffe8d84a), s.mute ? 17.0f : 0.0f);
    }

    // ---- pass 3: names and height badges on top of everything, moved apart where they would collide
    std::vector<juce::Rectangle<float>> belegt;
    auto frei = [&belegt] (juce::Rectangle<float> r, float dx, float dy)
    {
        for (int versuch = 0; versuch < 4; ++versuch)
        {
            bool trifft = false;
            for (auto& q : belegt) trifft = trifft || q.reduced (3.0f, 2.0f).intersects (r.reduced (3.0f, 2.0f));
            if (! trifft) break;
            r = r.translated (dx, dy);
        }
        belegt.push_back (r);
        return r;
    };
    for (auto it = items.rbegin(); it != items.rend(); ++it)      // the near ones keep their place
    {
        const auto& s = *it->s;
        const auto& v = it->v;
        const bool isOwn = s.local == &proc, isSelected = bird.selected.count (s.slot) > 0;
        const float dim = s.mutedNow ? 0.35f : 1.0f, rad = v.radius;
        const float level = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (s.level, -60.0f) + 60.0f) / 60.0f);
        const auto c = v.centre;
        float rechts = c.x + rad * 0.72f;                         // a wide source carries the badge at its right end
        if (images && s.imgOut.valid && panX (s.imgOut.hi) - panX (s.imgOut.lo) > 2.0f * rad) rechts = panX (s.imgOut.hi) - 6.0f;
        if (rechts > viewArea().getRight() - 40.0f) rechts = viewArea().getRight() - 40.0f;
        const float nameY = c.y + rad + (images && s.imgIn.valid && (isSelected || isOwn) ? 20.0f : 10.0f);
        const auto nameBox = frei (juce::Rectangle<float> (juce::jmax (84.0f, rad * 2.6f), 15.0f).withCentre ({ c.x, nameY }), 0.0f, 13.0f);
        g.setFont (juce::FontOptions (juce::jlimit (10.0f, 14.0f, rad * 0.45f), isOwn ? juce::Font::bold : juce::Font::plain));
        g.setColour (juce::Colours::black.withAlpha (0.6f * dim));
        g.drawFittedText (s.name, nameBox.translated (0.0f, 1.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
        g.setColour (textColour.withAlpha ((isOwn ? 1.0f : 0.88f) * dim));
        g.drawFittedText (s.name, nameBox.toNearestInt(), juce::Justification::centred, 1, 0.7f);

        // height badge + "little height audible" hint
        if (std::abs (s.effHeight) >= 0.5f)
        {
            const auto tag = frei (juce::Rectangle<float> (40.0f, 14.0f).withCentre ({ rechts + 18.0f, c.y - rad * 0.72f - 4.0f }), 42.0f, 0.0f);
            g.setColour ((s.effHeight > 0 ? heightUp : heightDown).withAlpha (0.9f * dim));
            g.fillRoundedRectangle (tag, 4.0f);
            g.setColour (juce::Colours::black);
            g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
            g.drawText ((s.effHeight > 0 ? T ("▲ ") : T ("▼ ")) + juce::String (juce::roundToInt (std::abs (s.effHeight))) + T ("°"), tag, juce::Justification::centred);
            if (s.hfShare < 0.08f && level > 0.05f)
            {
                const auto w = juce::Rectangle<float> (16.0f, 14.0f).withCentre ({ tag.getRight() + 10.0f, tag.getCentreY() });
                g.setColour (juce::Colour (0xffe0a040));
                g.fillRoundedRectangle (w, 4.0f);
                g.setColour (juce::Colours::black);
                g.drawText ("~", w, juce::Justification::centred);
            }
        }
    }
}

void PerspectiveView::drawHud (juce::Graphics& g)
{
    const auto a = viewArea();
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    g.drawText (T ("ICH-PERSPEKTIVE  ·  180°"), juce::Rectangle<float> (200.0f, 16.0f).withPosition (a.getX() + 8.0f, a.getY() + 6.0f), juce::Justification::centredLeft);

    if (drawingPath)
    {
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (T ("Pfad zeichnen: links/rechts und hoch/runter ziehen"), a.reduced (8.0f).removeFromTop (18.0f), juce::Justification::topRight);
    }
    if (drag == Drag::lasso)
    {
        g.setColour (accent.withAlpha (0.15f));
        g.fillRect (lasso);
        g.setColour (accent);
        g.drawRect (lasso, 1.0f);
    }

    // info for the hovered / dragged source (the same box as from above)
    const int show = grabbed >= 0 ? grabbed : hover;
    if (auto* s = bird.find (show))
        bird.drawInfoBox (g, *s, a);
    g.setFont (juce::FontOptions (10.5f));
    g.setColour (textColour.withAlpha (0.32f));
    g.drawText (T ("Ziehen: Pan + Höhe · Mausrad, Bild auf/ab: Entfernung · Alt: drehen"),
                juce::Rectangle<float> (a.getWidth() * 0.6f, 14.0f).withPosition (a.getX() + 8.0f, a.getY() + 22.0f), juce::Justification::centredLeft);
}

void PerspectiveView::paint (juce::Graphics& g)
{
    g.fillAll (background);
    bird.ensureFresh();
    const auto r = roomGeometry();
    const float scale = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
    const float key[8] = { r.w, r.d, r.h, r.lx, r.ly, (float) getWidth(), (float) getHeight(), scale };   // no string building per frame
    if (cache.isNull() || ! std::equal (key, key + 8, cacheKey))
    {
        cache = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * scale)), juce::jmax (1, juce::roundToInt ((float) getHeight() * scale)), true);
        juce::Graphics cg (cache);
        cg.addTransform (juce::AffineTransform::scale (scale));
        cg.reduceClipRegion (viewArea().toNearestInt());
        drawRoom (cg, r);
        std::copy (key, key + 8, cacheKey);
    }
    g.drawImage (cache, getLocalBounds().toFloat());
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (getLocalBounds());
        drawGrid (g);
    }
    drawPathFp (g);
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (viewArea().toNearestInt());
        drawSources (g);
    }
    drawHud (g);
    g.setColour (stageLines);
    g.drawRect (viewArea(), 1.0f);
}

//==============================================================================
int PerspectiveView::hitTest (juce::Point<float> pt) const
{
    // nearest first (drawn on top)
    int best = -1;
    float bestMetres = 1.0e9f;
    for (auto& s : bird.sources)
    {
        const auto v = see (s.effPan, s.effDist, s.effHeight, s.size);
        const float rx = v.radius, ry = v.radius;
        const float nx = (pt.x - v.centre.x) / rx, ny = (pt.y - v.centre.y) / ry;
        if (nx * nx + ny * ny <= 1.0f && v.metres < bestMetres) { bestMetres = v.metres; best = s.slot; }
    }
    if (best >= 0 || ! SharedStage::get().showImages.load()) return best;
    // not on a circle: the stretched stereo bodies (they can overlap other sources)
    for (auto& s : bird.sources)
    {
        if (! s.imgOut.valid) continue;
        const auto v = see (s.effPan, s.effDist, s.effHeight, s.size);
        const float rx = v.radius, ry = v.radius;
        const float xl = toScreen (s.imgOut.lo * 90.0f, 0.0f).x, xh = toScreen (s.imgOut.hi * 90.0f, 0.0f).x;
        if (xh - xl > 2.0f * rx && pt.x >= xl && pt.x <= xh && std::abs (pt.y - v.centre.y) <= ry && v.metres < bestMetres)
        { bestMetres = v.metres; best = s.slot; }
    }
    return best;
}

void PerspectiveView::mouseMove (const juce::MouseEvent& e)
{
    const int h = hitTest (e.position);
    if (h != hover) { hover = h; repaint(); }
    setMouseCursor (h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void PerspectiveView::endDrag()
{
    bird.endGestures();
    bird.setExternalOwnDrag (false);
    origins.clear();
    grabbed = -1;
    drag = Drag::none;
}

void PerspectiveView::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    bird.ensureFresh();
    const auto pos = e.position;
    pendingCollapse = -1;
    if (drawingPath && proc.isTrackMode())
    {
        drag = Drag::drawPath;
        const auto ang = toAngles (pos);
        drawPoints = { { juce::jlimit (-1.0f, 1.0f, ang.x / 90.0f + Shm::region().listenerX.load()), juce::jlimit (HeightModel::minDeg, HeightModel::maxDeg, ang.y) } };
        return;
    }
    const int hit = hitTest (pos);
    if (e.mods.isPopupMenu())
    {
        if (hit >= 0) bird.showSourceMenu (hit, this);
        return;
    }
    auto& selected = bird.selected;
    if (hit < 0)
    {
        if (! e.mods.isShiftDown()) selected.clear();
        drag = Drag::lasso;
        dragStart = pos;
        lasso = {};
        return;
    }
    // same rules as from above: Shift + click toggles the selection
    if (e.mods.isShiftDown() && ! e.mods.isCommandDown())
    {
        if (selected.count (hit) > 0) selected.erase (hit); else selected.insert (hit);
        drag = Drag::none;
        repaint();
        return;
    }
    if (selected.count (hit) == 0) { selected.clear(); selected.insert (hit); }
    else if (selected.size() > 1) pendingCollapse = hit;

    grabbed = hit;
    dragStart = pos;
    SharedStage::get().commitUndoPoint();
    origins = bird.collectMovers (selected, grabbed);
    if (e.mods.isAltDown())
    {
        drag = Drag::rotate;   // left / right = turn (1 px = 1 degree)
        bird.beginGestures (origins, { "direction" });
    }
    else if (e.mods.isCommandDown() && e.mods.isShiftDown())
    {
        drag = Drag::third;    // up / down = distance (up = farther away)
        bird.beginGestures (origins, { "distance" });
    }
    else
    {
        drag = Drag::move;     // pan + height; the distance is not written (no automation of it)
        bird.beginGestures (origins, { "pan", "height" });
    }
    bird.setExternalOwnDrag (grabbed == proc.getSlotIndex() && drag == Drag::move);
}

void PerspectiveView::mouseDrag (const juce::MouseEvent& e)
{
    if (e.getDistanceFromDragStart() > 3) pendingCollapse = -1;
    const bool snap = SharedStage::get().snapToGrid.load() != e.mods.isCommandDown();
    switch (drag)
    {
        case Drag::move:
        {
            const auto a0 = toAngles (dragStart), a1 = toAngles (e.position);
            const float dPan = (a1.x - a0.x) / 90.0f;          // 90 deg = 100 % pan
            const float dHeight = a1.y - a0.y;
            for (auto& o : origins)
            {
                if (! bird.stillValid (o)) continue;
                float pn = juce::jlimit (-1.0f, 1.0f, o.pan + (o.mirrored ? -dPan : dPan));
                float h = juce::jlimit (HeightModel::minDeg, HeightModel::maxDeg, o.height + dHeight);
                if (snap) { pn = std::round (pn * 20.0f) / 20.0f; h = std::round (h / 5.0f) * 5.0f; }
                bird.movePan (o.slot, pn * 100.0f);
                bird.setHeight (o.slot, h);
            }
            break;
        }
        case Drag::rotate:
        {
            const float delta = e.position.x - dragStart.x;   // 1 px = 1 degree
            for (auto& o : origins)
                if (bird.stillValid (o))
                {
                    float deg = o.direction + (o.mirrored ? -delta : delta);
                    if (snap) deg = std::round (deg / 15.0f) * 15.0f;
                    bird.setDirection (o.slot, deg);
                }
            break;
        }
        case Drag::third:
        {
            // up = farther away (fine distance)
            const float dDist = (dragStart.y - e.position.y) / juce::jmax (1.0f, viewArea().getHeight()) * 0.8f;
            for (auto& o : origins)
                if (bird.stillValid (o))
                {
                    float dd = juce::jlimit (0.0f, 1.0f, o.dist + dDist);
                    if (snap) dd = std::round (dd * 20.0f) / 20.0f;
                    bird.moveDist (o.slot, dd * 100.0f);
                }
            break;
        }
        case Drag::lasso:
        {
            lasso = juce::Rectangle<float> (dragStart, e.position);
            if (! e.mods.isShiftDown()) bird.selected.clear();
            for (auto& s : bird.sources)
                if (lasso.contains (see (s.effPan, s.effDist, s.effHeight, s.spread).centre))
                    bird.selected.insert (s.slot);
            break;
        }
        case Drag::drawPath:
        {
            const auto ang = toAngles (e.position);
            drawPoints.push_back ({ juce::jlimit (-1.0f, 1.0f, ang.x / 90.0f + Shm::region().listenerX.load()),
                                    juce::jlimit (HeightModel::minDeg, HeightModel::maxDeg, ang.y) });
            break;
        }
        case Drag::none:
            break;
    }
    repaint();
}

void PerspectiveView::mouseUp (const juce::MouseEvent&)
{
    if (pendingCollapse >= 0 && drag == Drag::move)
        bird.selected = { pendingCollapse };
    pendingCollapse = -1;
    if (drag == Drag::drawPath && drawPoints.size() > 1)
    {
        std::vector<float> len { 0.0f };
        for (size_t i = 1; i < drawPoints.size(); ++i)
        {
            // arc length in degrees (pan scaled to degrees, like on screen)
            const float dx = (drawPoints[i].x - drawPoints[i - 1].x) * 90.0f, dy = drawPoints[i].y - drawPoints[i - 1].y;
            len.push_back (len.back() + std::sqrt (dx * dx + dy * dy));
        }
        const float total = juce::jmax (1.0e-6f, len.back());
        const float dist = proc.apvts.getRawParameterValue ("distance")->load() / 100.0f;
        std::vector<Motion::PathPoint> pts;
        for (size_t i = 0; i < drawPoints.size(); ++i)
            if (i == 0 || len[i] - len[i - 1] > 0.2f || i + 1 == drawPoints.size())
                pts.push_back ({ len[i] / total, drawPoints[i].x, dist, drawPoints[i].y });
        SharedStage::get().commitUndoPoint();
        proc.setPath (pts, Motion::axesFirstPerson);
        proc.setParameterValue ("pathOn", 1.0f);
        drawingPath = false;
        drawPoints.clear();
    }
    endDrag();
    repaint();
}

void PerspectiveView::mouseDoubleClick (const juce::MouseEvent& e)
{
    // as from above: double-click = rename (a dialog, the circle here has no text field)
    const int hit = hitTest (e.position);
    if (hit >= 0)
        bird.renameInDialog (hit);
}

void PerspectiveView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    // third axis of this view: distance (over a source or the selection), away from you = scroll up
    if (std::abs (w.deltaY) < 1.0e-4f) return;
    const int hit = hitTest (e.position);
    if (hit < 0 && bird.selected.empty()) return;
    const float dir = (w.deltaY > 0.0f ? 1.0f : -1.0f) * (w.isReversed ? -1.0f : 1.0f);
    bird.stepAxis (StageView::Axis::distance, dir * (e.mods.isShiftDown() ? 0.5f : 2.0f), hit);
}

bool PerspectiveView::keyPressed (const juce::KeyPress& key)
{
    if (bird.handleCommonKey (key)) { drawingPath = false; repaint(); return true; }
    const auto mods = key.getModifiers();
    const float f = mods.isShiftDown() ? 5.0f : 1.0f;
    const int code = key.getKeyCode();
    // arrows = the two axes of this view (pan, height), Page Up/Down = the third one (distance)
    if (code == juce::KeyPress::leftKey)     { bird.stepAxis (StageView::Axis::pan, -2.0f * f); return true; }
    if (code == juce::KeyPress::rightKey)    { bird.stepAxis (StageView::Axis::pan, 2.0f * f); return true; }
    if (code == juce::KeyPress::upKey)       { bird.stepAxis (StageView::Axis::height, 1.0f * f); return true; }
    if (code == juce::KeyPress::downKey)     { bird.stepAxis (StageView::Axis::height, -1.0f * f); return true; }
    if (code == juce::KeyPress::pageUpKey)   { bird.stepAxis (StageView::Axis::distance, 1.0f * f); return true; }
    if (code == juce::KeyPress::pageDownKey) { bird.stepAxis (StageView::Axis::distance, -1.0f * f); return true; }
    return false;
}
