/*
    ==============================================================================

    TEAL Channel Strip — DSP

    Equalizer.h — Four-band musical equaliser.

    A classic "British" style four-band strip EQ. The two outer bands are
    shelving filters (switchable to bell), the two inner bands are bells
    (switchable to notch). Every band sweeps ±18 dB, and each has a character
    switch that broadens the curve for a gentler, more musical shape.

    Bands (low → high):

      LF   — low band. Shelf by default, bell when `peak` is set. 30 Hz .. 300 Hz.
             `glow` broadens the curve (lower Q) for a softer low-end lift.

      LMF  — low-mid bell, or notch when `notch` is set. 100 Hz .. 1 kHz, extended
             an octave lower (`div2` halves the frequency). Q 0.65 .. 2.0. In bell
             mode the gain is ±18 dB; in notch mode the gain is a cut of -19 .. 0 dB.

      HMF  — high-mid bell, or notch when `notch` is set. 500 Hz .. 4.5 kHz, extended
             an octave higher (`x2` doubles the frequency). Q 0.65 .. 2.0. Bell gain
             ±18 dB; notch gain -19 .. 0 dB.

      HF   — high band. Shelf by default, bell when `peak` is set. 2 kHz .. 21 kHz.
             `sheen` broadens the curve (lower Q) for an airier top.

    Each band has an independent `on` switch; a global `eqOn` bypasses the whole
    section (bit-identical pass-through when off). Active bands are cascaded on both
    channels. `magnitudeAt()` returns the product of the active bands' linear
    magnitudes, so the UI can draw the composite curve that matches the audio path.

    JUCE-independent: builds on Core.h only, so it is fully unit-testable with a
    bare compiler.

    ==============================================================================
*/

#pragma once

#include "Core.h"

namespace teal
{

//==============================================================================
// Equalizer
//==============================================================================

class Equalizer
{
public:
    //==========================================================================
    // Parameters. One sub-struct per band keeps the (many) controls readable.
    // Values are plain, de-normalised units: Hz, dB, dimensionless Q, and bools.
    //==========================================================================

    struct BandParams
    {
        bool   on     = false;   // is this band engaged?
        double freqHz = 1000.0;  // centre / corner frequency (base, before shifts)
        double gainDb = 0.0;     // boost/cut in dB
        double q      = 0.707;   // resonance (inner bands only; shelves use a fixed Q)
    };

    struct Params
    {
        bool eqOn = true;        // global engage; false == pass-through

        // ---- LF (outer low): shelf, or bell when `peak` -----------------------
        BandParams lf;
        bool lfPeak = false;     // false = low shelf, true = peaking bell
        bool lfGlow = false;     // broaden the curve (lower Q)

        // ---- LMF (inner low-mid): bell, or notch when `notch` -----------------
        BandParams lmf;
        bool lmfNotch = false;   // false = bell, true = notch (cut only)
        bool lmfDiv2  = false;   // extend range an octave lower (freq / 2)

        // ---- HMF (inner high-mid): bell, or notch when `notch` ----------------
        BandParams hmf;
        bool hmfNotch = false;   // false = bell, true = notch (cut only)
        bool hmfX2    = false;   // extend range an octave higher (freq * 2)

        // ---- HF (outer high): shelf, or bell when `peak` ----------------------
        BandParams hf;
        bool hfPeak  = false;    // false = high shelf, true = peaking bell
        bool hfSheen = false;    // broaden the curve (lower Q)
    };

    //==========================================================================
    void prepare (double sampleRate, int /*maxBlockSize*/)
    {
        sr = sampleRate > 0.0 ? sampleRate : 48000.0;
        reset();
        setParams (Params{}); // sane initial (all bands off) coefficients
    }

    //==========================================================================
    void reset()
    {
        for (int b = 0; b < kNumBands; ++b)
            for (int ch = 0; ch < 2; ++ch)
                filters[b][ch].reset();
    }

    //==========================================================================
    /** Per-block parameter update — recompute all coefficients here (cheap). */
    void setParams (const Params& p)
    {
        eqOn = p.eqOn;

        // ---- LF: low shelf or peaking bell --------------------------------
        active[LF] = p.lf.on;
        {
            const double freq = clampT (p.lf.freqHz, 30.0, 300.0);
            const double gain = clampT (p.lf.gainDb, -18.0, 18.0);
            // `glow` broadens the shape; shelves default to Butterworth Q.
            const double q = shelfQ (p.lfGlow);
            coeffs[LF] = p.lfPeak
                       ? BiquadCoeffs::peak     (freq, sr, bellQFromShelf (p.lfGlow), gain)
                       : BiquadCoeffs::lowShelf (freq, sr, q, gain);
        }

        // ---- LMF: bell or notch, with ÷2 range extension ------------------
        active[LMF] = p.lmf.on;
        {
            double freq = p.lmf.freqHz;
            if (p.lmfDiv2) freq *= 0.5;                 // extend an octave lower
            freq = clampT (freq, 50.0, 1000.0);         // 100..1k, or 50..500 with ÷2
            const double q = clampT (p.lmf.q, 0.65, 2.0);
            coeffs[LMF] = makeInner (freq, q, p.lmf.gainDb, p.lmfNotch);
        }

        // ---- HMF: bell or notch, with x2 range extension ------------------
        active[HMF] = p.hmf.on;
        {
            double freq = p.hmf.freqHz;
            if (p.hmfX2) freq *= 2.0;                   // extend an octave higher
            freq = clampT (freq, 500.0, 9500.0);        // 500..4.5k, or 1k..9.5k with x2
            const double q = clampT (p.hmf.q, 0.65, 2.0);
            coeffs[HMF] = makeInner (freq, q, p.hmf.gainDb, p.hmfNotch);
        }

        // ---- HF: high shelf or peaking bell -------------------------------
        active[HF] = p.hf.on;
        {
            const double freq = clampT (p.hf.freqHz, 2000.0, 21000.0);
            const double gain = clampT (p.hf.gainDb, -18.0, 18.0);
            const double q = shelfQ (p.hfSheen);
            coeffs[HF] = p.hfPeak
                       ? BiquadCoeffs::peak      (freq, sr, bellQFromShelf (p.hfSheen), gain)
                       : BiquadCoeffs::highShelf (freq, sr, q, gain);
        }

        // Push freshly computed coefficients into every per-channel filter.
        for (int b = 0; b < kNumBands; ++b)
            for (int ch = 0; ch < 2; ++ch)
                filters[b][ch].setCoeffs (coeffs[b]);
    }

    //==========================================================================
    /** In-place stereo processing: cascade the active bands when engaged. */
    void process (double* left, double* right, int numSamples)
    {
        if (! eqOn)
            return; // global bypass — leave samples untouched (bit-identical).

        double* ch[2] = { left, right };

        for (int c = 0; c < 2; ++c)
        {
            double* x = ch[c];
            if (x == nullptr)
                continue;

            for (int n = 0; n < numSamples; ++n)
            {
                double s = x[n];
                for (int b = 0; b < kNumBands; ++b)
                    if (active[b])
                        s = filters[b][c].process (s);
                x[n] = s;
            }
        }
    }

    //==========================================================================
    /** Composite magnitude response (linear) of the active bands, for the UI. */
    double magnitudeAt (double freq) const noexcept
    {
        if (! eqOn)
            return 1.0;

        double mag = 1.0;
        for (int b = 0; b < kNumBands; ++b)
            if (active[b])
                mag *= filters[b][0].magnitudeAt (freq, sr);
        return mag;
    }

    // ---- Introspection (handy for the UI / tests) --------------------------
    bool isBandActive (int band) const noexcept
    {
        return band >= 0 && band < kNumBands && active[band] && eqOn;
    }

    // Stable band indices for callers/tests.
    enum BandIndex { LF = 0, LMF = 1, HMF = 2, HF = 3, kNumBands = 4 };

private:
    //==========================================================================
    // Q helpers.
    //
    // Shelves use a Butterworth-ish Q (~0.707) for a clean S-curve; the character
    // switch (glow / sheen) drops that to ~0.4 for a wider, gentler transition.
    // The same character idea maps a shelf's "broadness" onto a lower bell Q when
    // the band is switched to peak mode.
    //==========================================================================

    static double shelfQ (bool broaden) noexcept
    {
        return broaden ? 0.4 : kInvSqrt2; // ~0.707 normal, 0.4 broadened
    }

    static double bellQFromShelf (bool broaden) noexcept
    {
        // Outer bands in bell mode: a gentle default bell, broadened by character.
        return broaden ? 0.4 : 0.7;
    }

    /** Build an inner (LMF/HMF) band: peaking bell, or a notch when requested.
        Notch mode is a cut only: the `gainDb` is treated as -19..0 dB and the
        depth of the cut is realised with a narrow bell so the amount is
        continuously variable (a pure RBJ notch is infinitely deep and not
        gain-graded, which the hardware's variable notch is not). */
    BiquadCoeffs makeInner (double freq, double q, double gainDb, bool notch) const noexcept
    {
        if (notch)
        {
            // Variable-depth notch: narrow, cut-only bell. Clamp to -19..0 dB.
            const double cut = clampT (gainDb, -19.0, 0.0);
            // Tighten Q for a notch-like bandwidth (at least ~2.5).
            const double notchQ = std::max (2.5, q * 1.5);
            return BiquadCoeffs::peak (freq, sr, notchQ, cut);
        }

        const double gain = clampT (gainDb, -18.0, 18.0);
        return BiquadCoeffs::peak (freq, sr, q, gain);
    }

    //==========================================================================
    double sr = 48000.0;

    bool eqOn = true;
    bool active[kNumBands] = { false, false, false, false };

    BiquadCoeffs coeffs[kNumBands];
    Biquad       filters[kNumBands][2]; // [band][channel]
};

} // namespace teal
