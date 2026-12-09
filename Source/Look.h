// Smooth - visual style: light warm-grey faceplate, anthracite knobs,
// recessed dark displays with cream / amber graphics, Inter typeface (SIL OFL 1.1).
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

namespace ui
{
// faceplate
const juce::Colour face     (0xffd9d7d2), faceLo (0xffcac8c2), faceHi (0xffe7e5e0);
const juce::Colour line     (0xffa6a39d), lineSoft (0xffbdbab4);
const juce::Colour ink      (0xff2a2927), sub (0xff6b6863), faint (0xff8e8b85);
const juce::Colour amberInk (0xffa5631b);   // amber text on the light faceplate
// displays
const juce::Colour disp     (0xff18191b), dispLine (0xff2f3134), dispInk (0xffe9e0cc), dispSub (0xff8d877b);
const juce::Colour good     (0xffe9e0cc), warn (0xffe25a4d), amber (0xffe9a43f), cool (0xffaac0d3);
// controls
const juce::Colour buttonOn (0xff2e2e31), bypassOn (0xffb5443b), soloOn (0xffe3a748), ledOff (0xff9b978f);

struct Fonts
{
    juce::Typeface::Ptr light, regular, medium, semibold;

    static Fonts& get()
    {
        static Fonts f;
        return f;
    }

private:
    Fonts()
    {
        light    = juce::Typeface::createSystemTypefaceFor (BinaryData::InterLight_otf,    BinaryData::InterLight_otfSize);
        regular  = juce::Typeface::createSystemTypefaceFor (BinaryData::InterRegular_otf,  BinaryData::InterRegular_otfSize);
        medium   = juce::Typeface::createSystemTypefaceFor (BinaryData::InterMedium_otf,   BinaryData::InterMedium_otfSize);
        semibold = juce::Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_otf, BinaryData::InterSemiBold_otfSize);
    }
};

// weight: 0 light, 1 regular, 2 medium, 3 semibold
inline juce::Font font (float height, int weight = 1, float kerning = 0.0f)
{
    // small text is drawn a bit larger and never in the light/regular cut: thin strokes at small sizes look blurry
    if (height < 11.0f) { height = juce::jmax (height + 0.5f, 10.0f); weight = juce::jmax (weight, 2); }
    else if (height < 12.5f && weight < 2 && height > 0) weight = 2;
    auto& f = Fonts::get();
    auto t = weight == 0 ? f.light : weight == 1 ? f.regular : weight == 2 ? f.medium : f.semibold;
    return juce::Font (juce::FontOptions (t).withHeight (height).withKerningFactor (kerning));
}

inline juce::Point<float> polar (juce::Point<float> c, float r, float angle)
{
    return { c.x + r * std::sin (angle), c.y - r * std::cos (angle) };
}

// recessed dark display window
inline void drawDisplay (juce::Graphics& g, juce::Rectangle<float> r, float corner = 3.0f)
{
    g.setColour (juce::Colours::white.withAlpha (0.55f));                     // lower lip highlight on the faceplate
    g.drawRoundedRectangle (r.translated (0, 1.0f), corner, 1.0f);
    g.setColour (disp);
    g.fillRoundedRectangle (r, corner);
    g.setColour (juce::Colours::black.withAlpha (0.55f));                     // inner top shadow
    g.drawLine (r.getX() + corner, r.getY() + 0.75f, r.getRight() - corner, r.getY() + 0.75f, 1.5f);
    g.setColour (juce::Colour (0xff0d0e0f));
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
}
} // namespace ui

class HardwareLookAndFeel : public juce::LookAndFeel_V4
{
public:
    HardwareLookAndFeel()
    {
        using namespace juce;
        setDefaultSansSerifTypeface (ui::Fonts::get().regular);

        setColour (ResizableWindow::backgroundColourId, ui::face);
        setColour (Slider::textBoxTextColourId, ui::ink);
        setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
        setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (Slider::textBoxHighlightColourId, ui::amber.withAlpha (0.35f));
        setColour (Label::textColourId, ui::ink);
        setColour (Label::textWhenEditingColourId, ui::ink);
        setColour (Label::backgroundWhenEditingColourId, ui::faceHi);
        setColour (Label::outlineWhenEditingColourId, ui::line);
        setColour (TextEditor::textColourId, ui::ink);
        setColour (TextEditor::backgroundColourId, ui::faceHi);
        setColour (TextEditor::highlightColourId, ui::amber.withAlpha (0.35f));
        setColour (TextEditor::highlightedTextColourId, ui::ink);
        setColour (CaretComponent::caretColourId, ui::ink);

        setColour (ComboBox::backgroundColourId, ui::faceHi);
        setColour (ComboBox::textColourId, ui::ink);
        setColour (ComboBox::outlineColourId, ui::line);
        setColour (ComboBox::arrowColourId, ui::ink);
        setColour (PopupMenu::backgroundColourId, Colour (0xfff2f0eb));
        setColour (PopupMenu::textColourId, ui::ink);
        setColour (PopupMenu::highlightedBackgroundColourId, ui::buttonOn);
        setColour (PopupMenu::highlightedTextColourId, ui::dispInk);
        setColour (PopupMenu::headerTextColourId, ui::sub);

        setColour (TooltipWindow::backgroundColourId, Colour (0xfffbfaf6));
        setColour (TooltipWindow::textColourId, ui::ink);
        setColour (TooltipWindow::outlineColourId, ui::line);

        setColour (TextButton::buttonColourId, ui::faceHi);
        setColour (TextButton::buttonOnColourId, ui::buttonOn);
        setColour (TextButton::textColourOffId, ui::ink);
        setColour (TextButton::textColourOnId, ui::dispInk);
        setColour (ToggleButton::textColourId, ui::ink);
        setColour (ToggleButton::tickColourId, ui::amber);
    }

    // ---- knob: anthracite cap, cream pointer, engraved scale
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startA, float endA, juce::Slider&) override
    {
        using namespace juce;
        auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
        const float R = jmin (b.getWidth(), b.getHeight()) * 0.5f;
        const auto c = b.getCentre();
        const float kr = R * 0.68f;

        for (int i = 0; i <= 10; ++i)                                           // scale
        {
            const float a = startA + (endA - startA) * (float) i / 10.0f;
            const bool major = i == 0 || i == 5 || i == 10;
            g.setColour (major ? ui::sub : ui::faint);
            g.drawLine ({ ui::polar (c, R * (major ? 0.80f : 0.84f), a), ui::polar (c, R * 0.97f, a) }, major ? 1.3f : 0.9f);
        }

        g.setColour (Colours::black.withAlpha (0.28f));                          // drop shadow
        g.fillEllipse (Rectangle<float> (kr * 2.0f + 2.0f, kr * 2.0f + 2.0f).withCentre (c.translated (0, 1.8f)));

        ColourGradient body (Colour (0xff4d4d51), c.x, c.y - kr, Colour (0xff1b1b1d), c.x, c.y + kr, false);
        g.setGradientFill (body);
        g.fillEllipse (Rectangle<float> (kr * 2.0f, kr * 2.0f).withCentre (c));

        const float cr = kr * 0.80f;                                             // cap
        ColourGradient cap (Colour (0xff3a3a3d), c.x, c.y - cr, Colour (0xff27272a), c.x, c.y + cr, false);
        g.setGradientFill (cap);
        g.fillEllipse (Rectangle<float> (cr * 2.0f, cr * 2.0f).withCentre (c));
        g.setColour (Colours::white.withAlpha (0.10f));
        g.drawEllipse (Rectangle<float> (cr * 2.0f, cr * 2.0f).withCentre (c).reduced (0.5f), 1.0f);

        const float a = startA + pos * (endA - startA);                          // pointer
        Path p;
        p.startNewSubPath (ui::polar (c, kr * 0.28f, a));
        p.lineTo (ui::polar (c, kr * 0.90f, a));
        g.setColour (ui::dispInk);
        g.strokePath (p, PathStrokeType (2.2f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (ui::font (11.5f, 2));
        l->setColour (juce::Label::textColourId, ui::ink);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        return l;
    }

    // ---- push buttons: light, slightly raised; when engaged: dark (or coloured) and pressed in
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        using namespace juce;
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        auto base = b.findColour (on ? TextButton::buttonOnColourId : TextButton::buttonColourId);
        if (down) base = base.darker (0.12f);
        else if (over) base = base.brighter (on ? 0.08f : 0.04f);

        g.setGradientFill (ColourGradient (base.brighter (on ? 0.04f : 0.10f), r.getX(), r.getY(),
                                           base.darker (on ? 0.10f : 0.05f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (on ? base.darker (0.45f) : ui::line);
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        if (! on)
        {
            g.setColour (Colours::white.withAlpha (0.55f));
            g.drawLine (r.getX() + 3.0f, r.getY() + 1.0f, r.getRight() - 3.0f, r.getY() + 1.0f, 1.0f);
        }
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override { return ui::font (12.0f, 2); }

    // ---- switches: small LED + label
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        using namespace juce;
        auto r = b.getLocalBounds().toFloat();
        const float d = 8.0f;
        auto led = Rectangle<float> (r.getX() + 2.0f, r.getCentreY() - d * 0.5f, d, d);
        const bool on = b.getToggleState();
        const auto col = b.findColour (ToggleButton::tickColourId);

        if (on)
        {
            g.setColour (col.withAlpha (0.30f));
            g.fillEllipse (led.expanded (3.0f));
            g.setGradientFill (ColourGradient (col.brighter (0.6f), led.getCentreX(), led.getCentreY() - 1.0f,
                                               col.darker (0.1f), led.getCentreX(), led.getBottom(), true));
        }
        else
            g.setGradientFill (ColourGradient (ui::ledOff.brighter (0.15f), led.getCentreX(), led.getY(),
                                               ui::ledOff.darker (0.25f), led.getCentreX(), led.getBottom(), false));
        g.fillEllipse (led);
        g.setColour (Colour (0xff5f5b55).withAlpha (0.9f));
        g.drawEllipse (led, 0.8f);

        g.setColour (b.findColour (ToggleButton::textColourId).withMultipliedAlpha (over ? 1.0f : 0.92f));
        g.setFont (ui::font (12.0f, 2));
        g.drawText (b.getButtonText(), r.withTrimmedLeft (d + 9.0f), Justification::centredLeft, true);
    }

    // ---- selectors
    void drawComboBox (juce::Graphics& g, int w, int h, bool down, int, int, int, int, juce::ComboBox& box) override
    {
        using namespace juce;
        auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        auto base = box.findColour (ComboBox::backgroundColourId);
        if (down) base = base.darker (0.06f);
        g.setGradientFill (ColourGradient (base.brighter (0.06f), 0, r.getY(), base.darker (0.05f), 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (box.findColour (ComboBox::outlineColourId));
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        g.setColour (Colours::white.withAlpha (0.55f));
        g.drawLine (r.getX() + 3.0f, r.getY() + 1.0f, r.getRight() - 3.0f, r.getY() + 1.0f, 1.0f);

        Path arrow;
        const float ax = (float) w - 13.0f, ay = (float) h * 0.5f;
        arrow.startNewSubPath (ax - 3.5f, ay - 1.5f);
        arrow.lineTo (ax, ay + 2.0f);
        arrow.lineTo (ax + 3.5f, ay - 1.5f);
        g.setColour (box.findColour (ComboBox::arrowColourId).withAlpha (box.isEnabled() ? 0.85f : 0.35f));
        g.strokePath (arrow, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return ui::font (12.0f, 2); }
    juce::Font getPopupMenuFont() override { return ui::font (13.0f, 1); }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (6, 1, box.getWidth() - 26, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    // ---- tooltips
    juce::Rectangle<int> getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent) override
    {
        auto layout = tooltipLayout (text, 340.0f);
        const int w = (int) std::ceil (layout.getWidth()) + 22, h = (int) std::ceil (layout.getHeight()) + 14;
        return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 24,
                                     pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h).constrainedWithin (parent);
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
        g.setColour (findColour (juce::TooltipWindow::backgroundColourId));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (findColour (juce::TooltipWindow::outlineColourId));
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
        // lay out with the same maximum width as getTooltipBounds, so the text wraps identically and is never cut
        tooltipLayout (text, 340.0f).draw (g, r.reduced (11.0f, 7.0f));
    }

private:
    static juce::TextLayout tooltipLayout (const juce::String& text, float maxWidth)
    {
        juce::AttributedString s;
        s.setJustification (juce::Justification::topLeft);
        s.append (text, ui::font (13.0f, 1), ui::ink);
        s.setLineSpacing (2.0f);
        juce::TextLayout tl;
        tl.createLayout (s, maxWidth);
        return tl;
    }
};
