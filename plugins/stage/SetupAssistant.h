#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include "PluginProcessor.h"

// Setup check: looks at ALL Spatzelino instances on this computer (also in other programs,
// via the shared memory) and lists what is probably wrong, each with a fix where one is
// possible. Fixes for instances of other programs go through their command mailbox.
namespace SetupCheck
{
    enum Level { info = 0, warning = 1, problem = 2 };
    struct Issue
    {
        int level = info;
        juce::String title, detail, fixLabel;
        std::function<void()> fix;   // empty: nothing to fix automatically
    };
    // openAssistant: called by issues whose fix is "set it up with the assistant"
    std::vector<Issue> run (SpatzelinoStageProcessor& self, std::function<void()> openAssistant);
    int countAtLeast (const std::vector<Issue>&, int level);
}

// List of the check results (overlay over the views)
class CheckPanel : public juce::Component, private juce::Timer
{
public:
    CheckPanel (SpatzelinoStageProcessor&, std::function<void()> openAssistant, std::function<void()> close);
    ~CheckPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh (bool force);

private:
    void timerCallback() override { refresh (false); }
    struct Row : public juce::Component
    {
        SetupCheck::Issue issue;
        juce::TextButton fixButton;
        void paint (juce::Graphics&) override;
        void resized() override;
    };
    SpatzelinoStageProcessor& proc;
    std::function<void()> openAssistant, onClose;
    juce::Viewport viewport;
    juce::Component list;
    juce::OwnedArray<Row> rows;
    juce::TextButton assistantButton, closeButton;
    juce::String lastKey;
};

// Step-by-step setup. Hall-Return: type -> bus -> who makes the reverb -> connect tracks.
// Track: how to create the Hall-Returns in Cubase.
class AssistantPanel : public juce::Component
{
public:
    AssistantPanel (SpatzelinoStageProcessor&, std::function<void()> openCheck, std::function<void()> close);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void showStep (int);
    void setParam (const char* id, float value);
    SpatzelinoStageProcessor& proc;
    std::function<void()> openCheck, onClose;
    int step = 0;
    juce::String heading, text;
    juce::OwnedArray<juce::TextButton> choices;
    juce::TextButton backButton, nextButton, closeButton;
};
