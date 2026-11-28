#include "LookAndFeel.h"

using namespace juce;

AfinadorLookAndFeel::AfinadorLookAndFeel()
{
    setColour (ResizableWindow::backgroundColourId, Palette::background);
    setColour (ComboBox::backgroundColourId, Palette::panel);
    setColour (ComboBox::outlineColourId, Palette::panelLine);
    setColour (ComboBox::textColourId, Palette::text);
    setColour (ComboBox::arrowColourId, Palette::textDim);
    setColour (PopupMenu::backgroundColourId, Palette::panel);
    setColour (PopupMenu::textColourId, Palette::text);
    setColour (PopupMenu::highlightedBackgroundColourId, Palette::track);
    setColour (PopupMenu::highlightedTextColourId, Palette::accent);
    setColour (Slider::textBoxTextColourId, Palette::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Label::textColourId, Palette::text);
    setColour (TooltipWindow::backgroundColourId, Palette::raised);
    setColour (TooltipWindow::textColourId, Palette::text);
    setColour (TooltipWindow::outlineColourId, Palette::panelLine);
    setColour (TextButton::textColourOffId, Palette::textDim.brighter (0.2f));
    setColour (TextButton::textColourOnId, Palette::text);
    setColour (AlertWindow::backgroundColourId, Palette::panel);
    setColour (AlertWindow::textColourId, Palette::text);
    setColour (AlertWindow::outlineColourId, Palette::panelLine);
}

void AfinadorLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    if (on)
    {
        ColourGradient grad (Palette::raised.brighter (0.15f), r.getCentreX(), r.getY(),
                             Palette::raised.darker (0.2f), r.getCentreX(), r.getBottom(), false);
        g.setGradientFill (grad);
    }
    else
    {
        g.setColour (Palette::panel.brighter (highlighted ? 0.06f : 0.0f).darker (down ? 0.2f : 0.0f));
    }
    g.fillRoundedRectangle (r, 7.0f);
    g.setColour (on ? Palette::accentDim.withAlpha (0.6f) : Palette::panelLine);
    g.drawRoundedRectangle (r, 7.0f, 1.0f);
}

void AfinadorLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool highlighted, bool)
{
    g.setFont (Font (FontOptions (15.0f)));
    g.setColour (b.getToggleState() || highlighted ? Palette::text : Palette::textDim.brighter (0.2f));
    g.drawText (b.getButtonText(), b.getLocalBounds().reduced (6, 0), Justification::centred);
}

void AfinadorLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int width, int height, float sliderPos,
                                            float, float, Slider::SliderStyle, Slider&)
{
    const float cy = (float) y + (float) height * 0.5f;
    auto track = Rectangle<float> ((float) x, cy - 1.5f, (float) width, 3.0f);
    g.setColour (Palette::track);
    g.fillRoundedRectangle (track, 1.5f);
    g.setColour (Palette::accent.withAlpha (0.85f));
    g.fillRoundedRectangle (track.withRight (sliderPos), 1.5f);
    const auto thumb = Rectangle<float> (14.0f, 14.0f).withCentre ({ sliderPos, cy });
    g.setColour (Palette::accentDim.withAlpha (0.35f));
    g.fillEllipse (thumb.expanded (4.0f));
    g.setColour (Palette::accent);
    g.fillEllipse (thumb);
}

Font AfinadorLookAndFeel::getPopupMenuFont()
{
    return Font (FontOptions (15.0f));
}

void AfinadorLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int width, int height,
                                            float sliderPos, float startAngle, float endAngle, Slider&)
{
    auto bounds = Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (6.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float angle = startAngle + sliderPos * (endAngle - startAngle);
    const float stroke = jmax (2.0f, radius * 0.07f);

    // Cuerpo
    ColourGradient body (Colour (0xff1a1e28), centre.x, centre.y - radius,
                         Colour (0xff0b0d12), centre.x, centre.y + radius, false);
    g.setGradientFill (body);
    g.fillEllipse (Rectangle<float> (radius * 1.55f, radius * 1.55f).withCentre (centre));
    g.setColour (Palette::panelLine);
    g.drawEllipse (Rectangle<float> (radius * 1.55f, radius * 1.55f).withCentre (centre), 1.0f);

    // Pista
    Path track;
    track.addCentredArc (centre.x, centre.y, radius - stroke, radius - stroke, 0.0f, startAngle, endAngle, true);
    g.setColour (Palette::track);
    g.strokePath (track, PathStrokeType (stroke, PathStrokeType::curved, PathStrokeType::rounded));

    // Valor con brillo
    Path value;
    value.addCentredArc (centre.x, centre.y, radius - stroke, radius - stroke, 0.0f, startAngle, angle, true);
    g.setColour (Palette::accentDim.withAlpha (0.35f));
    g.strokePath (value, PathStrokeType (stroke * 2.6f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Palette::accent);
    g.strokePath (value, PathStrokeType (stroke, PathStrokeType::curved, PathStrokeType::rounded));

    // Indicador
    const float inner = radius * 0.45f;
    Point<float> p1 (centre.x + inner * std::sin (angle), centre.y - inner * std::cos (angle));
    Point<float> p2 (centre.x + (radius * 0.72f) * std::sin (angle), centre.y - (radius * 0.72f) * std::cos (angle));
    g.setColour (Palette::text);
    g.drawLine ({ p1, p2 }, 2.0f);
}

void AfinadorLookAndFeel::drawComboBox (Graphics& g, int width, int height, bool,
                                        int, int, int, int, ComboBox& box)
{
    auto r = Rectangle<float> (0, 0, (float) width, (float) height).reduced (0.5f);
    g.setColour (box.findColour (ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (box.findColour (ComboBox::outlineColourId));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);

    Path arrow;
    const float ax = (float) width - 22.0f, ay = (float) height * 0.5f;
    arrow.startNewSubPath (ax, ay - 3.0f);
    arrow.lineTo (ax + 5.0f, ay + 2.5f);
    arrow.lineTo (ax + 10.0f, ay - 3.0f);
    g.setColour (box.findColour (ComboBox::arrowColourId));
    g.strokePath (arrow, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
}

Font AfinadorLookAndFeel::getComboBoxFont (ComboBox&)
{
    return Font (FontOptions (15.0f));
}

void AfinadorLookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (12, 1, box.getWidth() - 36, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

Label* AfinadorLookAndFeel::createSliderTextBox (Slider& slider)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (slider);
    l->setFont (Font (FontOptions (15.0f)));
    l->setColour (Label::textColourId, Palette::text);
    l->setColour (Label::outlineColourId, Colours::transparentBlack);
    l->setColour (Label::backgroundColourId, Colours::transparentBlack);
    return l;
}
