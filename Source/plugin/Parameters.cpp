/*
    ==============================================================================
    TEAL Channel Strip — Parameters.cpp
    ==============================================================================
*/

#include "Parameters.h"

namespace teal
{

using APF  = juce::AudioParameterFloat;
using APB  = juce::AudioParameterBool;
using APC  = juce::AudioParameterChoice;
using API  = juce::AudioParameterInt;
using Range = juce::NormalisableRange<float>;

//==============================================================================
// Range helpers
//==============================================================================

// Logarithmic (frequency) range with the skew set so the geometric centre lands
// at the visual/rotational midpoint of the control.
static Range logRange (float lo, float hi)
{
    Range r (lo, hi);
    r.setSkewForCentre (std::sqrt (lo * hi));
    return r;
}

static Range linRange (float lo, float hi, float step = 0.0f)
{
    return Range (lo, hi, step);
}

//==============================================================================
// Small builders that append to a vector of RangedAudioParameter uniques.
//==============================================================================

namespace
{
    using ParamPtr  = std::unique_ptr<juce::RangedAudioParameter>;
    using ParamList = std::vector<ParamPtr>;

    juce::ParameterID pid1 (const char* id) { return juce::ParameterID { id, kParameterVersion }; }

    void addFloat (ParamList& list, const char* id, const juce::String& name,
                   Range range, float def, const juce::String& unit = {})
    {
        auto attr = juce::AudioParameterFloatAttributes().withLabel (unit);
        list.push_back (std::make_unique<APF> (pid1 (id), name, range, def, attr));
    }

    void addBool (ParamList& list, const char* id, const juce::String& name, bool def)
    {
        list.push_back (std::make_unique<APB> (pid1 (id), name, def));
    }

    void addChoice (ParamList& list, const char* id, const juce::String& name,
                    juce::StringArray items, int def)
    {
        list.push_back (std::make_unique<APC> (pid1 (id), name, items, def));
    }

    void addInt (ParamList& list, const char* id, const juce::String& name,
                 int lo, int hi, int def)
    {
        list.push_back (std::make_unique<API> (pid1 (id), name, lo, hi, def));
    }
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    ParamList p;

    // ---- Filters -----------------------------------------------------------
    addBool  (p, pid::filterHpfOn,   "HPF On",  false);
    addBool  (p, pid::filterLpfOn,   "LPF On",  false);
    addFloat (p, pid::filterHpfHz,   "HPF Freq", logRange (20.0f, 300.0f),   20.0f,   "Hz");
    addFloat (p, pid::filterLpfHz,   "LPF Freq", logRange (4500.0f, 30000.0f), 30000.0f, "Hz");
    addBool  (p, pid::filterHpfX3,   "HPF x3",   false);
    addBool  (p, pid::filterLpfDiv3, "LPF /3",   false);
    addChoice(p, pid::filterRouting, "Filter Routing", choices::filterRouting(), 0);

    // ---- Gate / Expander ---------------------------------------------------
    addBool  (p, pid::gateOn,          "Gate On",       false);
    addChoice(p, pid::gateMode,        "Gate Mode",     choices::gateMode(), 0);
    addBool  (p, pid::gateInvert,      "Gate Invert",   false);
    addFloat (p, pid::gateThreshold,   "Gate Threshold", linRange (-80.0f, 0.0f, 0.1f), -40.0f, "dB");
    addBool  (p, pid::gateThreshShift, "Gate Thr -30",  false);
    addFloat (p, pid::gateRange,       "Gate Range",    linRange (0.0f, 80.0f, 0.1f), 0.0f, "dB");
    addFloat (p, pid::gateRatio,       "Expander Ratio", linRange (1.0f, 8.0f, 0.01f), 2.0f, ":1");
    addFloat (p, pid::gateHold,        "Gate Hold",     linRange (0.0f, 500.0f, 1.0f), 10.0f, "ms");
    addFloat (p, pid::gateRelease,     "Gate Release",  logRange (5.0f, 2000.0f), 120.0f, "ms");
    addBool  (p, pid::gateReleaseLin,  "Gate Rel Linear", false);
    addChoice(p, pid::gateAttack,      "Gate Attack",   choices::gateAttack(), 1);
    addBool  (p, pid::gateKeyListen,   "Gate Key Listen", false);
    addFloat (p, pid::gateScHpfHz,     "Gate SC HPF",   logRange (20.0f, 2000.0f), 20.0f, "Hz");
    addFloat (p, pid::gateScLpfHz,     "Gate SC LPF",   logRange (1000.0f, 20000.0f), 20000.0f, "Hz");
    addBool  (p, pid::gateScHpfHiQ,    "Gate SC HPF Q", false);
    addBool  (p, pid::gateScLpfHiQ,    "Gate SC LPF Q", false);

    // ---- Compressor --------------------------------------------------------
    addBool  (p, pid::compOn,        "Comp On",       false);
    addFloat (p, pid::compThreshold, "Comp Threshold", linRange (-60.0f, 0.0f, 0.1f), -18.0f, "dB");
    addFloat (p, pid::compRatio,     "Comp Ratio",    linRange (1.0f, 20.0f, 0.01f), 3.0f, ":1");
    addBool  (p, pid::compHardKnee,  "Comp Hard Knee", false);
    addFloat (p, pid::compAttack,    "Comp Attack",   logRange (0.1f, 100.0f), 10.0f, "ms");
    addFloat (p, pid::compRelease,   "Comp Release",  logRange (5.0f, 2000.0f), 120.0f, "ms");
    addBool  (p, pid::compAutoRel,   "Comp Auto Rel", false);
    addFloat (p, pid::compMakeup,    "Comp Makeup",   linRange (0.0f, 24.0f, 0.1f), 0.0f, "dB");
    addFloat (p, pid::compMix,       "Comp Mix",      linRange (0.0f, 100.0f, 0.1f), 100.0f, "%");
    addFloat (p, pid::compScHpfHz,   "Comp SC HPF",   logRange (20.0f, 500.0f), 20.0f, "Hz");
    addBool  (p, pid::compAmbience,  "Comp Ambience", false);

    // ---- Dynamics global ---------------------------------------------------
    addBool (p, pid::dynExtKey, "Ext Key", false);
    addBool (p, pid::dynLink,   "Link",    true);

    // ---- Limiter -----------------------------------------------------------
    addBool  (p, pid::limOn,        "Limiter On",       false);
    addFloat (p, pid::limThreshold, "Limiter Threshold", linRange (-24.0f, 0.0f, 0.1f), -1.0f, "dB");
    addFloat (p, pid::limRelease,   "Limiter Release",  logRange (1.0f, 1000.0f), 80.0f, "ms");
    addBool  (p, pid::limFastAtk,   "Limiter Fast Atk", false);
    addFloat (p, pid::limMakeup,    "Limiter Makeup",   linRange (0.0f, 24.0f, 0.1f), 0.0f, "dB");
    addBool  (p, pid::limClip,      "Limiter Clip",     false);
    addFloat (p, pid::limMix,       "Limiter Mix",      linRange (0.0f, 100.0f, 0.1f), 100.0f, "%");

    // ---- Equalizer ---------------------------------------------------------
    addBool  (p, pid::eqOn,         "EQ On",         false);
    addBool  (p, pid::eqAutoListen, "EQ Auto Listen", false);
    addChoice(p, pid::eqRouting,    "EQ Routing",    choices::eqRouting(), 1);

    addBool  (p, pid::eqHfOn,   "HF On",   false);
    addFloat (p, pid::eqHfGain, "HF Gain", linRange (-18.0f, 18.0f, 0.1f), 0.0f, "dB");
    addFloat (p, pid::eqHfHz,   "HF Freq", logRange (2000.0f, 21000.0f), 12000.0f, "Hz");
    addBool  (p, pid::eqHfPeak, "HF Peak", false);
    addBool  (p, pid::eqHfSheen,"HF Sheen", false);

    addBool  (p, pid::eqHmfOn,   "HMF On",   false);
    addFloat (p, pid::eqHmfGain, "HMF Gain", linRange (-19.0f, 18.0f, 0.1f), 0.0f, "dB");
    addFloat (p, pid::eqHmfHz,   "HMF Freq", logRange (500.0f, 4500.0f), 1500.0f, "Hz");
    addFloat (p, pid::eqHmfQ,    "HMF Q",    linRange (0.65f, 2.0f, 0.01f), 1.0f);
    addBool  (p, pid::eqHmfNotch,"HMF Notch", false);
    addBool  (p, pid::eqHmfX2,   "HMF x2",   false);

    addBool  (p, pid::eqLmfOn,   "LMF On",   false);
    addFloat (p, pid::eqLmfGain, "LMF Gain", linRange (-19.0f, 18.0f, 0.1f), 0.0f, "dB");
    addFloat (p, pid::eqLmfHz,   "LMF Freq", logRange (100.0f, 1000.0f), 400.0f, "Hz");
    addFloat (p, pid::eqLmfQ,    "LMF Q",    linRange (0.65f, 2.0f, 0.01f), 1.0f);
    addBool  (p, pid::eqLmfNotch,"LMF Notch", false);
    addBool  (p, pid::eqLmfDiv2, "LMF /2",   false);

    addBool  (p, pid::eqLfOn,   "LF On",   false);
    addFloat (p, pid::eqLfGain, "LF Gain", linRange (-18.0f, 18.0f, 0.1f), 0.0f, "dB");
    addFloat (p, pid::eqLfHz,   "LF Freq", logRange (30.0f, 300.0f), 80.0f, "Hz");
    addBool  (p, pid::eqLfPeak, "LF Peak", false);
    addBool  (p, pid::eqLfGlow, "LF Glow", false);

    // ---- Master ------------------------------------------------------------
    addFloat (p, pid::masterInput,     "Input Gain",  linRange (-24.0f, 24.0f, 0.1f), 0.0f, "dB");
    addFloat (p, pid::masterVGain,     "V Gain",      linRange (0.0f, 100.0f, 0.1f), 0.0f, "%");
    addFloat (p, pid::masterThd,       "THD",         linRange (-120.0f, -30.0f, 0.1f), -75.0f, "dB");
    addInt   (p, pid::masterChannelL,  "Channel L",   1, 128, 1);
    addInt   (p, pid::masterChannelR,  "Channel R",   1, 128, 2);
    addBool  (p, pid::masterPhase,     "Phase",       false);
    addBool  (p, pid::masterMute,      "Mute",        false);
    addChoice(p, pid::masterStereoMode,"Stereo Mode", choices::stereoMode(), 0);
    addFloat (p, pid::masterOutput,    "Output Gain", linRange (-24.0f, 24.0f, 0.1f), 0.0f, "dB");
    addChoice(p, pid::masterMeterPos,  "Meter Position", choices::meterPos(), 1);

    // ---- Mono maker / width ------------------------------------------------
    addBool  (p, pid::monoMakerOn, "Mono Maker On", false);
    addFloat (p, pid::monoMakerHz, "Mono Maker Freq", logRange (20.0f, 22000.0f), 120.0f, "Hz");
    addBool  (p, pid::widthOn,     "Width On",      false);
    addFloat (p, pid::width,       "Width",         linRange (0.0f, 200.0f, 0.1f), 100.0f, "%");

    // ---- Harmonic exciter --------------------------------------------------
    addBool  (p, pid::excOn,    "Exciter On",   false);
    addFloat (p, pid::excEven,  "Exciter Even", linRange (0.0f, 100.0f, 0.1f), 0.0f, "%");
    addFloat (p, pid::excOdd,   "Exciter Odd",  linRange (0.0f, 100.0f, 0.1f), 0.0f, "%");
    addFloat (p, pid::excDrive, "Exciter Drive",linRange (0.0f, 100.0f, 0.1f), 25.0f, "%");
    addFloat (p, pid::excTone,  "Exciter Tone", linRange (0.0f, 100.0f, 0.1f), 50.0f, "%");
    addChoice(p, pid::excFocus, "Exciter Focus", choices::excFocus(), 1);
    addFloat (p, pid::excMix,   "Exciter Mix",  linRange (0.0f, 100.0f, 0.1f), 100.0f, "%");
    addFloat (p, pid::excBlend, "Exciter Blend",linRange (0.0f, 100.0f, 0.1f), 50.0f, "%");

    // ---- Character generator ----------------------------------------------
    addBool  (p, pid::charOn,     "Character On",   false);
    addChoice(p, pid::charSource, "Character Source", choices::charSource(), 0);
    addFloat (p, pid::charWow,    "Character Wow",  linRange (0.0f, 100.0f, 0.1f), 0.0f, "%");
    addFloat (p, pid::charFlutter,"Character Flutter", linRange (0.0f, 100.0f, 0.1f), 0.0f, "%");
    addFloat (p, pid::charBias,   "Character Bias", linRange (0.0f, 100.0f, 0.1f), 50.0f, "%");
    addFloat (p, pid::charNoise,  "Character Noise", linRange (0.0f, 100.0f, 0.1f), 0.0f, "%");
    addFloat (p, pid::charHiss,   "Character Hiss", linRange (0.0f, 100.0f, 0.1f), 0.0f, "%");
    addChoice(p, pid::charXfmr,   "Character Xfmr", choices::charXfmr(), 0);
    addFloat (p, pid::charMix,    "Character Mix",  linRange (0.0f, 100.0f, 0.1f), 100.0f, "%");
    addFloat (p, pid::charBlend,  "Character Blend", linRange (0.0f, 100.0f, 0.1f), 50.0f, "%");
    addFloat (p, pid::charAge,    "Character Age",  linRange (0.0f, 100.0f, 0.1f), 0.0f, "%");

    // ---- Spectrum analyser -------------------------------------------------
    addChoice(p, pid::anaPoint,    "Analyser Point", choices::anaPoint(), 1);
    addBool  (p, pid::anaPeakHold, "Analyser Peak Hold", false);
    addFloat (p, pid::anaSlope,    "Analyser Slope", linRange (0.0f, 6.0f, 0.1f), 3.0f, "dB/oct");

    // ---- Toolbar / global monitoring --------------------------------------
    addChoice(p, pid::settingSlot, "Setting Slot", choices::settingSlot(), 0);
    addChoice(p, pid::msSolo,      "M/S Solo",     choices::msSolo(), 0);

    return { p.begin(), p.end() };
}

} // namespace teal
