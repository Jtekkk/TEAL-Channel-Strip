/*
    ==============================================================================
    TEAL Channel Strip — SectionComponent.cpp
    ==============================================================================
*/

#include "SectionComponent.h"

namespace teal
{

using namespace theme;

SectionComponent::SectionComponent (juce::String title, APVTS& state)
    : apvts (state), sectionTitle (std::move (title))
{
}

juce::Slider& SectionComponent::addKnob (const char* paramID, juce::String label, KnobStyle style)
{
    auto* s = new juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox);
    s->getProperties().set ("knobStyle", (int) style);
    s->setDoubleClickReturnValue (true, 0.0);
    sliders.add (s);
    addAndMakeVisible (s);
    sAtt.add (new APVTS::SliderAttachment (apvts, paramID, *s));

    auto* l = new juce::Label ({}, label);
    l->setJustificationType (juce::Justification::centred);
    l->setColour (juce::Label::textColourId, col::textBright);
    l->setFont (juce::Font (11.0f));
    labels.add (l);
    addAndMakeVisible (l);

    items.push_back ({ s, l, 66, 86, false });
    return *s;
}

juce::ToggleButton& SectionComponent::addToggle (const char* paramID, juce::String label)
{
    auto* t = new juce::ToggleButton();
    toggles.add (t);
    addAndMakeVisible (t);
    bAtt.add (new APVTS::ButtonAttachment (apvts, paramID, *t));

    auto* l = new juce::Label ({}, label);
    l->setJustificationType (juce::Justification::centred);
    l->setColour (juce::Label::textColourId, col::textMuted);
    l->setFont (juce::Font (9.5f, juce::Font::bold));
    labels.add (l);
    addAndMakeVisible (l);

    items.push_back ({ t, l, 40, 62, false });
    return *t;
}

juce::TextButton& SectionComponent::addButton (const char* paramID, juce::String label)
{
    auto* b = new juce::TextButton (label);
    b->setClickingTogglesState (true);
    buttons.add (b);
    addAndMakeVisible (b);
    bAtt.add (new APVTS::ButtonAttachment (apvts, paramID, *b));
    items.push_back ({ b, nullptr, 60, 22, false });
    return *b;
}

juce::ComboBox& SectionComponent::addCombo (const char* paramID, juce::StringArray items_, juce::String label)
{
    auto* c = new juce::ComboBox();
    c->addItemList (items_, 1);
    combos.add (c);
    addAndMakeVisible (c);
    cAtt.add (new APVTS::ComboBoxAttachment (apvts, paramID, *c));

    juce::Label* l = nullptr;
    if (label.isNotEmpty())
    {
        l = new juce::Label ({}, label);
        l->setJustificationType (juce::Justification::centredLeft);
        l->setColour (juce::Label::textColourId, col::textMuted);
        l->setFont (juce::Font (9.5f, juce::Font::bold));
        labels.add (l);
        addAndMakeVisible (l);
    }
    items.push_back ({ c, l, 110, 26, false });
    return *c;
}

Led& SectionComponent::addLed (juce::Colour colour)
{
    auto* led = new Led (colour);
    leds.add (led);
    addAndMakeVisible (led);
    items.push_back ({ led, nullptr, 14, 14, false });
    return *led;
}

void SectionComponent::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (col::panel);
    g.fillRoundedRectangle (r, metrics::cornerPanel);
    g.setColour (col::border);
    g.drawRoundedRectangle (r.reduced (0.5f), metrics::cornerPanel, 1.0f);

    // Header bar.
    auto header = r.withHeight ((float) metrics::headerHeight);
    g.setColour (col::panelHeader);
    g.fillRoundedRectangle (header, metrics::cornerPanel);
    g.fillRect (header.withTrimmedTop (header.getHeight() * 0.5f));
    g.setColour (col::accent);
    g.setFont (juce::Font (12.0f, juce::Font::bold));
    g.drawText (sectionTitle.toUpperCase(), (int) r.getX() + 12, (int) r.getY(),
                (int) r.getWidth() - 24, metrics::headerHeight, juce::Justification::centredLeft);
    // Accent underline.
    g.setColour (col::accentDeep);
    g.fillRect (r.getX() + 1.0f, r.getY() + metrics::headerHeight - 2.0f, r.getWidth() - 2.0f, 2.0f);
}

void SectionComponent::resized()
{
    auto area = getLocalBounds().reduced (10);
    area.removeFromTop (metrics::headerHeight);

    int x = area.getX();
    int y = area.getY();
    int rowH = 0;
    const int gap = 6;

    for (auto& it : items)
    {
        if (x + it.w > area.getRight())      // wrap
        {
            x = area.getX();
            y += rowH + gap;
            rowH = 0;
        }

        juce::Rectangle<int> cell (x, y, it.w, it.h);
        if (it.label != nullptr && (dynamic_cast<juce::Slider*> (it.comp) != nullptr
                                    || dynamic_cast<juce::ToggleButton*> (it.comp) != nullptr))
        {
            auto c = cell;
            auto lab = c.removeFromBottom (14);
            it.comp->setBounds (c.reduced (2));
            it.label->setBounds (lab);
        }
        else if (it.label != nullptr)        // combo with a left label
        {
            it.label->setBounds (cell.removeFromLeft (0)); // labels drawn separately above
            it.comp->setBounds (cell.reduced (2));
        }
        else
        {
            it.comp->setBounds (cell.reduced (2));
        }

        rowH = juce::jmax (rowH, it.h);
        x += it.w + gap;
        if (it.breakAfter) { x = area.getX(); y += rowH + gap; rowH = 0; }
    }
}

} // namespace teal
