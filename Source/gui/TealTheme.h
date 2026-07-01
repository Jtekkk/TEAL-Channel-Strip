/*
    ==============================================================================
    TEAL Channel Strip — TealTheme.h

    Colour palette and layout metrics, taken directly from the approved interface
    design (teal_channel_strip_ui.svg). Two cosmetic skins (Clean / Worn) and a
    dark-mode flag are exposed; these are purely visual and never affect audio.
    ==============================================================================
*/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace teal::theme
{

// ---- Core palette (from the SVG design tokens) -----------------------------
namespace col
{
    const juce::Colour bgTop        { 0xff161E22 };
    const juce::Colour bgBottom     { 0xff12181B };
    const juce::Colour panel        { 0xff222D33 };
    const juce::Colour panelInner   { 0xff28353B };
    const juce::Colour panelHeader  { 0xff12181B };
    const juce::Colour border       { 0xff2E3B42 };
    const juce::Colour buttonBg     { 0xff2B373D };

    const juce::Colour accent       { 0xff17A2AE }; // primary teal
    const juce::Colour accentDeep   { 0xff0E7C86 }; // deep teal (active fills)

    const juce::Colour knobBodyTop  { 0xff3E4C53 };
    const juce::Colour knobBodyBot  { 0xff1E272C };
    const juce::Colour knobTealTop  { 0xff17A2AE };
    const juce::Colour knobTealBot  { 0xff0A5A61 };
    const juce::Colour knobRedTop   { 0xffF07168 };
    const juce::Colour knobRedBot   { 0xffA8382F };
    const juce::Colour knobWell     { 0xff12181B };
    const juce::Colour pointer      { 0xffEDF3F5 };

    const juce::Colour textBright   { 0xffD9E2E6 };
    const juce::Colour textMuted    { 0xff7C8B92 };

    const juce::Colour ledGreen     { 0xff4FB477 };
    const juce::Colour ledRed       { 0xffE2564B };
    const juce::Colour ledMagenta   { 0xffD64BC8 };
    const juce::Colour ledYellow    { 0xffE8D24B };
    const juce::Colour ledAmber     { 0xffE8A03C };
    const juce::Colour ledOff       { 0xff243036 };

    const juce::Colour meterGreen   { 0xff4FB477 };
    const juce::Colour meterAmber   { 0xffE8A03C };
    const juce::Colour meterRed     { 0xffE2564B };
}

// ---- Knob colour variants matching the mockup ------------------------------
enum class KnobStyle { Grey, Teal, Red };

// ---- Layout metrics --------------------------------------------------------
namespace metrics
{
    constexpr int baseWidth   = 1760; // design canvas from the SVG
    constexpr int baseHeight  = 1240;
    constexpr float cornerPanel = 10.0f;
    constexpr float cornerButton = 5.0f;
    constexpr int   headerHeight = 26;
}

// ---- Cosmetic options ------------------------------------------------------
struct Skin
{
    enum class Look { Clean, Worn };
    Look look = Look::Clean;
    bool darkMode = true;
};

} // namespace teal::theme
