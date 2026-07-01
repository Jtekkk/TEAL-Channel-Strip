/*
    ==============================================================================
    TEAL Channel Strip — PluginEditor.h

    The plugin editor. Builds every console section from SectionComponents, adds
    the metering, spectrum-analyser and EQ-response displays, the top toolbar
    (A/B/C/D snapshots, copy/paste/reset, undo/redo, global THD/V-Gain, skin, and
    zoom), and drives all live displays from a shared 30 Hz timer.

    The whole UI is laid out at a fixed logical size and scaled by an affine
    transform for 100 %–200 % zoom, keeping every control vector-crisp.
    ==============================================================================
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "../gui/TealLookAndFeel.h"
#include "../gui/SectionComponent.h"
#include "../gui/Components.h"

namespace teal
{

class TealAudioProcessorEditor : public juce::AudioProcessorEditor,
                                 private juce::Timer
{
public:
    explicit TealAudioProcessorEditor (TealAudioProcessor&);
    ~TealAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void buildSections();
    void buildToolbar();
    void layoutContent();
    void setZoom (float z);
    void setSlot (int slot);
    void setMsSolo (int mode);

    TealAudioProcessor& processor;
    TealLookAndFeel lookAndFeel;

    // Logical design canvas (scaled by zoom).
    static constexpr int kLogicalW = 1400;
    static constexpr int kLogicalH = 1000;
    float zoom = 1.0f;

    // Content holder that the zoom transform is applied to.
    struct Content : public juce::Component
    {
        std::function<void()> onResized;
        void resized() override { if (onResized) onResized(); }
    };
    Content content;

    // ---- Sections ----------------------------------------------------------
    std::unique_ptr<SectionComponent> filters, gate, compressor, limiter, eq,
                                      master, exciter, character, analyserCtl, metering;

    // ---- Displays ----------------------------------------------------------
    std::unique_ptr<SpectrumAnalyzer> analyser;
    std::unique_ptr<EqCurve> eqCurve;
    LevelMeter meterL, meterR;
    GrDotMeter grGate, grComp, grLim;
    Led overloadLed { theme::col::ledRed };
    juce::Label ppmLabel, vuLabel, meterCaption;

    // ---- Toolbar -----------------------------------------------------------
    juce::Label titleLabel, brandLabel;
    juce::TextButton slotButtons[4];
    juce::TextButton copyButton { "COPY" }, pasteButton { "PASTE" }, resetButton { "RESET" };
    juce::TextButton undoButton { "UNDO" }, redoButton { "REDO" };
    juce::TextButton thdAllButton { "THD ALL" }, vgainAllButton { "V GAIN ALL" }, uiButton { "UI" };
    juce::TextButton randomOne { "RANDOM ONE" }, randomAll { "RANDOM ALL" };
    juce::TextButton msM { "M" }, msS { "S" };
    juce::ComboBox zoomBox;

    // Copy/paste scratch for snapshots.
    std::unordered_map<std::string, float> clipboard;

    // Section-enable LEDs, refreshed from the APVTS each timer tick.
    std::vector<std::pair<Led*, std::string>> ledBindings;

    theme::Skin skin;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TealAudioProcessorEditor)
};

} // namespace teal
