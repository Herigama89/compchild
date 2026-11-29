#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace pc::theme
{
const juce::Colour colA   { 0xffff4fd8 };   // reference (magenta)
const juce::Colour colB   { 0xff3fe0ff };   // your plugin (cyan)
const juce::Colour colNull{ 0xffc9a2ff };
const juce::Colour text   { 0xffe7e8ea };
const juce::Colour dim    { 0xff8fa3b8 };
const juce::Colour faint  { 0xff5c6b7a };
const juce::Colour grid   { 0xff24303c };
const juce::Colour panel  { 0xa3101620 };
const juce::Colour edge   { 0x298cd2ff };
const juce::Colour ink    { 0xff07090d };

inline juce::Font font (float h, bool bold = false) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }
inline juce::Font mono (float h) { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, juce::Font::plain)); }

inline juce::Colour scoreColour (float v) { return v >= 90 ? colB : v >= 75 ? colNull : juce::Colour (0xffff7a9a); }

inline void glass (juce::Graphics& g, juce::Rectangle<float> r, float radius = 10.0f)
{
    juce::DropShadow (juce::Colours::black.withAlpha (0.35f), 22, { 0, 8 }).drawForPath (g, [&] { juce::Path p; p.addRoundedRectangle (r, radius); return p; }());
    g.setColour (panel); g.fillRoundedRectangle (r, radius);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.045f), r.getX(), r.getY(), juce::Colours::transparentWhite, r.getX(), r.getY() + 80.0f, false));
    g.fillRoundedRectangle (r, radius);
    g.setColour (edge); g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}

inline void caps (juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r)
{
    g.setColour (dim); g.setFont (font (11.5f, true).withExtraKerningFactor (0.08f));
    g.drawText (s.toUpperCase(), r, juce::Justification::centredLeft);
}

// Buttons, combo boxes, toggles in the glass / neon style
class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xb31e2632));
        setColour (juce::ComboBox::outlineColourId, juce::Colour (0x408cd2ff));
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::arrowColourId, dim);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xf2121821));
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, colB.withAlpha (0.25f));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::ToggleButton::textColourId, text);
        setColour (juce::ToggleButton::tickColourId, colB);
        setColour (juce::ToggleButton::tickDisabledColourId, faint);
        setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xb31e2632));
        setColour (juce::TextEditor::outlineColourId, juce::Colour (0x408cd2ff));
        setColour (juce::TextEditor::focusedOutlineColourId, colB);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::ListBox::backgroundColourId, juce::Colour (0xf2121821));
        setColour (juce::Label::textColourId, text);
        setColour (juce::ScrollBar::thumbColourId, dim.withAlpha (0.5f));
        setColour (juce::CaretComponent::caretColourId, colB);
        setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xf2121821));
        setColour (juce::AlertWindow::textColourId, text);
        setColour (juce::ResizableWindow::backgroundColourId, juce::Colour (0xff0b0f15));
    }

    // style property on a button: "primary" (filled accent), "chip", "tab", "outlineA/B", default = glass
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const auto style = b.getProperties()["style"].toString();
        const auto accent = b.getProperties().contains ("accent") ? juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["accent"]) : colA;
        const float rad = style == "chip" ? r.getHeight() * 0.5f : style == "tab" ? 6.0f : 9.0f;
        const bool on = b.getToggleState();
        if (style == "primary")
        {
            g.setColour (accent.withMultipliedBrightness (down ? 0.85f : over ? 1.08f : 1.0f).withAlpha (b.isEnabled() ? 1.0f : 0.35f));
            g.fillRoundedRectangle (r, rad);
            if (b.isEnabled()) { g.setColour (accent.withAlpha (0.25f)); g.drawRoundedRectangle (r.expanded (2.0f), rad + 2.0f, 2.0f); }
            return;
        }
        if (style == "tab")
        {
            if (on) { g.setColour (juce::Colour (0xff24303c)); g.fillRoundedRectangle (r, rad); }
            else if (over) { g.setColour (juce::Colours::white.withAlpha (0.05f)); g.fillRoundedRectangle (r, rad); }
            return;
        }
        if (style == "chip" && on) { g.setColour (text); g.fillRoundedRectangle (r, rad); return; }
        if (style == "outline" || (style == "ab" && ! on))
        {
            g.setColour (accent.withAlpha (over ? 0.12f : 0.0f)); g.fillRoundedRectangle (r, rad);
            g.setColour (accent.withAlpha (b.isEnabled() ? 1.0f : 0.4f)); g.drawRoundedRectangle (r.reduced (0.5f), rad, style == "ab" ? 2.0f : 1.2f);
            return;
        }
        if (style == "ab" && on) { g.setColour (accent); g.fillRoundedRectangle (r, rad); return; }
        g.setColour (juce::Colour (0xb31e2632).brighter (over ? 0.15f : 0.0f).darker (down ? 0.2f : 0.0f)); g.fillRoundedRectangle (r, rad);
        g.setColour (juce::Colour (0x408cd2ff)); g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        const auto style = b.getProperties()["style"].toString();
        const auto accent = b.getProperties().contains ("accent") ? juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["accent"]) : colA;
        const bool on = b.getToggleState();
        juce::Colour c = text;
        if (style == "primary" || (style == "chip" && on) || (style == "ab" && on)) c = ink;
        else if (style == "outline" || style == "ab") c = accent;
        else if (style == "tab") c = on ? juce::Colours::white : dim;
        if (! b.isEnabled()) c = c.withAlpha (0.45f);
        const float h = b.getProperties().contains ("fontSize") ? (float) b.getProperties()["fontSize"] : 14.0f;
        g.setColour (c);
        g.setFont (font (h, style == "primary" || style == "ab" || style == "outline"));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (8, 2), juce::Justification::centred, 1);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId)); g.fillRoundedRectangle (r, 8.0f);
        g.setColour (box.findColour (juce::ComboBox::outlineColourId)); g.drawRoundedRectangle (r, 8.0f, 1.0f);
        juce::Path p; const float cx = (float) w - 16.0f, cy = (float) h * 0.5f;
        p.startNewSubPath (cx - 4, cy - 2); p.lineTo (cx, cy + 2); p.lineTo (cx + 4, cy - 2);
        g.setColour (dim); g.strokePath (p, juce::PathStrokeType (1.6f));
    }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (14.0f); }
    juce::Font getPopupMenuFont() override { return font (14.0f); }

    void drawTickBox (juce::Graphics& g, juce::Component& c, float x, float y, float w, float h, bool ticked, bool enabled, bool, bool) override
    {
        auto r = juce::Rectangle<float> (x, y, w, h).reduced (1.0f);
        g.setColour (ticked ? colB : juce::Colour (0xb31e2632)); g.fillRoundedRectangle (r, 4.0f);
        g.setColour (ticked ? colB : juce::Colour (0x668cd2ff)); g.drawRoundedRectangle (r, 4.0f, 1.2f);
        if (ticked)
        {
            juce::Path p; p.startNewSubPath (r.getX() + r.getWidth() * 0.22f, r.getCentreY()); p.lineTo (r.getX() + r.getWidth() * 0.43f, r.getBottom() - r.getHeight() * 0.25f); p.lineTo (r.getRight() - r.getWidth() * 0.2f, r.getY() + r.getHeight() * 0.25f);
            g.setColour (ink.withAlpha (enabled ? 1.0f : 0.5f)); g.strokePath (p, juce::PathStrokeType (2.0f));
        }
        juce::ignoreUnused (c);
    }
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool down) override
    {
        const float box = 18.0f;
        drawTickBox (g, b, 2.0f, ((float) b.getHeight() - box) * 0.5f, box, box, b.getToggleState(), b.isEnabled(), over, down);
        g.setColour (b.findColour (juce::ToggleButton::textColourId).withAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.setFont (font (14.0f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft ((int) box + 10), juce::Justification::centredLeft, 2);
    }
};

inline void styleButton (juce::Button& b, const juce::String& style, juce::Colour accent = colA, float fontSize = 14.0f)
{
    b.getProperties().set ("style", style);
    b.getProperties().set ("accent", (juce::int64) accent.getARGB());
    b.getProperties().set ("fontSize", fontSize);
    b.setMouseCursor (juce::MouseCursor::PointingHandCursor);
}
} // namespace pc::theme
