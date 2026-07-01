/*
    ==============================================================================

    TEAL Channel Strip — DSP

    FilterStage.h — Front-of-strip high-pass + low-pass section.

    The channel strip opens with a sweepable HPF and LPF, each a true 18 dB/oct
    (third-order) roll-off. A third order is built by cascading a 12 dB/oct
    Butterworth Biquad (Q = 1/sqrt(2)) with a 6 dB/oct first-order (one-pole)
    section — the classic way to realise an odd-order filter from a biquad plus a
    trailing single pole.

    Controls (per the hardware):
      * HPF corner sweeps 20 Hz .. 300 Hz, extended to 60 Hz .. 900 Hz by an
        "x3" switch that multiplies the corner by three.
      * LPF corner sweeps 4.5 kHz .. 30 kHz, extended to 1.5 kHz .. 10 kHz by a
        "÷3" switch that divides the corner by three.

    Signal flow: HPF (when engaged) then LPF (when engaged), applied in-place to
    both channels. When both are disengaged the stage is a bit-identical
    pass-through.

    JUCE-independent: builds on Core.h only, so it is fully unit-testable with a
    bare compiler.

    ==============================================================================
*/

#pragma once

#include "Core.h"

namespace teal
{

//==============================================================================
// FirstOrderHP / FirstOrderLP — the trailing 6 dB/oct sections.
//
// We roll our own first-order pair (rather than reuse Core::OnePole) so the two
// channels share coefficients while keeping independent state, and so the HP is
// derived directly from the matching LP (HP = input - LP) which guarantees the
// two sections track the same corner exactly.
//
// The one-pole low-pass uses the standard exponential smoother:
//     y += a * (x - y),      a = 1 - exp(-2*pi*fc/fs)
// which has a -3 dB point at fc and an asymptotic 6 dB/oct slope. The high-pass
// is the spectral complement, x - y, giving a first-order HP with the same -3 dB
// corner.
//==============================================================================

class FirstOrderSection
{
public:
    enum class Type { LowPass, HighPass };

    void setType (Type t) noexcept { type = t; }

    /** Set the corner frequency; sampleRate must already be known. */
    void setCorner (double freqHz, double sampleRate) noexcept
    {
        // a = 1 - exp(-2*pi*fc/fs), clamped to a stable (0,1) range.
        const double fc = clampT (freqHz, 1.0, sampleRate * 0.5 * 0.999);
        a = clampT (1.0 - std::exp (-kTwoPi * fc / sampleRate), 0.0, 1.0);
    }

    void reset() noexcept { z = 0.0; }

    inline double process (double x) noexcept
    {
        // One-pole low-pass state update, denormal-flushed on the recursive path.
        z = flush (z + a * (x - z));
        return (type == Type::HighPass) ? (x - z) : z;
    }

    /** Linear magnitude of this first-order section at a given frequency. */
    double magnitudeAt (double freq, double sampleRate) const noexcept
    {
        // Transfer function of y += a*(x-y):  H_lp(z) = a / (1 - (1-a) z^-1).
        // At z = e^{jw}, z^-1 = cos w - j sin w, so the denominator is
        //   den = (1 - b cos w) + j (b sin w),   b = 1 - a.
        const double w  = kTwoPi * freq / sampleRate;
        const double cw = std::cos (w), sw = std::sin (w);
        const double b  = 1.0 - a;                 // pole radius
        const double denR = 1.0 - b * cw;
        const double denI = b * sw;
        const double den2 = denR * denR + denI * denI;

        if (den2 < 1.0e-30)
            return type == Type::LowPass ? 0.0 : 1.0;

        // H_lp = a / den = a * conj(den) / |den|^2.
        const double lpR = a * denR / den2;
        const double lpI = -a * denI / den2;

        if (type == Type::LowPass)
            return std::sqrt (lpR * lpR + lpI * lpI);

        // High-pass is the spectral complement in the sample domain: HP = 1 - H_lp.
        const double hpR = 1.0 - lpR;
        const double hpI = -lpI;
        return std::sqrt (hpR * hpR + hpI * hpI);
    }

private:
    Type   type = Type::LowPass;
    double a = 0.0;   // smoothing coefficient
    double z = 0.0;   // one-pole state
};

//==============================================================================
// FilterStage
//==============================================================================

class FilterStage
{
public:
    struct Params
    {
        bool   hpfOn   = false;
        bool   lpfOn   = false;
        double hpfHz   = 20.0;    // base corner before the x3 multiplier
        double lpfHz   = 30000.0; // base corner before the ÷3 divider
        bool   hpfX3   = false;   // extend HPF range x3
        bool   lpfDiv3 = false;   // extend LPF range ÷3
    };

    //==========================================================================
    void prepare (double sampleRate, int /*maxBlockSize*/)
    {
        sr = sampleRate > 0.0 ? sampleRate : 48000.0;

        // Fixed section types; corners are (re)computed in setParams.
        for (auto* s : { &hpFirst[0], &hpFirst[1] })
            s->setType (FirstOrderSection::Type::HighPass);
        for (auto* s : { &lpFirst[0], &lpFirst[1] })
            s->setType (FirstOrderSection::Type::LowPass);

        reset();
        setParams (Params{}); // sane initial coefficients
    }

    //==========================================================================
    void reset()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            hpBiquad[ch].reset();
            lpBiquad[ch].reset();
            hpFirst[ch].reset();
            lpFirst[ch].reset();
        }
    }

    //==========================================================================
    /** Per-block parameter update — recompute coefficients here (cheap). */
    void setParams (const Params& p)
    {
        hpfOn = p.hpfOn;
        lpfOn = p.lpfOn;

        // ---- Effective corners with range-extension switches ---------------
        double hpCorner = p.hpfX3 ? p.hpfHz * 3.0 : p.hpfHz;
        hpCorner = clampT (hpCorner, 20.0, 900.0);

        double lpCorner = p.lpfDiv3 ? p.lpfHz / 3.0 : p.lpfHz;
        lpCorner = clampT (lpCorner, 1500.0, 30000.0);
        // Keep the LPF corner below Nyquist for coefficient stability.
        lpCorner = std::min (lpCorner, sr * 0.5 * 0.99);

        hpfCorner = hpCorner;
        lpfCorner = lpCorner;

        // ---- 12 dB/oct Butterworth biquad sections -------------------------
        const BiquadCoeffs hpC = BiquadCoeffs::highpass (hpCorner, sr, kInvSqrt2);
        const BiquadCoeffs lpC = BiquadCoeffs::lowpass  (lpCorner, sr, kInvSqrt2);
        for (int ch = 0; ch < 2; ++ch)
        {
            hpBiquad[ch].setCoeffs (hpC);
            lpBiquad[ch].setCoeffs (lpC);
            hpFirst[ch].setCorner (hpCorner, sr);
            lpFirst[ch].setCorner (lpCorner, sr);
        }
    }

    //==========================================================================
    /** In-place stereo processing: HPF then LPF, each when engaged. */
    void process (double* left, double* right, int numSamples)
    {
        double* ch[2] = { left, right };

        for (int c = 0; c < 2; ++c)
        {
            double* x = ch[c];
            if (x == nullptr)
                continue;

            if (hpfOn && lpfOn)
            {
                for (int n = 0; n < numSamples; ++n)
                {
                    double s = hpFirst[c].process (hpBiquad[c].process (x[n]));
                    s = lpFirst[c].process (lpBiquad[c].process (s));
                    x[n] = s;
                }
            }
            else if (hpfOn)
            {
                for (int n = 0; n < numSamples; ++n)
                    x[n] = hpFirst[c].process (hpBiquad[c].process (x[n]));
            }
            else if (lpfOn)
            {
                for (int n = 0; n < numSamples; ++n)
                    x[n] = lpFirst[c].process (lpBiquad[c].process (x[n]));
            }
            // else: both bypassed — leave samples untouched (bit-identical).
        }
    }

    //==========================================================================
    /** Combined magnitude response (linear) of the active sections, for UI. */
    double magnitudeAt (double freq) const noexcept
    {
        double mag = 1.0;

        if (hpfOn)
        {
            mag *= hpBiquad[0].magnitudeAt (freq, sr);
            mag *= hpFirst[0].magnitudeAt (freq, sr);
        }
        if (lpfOn)
        {
            mag *= lpBiquad[0].magnitudeAt (freq, sr);
            mag *= lpFirst[0].magnitudeAt (freq, sr);
        }
        return mag;
    }

    // ---- Introspection (handy for the UI / tests) --------------------------
    double effectiveHpfHz() const noexcept { return hpfCorner; }
    double effectiveLpfHz() const noexcept { return lpfCorner; }

private:
    double sr = 48000.0;

    bool   hpfOn = false, lpfOn = false;
    double hpfCorner = 20.0, lpfCorner = 30000.0;

    // Per-channel section state (index 0 = left, 1 = right).
    Biquad            hpBiquad[2];
    Biquad            lpBiquad[2];
    FirstOrderSection hpFirst[2];
    FirstOrderSection lpFirst[2];
};

} // namespace teal
