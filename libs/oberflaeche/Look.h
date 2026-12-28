#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Visual design "dark & noble": deep anthracite surfaces, one violet accent, a teal value
// colour, soft glows, Inter typeface (SIL Open Font License, embedded).
namespace Look
{
    namespace C
    {
        const juce::Colour window   { 0xff0b0c10 };
        const juce::Colour card     { 0xff13151b };
        const juce::Colour cardHi   { 0xff181a22 };
        const juce::Colour control  { 0xff1c1f28 };
        const juce::Colour line     { 0xff2a2e3a };
        const juce::Colour text     { 0xffe9eaf0 };
        const juce::Colour muted    { 0xff8d92a5 };
        const juce::Colour accent   { 0xffb48cdc };
        const juce::Colour value    { 0xff6fd6c8 };
        const juce::Colour warn     { 0xffe0565b };
        const juce::Colour amber    { 0xffe0a040 };
    }

    juce::Typeface::Ptr regular();
    juce::Typeface::Ptr semibold();
    juce::Typeface::Ptr bold();
    juce::FontOptions font (float height, int weight = 0);   // 0 regular, 1 semibold, 2 bold

    // the shared look of all Spatzelino windows
    class Feel : public juce::LookAndFeel_V4
    {
    public:
        Feel();
        juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
        juce::Label* createSliderTextBox (juce::Slider&) override;
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
        void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
        juce::Font getPopupMenuFont() override;
        void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
        void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
        juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
        juce::Font getLabelFont (juce::Label&) override;
        juce::Font getAlertWindowMessageFont() override;
        juce::Font getAlertWindowTitleFont() override;
    };

    Feel& shared();

    // group colours: 16 fixed ones (distinct on the dark stage); group n uses n-1 by default
    constexpr int numGroupColours = 16;
    inline juce::Colour groupPalette (int i)
    {
        static const juce::uint32 c[numGroupColours] = { 0xffe5484d, 0xfff2994a, 0xfff5c33b, 0xffe6e15c, 0xffa3d65c, 0xff4cc38a, 0xff2ec4b6, 0xff4cc9f0,
                                                         0xff5b9ee0, 0xff4361ee, 0xff7b6cf6, 0xffb48cdc, 0xffc86dd7, 0xffe86fae, 0xfff28ca0, 0xff9aa1b2 };
        return juce::Colour (c[((i % numGroupColours) + numGroupColours) % numGroupColours]);
    }

    // a card: rounded surface with a faint top highlight and border
    void card (juce::Graphics&, juce::Rectangle<float>, float radius = 12.0f, juce::Colour fill = C::card);
}
