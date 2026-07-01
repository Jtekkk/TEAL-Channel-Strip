/*
    ==============================================================================
    TEAL Channel Strip — ParameterIDs.h

    The single source of truth for every automatable parameter ID. Kept JUCE-free
    so it can be shared by the processor, the editor, and (for uniqueness checks)
    the test suite. Ranges/defaults live alongside in Parameters.cpp.

    Naming: "<section>_<control>", lower_snake_case, stable across versions.
    ==============================================================================
*/

#pragma once

namespace teal::pid
{

// ---- Filters ---------------------------------------------------------------
inline constexpr const char* filterHpfOn   = "filter_hpf_on";
inline constexpr const char* filterLpfOn   = "filter_lpf_on";
inline constexpr const char* filterHpfHz   = "filter_hpf_hz";
inline constexpr const char* filterLpfHz   = "filter_lpf_hz";
inline constexpr const char* filterHpfX3   = "filter_hpf_x3";
inline constexpr const char* filterLpfDiv3 = "filter_lpf_div3";
inline constexpr const char* filterRouting = "filter_routing";   // 0 Input, 1 Sidechain, 2 Post

// ---- Gate / Expander -------------------------------------------------------
inline constexpr const char* gateOn         = "gate_on";
inline constexpr const char* gateMode       = "gate_mode";        // 0 Gate, 1 Expander
inline constexpr const char* gateInvert     = "gate_invert";
inline constexpr const char* gateThreshold  = "gate_threshold_db";
inline constexpr const char* gateThreshShift= "gate_threshold_shift";
inline constexpr const char* gateRange      = "gate_range_db";
inline constexpr const char* gateRatio      = "gate_ratio";       // expander ratio
inline constexpr const char* gateHold       = "gate_hold_ms";     // gate hold
inline constexpr const char* gateRelease    = "gate_release_ms";
inline constexpr const char* gateReleaseLin = "gate_release_linear";
inline constexpr const char* gateAttack     = "gate_attack";      // 0 Fast,1 Med,2 Slow
inline constexpr const char* gateKeyListen  = "gate_key_listen";
inline constexpr const char* gateScHpfHz    = "gate_sc_hpf_hz";
inline constexpr const char* gateScLpfHz    = "gate_sc_lpf_hz";
inline constexpr const char* gateScHpfHiQ   = "gate_sc_hpf_hiq";
inline constexpr const char* gateScLpfHiQ   = "gate_sc_lpf_hiq";

// ---- Compressor ------------------------------------------------------------
inline constexpr const char* compOn        = "comp_on";
inline constexpr const char* compThreshold = "comp_threshold_db";
inline constexpr const char* compRatio     = "comp_ratio";
inline constexpr const char* compHardKnee  = "comp_hard_knee";
inline constexpr const char* compAttack    = "comp_attack_ms";
inline constexpr const char* compRelease   = "comp_release_ms";
inline constexpr const char* compAutoRel   = "comp_auto_release";
inline constexpr const char* compMakeup    = "comp_makeup_db";
inline constexpr const char* compMix       = "comp_mix";
inline constexpr const char* compScHpfHz   = "comp_sc_hpf_hz";
inline constexpr const char* compAmbience  = "comp_ambience";

// ---- Dynamics global -------------------------------------------------------
inline constexpr const char* dynExtKey = "dyn_ext_key";
inline constexpr const char* dynLink   = "dyn_link";

// ---- Limiter ---------------------------------------------------------------
inline constexpr const char* limOn        = "lim_on";
inline constexpr const char* limThreshold = "lim_threshold_db";
inline constexpr const char* limRelease   = "lim_release_ms";
inline constexpr const char* limFastAtk   = "lim_fast_attack";
inline constexpr const char* limMakeup    = "lim_makeup_db";
inline constexpr const char* limClip      = "lim_clip";
inline constexpr const char* limMix       = "lim_mix";

// ---- Equalizer -------------------------------------------------------------
inline constexpr const char* eqOn         = "eq_on";
inline constexpr const char* eqAutoListen = "eq_auto_listen";
inline constexpr const char* eqRouting    = "eq_routing";        // 0 Pre,1 Post,2 Sidechain

inline constexpr const char* eqHfOn    = "eq_hf_on";
inline constexpr const char* eqHfGain  = "eq_hf_gain_db";
inline constexpr const char* eqHfHz    = "eq_hf_hz";
inline constexpr const char* eqHfPeak  = "eq_hf_peak";
inline constexpr const char* eqHfSheen = "eq_hf_sheen";

inline constexpr const char* eqHmfOn    = "eq_hmf_on";
inline constexpr const char* eqHmfGain  = "eq_hmf_gain_db";
inline constexpr const char* eqHmfHz    = "eq_hmf_hz";
inline constexpr const char* eqHmfQ     = "eq_hmf_q";
inline constexpr const char* eqHmfNotch = "eq_hmf_notch";
inline constexpr const char* eqHmfX2    = "eq_hmf_x2";

inline constexpr const char* eqLmfOn    = "eq_lmf_on";
inline constexpr const char* eqLmfGain  = "eq_lmf_gain_db";
inline constexpr const char* eqLmfHz    = "eq_lmf_hz";
inline constexpr const char* eqLmfQ     = "eq_lmf_q";
inline constexpr const char* eqLmfNotch = "eq_lmf_notch";
inline constexpr const char* eqLmfDiv2  = "eq_lmf_div2";

inline constexpr const char* eqLfOn   = "eq_lf_on";
inline constexpr const char* eqLfGain = "eq_lf_gain_db";
inline constexpr const char* eqLfHz   = "eq_lf_hz";
inline constexpr const char* eqLfPeak = "eq_lf_peak";
inline constexpr const char* eqLfGlow = "eq_lf_glow";

// ---- Master ----------------------------------------------------------------
inline constexpr const char* masterInput    = "master_input_db";
inline constexpr const char* masterVGain     = "master_vgain";
inline constexpr const char* masterThd       = "master_thd_db";
inline constexpr const char* masterChannelL  = "master_channel_l";
inline constexpr const char* masterChannelR  = "master_channel_r";
inline constexpr const char* masterPhase     = "master_phase";
inline constexpr const char* masterMute      = "master_mute";
inline constexpr const char* masterStereoMode= "master_stereo_mode";  // 0 Analog,1 Digital
inline constexpr const char* masterOutput    = "master_output_db";
inline constexpr const char* masterMeterPos  = "master_meter_pos";    // 0 Input,1 Output

// ---- Mono maker / width ----------------------------------------------------
inline constexpr const char* monoMakerOn = "mono_maker_on";
inline constexpr const char* monoMakerHz = "mono_maker_hz";
inline constexpr const char* widthOn     = "width_on";
inline constexpr const char* width       = "width";                   // 0..200 %, 100 = normal

// ---- Harmonic exciter ------------------------------------------------------
inline constexpr const char* excOn    = "exc_on";
inline constexpr const char* excEven  = "exc_even";
inline constexpr const char* excOdd   = "exc_odd";
inline constexpr const char* excDrive = "exc_drive";
inline constexpr const char* excTone  = "exc_tone";
inline constexpr const char* excFocus = "exc_focus";                  // 0 Low, 1 High
inline constexpr const char* excMix   = "exc_mix";
inline constexpr const char* excBlend = "exc_blend";

// ---- Character generator ---------------------------------------------------
inline constexpr const char* charOn      = "char_on";
inline constexpr const char* charSource  = "char_source";            // 0 Tape..4 Hum
inline constexpr const char* charWow     = "char_wow";
inline constexpr const char* charFlutter = "char_flutter";
inline constexpr const char* charBias    = "char_bias";
inline constexpr const char* charNoise   = "char_noise";
inline constexpr const char* charHiss    = "char_hiss";
inline constexpr const char* charXfmr    = "char_xfmr";              // 0 Steel,1 Nickel,2 Iron
inline constexpr const char* charMix     = "char_mix";
inline constexpr const char* charBlend   = "char_blend";
inline constexpr const char* charAge     = "char_age";

// ---- Spectrum analyser -----------------------------------------------------
inline constexpr const char* anaPoint    = "ana_point";             // 0 Pre, 1 Post
inline constexpr const char* anaPeakHold  = "ana_peak_hold";
inline constexpr const char* anaSlope     = "ana_slope";

// ---- Toolbar / global monitoring ------------------------------------------
inline constexpr const char* settingSlot = "setting_slot";          // 0 A,1 B,2 C,3 D
inline constexpr const char* msSolo      = "ms_solo";               // 0 Off,1 Mid,2 Side

} // namespace teal::pid
