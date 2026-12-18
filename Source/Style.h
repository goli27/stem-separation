#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// macOS dark-appearance palette and type scale (HIG: 13 pt body, 11 pt secondary, min 10 pt).
namespace Style
{
    const juce::Colour window      (0xff1e1e1e);
    const juce::Colour card        (0xff2c2c2e);   // secondarySystemBackground
    const juce::Colour cardHover   (0xff3a3a3c);
    const juce::Colour separator   (0x33ffffff);
    const juce::Colour label       (0xf2ffffff);   // primary label
    const juce::Colour secondary   (0x99ebebf5);   // secondaryLabel
    const juce::Colour tertiary    (0x4debebf5);   // tertiaryLabel
    const juce::Colour accent      (0xff0a84ff);   // systemBlue, only for the primary action + progress
    const juce::Colour danger      (0xffff453a);   // systemRed

    inline juce::Font body()        { return juce::FontOptions (13.0f); }
    inline juce::Font bodyBold()    { return juce::FontOptions (13.0f, juce::Font::bold); }
    inline juce::Font small()       { return juce::FontOptions (11.0f); }
    inline juce::Font title()       { return juce::FontOptions (17.0f, juce::Font::bold); }
    inline juce::Font sectionHead() { return juce::FontOptions (11.0f, juce::Font::bold); }

    constexpr float cardRadius = 10.0f;
    constexpr float controlRadius = 6.0f;
}

class AppleLookAndFeel : public juce::LookAndFeel_V4
{
public:
    AppleLookAndFeel()
    {
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xf0323234));
        setColour (juce::PopupMenu::textColourId, Style::label);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, Style::accent);
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::ComboBox::textColourId, Style::label);
        setColour (juce::ComboBox::arrowColourId, Style::secondary);
        setColour (juce::TextButton::textColourOffId, Style::label);
        setColour (juce::TextButton::textColourOnId, Style::label);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff3a3a3c));
        setColour (juce::TooltipWindow::textColourId, Style::label);
        setColour (juce::TooltipWindow::outlineColourId, juce::Colours::transparentBlack);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override       { return Style::body(); }
    juce::Font getComboBoxFont (juce::ComboBox&) override                { return Style::body(); }
    juce::Font getPopupMenuFont() override                                { return Style::body(); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base,
                               bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto c = base;
        if (! b.isEnabled())   c = c.withMultipliedAlpha (0.4f);
        else if (down)         c = c.brighter (0.15f);
        else if (over)         c = c.brighter (0.08f);
        g.setColour (c);
        g.fillRoundedRectangle (r, Style::controlRadius);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setFont (b.getProperties()["bold"] ? Style::bodyBold() : Style::body());
        g.setColour (Style::label.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (box.isMouseOver (true) ? Style::cardHover.brighter (0.05f) : Style::cardHover);
        g.fillRoundedRectangle (r, Style::controlRadius);

        // up/down chevrons like an NSPopUpButton
        auto a = juce::Rectangle<float> ((float) w - 18.0f, 0, 12.0f, (float) h).withSizeKeepingCentre (7.0f, 11.0f);
        juce::Path p;
        p.startNewSubPath (a.getX(), a.getY() + 3.5f);  p.lineTo (a.getCentreX(), a.getY());  p.lineTo (a.getRight(), a.getY() + 3.5f);
        p.startNewSubPath (a.getX(), a.getBottom() - 3.5f); p.lineTo (a.getCentreX(), a.getBottom()); p.lineTo (a.getRight(), a.getBottom() - 3.5f);
        g.setColour (Style::secondary);
        g.strokePath (p, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& l) override
    {
        l.setBounds (4, 0, box.getWidth() - 24, box.getHeight());
        l.setFont (Style::body());
    }

    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
        juce::ignoreUnused (w, h);
    }
};
