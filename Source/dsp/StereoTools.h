/*
    ==============================================================================

    TEAL Channel Strip — DSP

    StereoTools.h — Stereo-field utilities: mono maker, stereo width, M/S solo.

    A small monitoring / mastering-style stereo section that sits near the end of
    the strip. Three cooperating tools, all working on the L/R pair:

      * Mono maker — folds the low end to mono while keeping the highs stereo.
        Bass energy in vinyl mastering (and most club systems) wants to be mono,
        but collapsing the whole signal kills the stereo image. So the band below
        a chosen corner is summed to mono and the band above it is left untouched.
        The crossover is a Linkwitz-Riley 2nd order (two cascaded Butterworth
        Q = 1/sqrt(2) low-passes), with the high band derived as the spectral
        complement (high = original - low) so the two bands sum back to the input
        with a flat magnitude response when width is neutral.

      * Width — a Mid/Side widener. Encode M = 0.5*(L+R), S = 0.5*(L-R), scale the
        Side by the width control (0 = mono, 1 = unchanged, 2 = widest), then
        decode L = M + S, R = M - S. The centre (mono) content is untouched; only
        the difference signal is expanded or collapsed.

      * Solo — a monitor tap. Mid-solo outputs M on both channels (what the mix
        sounds like in mono / the centre), Side-solo outputs S on both (the stereo
        difference only). Solo overrides the normal L/R output; if both are asked
        for, Mid wins.

    Signal order: width first (it reshapes the true stereo field), then the mono
    maker (folds the lows of that reshaped field), then solo as a final monitor
    tap that replaces the output. With mono maker off, width neutral (== 1) and no
    solo, the stage is a bit-identical pass-through.

    JUCE-independent: builds on Core.h only, so it is fully unit-testable with a
    bare compiler.

    ==============================================================================
*/

#pragma once

#include "Core.h"

namespace teal
{

//==============================================================================
// StereoTools
//==============================================================================

class StereoTools
{
public:
    struct Params
    {
        bool   monoMakerOn = false;   // fold lows below monoFreqHz to mono
        double monoFreqHz  = 120.0;   // crossover corner (20 .. 22000 Hz)
        bool   widthOn     = false;   // apply the M/S width control
        double width       = 1.0;     // 0 = mono, 1 = unchanged, 2 = widest
        bool   midSolo     = false;   // monitor the Mid (sum) on both channels
        bool   sideSolo    = false;   // monitor the Side (difference) on both
    };

    //==========================================================================
    void prepare (double sampleRate, int /*maxBlockSize*/)
    {
        sr = sampleRate > 0.0 ? sampleRate : 48000.0;
        reset();
        setParams (Params{}); // sane initial coefficients
    }

    //==========================================================================
    void reset()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            lp1[ch].reset();
            lp2[ch].reset();
        }
    }

    //==========================================================================
    /** Per-block parameter update — recompute coefficients here (cheap). */
    void setParams (const Params& p)
    {
        monoMakerOn = p.monoMakerOn;
        widthOn     = p.widthOn;
        midSolo     = p.midSolo;
        sideSolo    = p.sideSolo;

        // Width can never go negative; clamp to the documented [0, 2] range.
        width = clampT (p.width, 0.0, 2.0);

        // Crossover corner, clamped to the documented range and kept below
        // Nyquist for coefficient stability.
        double f = clampT (p.monoFreqHz, 20.0, 22000.0);
        f = std::min (f, sr * 0.5 * 0.99);
        monoCorner = f;

        // Linkwitz-Riley 2nd order == two cascaded Butterworth (Q = 1/sqrt(2))
        // low-passes. The pair shares one set of coefficients across both stages
        // and both channels; the high band is derived as (input - low) so the
        // two bands recombine flat.
        const BiquadCoeffs lpC = BiquadCoeffs::lowpass (monoCorner, sr, kInvSqrt2);
        for (int ch = 0; ch < 2; ++ch)
        {
            lp1[ch].setCoeffs (lpC);
            lp2[ch].setCoeffs (lpC);
        }
    }

    //==========================================================================
    /** In-place stereo processing: width -> mono maker -> solo. */
    void process (double* left, double* right, int numSamples)
    {
        if (left == nullptr || right == nullptr)
            return;

        for (int n = 0; n < numSamples; ++n)
        {
            double l = left[n];
            double r = right[n];

            // ---- 1) Width via Mid/Side ------------------------------------
            if (widthOn)
            {
                const double m = 0.5 * (l + r);
                double       s = 0.5 * (l - r);
                s *= width;
                l = m + s;
                r = m - s;
            }

            // ---- 2) Mono maker (fold lows to mono, keep highs stereo) -----
            if (monoMakerOn)
            {
                // LR2 low band per channel (two cascaded Butterworth low-passes).
                const double lowL = lp2[0].process (lp1[0].process (l));
                const double lowR = lp2[1].process (lp1[1].process (r));

                // High band = spectral complement of the low band.
                const double highL = l - lowL;
                const double highR = r - lowR;

                // Sum the low bands to mono, keep the highs stereo, recombine.
                const double lowMono = 0.5 * (lowL + lowR);
                l = lowMono + highL;
                r = lowMono + highR;
            }
            else
            {
                // Keep the crossover state warm-free of stale energy when the
                // mono maker is disengaged, so re-engaging it can't click from a
                // long-decayed filter tail. (Feeds zero, cheap, denormal-safe.)
                lp1[0].process (0.0); lp2[0].process (0.0);
                lp1[1].process (0.0); lp2[1].process (0.0);
            }

            // ---- 3) Solo monitor tap (overrides the L/R output) -----------
            if (midSolo)
            {
                const double m = 0.5 * (l + r);
                l = r = m;
            }
            else if (sideSolo)
            {
                const double s = 0.5 * (l - r);
                l = r = s;
            }

            left[n]  = l;
            right[n] = r;
        }
    }

    // ---- Introspection (handy for the UI / tests) --------------------------
    double effectiveMonoHz() const noexcept { return monoCorner; }
    double effectiveWidth()  const noexcept { return width; }

private:
    double sr = 48000.0;

    bool   monoMakerOn = false, widthOn = false, midSolo = false, sideSolo = false;
    double width       = 1.0;
    double monoCorner  = 120.0;

    // Per-channel crossover state (index 0 = left, 1 = right). Two cascaded
    // low-pass biquads per channel realise the LR2 low band.
    Biquad lp1[2];
    Biquad lp2[2];
};

} // namespace teal
