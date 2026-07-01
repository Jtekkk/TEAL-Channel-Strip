/*
    ==============================================================================
    TEAL Channel Strip — TealLookAndFeel.cpp
    ==============================================================================
*/

#include "TealLookAndFeel.h"

namespace teal
{

using namespace theme;

TealLookAndFeel::TealLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, col::textBright);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, col::textBright);
    setColour (juce::ComboBox::backgroundColourId, col::buttonBg);
    setColour (juce::ComboBox::textColourId, col::textBright);
    setColour (juce::ComboBox::outlineColourId, col::border);
    setColour (juce::PopupMenu::backgroundColourId, col::panelHeader);
    setColour (juce::PopupMenu::textColourId, col::textBright);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::accentDeep);
    setColour (juce::TextButton::buttonColourId, col::buttonBg);
    setColour (juce::TextButton::textColourOffId, col::textMuted);
    setColour (juce::TextButton::textColourOnId, col::textBright);
}

theme::KnobStyle TealLookAndFeel::knobStyleOf (const juce::Slider& s)
{
    const int v = (int) s.getProperties().getWithDefault ("knobStyle", (int) KnobStyle::Grey);
    return (KnobStyle) v;
}

void TealLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                        float sliderPos, float startAngle, float endAngle,
                                        juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
    const auto centre = bounds.getCentre();
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float angle  = startAngle + sliderPos * (endAngle - startAngle);

    // Recessed well behind the knob.
    g.setColour (col::knobWell);
    g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre));

    // Knob body gradient, coloured by the requested style.
    const float bodyR = radius * 0.9f;
    juce::Colour top, bot;
    switch (knobStyleOf (slider))
    {
        case KnobStyle::Teal: top = col::knobTealTop; bot = col::knobTealBot; break;
        case KnobStyle::Red:  top = col::knobRedTop;  bot = col::knobRedBot;  break;
        default:              top = col::knobBodyTop; bot = col::knobBodyBot; break;
    }
    juce::ColourGradient grad (top, centre.x, centre.y - bodyR, bot, centre.x, centre.y + bodyR, false);
    g.setGradientFill (grad);
    g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre));

    g.setColour (juce::Colour (0xff0c1114));
    g.drawEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre), 2.0f);

    // Inner index ring.
    const float ringR = radius * 0.55f;
    g.setColour (juce::Colour (0xff0c1114).withAlpha (0.45f));
    g.drawEllipse (juce::Rectangle<float> (ringR * 2.0f, ringR * 2.0f).withCentre (centre), 1.0f);

    // Pointer line from centre outward.
    const float pointerLen = radius * 0.82f;
    const float thickness  = juce::jmax (2.0f, radius * 0.09f);
    juce::Point<float> tip (centre.x + pointerLen * std::sin (angle),
                            centre.y - pointerLen * std::cos (angle));
    g.setColour (col::pointer);
    g.drawLine ({ centre, tip }, thickness);
}

void TealLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b,
                                            const juce::Colour& /*bg*/,
                                            bool highlighted, bool down)
{
    auto bounds = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();

    juce::Colour fill = on ? col::accentDeep : col::buttonBg;
    if (down)        fill = fill.brighter (0.15f);
    else if (highlighted) fill = fill.brighter (0.08f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, metrics::cornerButton);

    g.setColour (on ? col::accent : col::border);
    g.drawRoundedRectangle (bounds, metrics::cornerButton, 1.2f);

    // Subtle top gloss.
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.fillRoundedRectangle (bounds.withHeight (bounds.getHeight() * 0.5f).reduced (1.5f, 1.5f),
                            metrics::cornerButton);
}

juce::Font TealLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return juce::Font (juce::jmin (13.0f, (float) buttonHeight * 0.55f), juce::Font::bold);
}

void TealLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b,
                                        bool highlighted, bool /*down*/)
{
    // Vertical switch: a dark track with a light cap that sits high (on) or low (off).
    auto area = b.getLocalBounds().toFloat();
    const float trackW = juce::jmin (26.0f, area.getWidth());
    const float trackH = juce::jmin (44.0f, area.getHeight());
    juce::Rectangle<float> track (trackW, trackH);
    track.setCentre (area.getCentre());

    juce::ColourGradient trackGrad (juce::Colour (0xff11171A), track.getX(), track.getY(),
                                    juce::Colour (0xff232E34), track.getX(), track.getBottom(), false);
    g.setGradientFill (trackGrad);
    g.fillRoundedRectangle (track, 6.0f);
    g.setColour (juce::Colour (0xff0c1114));
    g.drawRoundedRectangle (track, 6.0f, 1.5f);

    const bool on = b.getToggleState();
    const float capH = trackH * 0.36f;
    juce::Rectangle<float> cap (track.getWidth() - 6.0f, capH);
    cap.setCentre (track.getCentreX(), on ? track.getY() + capH * 0.6f + 2.0f
                                          : track.getBottom() - capH * 0.6f - 2.0f);

    juce::ColourGradient capGrad (juce::Colour (0xffE4EAED), cap.getX(), cap.getY(),
                                  juce::Colour (0xff9BA8AF), cap.getX(), cap.getBottom(), false);
    g.setGradientFill (capGrad);
    g.fillRoundedRectangle (cap, 4.0f);
    g.setColour (juce::Colours::white.withAlpha (highlighted ? 0.5f : 0.35f));
    g.fillRoundedRectangle (cap.withHeight (cap.getHeight() * 0.45f), 4.0f);
}

void TealLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool /*down*/,
                                    int, int, int, int, juce::ComboBox& box)
{
    auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
    g.setColour (col::buttonBg);
    g.fillRoundedRectangle (bounds, metrics::cornerButton);
    g.setColour (box.isPopupActive() ? col::accent : col::border);
    g.drawRoundedRectangle (bounds, metrics::cornerButton, 1.2f);

    // Down chevron.
    const float cx = bounds.getRight() - 14.0f, cy = bounds.getCentreY();
    juce::Path p;
    p.addTriangle (cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.0f);
    g.setColour (col::textMuted);
    g.fillPath (p);
}

juce::Label* TealLookAndFeel::createSliderTextBox (juce::Slider& slider)
{
    auto* l = juce::LookAndFeel_V4::createSliderTextBox (slider);
    l->setColour (juce::Label::textColourId, col::textBright);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setJustificationType (juce::Justification::centred);
    return l;
}

void TealLookAndFeel::drawLed (juce::Graphics& g, juce::Rectangle<float> bounds,
                               juce::Colour colour, float intensity)
{
    intensity = juce::jlimit (0.0f, 1.0f, intensity);
    const auto c = bounds.getCentre();
    const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;

    if (intensity < 0.05f)
    {
        g.setColour (col::ledOff);
        g.fillEllipse (bounds);
        g.setColour (col::border);
        g.drawEllipse (bounds, 1.0f);
        return;
    }

    juce::ColourGradient grad (colour.brighter (0.6f), c.x - r * 0.2f, c.y - r * 0.3f,
                               colour.darker (0.6f), c.x + r, c.y + r, true);
    g.setGradientFill (grad);
    g.setOpacity (0.35f + 0.65f * intensity);
    g.fillEllipse (bounds);

    // Glow halo.
    g.setColour (colour.withAlpha (0.25f * intensity));
    g.fillEllipse (bounds.expanded (r * 0.6f));
}

} // namespace teal
