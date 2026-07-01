/*
    Tests for GateExpander.h — downward gate / expander with sidechain filtering.

    Behavioural coverage:
      * loud (above threshold) signal passes at ~unity
      * quiet (below threshold) signal is gated toward -rangeDb
      * expander attenuation deepens with ratio
      * rangeDb == 0 disables the section (passthrough)
      * off == false disables the section (passthrough)
      * invert passes the complement of the normal gate action
      * keyListen outputs the filtered sidechain key
      * gainReductionDb reflects the current state
      * no NaN / Inf under noise
*/

#include "TestHarness.h"
#include "../Source/dsp/GateExpander.h"

#include <cmath>
#include <vector>

using namespace teal;

//==============================================================================
// Helpers
//==============================================================================

// Run a steady sine of a given amplitude through the gate for `blocks` blocks of
// `n` samples and return the RMS gain (output RMS / input RMS) of the final block.
static double steadyGainRms (GateExpander& g, double amp, double freq, double sr,
                             int settleBlocks = 200, int n = 256)
{
    std::vector<double> L (n), R (n);
    double inSumSq = 0.0, outSumSq = 0.0;
    static double phase = 0.0;
    phase = 0.0;
    const double dph = kTwoPi * freq / sr;

    for (int b = 0; b < settleBlocks; ++b)
    {
        inSumSq = outSumSq = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double s = amp * std::sin (phase);
            phase += dph;
            if (phase > kTwoPi) phase -= kTwoPi;
            L[i] = R[i] = s;
            inSumSq += s * s;
        }
        g.process (L.data(), R.data(), n);
        for (int i = 0; i < n; ++i)
            outSumSq += L[i] * L[i];
    }

    const double inRms  = std::sqrt (inSumSq / n);
    const double outRms = std::sqrt (outSumSq / n);
    return inRms > 1.0e-12 ? outRms / inRms : 0.0;
}

//==============================================================================

TEAL_TEST (gate_passes_loud_signal_near_unity)
{
    GateExpander g;
    g.prepare (48000.0, 512);

    GateExpander::Params p;
    p.on = true;
    p.expander = false;               // hard gate
    p.thresholdDb = -30.0;
    p.rangeDb = 50.0;
    p.ratioOrHold = 0.0;              // no hold
    p.releaseSec = 0.05;
    p.attack = GateExpander::Attack::Fast;
    g.setParams (p);

    // -6 dBFS sine sits well above the -30 dB threshold -> gate open, ~unity.
    const double gain = steadyGainRms (g, 0.5, 1000.0, 48000.0);
    CHECK_MSG (gain > 0.98, "loud signal should pass at ~unity");
    CHECK_MSG (gain <= 1.001, "gate must not add gain");
    CHECK_CLOSE (g.gainReductionDb(), 0.0, 0.5);
}

TEAL_TEST (gate_attenuates_quiet_signal_by_range)
{
    GateExpander g;
    g.prepare (48000.0, 512);

    GateExpander::Params p;
    p.on = true;
    p.expander = false;               // hard gate
    p.thresholdDb = -20.0;
    p.rangeDb = 40.0;
    p.ratioOrHold = 0.0;              // no hold -> closes promptly
    p.releaseSec = 0.02;
    p.attack = GateExpander::Attack::Fast;
    g.setParams (p);

    // -46 dBFS sine (amp ~0.005) is well below the -20 dB threshold -> gate shut.
    const double amp = dbToGain (-46.0);
    const double gain = steadyGainRms (g, amp, 1000.0, 48000.0);
    const double reductionDb = gainToDb (gain);

    CHECK_MSG (reductionDb < -35.0, "quiet signal should be attenuated toward -rangeDb");
    CHECK_MSG (reductionDb >= -40.5, "attenuation should not exceed the range floor");
    CHECK_MSG (g.gainReductionDb() < -35.0, "meter should report deep reduction");
}

TEAL_TEST (expander_attenuation_scales_with_ratio)
{
    // Same sub-threshold level, two different ratios: a higher ratio must
    // produce a deeper (more negative dB) attenuation.
    auto reductionForRatio = [] (double ratio)
    {
        GateExpander g;
        g.prepare (48000.0, 512);
        GateExpander::Params p;
        p.on = true;
        p.expander = true;
        p.thresholdDb = -20.0;
        p.rangeDb = 60.0;             // large so the ratio, not the clamp, decides
        p.ratioOrHold = ratio;
        p.releaseSec = 0.02;
        p.attack = GateExpander::Attack::Fast;
        g.setParams (p);

        // 10 dB below threshold (-30 dBFS).
        const double amp = dbToGain (-30.0);
        const double gain = steadyGainRms (g, amp, 1000.0, 48000.0);
        return gainToDb (gain);
    };

    const double r2 = reductionForRatio (2.0);
    const double r4 = reductionForRatio (4.0);
    const double r8 = reductionForRatio (8.0);

    // 10 dB below, slope = 1-1/ratio:  ratio2 -> ~5 dB, ratio4 -> ~7.5 dB, ratio8 -> ~8.75 dB.
    CHECK_MSG (r4 < r2, "higher ratio must attenuate more");
    CHECK_MSG (r8 < r4, "highest ratio must attenuate most");
    CHECK_CLOSE (r2, -5.0, 1.5);
    CHECK_CLOSE (r4, -7.5, 1.5);
}

TEAL_TEST (expander_ratio_one_is_transparent)
{
    GateExpander g;
    g.prepare (48000.0, 512);
    GateExpander::Params p;
    p.on = true;
    p.expander = true;
    p.thresholdDb = -20.0;
    p.rangeDb = 40.0;
    p.ratioOrHold = 1.0;              // 1:1 -> slope 0 -> no reduction
    p.releaseSec = 0.02;
    g.setParams (p);

    const double amp = dbToGain (-40.0); // deep below threshold
    const double gain = steadyGainRms (g, amp, 1000.0, 48000.0);
    CHECK_MSG (gain > 0.98, "ratio 1:1 expander should be transparent");
}

TEAL_TEST (range_zero_disables_section)
{
    GateExpander g;
    g.prepare (48000.0, 512);
    GateExpander::Params p;
    p.on = true;
    p.expander = false;
    p.thresholdDb = -10.0;            // very high threshold
    p.rangeDb = 0.0;                 // disabled
    g.setParams (p);

    // A very quiet signal would normally be gated; rangeDb=0 must pass it.
    const double amp = dbToGain (-60.0);
    const double gain = steadyGainRms (g, amp, 1000.0, 48000.0);
    CHECK_MSG (gain > 0.999, "rangeDb=0 must be a bit-transparent passthrough");
    CHECK_CLOSE (g.gainReductionDb(), 0.0, 1.0e-9);
}

TEAL_TEST (off_disables_section)
{
    GateExpander g;
    g.prepare (48000.0, 512);
    GateExpander::Params p;
    p.on = false;                    // master off
    p.expander = false;
    p.thresholdDb = -10.0;
    p.rangeDb = 60.0;
    g.setParams (p);

    const double amp = dbToGain (-60.0);
    const double gain = steadyGainRms (g, amp, 1000.0, 48000.0);
    CHECK_MSG (gain > 0.999, "on=false must be passthrough");
}

TEAL_TEST (invert_passes_complement)
{
    // With invert, a quiet (normally-gated) signal should be passed, while a loud
    // (normally-open) signal should be mostly suppressed — the complement.
    GateExpander::Params base;
    base.on = true;
    base.expander = false;
    base.thresholdDb = -20.0;
    base.rangeDb = 40.0;
    base.ratioOrHold = 0.0;
    base.releaseSec = 0.02;
    base.attack = GateExpander::Attack::Fast;

    // Loud signal, inverted -> should be attenuated (complement of "open").
    {
        GateExpander g; g.prepare (48000.0, 512);
        GateExpander::Params p = base; p.invert = true;
        g.setParams (p);
        const double gain = steadyGainRms (g, 0.5, 1000.0, 48000.0); // -6 dBFS, loud
        CHECK_MSG (gainToDb (gain) < -20.0, "inverted gate should suppress loud signal");
    }

    // Quiet signal, inverted -> should be passed (complement of "closed").
    {
        GateExpander g; g.prepare (48000.0, 512);
        GateExpander::Params p = base; p.invert = true;
        g.setParams (p);
        const double amp = dbToGain (-50.0);
        const double gain = steadyGainRms (g, amp, 1000.0, 48000.0);
        CHECK_MSG (gain > 0.9, "inverted gate should pass quiet signal");
    }
}

TEAL_TEST (key_listen_outputs_filtered_key)
{
    // keyListen should replace the output with the sidechain-filtered key.
    // With a wide-open sidechain (HPF low, LPF high) the mid-band key passes
    // through the filters near unity, so the listen output tracks the input.
    GateExpander g;
    g.prepare (48000.0, 512);
    GateExpander::Params p;
    p.on = true;
    p.expander = false;
    p.thresholdDb = 0.0;             // would normally gate everything hard
    p.rangeDb = 60.0;
    p.scHpfHz = 20.0;
    p.scLpfHz = 20000.0;
    p.keyListen = true;
    g.setParams (p);

    const int n = 256;
    std::vector<double> L (n), R (n);
    double inSumSq = 0.0, outSumSq = 0.0;
    double phase = 0.0;
    const double dph = kTwoPi * 1000.0 / 48000.0;

    // Settle the filters, then measure a block.
    for (int b = 0; b < 40; ++b)
    {
        inSumSq = outSumSq = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double s = 0.3 * std::sin (phase);
            phase += dph; if (phase > kTwoPi) phase -= kTwoPi;
            L[i] = R[i] = s;
            inSumSq += s * s;
        }
        g.process (L.data(), R.data(), n);
        for (int i = 0; i < n; ++i)
            outSumSq += L[i] * L[i];
    }

    const double inRms  = std::sqrt (inSumSq / n);
    const double outRms = std::sqrt (outSumSq / n);
    // Despite the punishing gate threshold, the key-listen output is audible.
    CHECK_MSG (outRms > 0.5 * inRms, "keyListen should output the (audible) filtered key");
    // And it must not be silence.
    CHECK_MSG (outRms > 1.0e-3, "keyListen output must not be muted");
}

TEAL_TEST (key_listen_applies_sidechain_filter)
{
    // A sidechain HPF above the signal frequency should sharply reduce the
    // key-listen output compared to a wide-open sidechain.
    auto listenRms = [] (double hpfHz)
    {
        GateExpander g; g.prepare (48000.0, 512);
        GateExpander::Params p;
        p.on = true; p.rangeDb = 40.0; p.keyListen = true;
        p.scHpfHz = hpfHz; p.scLpfHz = 20000.0;
        g.setParams (p);

        const int n = 256;
        std::vector<double> L (n), R (n);
        double phase = 0.0;
        const double dph = kTwoPi * 200.0 / 48000.0; // 200 Hz tone
        double outSumSq = 0.0;
        for (int b = 0; b < 80; ++b)
        {
            outSumSq = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double s = 0.3 * std::sin (phase);
                phase += dph; if (phase > kTwoPi) phase -= kTwoPi;
                L[i] = R[i] = s;
            }
            g.process (L.data(), R.data(), n);
            for (int i = 0; i < n; ++i) outSumSq += L[i] * L[i];
        }
        return std::sqrt (outSumSq / n);
    };

    const double wide = listenRms (20.0);     // 200 Hz passes
    const double cut  = listenRms (2000.0);   // 200 Hz well into the HPF stopband
    CHECK_MSG (cut < 0.5 * wide, "sidechain HPF must attenuate the key below its cutoff");
}

TEAL_TEST (threshold_range_shift_lowers_window)
{
    // A signal between the shifted and un-shifted thresholds should be gated
    // WITHOUT the shift (below threshold) but pass WITH the shift (now above the
    // lowered threshold).
    const double amp = dbToGain (-45.0); // between -20 (unshifted) and -50 (shifted)

    // Unshifted: threshold -20 dB, -45 dB signal is below -> gated.
    {
        GateExpander g; g.prepare (48000.0, 512);
        GateExpander::Params p;
        p.on = true; p.expander = false;
        p.thresholdDb = -20.0; p.rangeDb = 40.0; p.ratioOrHold = 0.0;
        p.releaseSec = 0.02; p.attack = GateExpander::Attack::Fast;
        p.thresholdRangeShift = false;
        g.setParams (p);
        const double gain = steadyGainRms (g, amp, 1000.0, 48000.0);
        CHECK_MSG (gainToDb (gain) < -20.0, "unshifted: -45 dB signal should be gated");
    }

    // Shifted: threshold becomes -50 dB, so -45 dB signal is above -> passes.
    {
        GateExpander g; g.prepare (48000.0, 512);
        GateExpander::Params p;
        p.on = true; p.expander = false;
        p.thresholdDb = -20.0; p.rangeDb = 40.0; p.ratioOrHold = 0.0;
        p.releaseSec = 0.02; p.attack = GateExpander::Attack::Fast;
        p.thresholdRangeShift = true; // -20 - 30 = -50 dB
        g.setParams (p);
        const double gain = steadyGainRms (g, amp, 1000.0, 48000.0);
        CHECK_MSG (gain > 0.95, "shifted: -45 dB signal should pass (above -50 dB)");
    }
}

TEAL_TEST (external_key_drives_detection)
{
    // The main signal is loud (would open the gate), but a SILENT external key
    // must keep the gate shut -> the main output is attenuated.
    GateExpander g;
    g.prepare (48000.0, 512);
    GateExpander::Params p;
    p.on = true; p.expander = false;
    p.thresholdDb = -30.0; p.rangeDb = 40.0; p.ratioOrHold = 0.0;
    p.releaseSec = 0.02; p.attack = GateExpander::Attack::Fast;
    g.setParams (p);

    const int n = 256;
    std::vector<double> L (n), R (n), kL (n, 0.0), kR (n, 0.0);
    double phase = 0.0;
    const double dph = kTwoPi * 1000.0 / 48000.0;
    double inSumSq = 0.0, outSumSq = 0.0;

    for (int b = 0; b < 80; ++b)
    {
        inSumSq = outSumSq = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double s = 0.5 * std::sin (phase); // loud main
            phase += dph; if (phase > kTwoPi) phase -= kTwoPi;
            L[i] = R[i] = s;
            inSumSq += s * s;
            kL[i] = kR[i] = 0.0;                      // silent key
        }
        g.process (L.data(), R.data(), kL.data(), kR.data(), n);
        for (int i = 0; i < n; ++i) outSumSq += L[i] * L[i];
    }

    const double inRms  = std::sqrt (inSumSq / n);
    const double outRms = std::sqrt (outSumSq / n);
    CHECK_MSG (gainToDb (outRms / inRms) < -20.0,
               "silent external key must keep the gate closed on a loud main signal");
}

TEAL_TEST (no_nan_under_noise)
{
    GateExpander g;
    g.prepare (44100.0, 512);
    GateExpander::Params p;
    p.on = true; p.expander = true;
    p.thresholdDb = -25.0; p.rangeDb = 50.0; p.ratioOrHold = 4.0;
    p.releaseSec = 0.08; p.releaseLinear = true;
    p.scHpfHz = 80.0; p.scLpfHz = 12000.0;
    p.scHpfHighQ = true; p.scLpfHighQ = true;
    p.attack = GateExpander::Attack::Slow;
    g.setParams (p);

    Xorshift rng (12345);
    const int n = 128;
    std::vector<double> L (n), R (n);
    bool finite = true;
    double peak = 0.0;
    for (int b = 0; b < 2000; ++b)
    {
        for (int i = 0; i < n; ++i)
        {
            // Bursty noise: alternate loud and near-silent blocks to exercise
            // attack/release, hold and the linear-release path.
            const double amp = (b % 3 == 0) ? 0.8 : 0.002;
            L[i] = amp * rng.nextBipolar();
            R[i] = amp * rng.nextBipolar();
        }
        g.process (L.data(), R.data(), n);
        for (int i = 0; i < n; ++i)
        {
            if (! std::isfinite (L[i]) || ! std::isfinite (R[i])) finite = false;
            peak = std::max (peak, std::abs (L[i]));
        }
        if (! std::isfinite (g.gainReductionDb())) finite = false;
    }
    CHECK_MSG (finite, "no NaN/Inf under bursty noise");
    CHECK_MSG (peak < 4.0, "output must remain bounded");
}

TEAL_TEST (gain_reduction_meter_tracks_state)
{
    // Meter should read ~0 when open and go clearly negative when gated.
    GateExpander g;
    g.prepare (48000.0, 512);
    GateExpander::Params p;
    p.on = true; p.expander = false;
    p.thresholdDb = -25.0; p.rangeDb = 45.0; p.ratioOrHold = 0.0;
    p.releaseSec = 0.02; p.attack = GateExpander::Attack::Fast;
    g.setParams (p);

    // Open on a loud tone.
    steadyGainRms (g, 0.5, 1000.0, 48000.0, 60);
    const double openDb = g.gainReductionDb();
    CHECK_MSG (openDb > -1.0, "meter ~0 dB when open");

    // Close on a quiet tone.
    steadyGainRms (g, dbToGain (-55.0), 1000.0, 48000.0, 120);
    const double closedDb = g.gainReductionDb();
    CHECK_MSG (closedDb < -30.0, "meter deeply negative when gated");
    CHECK_MSG (closedDb < openDb, "closed reduction must be below open reduction");
}

int main() { return ::tealtest::runAll(); }
