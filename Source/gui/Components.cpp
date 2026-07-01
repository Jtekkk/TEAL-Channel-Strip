/*
    ==============================================================================
    TEAL Channel Strip — Components.cpp
    ==============================================================================
*/

#include "Components.h"
#include "../plugin/PluginProcessor.h"

namespace teal
{

using namespace theme;

//==============================================================================
// SpectrumAnalyzer
//==============================================================================
SpectrumAnalyzer::SpectrumAnalyzer (TealAudioProcessor& p) : proc (p)
{
    magsDb.assign (kFftSize / 2, -120.0f);
    peaks.assign (kFftSize / 2, -120.0f);
    pullBuffer.assign (kFftSize, 0.0f);
    startTimerHz (30);
}

SpectrumAnalyzer::~SpectrumAnalyzer() { stopTimer(); }

void SpectrumAnalyzer::pushSamples()
{
    // Drain whatever the processor has captured into the analysis FIFO.
    int got = proc.readAnalyser (pullBuffer.data(), (int) pullBuffer.size());
    for (int n = 0; n < got; ++n)
    {
        fifo[(size_t) fifoIndex] = pullBuffer[(size_t) n];
        if (++fifoIndex >= kFftSize)
        {
            if (! nextBlockReady)
            {
                std::fill (fftData.begin(), fftData.end(), 0.0f);
                std::copy (fifo.begin(), fifo.end(), fftData.begin());
                nextBlockReady = true;
            }
            fifoIndex = 0;
        }
    }
}

void SpectrumAnalyzer::timerCallback()
{
    pushSamples();
    if (! nextBlockReady)
        return;

    window.multiplyWithWindowingTable (fftData.data(), kFftSize);
    fft.performFrequencyOnlyForwardTransform (fftData.data());

    const float minDb = -100.0f;
    for (int i = 0; i < kFftSize / 2; ++i)
    {
        const float mag = fftData[(size_t) i] / (float) (kFftSize / 2);
        float db = juce::Decibels::gainToDecibels (mag, minDb);
        // Exponential smoothing for a fluid display.
        magsDb[(size_t) i] = magsDb[(size_t) i] * 0.6f + db * 0.4f;
        if (magsDb[(size_t) i] > peaks[(size_t) i]) peaks[(size_t) i] = magsDb[(size_t) i];
        else peaks[(size_t) i] -= 0.5f;
    }
    nextBlockReady = false;
    repaint();
}

void SpectrumAnalyzer::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (col::knobWell);
    g.fillRoundedRectangle (r, 6.0f);

    const double sr = proc.getCurrentSampleRate();
    const float minF = 20.0f, maxF = 20000.0f;
    const float minDb = -48.0f, maxDb = 6.0f;

    auto freqToX = [&] (float f) { return r.getX() + r.getWidth() * std::log10 (f / minF) / std::log10 (maxF / minF); };
    auto dbToY   = [&] (float db) { return juce::jmap (juce::jlimit (minDb, maxDb, db), maxDb, minDb, r.getY(), r.getBottom()); };

    // dB grid.
    g.setColour (col::border.withAlpha (0.5f));
    for (float db = 0.0f; db >= minDb; db -= 12.0f)
    {
        const float y = dbToY (db);
        g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
        g.setColour (col::textMuted.withAlpha (0.6f));
        g.setFont (9.0f);
        g.drawText (juce::String ((int) db), (int) r.getRight() - 26, (int) y - 6, 24, 12, juce::Justification::right);
        g.setColour (col::border.withAlpha (0.5f));
    }
    // Frequency grid.
    for (float f : { 20.f, 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f, 20000.f })
    {
        const float x = freqToX (f);
        g.setColour (col::border.withAlpha (0.4f));
        g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
        g.setColour (col::textMuted.withAlpha (0.6f));
        g.setFont (9.0f);
        g.drawText (f >= 1000.f ? juce::String (f / 1000.f, 0) + "k" : juce::String ((int) f),
                    (int) x - 12, (int) r.getBottom() - 12, 26, 12, juce::Justification::centred);
    }

    auto buildPath = [&] (const std::vector<float>& data, float tilt)
    {
        juce::Path path;
        bool started = false;
        const int bins = kFftSize / 2;
        for (int i = 1; i < bins; ++i)
        {
            const float f = (float) i * (float) sr / (float) kFftSize;
            if (f < minF || f > maxF) continue;
            const float tiltDb = tilt * std::log2 (f / minF); // spectral slope
            const float x = freqToX (f);
            const float y = dbToY (data[(size_t) i] + tiltDb + 24.0f);
            if (! started) { path.startNewSubPath (x, y); started = true; }
            else            path.lineTo (x, y);
        }
        return path;
    };

    // Filled main curve.
    auto curve = buildPath (magsDb, slope);
    {
        juce::Path fill = curve;
        fill.lineTo (r.getRight(), r.getBottom());
        fill.lineTo (r.getX(), r.getBottom());
        fill.closeSubPath();
        g.setColour (col::accent.withAlpha (0.12f));
        g.fillPath (fill);
    }
    g.setColour (col::accent);
    g.strokePath (curve, juce::PathStrokeType (1.6f));

    if (peakHoldEnabled)
    {
        g.setColour (col::ledYellow.withAlpha (0.7f));
        g.strokePath (buildPath (peaks, slope), juce::PathStrokeType (1.0f));
    }
}

//==============================================================================
// EqCurve
//==============================================================================
EqCurve::EqCurve (TealAudioProcessor& p) : proc (p) { startTimerHz (20); }
EqCurve::~EqCurve() { stopTimer(); }

void EqCurve::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const float minF = 20.0f, maxF = 20000.0f;
    const float maxDb = 18.0f;

    auto freqToX = [&] (float f) { return r.getX() + r.getWidth() * std::log10 (f / minF) / std::log10 (maxF / minF); };
    auto dbToY   = [&] (float db) { return juce::jmap (juce::jlimit (-maxDb, maxDb, db), maxDb, -maxDb, r.getY(), r.getBottom()); };

    // Zero line.
    g.setColour (col::border);
    g.drawHorizontalLine ((int) dbToY (0.0f), r.getX(), r.getRight());

    juce::Path path;
    bool started = false;
    for (float x = r.getX(); x <= r.getRight(); x += 1.0f)
    {
        const float norm = (x - r.getX()) / r.getWidth();
        const float f = minF * std::pow (maxF / minF, norm);
        const double magEq  = proc.eqModel().magnitudeAt (f);
        const double magFlt = proc.filterModel().magnitudeAt (f);
        const float db = (float) juce::Decibels::gainToDecibels (magEq * magFlt, -60.0);
        const float y = dbToY (db);
        if (! started) { path.startNewSubPath (x, y); started = true; }
        else            path.lineTo (x, y);
    }
    g.setColour (col::accent);
    g.strokePath (path, juce::PathStrokeType (1.5f));
}

} // namespace teal
