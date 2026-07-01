/*
    ==============================================================================
    TEAL Channel Strip — Limiter.h

    Brickwall-style peak limiter with an optional hard-clip mode and a
    parallel-mix (dry/wet) blend.

    Two operating flavours share the same threshold ceiling:

      * LIMIT (default): a zero-latency feed-forward peak limiter. A near-instant
        attack detector tracks the signal peak; when it exceeds the threshold the
        applied gain is driven to thresholdLin / peak so the output rides right on
        the ceiling. Attack is essentially instantaneous (~0.02 ms in fastAttack
        mode so single-sample transients trigger gain reduction, ~0.5 ms otherwise
        for a slightly rounder, less pumping response). The gain RECOVERS over
        releaseSec.

      * CLIP: the (already threshold-scaled) signal is pushed through the
        oversampler and hard-clipped at the ceiling. This is instantaneous and
        ignores releaseSec entirely — every sample is guaranteed <= ceiling at the
        base rate. fastAttack sharpens the knee (a harder, more aggressive clip).

    makeup gain is applied AFTER limiting/clipping. mix blends the processed
    signal against the un-processed dry signal (mix==0 => fully dry, mix==1 =>
    fully processed) for parallel-limiting effects.

    The limiter here is deliberately ZERO-LATENCY (no lookahead), so
    latencySamples() reports 0 in LIMIT mode. In CLIP mode the oversampler adds
    its own reported latency, which latencySamples() forwards to the host.

    All internal processing is 64-bit; recursive detector state is denormal-
    flushed via teal::flush(). No heap allocation occurs after prepare().
    ==============================================================================
*/

#pragma once

#include "Core.h"
#include "Oversampler.h"

namespace teal
{

class Limiter
{
public:
    //==========================================================================
    struct Params
    {
        bool   on = false;             // master enable

        double thresholdDb = -1.0;     // ceiling the output is held under (dBFS)
        double releaseSec  = 0.10;     // gain-recovery time (LIMIT mode only)
        bool   fastAttack  = false;    // very short attack -> catch fast transients
        double makeupDb    = 0.0;      // gain applied AFTER limiting/clipping

        bool   clip = false;           // hard-clip mode (bypasses release)
        double mix  = 1.0;             // dry/wet blend: 0 = dry, 1 = processed
    };

    //==========================================================================
    void prepare (double sampleRate, int /*maxBlockSize*/) noexcept
    {
        sr = sampleRate > 0.0 ? sampleRate : 48000.0;

        // The clip path runs the non-linearity at 4x to keep its aliasing low;
        // the generated harmonics of a hard clipper are otherwise unbounded.
        osL.setFactor (kClipOversample);
        osR.setFactor (kClipOversample);

        reset();
        setParams (params); // establish coefficients from defaults
    }

    void reset() noexcept
    {
        // Detector starts below any threshold and gain fully open (unity) so the
        // very first block does not click or pump.
        peakEnv = 0.0;
        gainLin = 1.0;
        curReductionDb = 0.0;

        osL.reset();
        osR.reset();
    }

    //==========================================================================
    /** Per-block parameter update; cheap coefficient recomputation only. */
    void setParams (const Params& p) noexcept
    {
        params = p;

        thresholdLin = dbToGain (p.thresholdDb);
        makeupLin    = dbToGain (p.makeupDb);
        mix          = clampT (p.mix, 0.0, 1.0);

        // Detector attack: fast enough to catch transients, faster still in
        // fastAttack mode where a single-sample spike must trigger reduction.
        const double attackSec = p.fastAttack ? kFastAttackSec : kNormalAttackSec;
        attackCoeff  = onePoleCoeff (attackSec, sr);
        releaseCoeff = onePoleCoeff (std::max (1.0e-4, p.releaseSec), sr);
    }

    //==========================================================================
    /** In-place stereo process. */
    void process (double* L, double* R, int numSamples) noexcept
    {
        // Bypass: pass the signal through untouched, meter reads open.
        if (! params.on)
        {
            curReductionDb = 0.0;
            return;
        }

        double maxReductionDb = 0.0; // most negative (deepest) reduction this block

        if (params.clip)
            maxReductionDb = processClip (L, R, numSamples);
        else
            maxReductionDb = processLimit (L, R, numSamples);

        curReductionDb = maxReductionDb;
    }

    //==========================================================================
    /** Current gain reduction in dB (<= 0). Peak reduction seen in the block. */
    double gainReductionDb() const noexcept { return curReductionDb; }

    /** Reported processing latency (samples). Zero-latency limiter; the clip
        path adds the oversampler's latency when engaged. */
    double latencySamples() const noexcept
    {
        return params.clip ? osL.latencySamples() : 0.0;
    }

private:
    //==========================================================================
    /** Feed-forward brickwall limiter. Returns the deepest reduction (dB) seen. */
    double processLimit (double* L, double* R, int numSamples) noexcept
    {
        double deepestDb = 0.0;

        for (int i = 0; i < numSamples; ++i)
        {
            const double l = L[i];
            const double r = R[i];

            // Stereo-linked peak detector: the louder channel governs the gain so
            // the image stays stable (both channels share one gain trajectory).
            const double inPeak = std::max (std::abs (l), std::abs (r));

            // Near-instant attack, exponential release. Rising level snaps up on
            // the attack coefficient; a falling level recovers on release.
            const double coeff = (inPeak > peakEnv) ? attackCoeff : releaseCoeff;
            peakEnv = flush (inPeak + coeff * (peakEnv - inPeak));

            // Target gain that would hold the detected peak exactly on the ceiling.
            // min(1, thr/peak): never boost, only pull down over-threshold peaks.
            double target = 1.0;
            if (peakEnv > thresholdLin)
                target = thresholdLin / peakEnv;

            // The applied gain follows the target with the same attack/release
            // envelope already baked into peakEnv, so a simple assignment keeps the
            // response tight and click-free.
            gainLin = clampT (target, 0.0, 1.0);

            // Feed-forward gain does the smooth, musical work; because there is
            // no lookahead the very first sample of a sudden transient can slip
            // through before the detector reacts. A per-sample safety clip at the
            // ceiling turns this into a true brickwall (standard practice for a
            // zero-latency limiter) so the wet path can never exceed threshold.
            const double procL = clampT (l * gainLin, -thresholdLin, thresholdLin);
            const double procR = clampT (r * gainLin, -thresholdLin, thresholdLin);

            // Parallel mix, then makeup.
            L[i] = lerp (l, procL, mix) * makeupLin;
            R[i] = lerp (r, procR, mix) * makeupLin;

            const double grDb = gainToDb (gainLin); // <= 0
            if (grDb < deepestDb)
                deepestDb = grDb;
        }

        return deepestDb;
    }

    //==========================================================================
    /** Hard-clip mode. Instantaneous, release-independent; every base-rate
        output sample is bounded to the ceiling. Returns deepest reduction (dB). */
    double processClip (double* L, double* R, int numSamples) noexcept
    {
        const double ceil = thresholdLin;

        // fastAttack sharpens the knee: a higher pre-gain drives the soft knee
        // toward the hard corner so the clip bites earlier/harder. Without it the
        // approach to the ceiling is a touch softer (a gentler saturation knee).
        const double knee = params.fastAttack ? kHardKneeDrive : kSoftKneeDrive;

        double deepestDb = 0.0;

        for (int i = 0; i < numSamples; ++i)
        {
            const double l = L[i];
            const double r = R[i];

            // Clip each channel through its own oversampler so the harmonics the
            // hard corner generates are band-limited before folding back.
            const double procL = osL.processSample (l, [ceil, knee] (double s) noexcept
            {
                return clipShape (s, ceil, knee);
            });
            const double procR = osR.processSample (r, [ceil, knee] (double s) noexcept
            {
                return clipShape (s, ceil, knee);
            });

            // Guard the base-rate output against any tiny FIR overshoot so the
            // hard ceiling promise holds sample-exactly.
            const double clampedL = clampT (procL, -ceil, ceil);
            const double clampedR = clampT (procR, -ceil, ceil);

            // Parallel mix, then makeup.
            L[i] = lerp (l, clampedL, mix) * makeupLin;
            R[i] = lerp (r, clampedR, mix) * makeupLin;

            // Report the instantaneous reduction implied by the clip on the
            // louder channel (how far the corner pulled the peak down).
            const double inPeak  = std::max (std::abs (l), std::abs (r));
            const double outPeak = std::max (std::abs (clampedL), std::abs (clampedR));
            if (inPeak > 1.0e-9)
            {
                const double grDb = gainToDb (std::min (1.0, outPeak / inPeak));
                if (grDb < deepestDb)
                    deepestDb = grDb;
            }
        }

        return deepestDb;
    }

    //==========================================================================
    /** Soft/hard clip corner used by the clip path. `knee` controls the drive
        into a tanh knee that transitions into a true hard clip at the ceiling. */
    static inline double clipShape (double s, double ceil, double knee) noexcept
    {
        if (ceil <= 0.0)
            return 0.0;

        // Normalise to the ceiling so the shaper works in +/-1 units.
        const double x = s / ceil;

        // tanh knee provides a smooth approach; scaled back so |y| < 1 always,
        // then re-scaled to the ceiling. A larger knee => sharper corner.
        const double y = std::tanh (x * knee) / std::tanh (knee);

        // Blend the soft knee toward a true hard clip near the corner so the
        // output genuinely reaches (and never exceeds) the ceiling.
        const double hard = clampT (x, -1.0, 1.0);
        const double t    = clampT (std::abs (x), 0.0, 1.0); // more hard as we near +/-1
        const double shaped = lerp (y, hard, t);

        return clampT (shaped, -1.0, 1.0) * ceil;
    }

    //==========================================================================
    // Detector time constants.
    static constexpr double kFastAttackSec   = 0.00002; // ~0.02 ms
    static constexpr double kNormalAttackSec = 0.0005;  // ~0.5 ms

    // Clip knee drives (larger => sharper corner).
    static constexpr double kSoftKneeDrive = 3.0;
    static constexpr double kHardKneeDrive = 12.0;

    // Oversampling factor for the clip non-linearity.
    static constexpr int kClipOversample = 4;

    //==========================================================================
    double sr = 48000.0;
    Params params;

    // Derived, denormalised control values.
    double thresholdLin = dbToGain (-1.0);
    double makeupLin    = 1.0;
    double mix          = 1.0;
    double attackCoeff  = 0.0;
    double releaseCoeff = 0.0;

    // Running state.
    double peakEnv        = 0.0;   // detector peak envelope (linear)
    double gainLin        = 1.0;   // current applied limiter gain
    double curReductionDb = 0.0;   // metered reduction (<= 0)

    // Oversamplers for the clip path (one per channel).
    Oversampler osL, osR;
};

} // namespace teal
