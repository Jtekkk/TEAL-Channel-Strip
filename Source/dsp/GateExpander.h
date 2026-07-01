/*
    ==============================================================================
    TEAL Channel Strip — GateExpander.h

    Downward gate / expander with sidechain filtering.

    The section attenuates signal that falls BELOW a threshold: a hard gate
    slams the level down toward a fixed floor (-rangeDb) once the key envelope
    dips under threshold and a hold time has elapsed, while the expander applies
    a gentler, ratio-dependent reduction that deepens the further the signal
    falls below threshold.

    A stereo-linked detector drives the gain computer:
        mono key = 0.5*(keyL + keyR)  (falls back to the main L/R bus)
          -> sidechain high-pass  (Biquad; Q ~ 0.707, or ~2.0 in "high-Q" mode)
          -> sidechain low-pass   (Biquad; same Q choice)
          -> peak EnvelopeFollower (attack from the Attack enum, fast ~50 ms
             release so the detector tracks transients closely).

    The gain computer turns the detected level into a target attenuation, which
    is then smoothed with an attack/release contour (curved by default, or a
    constant-dB/s "linear" release) before being applied equally to both audio
    channels — classic broadband, phase-coherent gating.

    Extras:
      * invert     — apply the COMPLEMENT gain, i.e. pass exactly what a normal
                     gate would have thrown away (useful for de-essers / effects).
      * keyListen  — monitor the filtered sidechain key on both outputs.
      * thresholdRangeShift — drops the whole threshold window by 30 dB, giving a
                     second, much lower operating range for quiet material.

    All internal processing is 64-bit; recursive state is denormal-flushed via the
    Core primitives (Biquad, EnvelopeFollower) and explicit teal::flush() calls.
    ==============================================================================
*/

#pragma once

#include "Core.h"

namespace teal
{

class GateExpander
{
public:
    //==========================================================================
    enum class Attack { Fast, Med, Slow }; // fixed 0.1 ms / 1 ms / 10 ms

    struct Params
    {
        bool   on = false;                 // master enable
        bool   expander = false;           // true = expander, false = hard gate
        bool   invert = false;             // pass what would be attenuated

        double thresholdDb = -40.0;        // key level at which action begins
        bool   thresholdRangeShift = false;// lower the threshold window by 30 dB
        double rangeDb = 40.0;             // max attenuation depth (positive dB);
                                           // 0 => section disabled (passthrough)

        double ratioOrHold = 2.0;          // expander: ratio 1..8
                                           // gate:     hold time 0..0.5 s
        double releaseSec = 0.10;          // release time
        bool   releaseLinear = false;      // constant dB/s release vs curved

        Attack attack = Attack::Med;       // fixed attack time bank

        double scHpfHz = 20.0;             // sidechain high-pass cutoff
        double scLpfHz = 20000.0;          // sidechain low-pass cutoff
        bool   scHpfHighQ = false;         // resonant sidechain HPF
        bool   scLpfHighQ = false;         // resonant sidechain LPF
        bool   keyListen = false;          // monitor the filtered key
    };

    //==========================================================================
    void prepare (double sampleRate, int /*maxBlockSize*/) noexcept
    {
        sr = sampleRate > 0.0 ? sampleRate : 48000.0;

        env.prepare (sr);
        env.setMode (EnvelopeFollower::Mode::Peak);

        reset();
        setParams (params); // establish coefficients from defaults
    }

    void reset() noexcept
    {
        hpf.reset();
        lpf.reset();
        env.reset();

        // Gain state starts fully open (unity) so the first block does not click.
        gainLin = 1.0;
        holdCounter = 0;
        curReductionDb = 0.0;
    }

    //==========================================================================
    /** Per-block parameter update; cheap coefficient recomputation only. */
    void setParams (const Params& p) noexcept
    {
        params = p;

        // ---- Sidechain filters -------------------------------------------------
        const double hpQ = p.scHpfHighQ ? kResoQ : kInvSqrt2;
        const double lpQ = p.scLpfHighQ ? kResoQ : kInvSqrt2;

        const double nyq = sr * 0.5;
        const double hpHz = clampT (p.scHpfHz, 10.0, nyq * 0.99);
        const double lpHz = clampT (p.scLpfHz, 20.0, nyq * 0.99);

        hpf.setCoeffs (BiquadCoeffs::highpass (hpHz, sr, hpQ));
        lpf.setCoeffs (BiquadCoeffs::lowpass  (lpHz, sr, lpQ));

        // ---- Detector timing ---------------------------------------------------
        env.setAttack  (attackSeconds (p.attack));
        env.setRelease (kKeyReleaseSec);   // fast key release, transient-accurate

        // ---- Effective threshold ----------------------------------------------
        thrDb = p.thresholdDb - (p.thresholdRangeShift ? kThresholdShiftDb : 0.0);

        // ---- Attack/release for the applied gain (linear-gain one-pole) --------
        // Attack (opening speed toward unity) tracks the attack bank.
        gAttackCoeff = onePoleCoeff (attackSeconds (p.attack), sr);
        // Curved release: exponential approach with the release time constant.
        gReleaseCoeff = onePoleCoeff (std::max (1.0e-4, p.releaseSec), sr);

        // Linear (constant-dB/s) release step: cover the full range in releaseSec.
        const double rangeMag = std::max (1.0e-3, p.rangeDb);
        const double relSec   = std::max (1.0e-4, p.releaseSec);
        linReleaseDbPerSample = rangeMag / (relSec * sr);

        // Hold length in samples (gate mode only).
        const double holdSec = clampT (p.ratioOrHold, 0.0, 0.5);
        holdSamples = (int) std::round (holdSec * sr);
    }

    //==========================================================================
    /** In-place stereo process with an optional external key input.
        keyL / keyR may be null, in which case the main L/R signal is the key. */
    void process (double* L, double* R,
                  const double* keyL, const double* keyR,
                  int numSamples) noexcept
    {
        // Passthrough: disabled section, or zero range means "no attenuation".
        if (! params.on || params.rangeDb <= 0.0)
        {
            gainLin = 1.0;
            curReductionDb = 0.0;
            // Key-listen still monitors even while the gain stage is bypassed.
            if (params.keyListen)
                keyListenBlock (L, R, keyL, keyR, numSamples);
            return;
        }

        const bool   expander = params.expander;
        const double rangeMag = params.rangeDb;          // positive magnitude
        const double floorLin = dbToGain (-rangeMag);    // deepest attenuation
        const double ratio    = clampT (params.ratioOrHold, 1.0, 8.0);
        const double invRatio = (ratio > 1.0) ? (1.0 / ratio) : 1.0;
        const double slope    = 1.0 - invRatio;          // expander slope factor

        for (int i = 0; i < numSamples; ++i)
        {
            // ---- Build & filter the detector key ------------------------------
            const double kl = keyL ? keyL[i] : L[i];
            const double kr = keyR ? keyR[i] : R[i];
            const double keyMono = 0.5 * (kl + kr);

            const double filtered = lpf.process (hpf.process (keyMono));
            const double level    = env.process (filtered);
            const double levelDb  = gainToDb (level);

            // ---- Gain computer: target attenuation (dB, <= 0) -----------------
            double targetReductionDb = 0.0; // 0 = open (unity)

            if (levelDb < thrDb)
            {
                if (expander)
                {
                    // Below threshold the expander reduces at (1 - 1/ratio) of
                    // the amount by which we fell short, capped to the range.
                    const double below = thrDb - levelDb;      // >= 0
                    targetReductionDb = -clampT (below * slope, 0.0, rangeMag);
                }
                else
                {
                    // Hard gate: fully closed to -rangeDb after the hold expires.
                    targetReductionDb = -rangeMag;
                }
            }

            // ---- Hold logic (gate mode) ---------------------------------------
            // While the gate is (or wants to be) open, refresh the hold timer;
            // once the key drops out the timer counts down before we may close.
            if (! expander)
            {
                if (levelDb >= thrDb)
                {
                    holdCounter = holdSamples;   // above threshold: re-arm hold
                }
                else if (holdCounter > 0)
                {
                    --holdCounter;
                    targetReductionDb = 0.0;     // still holding open
                }
            }

            // ---- Smooth the applied gain (attack/release contour) -------------
            const double targetGain = dbToGain (targetReductionDb);

            if (targetGain < gainLin)
            {
                // Closing / deepening attenuation -> attack coefficient.
                gainLin = flush (targetGain + gAttackCoeff * (gainLin - targetGain));
            }
            else
            {
                // Opening / releasing attenuation.
                if (params.releaseLinear)
                {
                    // Constant dB/s: move current reduction toward 0 by a fixed step.
                    double curDb = gainToDb (gainLin);
                    curDb = std::min (0.0, curDb + linReleaseDbPerSample);
                    gainLin = dbToGain (curDb);
                    if (gainLin > targetGain) // never overshoot the target
                        gainLin = targetGain;
                }
                else
                {
                    gainLin = flush (targetGain + gReleaseCoeff * (gainLin - targetGain));
                }
            }

            gainLin = clampT (gainLin, floorLin, 1.0);

            // ---- Apply (or invert) --------------------------------------------
            double applyGain = gainLin;
            if (params.invert)
            {
                // Complement: pass exactly the portion a normal gate discards.
                applyGain = clampT (1.0 - gainLin, floorLin * 0.0, 1.0);
            }

            if (params.keyListen)
            {
                // Monitor the filtered key on both channels; gain stage muted.
                L[i] = filtered;
                R[i] = filtered;
            }
            else
            {
                L[i] *= applyGain;
                R[i] *= applyGain;
            }

            curReductionDb = gainToDb (gainLin); // report the un-inverted reduction
        }
    }

    /** Convenience overload: use the main signal as its own key. */
    void process (double* L, double* R, int numSamples) noexcept
    {
        process (L, R, nullptr, nullptr, numSamples);
    }

    //==========================================================================
    /** Current gain reduction in dB (<= 0). Reflects the smoothed attenuation. */
    double gainReductionDb() const noexcept { return curReductionDb; }

private:
    //==========================================================================
    static double attackSeconds (Attack a) noexcept
    {
        switch (a)
        {
            case Attack::Fast: return 0.0001; // 0.1 ms
            case Attack::Med:  return 0.001;  // 1 ms
            case Attack::Slow: return 0.010;  // 10 ms
        }
        return 0.001;
    }

    /** Key-listen path when the main gain stage is bypassed (off / rangeDb<=0). */
    void keyListenBlock (double* L, double* R,
                         const double* keyL, const double* keyR,
                         int numSamples) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const double kl = keyL ? keyL[i] : L[i];
            const double kr = keyR ? keyR[i] : R[i];
            const double filtered = lpf.process (hpf.process (0.5 * (kl + kr)));
            L[i] = filtered;
            R[i] = filtered;
        }
    }

    //==========================================================================
    static constexpr double kResoQ            = 2.0;   // "high-Q" sidechain Q
    static constexpr double kKeyReleaseSec    = 0.050; // fast detector release
    static constexpr double kThresholdShiftDb = 30.0;  // range-shift depth

    double sr = 48000.0;
    Params params;

    // Detector chain.
    Biquad hpf, lpf;
    EnvelopeFollower env;

    // Derived timing / thresholds.
    double thrDb = -40.0;
    double gAttackCoeff = 0.0, gReleaseCoeff = 0.0;
    double linReleaseDbPerSample = 1.0;
    int    holdSamples = 0;

    // Running state.
    double gainLin = 1.0;        // current applied linear gain
    int    holdCounter = 0;
    double curReductionDb = 0.0; // metered reduction (<= 0)
};

} // namespace teal
