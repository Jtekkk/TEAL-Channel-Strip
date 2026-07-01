/*
    ==============================================================================
    TEAL Channel Strip — TealLookAndFeel.h

    Custom LookAndFeel drawing the console-style knobs, toggle switches, LEDs and
    buttons from the approved interface design. Knob colour (grey / teal / red) is
    selected per-slider via a "knobStyle" component property.
    ==============================================================================
*/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "TealTheme.h"

namespace teal
{

class TealLookAndFeel : public juce::LookAndFeel_V4
{
public:
    TealLookAndFeel();
    ~TealLookAndFeel() override = default;

    void setSkin (theme::Skin s) { skin = s; }

    // Rotary knobs (console style: well, gradient body, pointer line).
    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider&) override;

    // Rounded rectangular buttons (COPY / PASTE / RANDOM ... and toggles-as-buttons).
    void drawButtonBackground (juce::Graphics&, juce::Button&,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    // Vertical console toggle switch (used for HPF/LPF/GATE/EXP/etc.).
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&,
                           bool shouldDrawButtonAsHighlighted,
                           bool shouldDrawButtonAsDown) override;

    // ComboBoxes styled to match the flat panel look.
    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox&) override;

    juce::Label* createSliderTextBox (juce::Slider&) override;

    // Helpers used by custom components.
    static void drawLed (juce::Graphics&, juce::Rectangle<float> bounds,
                         juce::Colour colour, float intensity);

    static theme::KnobStyle knobStyleOf (const juce::Slider&);

private:
    theme::Skin skin;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TealLookAndFeel)
};

} // namespace teal
