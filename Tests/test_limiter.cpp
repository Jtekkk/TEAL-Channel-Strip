/*
    Tests for Limiter.h — brickwall peak limiter with clip mode and parallel mix.

    Behavioural coverage:
      * a signal +6 dB over threshold is limited so the output peak ~= threshold
      * a signal below threshold passes unchanged (transparency)
      * clip mode holds the output at or below the ceiling
      * makeup adds gain after limiting
      * mix == 0 is fully dry
      * deeper over-threshold drive => deeper gain reduction (monotonic)
      * bypass (on == false) is bit-transparent
      * latency: 0 in limit mode, oversampler latency in clip mode
      * no NaN / Inf under noise, output stays bounded near threshold+makeup
*/

#include "TestHarness.h"
#include "../Source/dsp/Limiter.h"

#include <cmath>
#include <vector>

using namespace teal;

//==============================================================================
// Helpers
//==============================================================================

// Push a steady sine of amplitude `amp` through the limiter for `blocks` blocks
// of `n` samples, returning the peak absolute output of the final block (after
// the detector/gain has settled).
static double steadyPeak (Limiter& lim, double amp, double freq, double sr,
                          int settleBlocks = 120, int n = 256)
{
    std::vector<double> L (n), R (n);
    double phase = 0.0;
    const double dph = kTwoPi * freq / sr;
    double peak = 0.0;

    for (int b = 0; b < settleBlocks; ++b)
    {
        peak = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double s = amp * std::sin (phase);
            phase += dph;
            if (phase > kTwoPi) phase -= kTwoPi;
            L[i] = R[i] = s;
        }
        lim.process (L.data(), R.data(), n);
        for (int i = 0; i < n; ++i)
            peak = std::max (peak, std::abs (L[i]));
    }
    return peak;
}

// Peak-normalised RMS gain of the final block (output RMS / input RMS).
static double steadyRmsGain (Limiter& lim, double amp, double freq, double sr,
                             int settleBlocks = 120, int n = 256)
{
    std::vector<double> L (n), R (n);
    double phase = 0.0;
    const double dph = kTwoPi * freq / sr;
    double inSq = 0.0, outSq = 0.0;

    for (int b = 0; b < settleBlocks; ++b)
    {
        inSq = outSq = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double s = amp * std::sin (phase);
            phase += dph;
            if (phase > kTwoPi) phase -= kTwoPi;
            L[i] = R[i] = s;
            inSq += s * s;
        }
        lim.process (L.data(), R.data(), n);
        for (int i = 0; i < n; ++i)
            outSq += L[i] * L[i];
    }
    const double inRms = std::sqrt (inSq / n), outRms = std::sqrt (outSq / n);
    return inRms > 1.0e-12 ? outRms / inRms : 0.0;
}

//==============================================================================

TEAL_TEST (limits_signal_over_threshold_to_ceiling)
{
    // A tone driven +6 dB above the threshold must be limited back to ~threshold.
    Limiter lim;
    lim.prepare (48000.0, 512);

    Limiter::Params p;
    p.on = true;
    p.thresholdDb = -6.0;
    p.releaseSec = 0.05;
    p.fastAttack = true;
    lim.setParams (p);

    // Threshold -6 dB (lin ~0.501); drive the input +6 dB over it (0 dBFS, amp 1.0).
    const double thr = dbToGain (-6.0);
    const double peak = steadyPeak (lim, 1.0, 1000.0, 48000.0);
    const double peakDb = gainToDb (peak);

    CHECK_MSG (peakDb <= -6.0 + 0.5, "output peak should sit at or just under threshold");
    CHECK_MSG (peakDb >= -6.0 - 0.6, "output peak should reach up to threshold");
    CHECK_CLOSE (peak, thr, 0.05);
    CHECK_MSG (lim.gainReductionDb() < -3.0, "meter should report the ~6 dB of reduction");
}

TEAL_TEST (below_threshold_passes_unchanged)
{
    // A tone well below the threshold must pass at unity (no reduction, no makeup).
    Limiter lim;
    lim.prepare (48000.0, 512);

    Limiter::Params p;
    p.on = true;
    p.thresholdDb = -6.0;
    p.releaseSec = 0.05;
    lim.setParams (p);

    // -20 dBFS is 14 dB below threshold -> untouched.
    const double amp = dbToGain (-20.0);
    const double rmsGain = steadyRmsGain (lim, amp, 1000.0, 48000.0);

    CHECK_MSG (rmsGain > 0.999, "sub-threshold signal must pass at unity");
    CHECK_MSG (rmsGain < 1.001, "sub-threshold signal must not be boosted");
    CHECK_CLOSE (lim.gainReductionDb(), 0.0, 0.05);
}

TEAL_TEST (clip_mode_holds_output_at_or_below_ceiling)
{
    // Clip mode: even hammered far above the ceiling, no base-rate sample may
    // exceed the threshold ceiling.
    Limiter lim;
    lim.prepare (48000.0, 512);

    Limiter::Params p;
    p.on = true;
    p.thresholdDb = -3.0;   // ceiling ~0.708
    p.clip = true;
    p.fastAttack = true;    // hardest knee
    lim.setParams (p);

    const double ceil = dbToGain (-3.0);
    // Drive at +9 dB over the ceiling.
    const double peak = steadyPeak (lim, dbToGain (6.0), 700.0, 48000.0);

    CHECK_MSG (peak <= ceil + 1.0e-9, "clip output must never exceed the ceiling");
    CHECK_MSG (peak > 0.5 * ceil, "clip output should reach up toward the ceiling");
}

TEAL_TEST (clip_mode_ignores_release_but_still_bounds)
{
    // Clip should be release-independent: two very different release times give
    // the same bounded output (the clip path never consults releaseSec).
    auto clipPeak = [] (double releaseSec)
    {
        Limiter lim; lim.prepare (48000.0, 512);
        Limiter::Params p;
        p.on = true; p.thresholdDb = -6.0; p.clip = true; p.releaseSec = releaseSec;
        lim.setParams (p);
        return steadyPeak (lim, dbToGain (3.0), 500.0, 48000.0);
    };

    const double fast = clipPeak (0.001);
    const double slow = clipPeak (0.5);
    const double ceil = dbToGain (-6.0);

    CHECK_CLOSE (fast, slow, 1.0e-6);
    CHECK_MSG (fast <= ceil + 1.0e-9, "clip must bound regardless of release");
}

TEAL_TEST (makeup_adds_gain_after_limiting)
{
    // With the input at threshold (no reduction) makeup should scale the output
    // by exactly the makeup gain.
    auto peakWithMakeup = [] (double makeupDb)
    {
        Limiter lim; lim.prepare (48000.0, 512);
        Limiter::Params p;
        p.on = true; p.thresholdDb = 0.0; p.makeupDb = makeupDb; p.releaseSec = 0.05;
        lim.setParams (p);
        // -6 dBFS input, threshold 0 dB -> no limiting, pure makeup scaling.
        return steadyPeak (lim, dbToGain (-6.0), 1000.0, 48000.0);
    };

    const double p0 = peakWithMakeup (0.0);
    const double p6 = peakWithMakeup (6.0);

    CHECK_MSG (p6 > p0, "makeup must add gain");
    // +6 dB makeup ~= 2x linear.
    CHECK_CLOSE (p6 / p0, dbToGain (6.0), 0.02);
}

TEAL_TEST (mix_zero_is_fully_dry)
{
    // mix == 0 must return the dry signal untouched even with heavy limiting and
    // makeup dialled in (they apply only to the wet path, which is muted).
    Limiter lim;
    lim.prepare (48000.0, 512);

    Limiter::Params p;
    p.on = true;
    p.thresholdDb = -24.0;  // would limit hard
    p.makeupDb = 0.0;       // makeup still applies as an output trim; keep at 0 for dry check
    p.mix = 0.0;
    p.releaseSec = 0.05;
    lim.setParams (p);

    const double amp = dbToGain (-3.0); // well over the -24 dB threshold
    const double rmsGain = steadyRmsGain (lim, amp, 1000.0, 48000.0);

    CHECK_MSG (rmsGain > 0.999, "mix=0 must be fully dry");
    CHECK_MSG (rmsGain < 1.001, "mix=0 must not alter level");
}

TEAL_TEST (mix_blends_dry_and_wet)
{
    // A partial mix should sit between fully dry and fully wet peaks.
    auto peakForMix = [] (double mix)
    {
        Limiter lim; lim.prepare (48000.0, 512);
        Limiter::Params p;
        p.on = true; p.thresholdDb = -12.0; p.mix = mix; p.releaseSec = 0.05;
        p.fastAttack = true;
        lim.setParams (p);
        return steadyPeak (lim, dbToGain (0.0), 1000.0, 48000.0); // +12 dB over thr
    };

    const double dry = peakForMix (0.0);   // ~0 dBFS = 1.0
    const double wet = peakForMix (1.0);   // ~ -12 dB ceiling
    const double half = peakForMix (0.5);

    CHECK_MSG (wet < dry, "full wet must be quieter than dry (it is limited)");
    CHECK_MSG (half < dry && half > wet, "half mix must lie between dry and wet");
}

TEAL_TEST (reduction_deepens_with_drive)
{
    // Driving further over the threshold must produce deeper gain reduction.
    auto reductionForDrive = [] (double inDb)
    {
        Limiter lim; lim.prepare (48000.0, 512);
        Limiter::Params p;
        p.on = true; p.thresholdDb = -12.0; p.releaseSec = 0.03; p.fastAttack = true;
        lim.setParams (p);
        steadyPeak (lim, dbToGain (inDb), 1000.0, 48000.0);
        return lim.gainReductionDb();
    };

    const double gr3  = reductionForDrive (-9.0);  // 3 dB over
    const double gr6  = reductionForDrive (-6.0);  // 6 dB over
    const double gr12 = reductionForDrive (0.0);   // 12 dB over

    CHECK_MSG (gr6 < gr3, "6 dB over must reduce more than 3 dB over");
    CHECK_MSG (gr12 < gr6, "12 dB over must reduce the most");
    // Sanity: reduction magnitude roughly tracks how far over threshold we drove.
    CHECK_CLOSE (gr3, -3.0, 1.0);
    CHECK_CLOSE (gr6, -6.0, 1.0);
}

TEAL_TEST (bypass_is_transparent)
{
    // on == false must be a bit-exact passthrough.
    Limiter lim;
    lim.prepare (48000.0, 512);

    Limiter::Params p;
    p.on = false;
    p.thresholdDb = -24.0;
    p.makeupDb = 12.0;
    p.clip = true;
    lim.setParams (p);

    Xorshift rng (777);
    const int n = 256;
    std::vector<double> L (n), R (n), refL (n), refR (n);
    for (int i = 0; i < n; ++i)
    {
        const double s = rng.nextBipolar();
        L[i] = refL[i] = s;
        R[i] = refR[i] = rng.nextBipolar() * 0.5 + s * 0.25;
    }

    lim.process (L.data(), R.data(), n);

    bool exact = true;
    for (int i = 0; i < n; ++i)
        if (L[i] != refL[i] || R[i] != refR[i]) exact = false;

    CHECK_MSG (exact, "bypass must be bit-transparent");
    CHECK_CLOSE (lim.gainReductionDb(), 0.0, 1.0e-12);
}

TEAL_TEST (latency_zero_in_limit_nonzero_in_clip)
{
    Limiter lim;
    lim.prepare (48000.0, 512);

    Limiter::Params p;
    p.on = true; p.thresholdDb = -6.0; p.clip = false;
    lim.setParams (p);
    CHECK_MSG (lim.latencySamples() == 0.0, "limit mode is zero-latency");

    p.clip = true;
    lim.setParams (p);
    CHECK_MSG (lim.latencySamples() > 0.0, "clip mode reports oversampler latency");
}

TEAL_TEST (no_nan_and_bounded_under_noise)
{
    // Bursty noise across both modes must stay finite and never exceed
    // threshold+makeup by more than a small margin.
    auto runNoise = [] (bool clip)
    {
        Limiter lim; lim.prepare (44100.0, 512);
        Limiter::Params p;
        p.on = true; p.thresholdDb = -6.0; p.makeupDb = 3.0;
        p.releaseSec = 0.02; p.fastAttack = true; p.clip = clip; p.mix = 1.0;
        lim.setParams (p);

        const double ceil   = dbToGain (-6.0);
        const double makeup = dbToGain (3.0);
        const double bound  = ceil * makeup;

        Xorshift rng (24680);
        const int n = 128;
        std::vector<double> L (n), R (n);
        bool finite = true;
        double peak = 0.0;
        for (int b = 0; b < 1500; ++b)
        {
            for (int i = 0; i < n; ++i)
            {
                const double amp = (b % 4 == 0) ? 2.0 : 0.3; // occasional huge bursts
                L[i] = amp * rng.nextBipolar();
                R[i] = amp * rng.nextBipolar();
            }
            lim.process (L.data(), R.data(), n);
            for (int i = 0; i < n; ++i)
            {
                if (! std::isfinite (L[i]) || ! std::isfinite (R[i])) finite = false;
                peak = std::max (peak, std::max (std::abs (L[i]), std::abs (R[i])));
            }
            if (! std::isfinite (lim.gainReductionDb())) finite = false;
        }

        CHECK_MSG (finite, "no NaN/Inf under bursty noise");
        // Both paths are true brickwalls: the limiter safety-clips its wet output
        // to the ceiling and the clip path is bounded by construction, so neither
        // may exceed ceiling*makeup beyond floating-point slop.
        CHECK_MSG (peak <= bound + 1.0e-9,
                   clip ? "clip output must stay within ceiling*makeup"
                        : "limiter output must stay within ceiling*makeup");
    };

    runNoise (false);
    runNoise (true);
}

TEAL_TEST (release_recovers_gain)
{
    // After a loud burst opens gain reduction, a quiet passage must let the gain
    // recover back toward unity (release working).
    Limiter lim;
    lim.prepare (48000.0, 512);

    Limiter::Params p;
    p.on = true; p.thresholdDb = -6.0; p.releaseSec = 0.02; p.fastAttack = true;
    lim.setParams (p);

    // Loud tone -> deep reduction.
    steadyPeak (lim, 1.0, 1000.0, 48000.0, 60);
    const double loudDb = lim.gainReductionDb();
    CHECK_MSG (loudDb < -3.0, "loud passage should engage limiting");

    // Quiet tone well below threshold -> gain recovers to ~unity.
    const double quiet = dbToGain (-24.0);
    const double rmsGain = steadyRmsGain (lim, quiet, 1000.0, 48000.0, 120);
    CHECK_MSG (rmsGain > 0.99, "gain must recover on a quiet passage");
    CHECK_CLOSE (lim.gainReductionDb(), 0.0, 0.1);
}

int main() { return ::tealtest::runAll(); }
