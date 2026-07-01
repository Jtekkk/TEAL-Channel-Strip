/*
    Unit tests for dsp/Equalizer.h — the four-band musical EQ.

    Coverage:
      * HF bell boost reads the intended gain at its centre frequency.
      * LF shelf lifts the lows and leaves the highs alone.
      * Notch mode cuts at its centre and passes elsewhere.
      * Q controls bandwidth: a higher Q narrows the peak.
      * sheen / glow broaden the outer bands' curves.
      * A band switched off has no effect; eqOn=false is bit-identical.
      * magnitudeAt() agrees with the real-time audio path.
      * Stable & finite under white-noise excitation with all bands active.
*/

#include "TestHarness.h"
#include "../Source/dsp/Equalizer.h"

#include <vector>

using namespace teal;

static constexpr double kSR = 48000.0;

// Convenience: build an EQ with given params, prepared at kSR.
static Equalizer makeEq (const Equalizer::Params& p)
{
    Equalizer eq;
    eq.prepare (kSR, 512);
    eq.setParams (p);
    return eq;
}

// Measure steady-state gain of a sine at freqHz through the audio path.
// Uses RMS rather than a peak-of-samples so the result is not biased low at
// high frequencies, where only a handful of samples span each cycle and the
// discrete crest under-reads the true continuous peak. A unit-amplitude sine
// has RMS 1/sqrt(2); dividing the output RMS by that recovers the linear gain.
static double measureGain (Equalizer& eq, double freqHz, double sr = kSR)
{
    const int N = 16384;
    std::vector<double> L (N), R (N);
    for (int i = 0; i < N; ++i)
    {
        const double s = std::sin (kTwoPi * freqHz * i / sr);
        L[i] = s; R[i] = s;
    }
    eq.reset();
    eq.process (L.data(), R.data(), N);

    double sumSq = 0.0;
    const int start = N / 2;                 // settled tail only
    for (int i = start; i < N; ++i)
        sumSq += L[i] * L[i];
    const double rms = std::sqrt (sumSq / (double) (N - start));
    return rms * kSqrt2;                      // input RMS is 1/sqrt(2)
}

//==============================================================================
TEAL_TEST (eq_hf_peak_boost_reads_at_centre)
{
    // HF in bell mode, +6 dB at 5 kHz.
    Equalizer::Params p;
    p.hf.on = true;
    p.hf.freqHz = 5000.0;
    p.hf.gainDb = 6.0;
    p.hfPeak = true;         // bell, not shelf
    auto eq = makeEq (p);

    // At the centre a bell reaches (close to) its full boost.
    const double atCentre = gainToDb (eq.magnitudeAt (5000.0));
    CHECK_CLOSE (atCentre, 6.0, 0.3);

    // Far from the centre it returns toward unity.
    CHECK_CLOSE (gainToDb (eq.magnitudeAt (100.0)), 0.0, 0.5);
}

//==============================================================================
TEAL_TEST (eq_lf_shelf_boosts_lows_only)
{
    // LF low shelf, +9 dB at 80 Hz.
    Equalizer::Params p;
    p.lf.on = true;
    p.lf.freqHz = 80.0;
    p.lf.gainDb = 9.0;
    p.lfPeak = false;        // shelf
    auto eq = makeEq (p);

    // Well below the corner the shelf approaches its full lift.
    const double lowGain = gainToDb (eq.magnitudeAt (20.0));
    CHECK_MSG (lowGain > 7.0 && lowGain < 10.0, "LF shelf did not lift the lows");

    // Highs are essentially untouched.
    CHECK_CLOSE (gainToDb (eq.magnitudeAt (10000.0)), 0.0, 0.5);

    // A negative shelf must cut the lows.
    p.lf.gainDb = -9.0;
    auto eqCut = makeEq (p);
    CHECK (gainToDb (eqCut.magnitudeAt (20.0)) < -6.0);
}

//==============================================================================
TEAL_TEST (eq_notch_cuts_at_centre)
{
    // HMF in notch mode at 2 kHz, deep cut.
    Equalizer::Params p;
    p.hmf.on = true;
    p.hmf.freqHz = 2000.0;
    p.hmf.gainDb = -18.0;    // notch depth (clamped to -19..0)
    p.hmf.q = 2.0;
    p.hmfNotch = true;
    auto eq = makeEq (p);

    // Deep attenuation at the centre.
    CHECK (gainToDb (eq.magnitudeAt (2000.0)) < -12.0);

    // Two octaves away the notch has mostly recovered.
    CHECK_CLOSE (gainToDb (eq.magnitudeAt (500.0)),  0.0, 1.5);
    CHECK_CLOSE (gainToDb (eq.magnitudeAt (8000.0)), 0.0, 1.5);

    // A notch is a cut: it never boosts anywhere.
    for (double f : { 100.0, 500.0, 2000.0, 5000.0, 15000.0 })
        CHECK (gainToDb (eq.magnitudeAt (f)) <= 0.1);
}

//==============================================================================
TEAL_TEST (eq_q_controls_bandwidth)
{
    // Same +6 dB LMF bell at 500 Hz, compared at low vs high Q.
    auto makeBell = [] (double q)
    {
        Equalizer::Params p;
        p.lmf.on = true;
        p.lmf.freqHz = 500.0;
        p.lmf.gainDb = 6.0;
        p.lmf.q = q;
        return makeEq (p);
    };

    auto wide   = makeBell (0.65);
    auto narrow = makeBell (2.0);

    // Both reach ~+6 dB at the centre.
    CHECK_CLOSE (gainToDb (wide.magnitudeAt (500.0)),   6.0, 0.3);
    CHECK_CLOSE (gainToDb (narrow.magnitudeAt (500.0)), 6.0, 0.3);

    // An octave away, the wide (low-Q) bell still has more boost than the
    // narrow one — i.e. higher Q => narrower bandwidth.
    const double wideOct   = gainToDb (wide.magnitudeAt (1000.0));
    const double narrowOct = gainToDb (narrow.magnitudeAt (1000.0));
    CHECK_MSG (wideOct > narrowOct + 1.0, "higher Q did not narrow the bell");
}

//==============================================================================
TEAL_TEST (eq_sheen_glow_broaden_outer_bands)
{
    // HF shelf: `sheen` should widen the transition (gentler slope), so at a
    // point below the corner the broadened shelf lifts less aggressively there
    // is a measurable difference in the transition band.
    auto makeShelf = [] (bool sheen)
    {
        Equalizer::Params p;
        p.hf.on = true;
        p.hf.freqHz = 8000.0;
        p.hf.gainDb = 9.0;
        p.hfPeak = false;      // shelf
        p.hfSheen = sheen;
        return makeEq (p);
    };

    auto normal = makeShelf (false);
    auto sheen  = makeShelf (true);

    // Both reach a similar plateau well above the corner.
    CHECK (gainToDb (sheen.magnitudeAt (20000.0)) > 7.0);
    CHECK (gainToDb (normal.magnitudeAt (20000.0)) > 7.0);

    // The two curves must differ somewhere in the transition band — the lower Q
    // of `sheen` reshapes the knee. Probe an octave below the corner.
    const double nAt = gainToDb (normal.magnitudeAt (4000.0));
    const double sAt = gainToDb (sheen.magnitudeAt (4000.0));
    CHECK_MSG (std::abs (nAt - sAt) > 0.5, "sheen did not reshape the HF shelf");

    // LF glow on a low shelf: same idea, curves differ in the knee.
    auto makeLow = [] (bool glow)
    {
        Equalizer::Params p;
        p.lf.on = true;
        p.lf.freqHz = 120.0;
        p.lf.gainDb = 9.0;
        p.lfGlow = glow;
        return makeEq (p);
    };
    auto ln = makeLow (false);
    auto lg = makeLow (true);
    const double lnAt = gainToDb (ln.magnitudeAt (250.0));
    const double lgAt = gainToDb (lg.magnitudeAt (250.0));
    CHECK_MSG (std::abs (lnAt - lgAt) > 0.5, "glow did not reshape the LF shelf");
}

//==============================================================================
TEAL_TEST (eq_band_off_has_no_effect)
{
    // With a band's `on` flag false its coefficients are irrelevant: magnitude
    // is flat and audio is unchanged even though a big boost is dialled in.
    Equalizer::Params p;
    p.lmf.on = false;
    p.lmf.freqHz = 800.0;
    p.lmf.gainDb = 18.0;    // large boost, but band is off
    auto eq = makeEq (p);

    for (double f : { 100.0, 800.0, 5000.0 })
        CHECK_CLOSE (gainToDb (eq.magnitudeAt (f)), 0.0, 1.0e-9);

    // Audio path is bit-identical.
    Xorshift rng (7u);
    std::vector<double> L (128), R (128), Lr (128), Rr (128);
    for (int i = 0; i < 128; ++i)
    {
        L[i] = Lr[i] = rng.nextBipolar();
        R[i] = Rr[i] = rng.nextBipolar();
    }
    eq.process (L.data(), R.data(), 128);
    for (int i = 0; i < 128; ++i)
    {
        CHECK (L[i] == Lr[i]);
        CHECK (R[i] == Rr[i]);
    }
}

//==============================================================================
TEAL_TEST (eq_global_bypass_is_bit_identical)
{
    // eqOn=false with every band on and boosted -> still pass-through.
    Equalizer::Params p;
    p.eqOn = false;
    p.lf.on = true;  p.lf.gainDb = 12.0;
    p.lmf.on = true; p.lmf.gainDb = 12.0;
    p.hmf.on = true; p.hmf.gainDb = -12.0;
    p.hf.on = true;  p.hf.gainDb = 12.0;
    auto eq = makeEq (p);

    CHECK_CLOSE (eq.magnitudeAt (1000.0), 1.0, 1.0e-12);

    Xorshift rng (999u);
    std::vector<double> L (256), R (256), Lr (256), Rr (256);
    for (int i = 0; i < 256; ++i)
    {
        L[i] = Lr[i] = rng.nextBipolar();
        R[i] = Rr[i] = rng.nextBipolar();
    }
    eq.process (L.data(), R.data(), 256);
    for (int i = 0; i < 256; ++i)
    {
        CHECK (L[i] == Lr[i]);
        CHECK (R[i] == Rr[i]);
    }
}

//==============================================================================
TEAL_TEST (eq_process_matches_magnitude_response)
{
    // Drive sines through the real-time path and confirm the measured gain
    // agrees with magnitudeAt() — links the two code paths.
    Equalizer::Params p;
    p.lf.on = true;  p.lf.freqHz = 100.0; p.lf.gainDb = 6.0;   // low shelf
    p.lmf.on = true; p.lmf.freqHz = 700.0; p.lmf.gainDb = -8.0; p.lmf.q = 1.2; // dip
    p.hf.on = true;  p.hf.freqHz = 8000.0; p.hf.gainDb = 5.0; p.hfPeak = true; // bell
    auto eq = makeEq (p);

    for (double f : { 60.0, 700.0, 2000.0, 8000.0 })
    {
        const double measured  = measureGain (eq, f);
        const double predicted = eq.magnitudeAt (f);
        CHECK_CLOSE (measured, predicted, 0.04);
    }
}

//==============================================================================
TEAL_TEST (eq_freq_extension_switches)
{
    // ÷2 on the LMF lowers the effective centre by an octave; x2 on the HMF
    // raises it. We confirm the boost peak moves accordingly.

    // LMF at 800 Hz base; with ÷2 the peak should sit near 400 Hz.
    {
        Equalizer::Params p;
        p.lmf.on = true; p.lmf.freqHz = 800.0; p.lmf.gainDb = 8.0; p.lmf.q = 1.5;
        p.lmfDiv2 = true;
        auto eq = makeEq (p);
        CHECK (eq.magnitudeAt (400.0) > eq.magnitudeAt (800.0));
    }

    // HMF at 2 kHz base; with x2 the peak should sit near 4 kHz.
    {
        Equalizer::Params p;
        p.hmf.on = true; p.hmf.freqHz = 2000.0; p.hmf.gainDb = 8.0; p.hmf.q = 1.5;
        p.hmfX2 = true;
        auto eq = makeEq (p);
        CHECK (eq.magnitudeAt (4000.0) > eq.magnitudeAt (2000.0));
    }
}

//==============================================================================
TEAL_TEST (eq_stable_under_white_noise)
{
    // All four bands engaged with aggressive settings.
    Equalizer::Params p;
    p.lf.on = true;  p.lf.freqHz = 60.0;  p.lf.gainDb = 18.0;
    p.lmf.on = true; p.lmf.freqHz = 400.0; p.lmf.gainDb = 18.0; p.lmf.q = 2.0;
    p.hmf.on = true; p.hmf.freqHz = 3000.0; p.hmf.gainDb = -19.0; p.hmf.q = 2.0; p.hmfNotch = true;
    p.hf.on = true;  p.hf.freqHz = 12000.0; p.hf.gainDb = 18.0; p.hfPeak = true;
    auto eq = makeEq (p);

    Xorshift rng (0xBEEFu);
    std::vector<double> L (1024), R (1024);
    for (int block = 0; block < 200; ++block)
    {
        for (int i = 0; i < 1024; ++i)
        {
            L[i] = rng.nextBipolar();
            R[i] = rng.nextBipolar();
        }
        eq.process (L.data(), R.data(), 1024);
        for (int i = 0; i < 1024; ++i)
        {
            CHECK (std::isfinite (L[i]));
            CHECK (std::isfinite (R[i]));
            CHECK (std::abs (L[i]) < 64.0); // ~+18 dB * 2 bands headroom
            CHECK (std::abs (R[i]) < 64.0);
        }
    }
}

//==============================================================================
TEAL_TEST (eq_channels_are_independent)
{
    // Process an impulse on the left only; right must stay silent.
    Equalizer::Params p;
    p.lmf.on = true; p.lmf.freqHz = 500.0; p.lmf.gainDb = 12.0; p.lmf.q = 1.5;
    auto eq = makeEq (p);

    std::vector<double> L (64, 0.0), R (64, 0.0);
    L[0] = 1.0;
    eq.process (L.data(), R.data(), 64);

    for (int i = 0; i < 64; ++i)
        CHECK (R[i] == 0.0);

    double energy = 0.0;
    for (int i = 0; i < 64; ++i) energy += L[i] * L[i];
    CHECK (energy > 0.0);
}

int main() { return ::tealtest::runAll(); }
