/*
    Tests for Compressor.h — feed-forward compressor with soft/hard knee,
    parallel mix and ambience (difference) mode.

    Behavioural coverage:
      * static curve: 10 dB over threshold at ratio 4 => ~2.5 dB over in steady state
      * below threshold => unity (no reduction)
      * makeup gain adds output level
      * mix == 0 => dry (bit-for-bit passthrough)
      * hard knee vs soft knee differ near the threshold
      * ambience mode is silent when there is no gain reduction
      * gainReductionDb is <= 0 and tracks the reduction
      * ratio monotonicity (more ratio => more reduction)
      * stability / no NaN under noise
*/

#include "TestHarness.h"
#include "../Source/dsp/Compressor.h"

#include <cmath>
#include <vector>

using namespace teal;

//==============================================================================
// Helpers
//==============================================================================

// Run a steady sine of amplitude `amp` through the compressor for `settleBlocks`
// blocks of `n` samples; return the output PEAK amplitude of the final block.
static double steadyPeak (Compressor& c, double amp, double freq, double sr,
                          int settleBlocks = 400, int n = 256)
{
    std::vector<double> L (n), R (n);
    double phase = 0.0;
    const double dph = kTwoPi * freq / sr;
    double peak = 0.0;

    for (int b = 0; b < settleBlocks; ++b)
    {
        for (int i = 0; i < n; ++i)
        {
            const double s = amp * std::sin (phase);
            phase += dph;
            if (phase > kTwoPi) phase -= kTwoPi;
            L[i] = R[i] = s;
        }
        c.process (L.data(), R.data(), n);

        if (b == settleBlocks - 1)
            for (int i = 0; i < n; ++i)
                peak = std::max (peak, std::abs (L[i]));
    }
    return peak;
}

//==============================================================================

TEAL_TEST (compressor_static_curve_ratio4)
{
    Compressor c;
    c.prepare (48000.0, 512);

    Compressor::Params p;
    p.on = true;
    p.thresholdDb = -30.0;
    p.ratio = 4.0;
    p.hardKnee = true;       // sharp kink => clean static-curve math
    p.attackSec = 0.001;
    p.releaseSec = 0.05;
    p.makeupDb = 0.0;
    p.mix = 1.0;
    c.setParams (p);

    // Input 10 dB over threshold: threshold -30 dB => input at -20 dBFS.
    const double inDb  = -20.0;
    const double amp   = dbToGain (inDb);
    const double outPk = steadyPeak (c, amp, 1000.0, 48000.0);
    const double outDb = gainToDb (outPk);

    // Steady state: output should sit ~threshold + over/ratio = -30 + 10/4 = -27.5 dB.
    CHECK_CLOSE (outDb, -27.5, 0.6);

    // And gain reduction should be ~ (in - thr) * (1 - 1/ratio) = 10 * 0.75 = 7.5 dB.
    CHECK_CLOSE (c.gainReductionDb(), -7.5, 0.6);
    CHECK (c.gainReductionDb() <= 0.0);
}

TEAL_TEST (compressor_below_threshold_is_unity)
{
    Compressor c;
    c.prepare (48000.0, 512);

    Compressor::Params p;
    p.on = true;
    p.thresholdDb = -12.0;
    p.ratio = 8.0;
    p.hardKnee = true;
    p.attackSec = 0.001;
    p.releaseSec = 0.05;
    c.setParams (p);

    // -30 dBFS is well below the -12 dB threshold => no reduction, ~unity.
    const double amp   = dbToGain (-30.0);
    const double outPk = steadyPeak (c, amp, 1000.0, 48000.0);

    CHECK_CLOSE (outPk / amp, 1.0, 0.02);
    CHECK_CLOSE (c.gainReductionDb(), 0.0, 0.05);
}

TEAL_TEST (compressor_makeup_adds_gain)
{
    Compressor c;
    c.prepare (48000.0, 512);

    Compressor::Params p;
    p.on = true;
    p.thresholdDb = -30.0;
    p.ratio = 4.0;
    p.hardKnee = true;
    p.attackSec = 0.001;
    p.releaseSec = 0.05;
    p.makeupDb = 0.0;
    p.mix = 1.0;
    c.setParams (p);

    const double amp = dbToGain (-20.0);
    const double noMakeup = steadyPeak (c, amp, 1000.0, 48000.0);

    p.makeupDb = 6.0;
    c.setParams (p);
    c.reset();
    const double withMakeup = steadyPeak (c, amp, 1000.0, 48000.0);

    // +6 dB makeup => ~2x output amplitude.
    CHECK_CLOSE (gainToDb (withMakeup) - gainToDb (noMakeup), 6.0, 0.1);
    CHECK (withMakeup > noMakeup);
}

TEAL_TEST (compressor_mix_zero_is_dry)
{
    Compressor c;
    c.prepare (48000.0, 512);

    Compressor::Params p;
    p.on = true;
    p.thresholdDb = -40.0;   // force heavy compression on the wet path
    p.ratio = 10.0;
    p.attackSec = 0.001;
    p.releaseSec = 0.05;
    p.makeupDb = 12.0;       // and a big makeup, to make wet != dry obvious
    p.mix = 0.0;             // fully dry
    c.setParams (p);

    const int n = 256;
    std::vector<double> L (n), R (n), refL (n);
    double phase = 0.0;
    const double dph = kTwoPi * 500.0 / 48000.0;
    for (int i = 0; i < n; ++i)
    {
        const double s = 0.4 * std::sin (phase);
        phase += dph;
        L[i] = R[i] = refL[i] = s;
    }

    // Even after settling, mix==0 must return exactly the dry input.
    for (int b = 0; b < 50; ++b)
    {
        for (int i = 0; i < n; ++i) { L[i] = R[i] = refL[i]; }
        c.process (L.data(), R.data(), n);
    }
    for (int i = 0; i < n; ++i)
        CHECK_CLOSE (L[i], refL[i], 1.0e-12);
}

TEAL_TEST (compressor_hard_vs_soft_knee_differ)
{
    // Right AT the threshold, a hard knee has its kink exactly here (still unity)
    // while a soft knee is already halfway into its 6 dB knee and applying real
    // reduction. This is the cleanest point to distinguish the two knee shapes.
    const double thrDb = -20.0;
    const double inDb  = thrDb;               // exactly at threshold
    const double amp   = dbToGain (inDb);

    Compressor::Params base;
    base.on = true;
    base.thresholdDb = thrDb;
    base.ratio = 4.0;
    base.attackSec = 0.001;
    base.releaseSec = 0.05;
    base.mix = 1.0;

    Compressor hard, soft;
    hard.prepare (48000.0, 512);
    soft.prepare (48000.0, 512);

    Compressor::Params ph = base; ph.hardKnee = true;
    Compressor::Params ps = base; ps.hardKnee = false;
    hard.setParams (ph);
    soft.setParams (ps);

    const double hardPk = steadyPeak (hard, amp, 1000.0, 48000.0);
    const double softPk = steadyPeak (soft, amp, 1000.0, 48000.0);

    // Hard knee: kink is exactly at threshold => no reduction yet, ~unity.
    CHECK_CLOSE (hardPk / amp, 1.0, 0.02);
    CHECK_CLOSE (hard.gainReductionDb(), 0.0, 0.05);

    // Soft knee: meaningfully into the knee already (~0.4 dB reduction here).
    CHECK (soft.gainReductionDb() < -0.2);
    CHECK (softPk < hardPk * 0.99);
}

TEAL_TEST (compressor_ambience_silent_without_gr)
{
    Compressor c;
    c.prepare (48000.0, 512);

    Compressor::Params p;
    p.on = true;
    p.thresholdDb = -6.0;    // high threshold
    p.ratio = 4.0;
    p.hardKnee = true;
    p.attackSec = 0.001;
    p.releaseSec = 0.05;
    p.makeupDb = 12.0;       // makeup applied AFTER the difference
    p.mix = 1.0;
    p.ambience = true;
    c.setParams (p);

    // -40 dBFS: far below threshold => no reduction => difference is zero =>
    // ambience output is silent regardless of makeup.
    const double amp = dbToGain (-40.0);
    const double outPk = steadyPeak (c, amp, 1000.0, 48000.0);
    CHECK (outPk < 1.0e-6);
}

TEAL_TEST (compressor_ambience_nonsilent_with_gr)
{
    Compressor c;
    c.prepare (48000.0, 512);

    Compressor::Params p;
    p.on = true;
    p.thresholdDb = -40.0;   // very low threshold => strong compression
    p.ratio = 8.0;
    p.hardKnee = true;
    p.attackSec = 0.001;
    p.releaseSec = 0.05;
    p.makeupDb = 0.0;
    p.mix = 1.0;
    p.ambience = true;
    c.setParams (p);

    // Loud input well above threshold => meaningful reduction => difference audible.
    const double amp = dbToGain (-6.0);
    const double outPk = steadyPeak (c, amp, 1000.0, 48000.0);
    CHECK (outPk > 1.0e-3);
    CHECK (c.gainReductionDb() < -1.0);
}

TEAL_TEST (compressor_ratio_monotonic_reduction)
{
    const double thrDb = -30.0;
    const double amp   = dbToGain (-15.0);   // 15 dB over threshold

    auto reductionForRatio = [&] (double ratio)
    {
        Compressor c;
        c.prepare (48000.0, 512);
        Compressor::Params p;
        p.on = true;
        p.thresholdDb = thrDb;
        p.ratio = ratio;
        p.hardKnee = true;
        p.attackSec = 0.001;
        p.releaseSec = 0.05;
        c.setParams (p);
        steadyPeak (c, amp, 1000.0, 48000.0);
        return c.gainReductionDb();
    };

    const double gr2  = reductionForRatio (2.0);
    const double gr4  = reductionForRatio (4.0);
    const double gr10 = reductionForRatio (10.0);

    // Higher ratio => deeper (more negative) reduction.
    CHECK (gr4 < gr2);
    CHECK (gr10 < gr4);

    // Cross-check magnitudes: 15 dB over at ratio 2 => 7.5 dB reduction.
    CHECK_CLOSE (gr2, -7.5, 0.6);
    CHECK_CLOSE (gr4, -11.25, 0.7);
}

TEAL_TEST (compressor_stable_under_noise)
{
    Compressor c;
    c.prepare (48000.0, 512);

    Compressor::Params p;
    p.on = true;
    p.thresholdDb = -24.0;
    p.ratio = 6.0;
    p.hardKnee = false;
    p.attackSec = 0.005;
    p.releaseSec = 0.1;
    p.autoRelease = true;    // exercise the program-dependent release path
    p.makeupDb = 3.0;
    p.mix = 0.7;
    p.scHpfHz = 80.0;        // exercise the sidechain HPF
    c.setParams (p);

    Xorshift rng (1234u);
    const int n = 256;
    std::vector<double> L (n), R (n);
    for (int b = 0; b < 500; ++b)
    {
        for (int i = 0; i < n; ++i)
        {
            L[i] = rng.nextBipolar();
            R[i] = rng.nextBipolar();
        }
        c.process (L.data(), R.data(), n);
        for (int i = 0; i < n; ++i)
        {
            CHECK (std::isfinite (L[i]));
            CHECK (std::isfinite (R[i]));
            CHECK (std::abs (L[i]) < 100.0);
            CHECK (std::abs (R[i]) < 100.0);
        }
    }
    CHECK (std::isfinite (c.gainReductionDb()));
    CHECK (c.gainReductionDb() <= 0.0);
}

TEAL_TEST (compressor_off_is_passthrough)
{
    Compressor c;
    c.prepare (48000.0, 512);

    Compressor::Params p;
    p.on = false;            // disabled
    p.thresholdDb = -40.0;
    p.ratio = 10.0;
    p.makeupDb = 12.0;
    p.mix = 1.0;
    c.setParams (p);

    const int n = 128;
    std::vector<double> L (n), R (n), ref (n);
    double phase = 0.0;
    const double dph = kTwoPi * 440.0 / 48000.0;
    for (int i = 0; i < n; ++i)
    {
        const double s = 0.3 * std::sin (phase);
        phase += dph;
        L[i] = R[i] = ref[i] = s;
    }
    c.process (L.data(), R.data(), n);
    for (int i = 0; i < n; ++i)
    {
        CHECK_CLOSE (L[i], ref[i], 1.0e-15);
        CHECK_CLOSE (R[i], ref[i], 1.0e-15);
    }
    CHECK_CLOSE (c.gainReductionDb(), 0.0, 1.0e-12);
}

TEAL_TEST (compressor_external_key_drives_detection)
{
    // With a loud external key but a quiet main signal, compression should engage
    // (reduction) even though the main audio itself is below threshold.
    Compressor c;
    c.prepare (48000.0, 512);

    Compressor::Params p;
    p.on = true;
    p.thresholdDb = -20.0;
    p.ratio = 6.0;
    p.hardKnee = true;
    p.attackSec = 0.001;
    p.releaseSec = 0.05;
    p.mix = 1.0;
    c.setParams (p);

    const int n = 256;
    std::vector<double> L (n), R (n), kL (n), kR (n);
    double phase = 0.0;
    const double dphMain = kTwoPi * 1000.0 / 48000.0;
    const double dphKey  = kTwoPi * 300.0 / 48000.0;
    double kphase = 0.0;

    for (int b = 0; b < 400; ++b)
    {
        for (int i = 0; i < n; ++i)
        {
            L[i] = R[i] = 0.02 * std::sin (phase);      // ~-34 dBFS, below thr
            kL[i] = kR[i] = 0.5 * std::sin (kphase);    // ~-6 dBFS key, above thr
            phase  += dphMain;  if (phase  > kTwoPi) phase  -= kTwoPi;
            kphase += dphKey;   if (kphase > kTwoPi) kphase -= kTwoPi;
        }
        c.process (L.data(), R.data(), kL.data(), kR.data(), n);
    }

    // The external key is well above threshold => noticeable reduction.
    CHECK (c.gainReductionDb() < -1.0);
}

int main() { return ::tealtest::runAll(); }
