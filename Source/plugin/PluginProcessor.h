/*
    ==============================================================================
    TEAL Channel Strip — PluginProcessor.h

    The AudioProcessor that hosts the full console signal path. It owns the
    parameter tree (APVTS), the JUCE-independent DSP modules, and the metering /
    analyser taps read by the editor. All audio-thread processing is 64-bit with
    denormals disabled.

    Signal flow (per the operation manual, left-to-right):
        input gain
          -> filters            (routing: Input / Sidechain / Post)
          -> gate / expander     (keyed by the routed sidechain)
          -> compressor          (keyed by the routed sidechain)
          -> limiter
          -> EQ                  (routing: Pre / Post / Sidechain)
          -> THD saturation      (per-channel, TMT-trimmed)
          -> harmonic exciter
          -> character generator
          -> V-gain noise
          -> mono maker / stereo width / M-S solo
          -> output gain, phase, mute
    ==============================================================================
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <unordered_map>

#include "Parameters.h"

#include "../dsp/FilterStage.h"
#include "../dsp/GateExpander.h"
#include "../dsp/Compressor.h"
#include "../dsp/Limiter.h"
#include "../dsp/Equalizer.h"
#include "../dsp/Saturation.h"
#include "../dsp/HarmonicExciter.h"
#include "../dsp/CharacterGenerator.h"
#include "../dsp/StereoTools.h"
#include "../dsp/NoiseGen.h"
#include "../dsp/Metering.h"
#include "../dsp/Tmt.h"
#include "../dsp/DelayLine.h"

namespace teal
{

class TealAudioProcessor : public juce::AudioProcessor,
                           private juce::AsyncUpdater,
                           private juce::AudioProcessorValueTreeState::Listener
{
public:
    TealAudioProcessor();
    ~TealAudioProcessor() override;

    //==== AudioProcessor ======================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "TEAL Channel Strip"; }
    bool acceptsMidi()  const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==== Access for the editor ==============================================
    juce::AudioProcessorValueTreeState& getApvts() noexcept { return apvts; }
    juce::UndoManager& getUndoManager() noexcept { return undoManager; }

    // --- Metering snapshot (updated per block; read by the editor timer) ---
    struct MeterState
    {
        std::atomic<float> peakL { 0.0f }, peakR { 0.0f };   // dBFS
        std::atomic<float> ppm   { -100.0f }, vu { -100.0f }; // referred readings
        std::atomic<float> gateGr { 0.0f }, compGr { 0.0f }, limGr { 0.0f };
        std::atomic<bool>  overload { false };
    };
    MeterState& meters() noexcept { return meterState; }

    // --- EQ / filter response for the UI curve (thread-safe copies) ---
    Equalizer&   eqModel()     noexcept { return eq; }
    FilterStage& filterModel() noexcept { return filter; }

    // --- Spectrum analyser tap (lock-free) ---
    int  readAnalyser (float* dest, int maxSamples);
    bool analyserIsPost() const noexcept { return lastAnaPost; }

    // --- TMT profile helpers used by the editor's Random buttons ---
    void randomiseThisInstance();
    static void randomiseAllInstances();

    // --- Global offset broadcasts (THD ALL / V GAIN ALL) ---
    void applyThdToAllInstances();
    void applyVGainToAllInstances();

    double getCurrentSampleRate() const noexcept { return currentSampleRate; }

private:
    //==========================================================================
    void handleAsyncUpdate() override;                 // A/B/C/D slot switching
    void parameterChanged (const juce::String&, float) override;

    float pval (const char* id) const noexcept
    {
        // Reuse a per-thread buffer so parameter lookups allocate nothing on the
        // audio thread once the buffer has warmed to the longest ID.
        thread_local std::string key;
        if (key.capacity() < 64) key.reserve (64);
        key.assign (id);
        const auto it = paramPtrs.find (key);
        return it != paramPtrs.end() ? it->second->load() : 0.0f;
    }

    void cacheParameterPointers();
    void pushParamsToModules();                        // build DSP Params from APVTS
    void captureSlot (int slot);
    void applySlot (int slot);

    //==========================================================================
    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;
    std::unordered_map<std::string, std::atomic<float>*> paramPtrs;

    double currentSampleRate = 48000.0;
    int    currentBlockSize  = 512;

    // ---- DSP modules -------------------------------------------------------
    FilterStage        filter;
    GateExpander       gate;
    Compressor         comp;
    Limiter            limiter;
    Equalizer          eq;
    std::array<Saturator, 2> thd;      // per-channel THD (allows TMT variation)
    HarmonicExciter    exciter;
    CharacterGenerator character;
    NoiseGen           vgain;
    StereoTools        stereo;

    // ---- Metering ----------------------------------------------------------
    std::array<PeakMeter, 2> peakMeter;
    std::array<PpmMeter,  2> ppmMeter;
    std::array<VuMeter,   2> vuMeter;
    MeterState meterState;

    // ---- TMT ---------------------------------------------------------------
    TmtBank tmt;
    ChannelTolerances tolL, tolR;

    // ---- Latency compensation (keeps reported PDC constant) ----------------
    std::array<IntegerDelay, 2> latencyComp;
    int reportedLatency = 0;   // fixed total reported to the host
    int engagedLatency  = 0;   // latency actually incurred this block

    // Per-stage reserved latencies (base-rate samples, constant across SR).
    static constexpr int kThdReserve  = 15; // 2x oversampler
    static constexpr int kExcReserve  = 23; // 4x oversampler (ceil 22.5)
    static constexpr int kCharReserve = 15; // 2x oversampler
    static constexpr int kLimReserve  = 23; // 4x oversampler (ceil 22.5)

    // ---- Working buffers (double, allocated in prepareToPlay) --------------
    std::vector<double> workL, workR, keyL, keyR;
    std::vector<double> monInL, monInR;   // post-gain input copy for metering

    // ---- Analyser FIFO -----------------------------------------------------
    static constexpr int kAnalyserFifoSize = 1 << 15;
    juce::AbstractFifo analyserFifo { kAnalyserFifoSize };
    std::vector<float> analyserBuffer;
    bool lastAnaPost = true;

    // ---- A/B/C/D snapshots -------------------------------------------------
    std::array<std::unordered_map<std::string, float>, 4> slots;
    int  activeSlot = 0;
    bool slotsInitialised = false;
    std::atomic<int> pendingSlot { -1 };
    bool applyingSlot = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TealAudioProcessor)
};

} // namespace teal
