/*
    ==============================================================================
    TEAL Channel Strip — SectionComponent.h

    A titled console panel that manufactures its own APVTS-attached controls
    (knobs, toggle switches, latching buttons, choice menus) and lays them out in
    a wrapping grid. Each control section of the strip is one of these.
    ==============================================================================
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "TealTheme.h"
#include "TealLookAndFeel.h"
#include "Components.h"

namespace teal
{

class SectionComponent : public juce::Component
{
public:
    using APVTS = juce::AudioProcessorValueTreeState;

    SectionComponent (juce::String title, APVTS& state);

    juce::Slider&       addKnob   (const char* paramID, juce::String label, theme::KnobStyle style = theme::KnobStyle::Grey);
    juce::ToggleButton& addToggle (const char* paramID, juce::String label);
    juce::TextButton&   addButton (const char* paramID, juce::String label); // bool as latching button
    juce::ComboBox&     addCombo  (const char* paramID, juce::StringArray items, juce::String label);

    /** A non-parameter LED the owner updates (e.g. a section "on" indicator). */
    Led& addLed (juce::Colour colour);

    /** Force a layout break before the next control. */
    void addBreak() { if (! items.empty()) items.back().breakAfter = true; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Item
    {
        juce::Component* comp = nullptr;
        juce::Label*     label = nullptr;
        int  w = 66, h = 86;
        bool breakAfter = false;
    };

    APVTS& apvts;
    juce::String sectionTitle;

    juce::OwnedArray<juce::Slider> sliders;
    juce::OwnedArray<juce::ToggleButton> toggles;
    juce::OwnedArray<juce::TextButton> buttons;
    juce::OwnedArray<juce::ComboBox> combos;
    juce::OwnedArray<juce::Label> labels;
    juce::OwnedArray<Led> leds;

    juce::OwnedArray<APVTS::SliderAttachment>   sAtt;
    juce::OwnedArray<APVTS::ButtonAttachment>   bAtt;
    juce::OwnedArray<APVTS::ComboBoxAttachment> cAtt;

    std::vector<Item> items;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SectionComponent)
};

} // namespace teal
