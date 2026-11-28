#include "Widgets.h"

using namespace juce;

// ================= IconButton =================

void IconButton::paintButton (Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat();
    const bool on = getToggleState();

    if (framed || on)
    {
        g.setColour (on ? Palette::raised : Palette::panel.brighter (highlighted ? 0.08f : 0.0f));
        g.fillRoundedRectangle (r.reduced (1.0f), 8.0f);
        g.setColour (on ? Palette::accentDim.withAlpha (0.7f) : Palette::panelLine);
        g.drawRoundedRectangle (r.reduced (1.0f), 8.0f, 1.0f);
    }

    Colour c = ! isEnabled() ? Palette::textDim.withAlpha (0.35f)
             : on ? Palette::accent
             : highlighted ? Palette::text : Palette::textDim.brighter (0.25f);
    if (down) c = c.brighter (0.3f);
    g.setColour (c);

    const float s = jmin (r.getWidth(), r.getHeight()) * 0.5f;
    const auto ctr = r.getCentre();
    const auto box = Rectangle<float> (s, s).withCentre (ctr);
    const PathStrokeType stroke (jmax (1.4f, s * 0.11f), PathStrokeType::curved, PathStrokeType::rounded);
    Path p;

    switch (icon)
    {
        case Icon::undo:
        case Icon::redo:
        {
            const bool mirror = icon == Icon::redo;
            Path arc;
            arc.startNewSubPath (box.getX() + box.getWidth() * 0.18f, box.getY() + box.getHeight() * 0.38f);
            arc.lineTo (box.getX() + box.getWidth() * 0.62f, box.getY() + box.getHeight() * 0.38f);
            arc.cubicTo (box.getRight() + box.getWidth() * 0.1f, box.getY() + box.getHeight() * 0.38f,
                         box.getRight() + box.getWidth() * 0.1f, box.getBottom(),
                         box.getX() + box.getWidth() * 0.58f, box.getBottom());
            arc.lineTo (box.getX() + box.getWidth() * 0.3f, box.getBottom());
            arc.startNewSubPath (box.getX() + box.getWidth() * 0.4f, box.getY() + box.getHeight() * 0.12f);
            arc.lineTo (box.getX() + box.getWidth() * 0.14f, box.getY() + box.getHeight() * 0.38f);
            arc.lineTo (box.getX() + box.getWidth() * 0.4f, box.getY() + box.getHeight() * 0.64f);
            if (mirror)
                arc.applyTransform (AffineTransform::scale (-1.0f, 1.0f, ctr.x, ctr.y));
            g.strokePath (arc, stroke);
            break;
        }
        case Icon::gear:
        {
            const float ro = s * 0.55f, ri = s * 0.42f;
            for (int i = 0; i < 16; ++i)
            {
                const float a = MathConstants<float>::twoPi * (float) i / 16.0f;
                const float rr = (i % 2 == 0) ? ro : ri;
                const float a2 = a + MathConstants<float>::twoPi / 16.0f;
                if (i == 0) p.startNewSubPath (ctr.x + rr * std::sin (a), ctr.y - rr * std::cos (a));
                else p.lineTo (ctr.x + rr * std::sin (a), ctr.y - rr * std::cos (a));
                p.lineTo (ctr.x + rr * std::sin (a2 - 0.02f), ctr.y - rr * std::cos (a2 - 0.02f));
            }
            p.closeSubPath();
            g.strokePath (p, PathStrokeType (stroke.getStrokeThickness() * 0.9f, PathStrokeType::mitered));
            g.drawEllipse (Rectangle<float> (s * 0.36f, s * 0.36f).withCentre (ctr), stroke.getStrokeThickness() * 0.9f);
            break;
        }
        case Icon::toStart:
        {
            g.fillRect (Rectangle<float> (box.getX() + s * 0.1f, box.getY() + s * 0.15f, s * 0.12f, s * 0.7f));
            p.addTriangle (box.getRight() - s * 0.1f, box.getY() + s * 0.15f, box.getRight() - s * 0.1f, box.getBottom() - s * 0.15f,
                           box.getX() + s * 0.26f, ctr.y);
            g.fillPath (p);
            break;
        }
        case Icon::record:
        {
            g.setColour (on ? Colour (0xffff5a5a) : c);
            g.fillEllipse (Rectangle<float> (s * 0.55f, s * 0.55f).withCentre (ctr));
            break;
        }
        case Icon::follow:
        {
            // línea de reproducción con flechas
            g.fillRect (Rectangle<float> (s * 0.1f, s).withCentre (ctr));
            p.addTriangle (ctr.x + s * 0.2f, ctr.y - s * 0.22f, ctr.x + s * 0.2f, ctr.y + s * 0.22f, ctr.x + s * 0.5f, ctr.y);
            p.addTriangle (ctr.x - s * 0.2f, ctr.y - s * 0.22f, ctr.x - s * 0.2f, ctr.y + s * 0.22f, ctr.x - s * 0.5f, ctr.y);
            g.fillPath (p);
            break;
        }
        case Icon::zoomIn:
        case Icon::zoomOut:
        case Icon::zoomFit:
        {
            const auto lens = Rectangle<float> (s * 0.72f, s * 0.72f).withCentre (ctr.translated (-s * 0.1f, -s * 0.1f));
            g.drawEllipse (lens, stroke.getStrokeThickness());
            g.drawLine (lens.getRight() - s * 0.1f, lens.getBottom() - s * 0.1f, ctr.x + s * 0.48f, ctr.y + s * 0.48f, stroke.getStrokeThickness());
            const auto lc = lens.getCentre();
            const float a = s * 0.18f;
            if (icon == Icon::zoomFit)
            {
                g.drawLine (lc.x - a, lc.y, lc.x + a, lc.y, stroke.getStrokeThickness() * 0.8f);
                g.drawLine (lc.x - a, lc.y - a * 0.6f, lc.x - a, lc.y + a * 0.6f, stroke.getStrokeThickness() * 0.8f);
                g.drawLine (lc.x + a, lc.y - a * 0.6f, lc.x + a, lc.y + a * 0.6f, stroke.getStrokeThickness() * 0.8f);
            }
            else
            {
                g.drawLine (lc.x - a, lc.y, lc.x + a, lc.y, stroke.getStrokeThickness());
                if (icon == Icon::zoomIn)
                    g.drawLine (lc.x, lc.y - a, lc.x, lc.y + a, stroke.getStrokeThickness());
            }
            break;
        }
        case Icon::wave:
        {
            p.startNewSubPath (box.getX() - s * 0.1f, ctr.y);
            p.lineTo (box.getX() + s * 0.2f, ctr.y);
            p.lineTo (box.getX() + s * 0.38f, box.getY() + s * 0.1f);
            p.lineTo (box.getX() + s * 0.6f, box.getBottom() - s * 0.1f);
            p.lineTo (box.getX() + s * 0.8f, ctr.y);
            p.lineTo (box.getRight() + s * 0.1f, ctr.y);
            g.strokePath (p, stroke);
            break;
        }
        case Icon::trash:
        {
            g.drawLine (box.getX(), box.getY() + s * 0.2f, box.getRight(), box.getY() + s * 0.2f, stroke.getStrokeThickness());
            g.drawRoundedRectangle (Rectangle<float> (box.getX() + s * 0.15f, box.getY() + s * 0.2f, s * 0.7f, s * 0.8f), 2.0f, stroke.getStrokeThickness());
            g.drawLine (ctr.x - s * 0.15f, box.getY(), ctr.x + s * 0.15f, box.getY(), stroke.getStrokeThickness());
            break;
        }
    }
}

// ================= SegmentedTabs =================


Rectangle<float> SegmentedTabs::tabBounds (int i) const
{
    auto r = getLocalBounds().toFloat().reduced (4.0f);
    const float w = r.getWidth() / (float) jmax (1, names.size());
    return { r.getX() + w * (float) i, r.getY(), w, r.getHeight() };
}

void SegmentedTabs::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (Palette::panel.darker (0.2f));
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (Palette::panelLine);
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);

    for (int i = 0; i < names.size(); ++i)
    {
        auto t = tabBounds (i);
        const bool sel = i == selected;
        if (sel)
        {
            ColourGradient grad (Palette::raised.brighter (0.1f), t.getCentreX(), t.getY(),
                                 Palette::raised.darker (0.3f), t.getCentreX(), t.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (t, t.getHeight() * 0.5f);
            // subrayado brillante
            g.setColour (Palette::accent.withAlpha (0.9f));
            g.fillRoundedRectangle (t.withSizeKeepingCentre (t.getWidth() * 0.55f, 2.0f).withY (t.getBottom() - 3.0f), 1.0f);
        }
        g.setColour (sel ? Palette::text : (i == hover ? Palette::text.withAlpha (0.8f) : Palette::textDim));
        g.setFont (Font (FontOptions (16.0f)));
        g.drawText (names[i], t, Justification::centred);
    }
}

void SegmentedTabs::mouseDown (const MouseEvent& e)
{
    for (int i = 0; i < names.size(); ++i)
        if (tabBounds (i).contains (e.position))
            setSelected (i, true);
}

void SegmentedTabs::mouseMove (const MouseEvent& e)
{
    int h = -1;
    for (int i = 0; i < names.size(); ++i)
        if (tabBounds (i).contains (e.position)) h = i;
    if (h != hover) { hover = h; repaint(); }
}

void SegmentedTabs::mouseExit (const MouseEvent&)
{
    hover = -1;
    repaint();
}

void SegmentedTabs::setSelected (int index, bool notify)
{
    index = jlimit (0, names.size() - 1, index);
    if (index == selected && ! notify) return;
    selected = index;
    repaint();
    if (notify && onChange) onChange (selected);
}

// ================= LabeledKnob =================

LabeledKnob::LabeledKnob (const String& t) : title (t)
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::TextBoxBelow, false, 100, 24);
    slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    addAndMakeVisible (slider);
}

void LabeledKnob::resized()
{
    slider.setBounds (getLocalBounds().withTrimmedTop (26));
}

void LabeledKnob::paint (Graphics& g)
{
    g.setColour (Palette::text.withAlpha (0.9f));
    g.setFont (Font (FontOptions (16.0f)));
    g.drawText (title, getLocalBounds().removeFromTop (24), Justification::centred);
}

// ================= Logo =================

void drawLogo (Graphics& g, Rectangle<float> area)
{
    const float h = area.getHeight();
    const float heights[] = { 0.35f, 0.7f, 1.0f, 0.55f, 0.85f, 0.3f };
    const float bx = area.getX(), cy = area.getCentreY();
    const float bw = h * 0.075f, gap = h * 0.13f;
    for (int i = 0; i < 6; ++i)
    {
        g.setColour (Palette::text.withAlpha (i == 2 ? 1.0f : 0.85f));
        g.fillRoundedRectangle (bx + (float) i * gap, cy - h * 0.38f * heights[i], bw, h * 0.76f * heights[i], bw * 0.5f);
    }
    g.setColour (Palette::text);
    g.setFont (Font (FontOptions (h * 0.42f, Font::plain)).withExtraKerningFactor (0.45f));
    g.drawText ("AFINADOR", area.withTrimmedLeft (gap * 6.0f + h * 0.45f), Justification::centredLeft);
}
