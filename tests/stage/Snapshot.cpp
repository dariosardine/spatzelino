// Renders every tab of every mode to /tmp/snap_*.png (layout check)
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "SharedStage.h"
#include "SetupAssistant.h"
#include <juce_gui_basics/juce_gui_basics.h>

static void setP (SpatzelinoStageProcessor& p, const char* id, float v)
{ auto* prm = p.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); }

static juce::File bildOrdner;
static void snap (juce::Component& c, const juce::String& name)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds());
    juce::File f = bildOrdner.getChildFile ("stage_" + name + ".png");
    f.deleteFile(); juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
}

static void feed (std::initializer_list<SpatzelinoStageProcessor*> ps, int blocks)
{
    juce::Random rng (3);
    juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer midi;
    // realistic material: vocal and guitars mono, piano a stereo recording, drums wide
    const float spread[] = { 0.0f, 0.0f, 0.0f, 0.7f, 1.6f, 0.0f, 0.0f };
    for (int k = 0; k < blocks; ++k)
        for (size_t idx = 0; idx < ps.size(); ++idx)
        {
            auto* p = ps.begin()[idx];
            const float w = spread[juce::jmin<size_t> (idx, 6)];
            for (int i = 0; i < 512; ++i) { const float m = rng.nextFloat() - 0.5f; b.setSample (0, i, 0.3f * (m + w * (rng.nextFloat() - 0.5f))); b.setSample (1, i, 0.3f * (m + w * (rng.nextFloat() - 0.5f))); }
            if (p->isRoomMode()) b.clear();
            p->processBlock (b, midi);
        }
}

static void allTabs (juce::AudioProcessorEditor& ed, const juce::String& prefix)
{
    juce::Array<juce::TextButton*> tabs;
    for (auto* child : ed.getChildren())
        if (auto* b = dynamic_cast<juce::TextButton*> (child))
            if (b->getRadioGroupId() == 77)
                tabs.add (b);
    for (int i = 0; i < tabs.size(); ++i)
    {
        tabs[i]->setToggleState (true, juce::dontSendNotification);
        if (tabs[i]->onClick) tabs[i]->onClick();
        snap (ed, prefix + "_" + juce::String (i) + "_" + tabs[i]->getButtonText().removeCharacters (" -/"));
    }
}

int stageBilder (int argc, char** argv);
int stageBilder (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    bildOrdner = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "build/bilder"); bildOrdner.createDirectory();
    SpatzelinoStageProcessor v, a, b, c, d, room, prev;
    for (auto* p : { &v, &a, &b, &c, &d, &room, &prev }) p->prepareToPlay (48000, 512);
    v.updateTrackProperties ({ juce::String ("Lead Vocal"), 0xffd96ad0u });
    a.updateTrackProperties ({ juce::String ("Gitarre L"), 0xffe06c5bu });
    b.updateTrackProperties ({ juce::String ("Gitarre R"), 0xff5b9ee0u });
    c.updateTrackProperties ({ juce::String ("Klavier"), 0xffd9b44au });
    d.updateTrackProperties ({ juce::String ("Drums"), 0xff6ad99au });
    setP (v, "distance", 10);
    setP (a, "pan", -60); setP (a, "distance", 35); a.setLocked (true); a.setGroup (1); Shm::writeGroupName (1, "Gitarren");
    setP (b, "pan", 60); setP (b, "distance", 35); setP (b, "direction", 60); b.setGroup (1); b.setGroupMirror (true);
    setP (c, "pan", 30); setP (c, "distance", 55); setP (c, "size", 60);
    setP (d, "distance", 75); setP (d, "lfoOn", 1);
    setP (v, "pan", 4); setP (v, "height", 6);
    setP (d, "height", 22); setP (a, "height", -12); setP (b, "height", 10); setP (c, "height", 30);
    setP (room, "mode", 1); setP (room, "roomType", 3); setP (room, "reverbEngine", 1);
    room.updateTrackProperties ({ juce::String ("Hall Kirche"), {} });
    setP (room, "busType", 1);
    setP (v, "sendC", -6); setP (v, "sendA", -14); setP (a, "sendB", -10); setP (c, "level", -3.5f);
    setP (prev, "mode", 2);
    c.setPath ({ { 0.0f, 0.3f, 0.55f }, { 0.5f, -0.4f, 0.3f }, { 1.0f, 0.3f, 0.55f } });
    feed ({ &v, &a, &b, &c, &d, &room }, 60);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
    feed ({ &v, &a, &b, &c, &d, &room }, 20);

    {
        // a group member: its pages (with "Gruppe")
        Shm::region().group[1].colour.store (0xff4cc38au);   // guitars green
        std::unique_ptr<juce::AudioProcessorEditor> ed (a.createEditor());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        allTabs (*ed, "member");
    }
    for (auto [p, name] : { std::pair { &c, "track" }, std::pair { &room, "room" }, std::pair { &prev, "preview" } })
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        allTabs (*ed, name);
        if (p == &c)
            if (auto* se = dynamic_cast<SpatzelinoStageEditor*> (ed.get()))
            {
                for (auto* child : se->getChildren())
                    if (auto* sv = dynamic_cast<StageView*> (child))
                    {
                        sv->setView (StageView::View::analysis);
                        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
                        snap (*se, "track_view_analysis");
                        sv->setView (StageView::View::spectrum);
                        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
                        snap (*se, "track_view_spectrum");
                        sv->setView (StageView::View::matrix);
                        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
                        se->resized();
                        snap (*se, "track_view_matrix");
                        sv->setView (StageView::View::stage);
                    }
                se->setSize (940, 720);
                snap (*se, "track_min_size");
            }
    }
    // Einfach mode, setup check, assistant
    SpatzelinoStageEditor::setProfiMode (false);
    for (auto [p, name] : { std::pair { &c, "simple_track" }, std::pair { &room, "simple_room" } })
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
        allTabs (*ed, name);
    }
    SpatzelinoStageEditor::setProfiMode (true);
    {
        setP (v, "monoCheck", 1); setP (a, "compare", 1); setP (d, "sendE", -10);
        feed ({ &v, &a, &b, &c, &d, &room }, 10);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        std::unique_ptr<juce::AudioProcessorEditor> ed (c.createEditor());
        auto* se = dynamic_cast<SpatzelinoStageEditor*> (ed.get());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
        se->openCheck();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        snap (*se, "check_panel");
        se->openAssistant();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        snap (*se, "assistant_track");
        setP (v, "monoCheck", 0); setP (a, "compare", 0);
    }
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (room.createEditor());
        auto* se = dynamic_cast<SpatzelinoStageEditor*> (ed.get());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        se->openAssistant();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        snap (*se, "assistant_room_1");
        // click "Weiter" through the steps
        for (int step = 2; step <= 4; ++step)
        {
            for (auto* child : se->getChildren())
                if (auto* ap = dynamic_cast<AssistantPanel*> (child))
                    for (auto* b2 : ap->getChildren())
                        if (auto* tb = dynamic_cast<juce::TextButton*> (b2))
                            if (tb->getButtonText() == "Weiter" && tb->isVisible()) { tb->triggerClick(); break; }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            snap (*se, "assistant_room_" + juce::String (step));
        }
    }
    // first person alone, large window
    {
        c.apvts.state.setProperty ("viewLayout", 1, nullptr);
        std::unique_ptr<juce::AudioProcessorEditor> ed (c.createEditor());
        ed->setSize (1400, 980);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        snap (*ed, "fp_large");
        ed->setSize (1000, 820);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        snap (*ed, "fp_default");
        c.apvts.state.setProperty ("viewLayout", 0, nullptr);
        std::unique_ptr<juce::AudioProcessorEditor> ed2 (c.createEditor());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
        snap (*ed2, "bird_only");
    }
    return 0;
}
