/*
    Unit tests for dsp/StereoTools.h — mono maker + stereo width + M/S solo.

    Coverage:
      * width == 1  -> output unchanged (neutral M/S round-trip).
      * width == 0  -> L == R (fully mono / centre only).
      * width == 2  -> Side doubled: a hard-panned signal widens.
      * mono maker folds a LOW sine to mono (L ~= R) while a HIGH sine stays
        stereo (L != R).
      * midSolo  -> both channels carry the Mid (sum)   0.5*(L+R).
      * sideSolo -> both channels carry the Side (diff)  0.5*(L-R).
      * everything off / neutral -> bit-identical pass-through.
      * finite & bounded under white-noise excitation (no NaN / runaway).
*/

#include "TestHarness.h"
#include "../Source/dsp/StereoTools.h"

#include <vector>

using namespace teal;

static constexpr double kSR = 48000.0;

// Convenience: build a tool with given params, prepared at kSR.
static StereoTools makeTool (const StereoTools::Params& p)
{
    StereoTools st;
    st.prepare (kSR, 512);
    st.setParams (p);
    return st;
}

// Peak absolute value over the settled tail of a buffer.
static double tailPeak (const std::vector<double>& v)
{
    double peak = 0.0;
    for (size_t i = v.size() / 2; i < v.size(); ++i)
        peak = std::max (peak, std::abs (v[i]));
    return peak;
}

//==============================================================================
TEAL_TEST (stereo_width_unity_is_unchanged)
{
    // width == 1 must be a transparent M/S round-trip.
    StereoTools::Params p;
    p.widthOn = true;
    p.width   = 1.0;
    auto st = makeTool (p);

    Xorshift rng (2024u);
    const int N = 256;
    std::vector<double> L (N), R (N), Lref (N), Rref (N);
    for (int i = 0; i < N; ++i)
    {
        const double l = rng.nextBipolar();
        const double r = rng.nextBipolar();
        L[i] = Lref[i] = l;
        R[i] = Rref[i] = r;
    }

    st.process (L.data(), R.data(), N);

    for (int i = 0; i < N; ++i)
    {
        // M/S encode/decode with width 1 is algebraically exact.
        CHECK_CLOSE (L[i], Lref[i], 1.0e-12);
        CHECK_CLOSE (R[i], Rref[i], 1.0e-12);
    }
}

//==============================================================================
TEAL_TEST (stereo_width_zero_is_mono)
{
    // width == 0 collapses the Side, so L must equal R (the Mid) everywhere.
    StereoTools::Params p;
    p.widthOn = true;
    p.width   = 0.0;
    auto st = makeTool (p);

    Xorshift rng (77u);
    const int N = 256;
    std::vector<double> L (N), R (N), Lin (N), Rin (N);
    for (int i = 0; i < N; ++i)
    {
        const double l = rng.nextBipolar();
        const double r = rng.nextBipolar();
        L[i] = Lin[i] = l;
        R[i] = Rin[i] = r;
    }

    st.process (L.data(), R.data(), N);

    for (int i = 0; i < N; ++i)
    {
        CHECK_CLOSE (L[i], R[i], 1.0e-12);          // fully mono
        CHECK_CLOSE (L[i], 0.5 * (Lin[i] + Rin[i]), 1.0e-12); // == Mid
    }
}

//==============================================================================
TEAL_TEST (stereo_width_two_doubles_side)
{
    // A hard-panned signal (all in L, R = 0) has S = 0.5*L. With width == 2 the
    // Side doubles, so the difference (L - R) of the output should double
    // relative to the neutral (width == 1) case.
    StereoTools::Params wide;  wide.widthOn = true;  wide.width = 2.0;
    StereoTools::Params unity; unity.widthOn = true; unity.width = 1.0;

    auto stWide  = makeTool (wide);
    auto stUnity = makeTool (unity);

    const int N = 128;
    std::vector<double> Lw (N), Rw (N), Lu (N), Ru (N);
    for (int i = 0; i < N; ++i)
    {
        const double s = std::sin (kTwoPi * 1000.0 * i / kSR);
        Lw[i] = Lu[i] = s;   // hard left
        Rw[i] = Ru[i] = 0.0;
    }

    stWide.process  (Lw.data(), Rw.data(), N);
    stUnity.process (Lu.data(), Ru.data(), N);

    for (int i = 0; i < N; ++i)
    {
        const double diffWide  = Lw[i] - Rw[i];
        const double diffUnity = Lu[i] - Ru[i];
        // The Side (difference) doubles under width == 2.
        CHECK_CLOSE (diffWide, 2.0 * diffUnity, 1.0e-9);
        // The Mid (sum) is preserved regardless of width.
        CHECK_CLOSE (Lw[i] + Rw[i], Lu[i] + Ru[i], 1.0e-9);
    }
}

//==============================================================================
TEAL_TEST (stereo_mono_maker_folds_lows)
{
    // Feed a LOW sine hard-panned to the left (L = tone, R = 0), well below the
    // crossover. The mono maker sums the low band to mono, so:
    //   * both channels end up at ~half the input level (lowMono = 0.5*lowL),
    //   * the L/R difference (which is only the small high-band residual of the
    //     complementary LR2 crossover) is a small fraction of the output, and is
    //     dramatically smaller than the un-mono'd difference (== the full tone).
    // Note: a magnitude-complementary crossover (high = input - low) leaves a
    // phase-driven residual below the corner, so we compare the mono'd difference
    // against the bypassed difference rather than demanding L == R exactly.
    const double tone = 50.0;

    StereoTools::Params on;  on.monoMakerOn = true; on.monoFreqHz = 2000.0;
    StereoTools::Params off;                        off.monoFreqHz = 2000.0; // maker off
    auto stOn  = makeTool (on);
    auto stOff = makeTool (off);

    const int N = 16384;
    std::vector<double> Lon (N), Ron (N), Loff (N), Roff (N);
    for (int i = 0; i < N; ++i)
    {
        const double s = std::sin (kTwoPi * tone * i / kSR);
        Lon[i] = Loff[i] = s;   // hard left
        Ron[i] = Roff[i] = 0.0;
    }

    stOn.process  (Lon.data(),  Ron.data(),  N);
    stOff.process (Loff.data(), Roff.data(), N);

    double diffOn = 0.0, diffOff = 0.0, peakLon = 0.0, peakInput = 0.0;
    for (int i = N / 2; i < N; ++i)
    {
        diffOn    = std::max (diffOn,    std::abs (Lon[i]  - Ron[i]));
        diffOff   = std::max (diffOff,   std::abs (Loff[i] - Roff[i]));
        peakLon   = std::max (peakLon,   std::abs (Lon[i]));
        peakInput = std::max (peakInput, std::abs (Loff[i]));
    }

    CHECK (peakInput > 0.9);                       // full tone bypassed on left
    // Folded output sits near half the input (low band summed to mono).
    CHECK_CLOSE (peakLon, 0.5 * peakInput, 0.02);
    // The mono maker collapses the low-band difference: at least 10x smaller
    // than the un-mono'd (bypassed) difference.
    CHECK (diffOn < 0.1 * diffOff);
    // And the residual difference is a modest fraction of the folded output.
    CHECK (diffOn < 0.2 * peakLon);
}

//==============================================================================
TEAL_TEST (stereo_mono_maker_keeps_highs_stereo)
{
    // Feed a HIGH sine hard-panned left. Above the crossover the mono maker must
    // leave the stereo image intact, so L and R stay clearly different (R ~= 0).
    StereoTools::Params p;
    p.monoMakerOn = true;
    p.monoFreqHz  = 200.0;   // crossover well below the 5 kHz test tone
    auto st = makeTool (p);

    const int N = 16384;
    std::vector<double> L (N), R (N);
    for (int i = 0; i < N; ++i)
    {
        L[i] = std::sin (kTwoPi * 5000.0 * i / kSR); // high tone, hard left
        R[i] = 0.0;
    }

    st.process (L.data(), R.data(), N);

    double peakL = 0.0, peakR = 0.0;
    for (int i = N / 2; i < N; ++i)
    {
        peakL = std::max (peakL, std::abs (L[i]));
        peakR = std::max (peakR, std::abs (R[i]));
    }
    CHECK (peakL > 0.5);                 // high tone passes on the left
    // The right channel stays near silent — the high band was left stereo, and
    // the (already-mono) low content of a pure high tone is negligible.
    CHECK (peakR < 0.1 * peakL);
}

//==============================================================================
TEAL_TEST (stereo_mono_maker_recombines_flat_when_centred)
{
    // A centred (mono) input (L == R) must pass through the mono maker unchanged
    // in magnitude: low+high recombine flat and the mono fold is a no-op when the
    // channels are already identical. Check broadband transparency.
    StereoTools::Params p;
    p.monoMakerOn = true;
    p.monoFreqHz  = 300.0;
    auto st = makeTool (p);

    for (double freq : { 40.0, 120.0, 300.0, 1000.0, 8000.0 })
    {
        st.reset();
        const int N = 16384;
        std::vector<double> L (N), R (N), ref (N);
        for (int i = 0; i < N; ++i)
        {
            const double s = std::sin (kTwoPi * freq * i / kSR);
            L[i] = R[i] = ref[i] = s; // centred
        }

        st.process (L.data(), R.data(), N);

        // Identical channels stay identical (mono fold is a no-op for L == R).
        for (int i = 0; i < N; ++i)
            CHECK_CLOSE (L[i], R[i], 1.0e-9);

        // And the level is preserved (bands sum flat) — compare settled peaks.
        const double outPeak = tailPeak (L);
        const double inPeak  = tailPeak (ref);
        CHECK_CLOSE (outPeak, inPeak, 0.02);
    }
}

//==============================================================================
TEAL_TEST (stereo_mid_solo_outputs_sum)
{
    // midSolo -> both channels carry the Mid = 0.5*(L+R).
    StereoTools::Params p;
    p.midSolo = true;
    auto st = makeTool (p);

    Xorshift rng (555u);
    const int N = 200;
    std::vector<double> L (N), R (N), Lin (N), Rin (N);
    for (int i = 0; i < N; ++i)
    {
        const double l = rng.nextBipolar();
        const double r = rng.nextBipolar();
        L[i] = Lin[i] = l;
        R[i] = Rin[i] = r;
    }

    st.process (L.data(), R.data(), N);

    for (int i = 0; i < N; ++i)
    {
        const double mid = 0.5 * (Lin[i] + Rin[i]);
        CHECK_CLOSE (L[i], mid, 1.0e-12);
        CHECK_CLOSE (R[i], mid, 1.0e-12);
        CHECK_CLOSE (L[i], R[i], 1.0e-12);
    }
}

//==============================================================================
TEAL_TEST (stereo_side_solo_outputs_difference)
{
    // sideSolo -> both channels carry the Side = 0.5*(L-R).
    StereoTools::Params p;
    p.sideSolo = true;
    auto st = makeTool (p);

    Xorshift rng (999u);
    const int N = 200;
    std::vector<double> L (N), R (N), Lin (N), Rin (N);
    for (int i = 0; i < N; ++i)
    {
        const double l = rng.nextBipolar();
        const double r = rng.nextBipolar();
        L[i] = Lin[i] = l;
        R[i] = Rin[i] = r;
    }

    st.process (L.data(), R.data(), N);

    for (int i = 0; i < N; ++i)
    {
        const double side = 0.5 * (Lin[i] - Rin[i]);
        CHECK_CLOSE (L[i], side, 1.0e-12);
        CHECK_CLOSE (R[i], side, 1.0e-12);
    }
}

//==============================================================================
TEAL_TEST (stereo_mid_solo_wins_over_side_solo)
{
    // If both solos are requested, Mid takes priority.
    StereoTools::Params p;
    p.midSolo  = true;
    p.sideSolo = true;
    auto st = makeTool (p);

    Xorshift rng (13u);
    const int N = 64;
    std::vector<double> L (N), R (N), Lin (N), Rin (N);
    for (int i = 0; i < N; ++i)
    {
        const double l = rng.nextBipolar();
        const double r = rng.nextBipolar();
        L[i] = Lin[i] = l;
        R[i] = Rin[i] = r;
    }

    st.process (L.data(), R.data(), N);

    for (int i = 0; i < N; ++i)
    {
        const double mid = 0.5 * (Lin[i] + Rin[i]);
        CHECK_CLOSE (L[i], mid, 1.0e-12); // Mid, not Side
        CHECK_CLOSE (R[i], mid, 1.0e-12);
    }
}

//==============================================================================
TEAL_TEST (stereo_all_off_is_bit_identical)
{
    // monoMaker off, width off, no solo -> exact pass-through.
    StereoTools::Params p; // all defaults are off / neutral
    auto st = makeTool (p);

    Xorshift rng (0xABCDu);
    const int N = 300;
    std::vector<double> L (N), R (N), Lref (N), Rref (N);
    for (int i = 0; i < N; ++i)
    {
        const double l = rng.nextBipolar();
        const double r = rng.nextBipolar();
        L[i] = Lref[i] = l;
        R[i] = Rref[i] = r;
    }

    st.process (L.data(), R.data(), N);

    for (int i = 0; i < N; ++i)
    {
        CHECK (L[i] == Lref[i]);   // exact — no processing applied
        CHECK (R[i] == Rref[i]);
    }
}

//==============================================================================
TEAL_TEST (stereo_stable_under_white_noise)
{
    // Everything engaged and driven with white noise: stay finite and bounded.
    StereoTools::Params p;
    p.monoMakerOn = true;  p.monoFreqHz = 150.0;
    p.widthOn     = true;  p.width      = 1.8;
    auto st = makeTool (p);

    Xorshift rng (0xFEEDu);
    std::vector<double> L (1024), R (1024);

    for (int block = 0; block < 200; ++block)
    {
        for (int i = 0; i < 1024; ++i)
        {
            L[i] = rng.nextBipolar();
            R[i] = rng.nextBipolar();
        }
        st.process (L.data(), R.data(), 1024);

        for (int i = 0; i < 1024; ++i)
        {
            CHECK (std::isfinite (L[i]));
            CHECK (std::isfinite (R[i]));
            // Width up to 2 plus a passive crossover cannot run away; a modest
            // bound catches any instability.
            CHECK (std::abs (L[i]) < 8.0);
            CHECK (std::abs (R[i]) < 8.0);
        }
    }
}

int main() { return ::tealtest::runAll(); }
