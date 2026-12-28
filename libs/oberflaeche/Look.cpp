#include "Look.h"
#include "BinaryData.h"

namespace Look
{
juce::Typeface::Ptr regular()  { static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::InterRegular_ttf, BinaryData::InterRegular_ttfSize); return t; }
juce::Typeface::Ptr semibold() { static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_ttf, BinaryData::InterSemiBold_ttfSize); return t; }
juce::Typeface::Ptr bold()     { static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::InterBold_ttf, BinaryData::InterBold_ttfSize); return t; }

juce::FontOptions font (float height, int weight)
{
    return juce::FontOptions (weight == 2 ? bold() : weight == 1 ? semibold() : regular()).withHeight (height);
}

Feel& shared() { static Feel f; return f; }

void card (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour fill)
{
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r.translated (0.0f, 2.0f), radius);   // soft drop shadow
    g.setGradientFill (juce::ColourGradient (fill.brighter (0.04f), r.getX(), r.getY(), fill.darker (0.06f), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, radius);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}

Feel::Feel()
{
    setColour (juce::ResizableWindow::backgroundColourId, C::window);
    setColour (juce::TextButton::buttonColourId, C::control);
    setColour (juce::TextButton::buttonOnColourId, C::accent.darker (0.25f));
    setColour (juce::TextButton::textColourOffId, C::text);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::ComboBox::backgroundColourId, C::control);
    setColour (juce::ComboBox::textColourId, C::text);
    setColour (juce::ComboBox::outlineColourId, C::line);
    setColour (juce::ComboBox::arrowColourId, C::muted);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff15171e));
    setColour (juce::PopupMenu::textColourId, C::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, C::accent.withAlpha (0.28f));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::PopupMenu::headerTextColourId, C::muted);
    setColour (juce::Label::textColourId, C::text);
    setColour (juce::Slider::rotarySliderFillColourId, C::accent);
    setColour (juce::Slider::textBoxTextColourId, C::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, C::accent.withAlpha (0.4f));
    setColour (juce::TextEditor::backgroundColourId, C::control);
    setColour (juce::TextEditor::outlineColourId, C::line);
    setColour (juce::TextEditor::focusedOutlineColourId, C::accent);
    setColour (juce::TextEditor::textColourId, C::text);
    setColour (juce::TextEditor::highlightColourId, C::accent.withAlpha (0.35f));
    setColour (juce::AlertWindow::backgroundColourId, C::card);
    setColour (juce::AlertWindow::textColourId, C::text);
    setColour (juce::AlertWindow::outlineColourId, C::line);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xf2101116));
    setColour (juce::TooltipWindow::textColourId, C::text);
    setColour (juce::TooltipWindow::outlineColourId, C::line);
    setColour (juce::ScrollBar::thumbColourId, C::line.brighter (0.3f));
}

juce::Typeface::Ptr Feel::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName() || f.getTypefaceName().isEmpty())
        return f.isBold() ? semibold() : regular();
    return LookAndFeel_V4::getTypefaceForFont (f);
}

void Feel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float arcR = r - 3.0f;
    const float angle = start + pos * (end - start);
    const bool enabled = s.isEnabled();
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const float zeroPos = bipolar ? (float) s.valueToProportionOfLength (0.0) : 0.0f;
    const float zeroAngle = start + zeroPos * (end - start);
    auto accentCol = (s.findColour (juce::Slider::rotarySliderFillColourId) == juce::Colour() ? C::accent : s.findColour (juce::Slider::rotarySliderFillColourId));
    if (! enabled) accentCol = C::muted.withAlpha (0.5f);

    // body: dark well with a soft rim
    const float bodyR = arcR - 7.0f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff252833), c.x, c.y - bodyR, juce::Colour (0xff12141a), c.x, c.y + bodyR, false));
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (c));
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (c).reduced (0.5f), 1.0f);

    // track and value arc (with a glow)
    juce::Path track;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, start, end, true);
    g.setColour (C::line);
    g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (std::abs (angle - zeroAngle) > 0.001f)
    {
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, juce::jmin (zeroAngle, angle), juce::jmax (zeroAngle, angle), true);
        g.setColour (accentCol.withAlpha (0.18f));
        g.strokePath (arc, juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accentCol);
        g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    // pointer
    const juce::Point<float> dir (std::sin (angle), -std::cos (angle));
    g.setColour (enabled ? C::text : C::muted);
    g.drawLine ({ c + dir * bodyR * 0.35f, c + dir * bodyR * 0.85f }, 2.2f);
    // the value dot on the arc
    g.setColour (enabled ? juce::Colours::white : C::muted);
    g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (c + dir * arcR));
}

juce::Label* Feel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (font (12.5f, 1));
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::textColourId, C::value);
    return l;
}

void Feel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const bool tab = b.getRadioGroupId() == 77;
    if (tab)
    {
        // page tabs: flat, the active one gets a light surface and an accent line
        if (on || over)
        {
            g.setColour ((on ? C::cardHi : C::control).withAlpha (on ? 1.0f : 0.6f));
            g.fillRoundedRectangle (r, 8.0f);
        }
        if (on)
        {
            g.setColour (C::accent);
            g.fillRoundedRectangle (r.removeFromBottom (2.5f).reduced (r.getWidth() * 0.18f, 0.0f), 1.25f);
        }
        return;
    }
    if (b.getProperties().contains ("swatch"))
    {
        // colour swatch: the colour itself, the chosen one with a white ring
        g.setColour (b.findColour (juce::TextButton::buttonColourId).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.fillRoundedRectangle (r.reduced (on ? 3.0f : 1.0f), 5.0f);
        if (on || over)
        {
            g.setColour (juce::Colours::white.withAlpha (on ? 1.0f : 0.5f));
            g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, on ? 2.0f : 1.0f);
        }
        return;
    }
    const float rad = juce::jmin (8.0f, r.getHeight() * 0.5f);
    auto base = on ? b.findColour (juce::TextButton::buttonOnColourId) : bg;
    if (! b.isEnabled()) base = base.withMultipliedAlpha (0.5f);
    if (over) base = base.brighter (0.08f);
    if (down) base = base.darker (0.1f);
    g.setGradientFill (juce::ColourGradient (base.brighter (0.06f), r.getX(), r.getY(), base.darker (0.08f), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, rad);
    g.setColour (on ? C::accent.brighter (0.2f).withAlpha (0.9f) : juce::Colours::white.withAlpha (over ? 0.14f : 0.07f));
    g.drawRoundedRectangle (r, rad, 1.0f);
    if (on)
    {
        g.setColour (C::accent.withAlpha (0.18f));
        g.drawRoundedRectangle (r.expanded (1.5f), rad + 1.5f, 2.0f);   // glow
    }
}

void Feel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool)
{
    const bool tab = b.getRadioGroupId() == 77;
    const bool on = b.getToggleState();
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (tab ? (on ? C::text : (over ? C::text.withAlpha (0.85f) : C::muted)) : (b.isEnabled() ? C::text : C::muted));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 2), juce::Justification::centred, 1, 0.7f);
}

juce::Font Feel::getTextButtonFont (juce::TextButton& b, int h)
{
    return juce::Font (font (juce::jmin (14.0f, (float) h * 0.48f), b.getRadioGroupId() == 77 && b.getToggleState() ? 2 : 1));
}

void Feel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 7.0f);
    g.setColour (juce::Colours::white.withAlpha (box.isMouseOver (true) ? 0.14f : 0.07f));
    g.drawRoundedRectangle (r, 7.0f, 1.0f);
    // chevron
    const float cx = (float) w - 14.0f, cy = (float) h * 0.5f;
    juce::Path p;
    p.startNewSubPath (cx - 4.0f, cy - 2.0f); p.lineTo (cx, cy + 2.5f); p.lineTo (cx + 4.0f, cy - 2.0f);
    g.setColour (C::muted);
    g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font Feel::getComboBoxFont (juce::ComboBox&) { return juce::Font (font (13.0f)); }

void Feel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (8, 1, box.getWidth() - 28, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

juce::Font Feel::getPopupMenuFont() { return juce::Font (font (13.5f)); }

void Feel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
    g.setColour (C::line);
    g.drawRect (0, 0, w, h, 1);
}

void Feel::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h);
    g.setColour (findColour (juce::TooltipWindow::backgroundColourId));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (C::line);
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    juce::AttributedString s;
    s.setJustification (juce::Justification::centredLeft);
    s.append (text, juce::Font (font (12.5f)), C::text);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths (s, (float) w - 20.0f);
    tl.draw (g, r.reduced (10.0f, 6.0f));
}

juce::Rectangle<int> Feel::getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    juce::AttributedString s;
    s.append (text, juce::Font (font (12.5f)), C::text);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths (s, 340.0f);
    const int w = (int) std::ceil (tl.getWidth()) + 22, h = (int) std::ceil (tl.getHeight()) + 14;
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 12,
                                 pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h).constrainedWithin (parent);
}

juce::Font Feel::getLabelFont (juce::Label& l)
{
    const auto f = l.getFont();
    return juce::Font (font (f.getHeight(), f.isBold() ? 1 : 0));
}

juce::Font Feel::getAlertWindowMessageFont() { return juce::Font (font (14.0f)); }
juce::Font Feel::getAlertWindowTitleFont()   { return juce::Font (font (16.0f, 2)); }
}
