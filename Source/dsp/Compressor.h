/*
    ==============================================================================
    TEAL Channel Strip — Compressor.h

    Feed-forward compressor with soft / hard knee, parallel (dry/wet) mix and an
    "ambience" difference mode.

    Topology (classic feed-forward, decoupled peak detector):
        mono key  = 0.5*(keyL + keyR)   (or an external sidechain key)
          -> sidechain high-pass  (Biquad; LF drives the compressor less)
          -> peak EnvelopeFollower with program-dependent (auto) or manual
             attack / release
        detected level (dB)
          -> STATIC gain computer (threshold, ratio, soft/hard knee)
          -> smoothed gain reduction, applied EQUALLY to L and R.

    The static gain computer maps input level to output level:
        below knee            : unity (no reduction)
        above knee            : output = threshold + (in - threshold) / ratio
        inside the ~6 dB knee : the reduction blends in quadratically so the
                                transition is gradual (soft knee); a hard knee is
                                a sharp kink exactly at the threshold.

    Output modes:
        Normal    : y = mix * ((gr * dry) * makeup) + (1 - mix) * dry
        Ambience  : outputs only what the compressor CHANGED. The compression
                    effect is (gr*dry - dry) computed BEFORE makeup, then makeup
                    is applied, then blended by mix. With no gain reduction the
                    difference is zero, so the ambience output is silent.

    All internal processing is 64-bit; recursive state is denormal-flushed via the
    Core primitives (Biquad, EnvelopeFollower) and explicit teal::flush() calls.
    No heap allocation occurs after prepare().
    ==============================================================================
*/

#pragma once

#include "Core.h"

namespace teal
{

class Compressor
{
public:
    //==========================================================================
    struct Params
    {
        bool   on = false;             // master enable

        double thresholdDb = -18.0;    // level above which reduction begins
        double ratio = 4.0;            // 1..20; >= 20 treated as near-limiting
        bool   hardKnee = false;       // false => soft knee (~6 dB gradual)

        double attackSec = 0.010;      // detector / gain attack time
        double releaseSec = 0.150;     // detector / gain release time
        bool   autoRelease = false;    // program-dependent release (crest based)

        double makeupDb = 0.0;         // output make-up gain
        double mix = 1.0;              // parallel blend: 1 = wet, 0 = dry
        double scHpfHz = 20.0;         // sidechain high-pass; <= 20 disables

        bool   ambience = false;       // output difference (compressed - dry)
    };

    //==========================================================================
    void prepare (double sampleRate, int /*maxBlockSize*/) noexcept
    {
        sr = sampleRate > 0.0 ? sampleRate : 48000.0;

        env.prepare (sr);
        env.setMode (EnvelopeFollower::Mode::Peak);

        // Fast/slow release detectors for the program-dependent (auto) mode.
        fastEnv.prepare (sr);
        fastEnv.setMode (EnvelopeFollower::Mode::Peak);
        slowEnv.prepare (sr);
        slowEnv.setMode (EnvelopeFollower::Mode::Peak);

        reset();
        setParams (params); // establish coefficients from defaults
    }

    void reset() noexcept
    {
        hpf.reset();
        env.reset();
        fastEnv.reset();
        slowEnv.reset();

        // Gain reduction starts at unity (0 dB reduction) so the first block is clean.
        grLin = 1.0;
        curReductionDb = 0.0;
        crestEnv = 0.0;
    }

    //==========================================================================
    /** Per-block parameter update; cheap coefficient recomputation only. */
    void setParams (const Params& p) noexcept
    {
        params = p;

        // ---- Sidechain high-pass (<= 20 Hz disables the filter) ---------------
        const double nyq = sr * 0.5;
        scHpfActive = p.scHpfHz > 20.0;
        if (scHpfActive)
        {
            const double hpHz = clampT (p.scHpfHz, 20.0, nyq * 0.99);
            hpf.setCoeffs (BiquadCoeffs::highpass (hpHz, sr, kInvSqrt2));
        }

        // ---- Detector timing ---------------------------------------------------
        const double atkSec = std::max (kMinTimeSec, p.attackSec);
        const double relSec = std::max (kMinTimeSec, p.releaseSec);

        env.setAttack  (atkSec);
        env.setRelease (relSec);

        // Auto-release blends a fast and slow release contour based on crest.
        // Fast release recovers quickly after transients; slow release holds the
        // reduction steady under sustained material.
        fastEnv.setAttack (atkSec);
        fastEnv.setRelease (kAutoFastRelSec);
        slowEnv.setAttack (atkSec);
        slowEnv.setRelease (kAutoSlowRelSec);

        // ---- Gain smoothing (applied-gain contour) ----------------------------
        gAttackCoeff  = onePoleCoeff (atkSec, sr);
        gReleaseCoeff = onePoleCoeff (relSec, sr);

        // Crest tracker time constant (slow, ~200 ms) for the auto-release blend.
        crestCoeff = onePoleCoeff (kCrestTimeSec, sr);

        // ---- Static curve parameters ------------------------------------------
        thrDb   = p.thresholdDb;
        ratio   = clampT (p.ratio, 1.0, 20.0);
        invRatio = ratio > 1.0 ? 1.0 / ratio : 1.0;
        makeupLin = dbToGain (p.makeupDb);
        mix = clampT (p.mix, 0.0, 1.0);
        kneeWidthDb = p.hardKnee ? 0.0 : kSoftKneeDb;
    }

    //==========================================================================
    /** In-place stereo process with an optional external key input.
        keyL / keyR may be null, in which case the main L/R signal is the key. */
    void process (double* L, double* R,
                  const double* keyL, const double* keyR,
                  int numSamples) noexcept
    {
        // Passthrough when disabled: leave the audio untouched.
        if (! params.on)
        {
            grLin = 1.0;
            curReductionDb = 0.0;
            return;
        }

        const bool   ambience = params.ambience;
        const bool   autoRel  = params.autoRelease;

        for (int i = 0; i < numSamples; ++i)
        {
            const double dryL = L[i];
            const double dryR = R[i];

            // ---- Build & (optionally) filter the detector key -----------------
            const double kl = keyL ? keyL[i] : dryL;
            const double kr = keyR ? keyR[i] : dryR;
            double keyMono = 0.5 * (kl + kr);
            if (scHpfActive)
                keyMono = hpf.process (keyMono);

            // ---- Peak envelope detection --------------------------------------
            const double level = env.process (keyMono);
            const double levelDb = gainToDb (level);

            // ---- Static gain computer: target reduction in dB (<= 0) ----------
            const double targetReductionDb = computeReductionDb (levelDb);
            const double targetGr = dbToGain (targetReductionDb);

            // ---- Smooth the applied gain reduction (attack / release) ---------
            if (targetGr < grLin)
            {
                // Reduction deepening -> attack coefficient.
                grLin = flush (targetGr + gAttackCoeff * (grLin - targetGr));
            }
            else
            {
                // Recovering toward unity -> release coefficient.
                double relCoeff = gReleaseCoeff;

                if (autoRel)
                {
                    // Program-dependent release: run the key through a fast and a
                    // slow release detector, and use the crest (peak/avg-ish
                    // relationship) to blend between them. High crest (spiky /
                    // percussive) favours the fast release; low crest (sustained)
                    // favours the slow release for a smoother, gentler recovery.
                    const double fast = fastEnv.process (keyMono);
                    const double slow = slowEnv.process (keyMono);

                    // Crest measure: how much the fast detector exceeds the slow
                    // one, smoothed. Larger => more transient content.
                    const double inst = (slow > 1.0e-9) ? (fast / slow) : 1.0;
                    crestEnv = flush (inst + crestCoeff * (crestEnv - inst));
                    const double crest = clampT (crestEnv, 1.0, 4.0);
                    // Map crest 1..4 -> blend 0..1 toward the FAST release.
                    const double blend = clampT ((crest - 1.0) / 3.0, 0.0, 1.0);

                    const double fastCoeff = onePoleCoeff (kAutoFastRelSec, sr);
                    const double slowCoeff = onePoleCoeff (kAutoSlowRelSec, sr);
                    relCoeff = lerp (slowCoeff, fastCoeff, blend);
                }
                else
                {
                    // Keep the auxiliary detectors tracking so a later switch to
                    // auto mode is well-conditioned (no click from stale state).
                    fastEnv.process (keyMono);
                    slowEnv.process (keyMono);
                }

                grLin = flush (targetGr + relCoeff * (grLin - targetGr));
            }

            grLin = clampT (grLin, 0.0, 1.0);

            // ---- Compressed path ----------------------------------------------
            const double compL = grLin * dryL;
            const double compR = grLin * dryR;

            double procL, procR;
            if (ambience)
            {
                // What the compressor CHANGED (before makeup), then makeup.
                procL = (compL - dryL) * makeupLin;
                procR = (compR - dryR) * makeupLin;
            }
            else
            {
                procL = compL * makeupLin;
                procR = compR * makeupLin;
            }

            // ---- Parallel mix -------------------------------------------------
            // Normal   : blend processed (wet) with the original dry signal.
            // Ambience : blend the (difference*makeup) with silence at mix=0,
            //            so mix scales the amount of "air" folded in.
            if (ambience)
            {
                L[i] = mix * procL;
                R[i] = mix * procR;
            }
            else
            {
                L[i] = mix * procL + (1.0 - mix) * dryL;
                R[i] = mix * procR + (1.0 - mix) * dryR;
            }

            curReductionDb = gainToDb (grLin); // <= 0
        }
    }

    /** Convenience overload: use the main signal as its own key. */
    void process (double* L, double* R, int numSamples) noexcept
    {
        process (L, R, nullptr, nullptr, numSamples);
    }

    //==========================================================================
    /** Current gain reduction in dB (<= 0). Reflects the smoothed reduction. */
    double gainReductionDb() const noexcept { return curReductionDb; }

private:
    //==========================================================================
    /** Static gain computer. Returns the target gain reduction in dB (<= 0)
        for a given detector level in dB.

        Above the knee the output follows output = threshold + (in-threshold)/ratio,
        so the reduction is (in - threshold) * (1 - 1/ratio). A soft knee of width
        `kneeWidthDb` blends the reduction in quadratically across
        [threshold - W/2, threshold + W/2]; a hard knee (W = 0) is a sharp kink. */
    inline double computeReductionDb (double levelDb) const noexcept
    {
        const double over = levelDb - thrDb;         // dB over threshold (signed)
        const double slope = 1.0 - invRatio;         // reduction per dB above knee

        if (kneeWidthDb <= 0.0)
        {
            // Hard knee: sharp kink at the threshold.
            if (over <= 0.0)
                return 0.0;
            return -over * slope;
        }

        const double halfKnee = 0.5 * kneeWidthDb;

        if (over <= -halfKnee)
            return 0.0;                              // fully below knee: unity

        if (over >= halfKnee)
            return -over * slope;                    // fully above knee: full ratio

        // Inside the knee: quadratic interpolation of the reduction. At the lower
        // knee the reduction and its slope are zero; at the upper knee they match
        // the linear above-threshold region, giving a smooth C1 transition.
        const double x = over + halfKnee;            // 0 .. kneeWidthDb
        const double reduction = slope * (x * x) / (2.0 * kneeWidthDb);
        return -reduction;
    }

    //==========================================================================
    static constexpr double kSoftKneeDb    = 6.0;    // soft-knee width
    static constexpr double kMinTimeSec    = 1.0e-4; // clamp for time constants
    static constexpr double kAutoFastRelSec = 0.050; // auto-release fast contour
    static constexpr double kAutoSlowRelSec = 0.400; // auto-release slow contour
    static constexpr double kCrestTimeSec  = 0.200;  // crest tracker time constant

    double sr = 48000.0;
    Params params;

    // Detector chain.
    Biquad hpf;
    bool   scHpfActive = false;
    EnvelopeFollower env;
    EnvelopeFollower fastEnv, slowEnv; // auxiliary detectors for auto-release
    double crestEnv = 0.0;             // smoothed crest measure
    double crestCoeff = 0.0;

    // Derived static-curve parameters.
    double thrDb = -18.0;
    double ratio = 4.0, invRatio = 0.25;
    double kneeWidthDb = kSoftKneeDb;
    double makeupLin = 1.0;
    double mix = 1.0;

    // Gain-smoothing coefficients.
    double gAttackCoeff = 0.0, gReleaseCoeff = 0.0;

    // Running state.
    double grLin = 1.0;          // current applied linear gain reduction (0..1)
    double curReductionDb = 0.0; // metered reduction (<= 0)
};

} // namespace teal
