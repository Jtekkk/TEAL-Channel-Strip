/*
    ==============================================================================
    TEAL Channel Strip — Components.h

    Custom display widgets: LEDs, level meters, gain-reduction meters, the real-
    time spectrum analyser and the EQ/filter response curve. All are driven from
    the processor's lock-free meter/analyser taps on a shared timer in the editor.
    ==============================================================================
*/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "TealTheme.h"
#include "TealLookAndFeel.h"

namespace teal
{

class TealAudioProcessor;

//==============================================================================
/** A single indicator LED. */
class Led : public juce::Component
{
public:
    explicit Led (juce::Colour c = theme::col::ledGreen) : colour (c) {}

    void setColour (juce::Colour c) { colour = c; repaint(); }
    void setIntensity (float v) { if (std::abs (v - intensity) > 0.02f) { intensity = v; repaint(); } }

    void paint (juce::Graphics& g) override
    {
        TealLookAndFeel::drawLed (g, getLocalBounds().toFloat().reduced (1.0f), colour, intensity);
    }

private:
    juce::Colour colour;
    float intensity = 0.0f;
};

//==============================================================================
/** Vertical segmented level meter (dBFS) with a peak cap. */
class LevelMeter : public juce::Component
{
public:
    void setLevelDb (float db) { targetDb = db; }

    void update()
    {
        // Smooth fall-back / instant rise for a lively but readable meter.
        if (targetDb > shownDb) shownDb = targetDb;
        else                    shownDb += (targetDb - shownDb) * 0.3f;
        if (targetDb > peakDb || peakHold-- <= 0) { peakDb = targetDb; peakHold = 30; }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (theme::col::knobWell);
        g.fillRoundedRectangle (r, 2.0f);

        const float minDb = -60.0f, maxDb = 6.0f;
        auto norm = [&] (float db) { return juce::jlimit (0.0f, 1.0f, (db - minDb) / (maxDb - minDb)); };

        const int segs = 24;
        const float segH = r.getHeight() / (float) segs;
        const float lvl = norm (shownDb);
        for (int i = 0; i < segs; ++i)
        {
            const float f = (float) i / (float) (segs - 1);
            if (f > lvl) break;
            juce::Colour c = f > 0.9f ? theme::col::meterRed
                           : f > 0.75f ? theme::col::meterAmber : theme::col::meterGreen;
            auto seg = juce::Rectangle<float> (r.getX() + 1.0f, r.getBottom() - (i + 1) * segH + 1.0f,
                                               r.getWidth() - 2.0f, segH - 1.5f);
            g.setColour (c);
            g.fillRect (seg);
        }
        // Peak cap.
        const float py = r.getBottom() - norm (peakDb) * r.getHeight();
        g.setColour (theme::col::textBright);
        g.fillRect (r.getX() + 1.0f, py - 1.0f, r.getWidth() - 2.0f, 1.5f);
    }

private:
    float targetDb = -100.0f, shownDb = -100.0f, peakDb = -100.0f;
    int   peakHold = 0;
};

//==============================================================================
/** Column-of-dots gain-reduction meter (as in the mockup). */
class GrDotMeter : public juce::Component
{
public:
    void setGrDb (float db) { grDb = db; }
    void update() { repaint(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const int dots = 8;
        const float maxGr = 24.0f;
        const float active = juce::jlimit (0.0f, 1.0f, -grDb / maxGr) * dots;
        const float d = juce::jmin (r.getWidth(), r.getHeight() / dots) * 0.8f;
        for (int i = 0; i < dots; ++i)
        {
            auto c = juce::Rectangle<float> (d, d).withCentre (
                { r.getCentreX(), r.getY() + (i + 0.5f) * r.getHeight() / dots });
            const bool on = (float) i < active;
            juce::Colour col = i < 2 ? theme::col::meterRed : (i < 4 ? theme::col::meterAmber : theme::col::meterGreen);
            TealLookAndFeel::drawLed (g, c, col, on ? 1.0f : 0.12f);
        }
    }

private:
    float grDb = 0.0f;
};

//==============================================================================
/** Real-time FFT spectrum analyser with slope tilt and peak hold. */
class SpectrumAnalyzer : public juce::Component, private juce::Timer
{
public:
    explicit SpectrumAnalyzer (TealAudioProcessor& p);
    ~SpectrumAnalyzer() override;

    void setSlopeDbPerOct (float s) { slope = s; }
    void setPeakHold (bool b) { peakHoldEnabled = b; if (! b) std::fill (peaks.begin(), peaks.end(), -120.0f); }

    void paint (juce::Graphics& g) override;

private:
    void timerCallback() override;
    void pushSamples();

    TealAudioProcessor& proc;

    static constexpr int kFftOrder = 11;
    static constexpr int kFftSize  = 1 << kFftOrder;
    juce::dsp::FFT fft { kFftOrder };
    juce::dsp::WindowingFunction<float> window { kFftSize, juce::dsp::WindowingFunction<float>::hann };

    std::array<float, kFftSize>       fifo {};
    std::array<float, kFftSize * 2>   fftData {};
    int   fifoIndex = 0;
    bool  nextBlockReady = false;

    std::vector<float> magsDb, peaks;
    std::vector<float> pullBuffer;
    float slope = 3.0f;
    bool  peakHoldEnabled = false;
};

//==============================================================================
/** Draws the combined EQ + filter magnitude response. */
class EqCurve : public juce::Component, private juce::Timer
{
public:
    explicit EqCurve (TealAudioProcessor& p);
    ~EqCurve() override;

    void paint (juce::Graphics& g) override;

private:
    void timerCallback() override { repaint(); }
    TealAudioProcessor& proc;
};

} // namespace teal
