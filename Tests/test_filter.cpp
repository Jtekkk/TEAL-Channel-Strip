/*
    Unit tests for dsp/FilterStage.h — the front-of-strip HPF + LPF section.

    Coverage:
      * HPF attenuates lows / passes highs when its corner is high.
      * LPF attenuates highs / passes lows when its corner is low.
      * ~18 dB/oct (third-order) slope one octave beyond each corner.
      * x3 / ÷3 range-extension switches shift the effective corner.
      * Both filters bypassed == bit-identical pass-through.
      * Stable & finite under white-noise excitation.
*/

#include "TestHarness.h"
#include "../Source/dsp/FilterStage.h"

#include <vector>

using namespace teal;

static constexpr double kSR = 48000.0;

// Convenience: build a stage with given params, prepared at kSR.
static FilterStage makeStage (const FilterStage::Params& p)
{
    FilterStage fs;
    fs.prepare (kSR, 512);
    fs.setParams (p);
    return fs;
}

//==============================================================================
TEAL_TEST (filter_hpf_shapes_lows_and_passes_highs)
{
    // HPF at a high corner (300 Hz) with x3 -> 900 Hz effective.
    FilterStage::Params p;
    p.hpfOn = true;
    p.hpfHz = 300.0;
    p.hpfX3 = true;                 // 900 Hz effective
    auto fs = makeStage (p);

    CHECK_CLOSE (fs.effectiveHpfHz(), 900.0, 1.0e-9);

    // Deep attenuation ~4.5 octaves below the 900 Hz corner (~40 Hz)...
    CHECK (gainToDb (fs.magnitudeAt (40.0)) < -40.0);
    // ...and near unity well above it. The trailing first-order HP section has
    // a small (< 1 dB) high-frequency droop this close to Nyquist, so allow it.
    CHECK_CLOSE (gainToDb (fs.magnitudeAt (20000.0)), 0.0, 1.0);
    // -3 dB (approx) at the corner for the composite is deeper than a single
    // pole; just confirm the corner sits well below the passband.
    CHECK (fs.magnitudeAt (900.0) < fs.magnitudeAt (20000.0));
}

//==============================================================================
TEAL_TEST (filter_lpf_shapes_highs_and_passes_lows)
{
    // LPF at 4.5 kHz with ÷3 -> 1.5 kHz effective.
    FilterStage::Params p;
    p.lpfOn  = true;
    p.lpfHz  = 4500.0;
    p.lpfDiv3 = true;               // 1.5 kHz effective
    auto fs = makeStage (p);

    CHECK_CLOSE (fs.effectiveLpfHz(), 1500.0, 1.0e-9);

    // Passband: 100 Hz near unity.
    CHECK_CLOSE (gainToDb (fs.magnitudeAt (100.0)), 0.0, 0.5);
    // Stopband: three octaves above 1.5 kHz (~12 kHz) strongly attenuated.
    CHECK (gainToDb (fs.magnitudeAt (12000.0)) < -40.0);
}

//==============================================================================
TEAL_TEST (filter_hpf_third_order_slope)
{
    // Third-order == ~18 dB/oct asymptotically. Near the corner the response is
    // rounded, so the true slope is only reached well into the stopband. Probe
    // an octave step deep below the 100 Hz corner (25 Hz -> 12.5 Hz).
    FilterStage::Params p;
    p.hpfOn = true;
    p.hpfHz = 100.0;                // effective corner 100 Hz
    auto fs = makeStage (p);
    CHECK_CLOSE (fs.effectiveHpfHz(), 100.0, 1.0e-9);

    const double ref  = gainToDb (fs.magnitudeAt (2000.0)); // ~0 dB reference
    const double hi   = gainToDb (fs.magnitudeAt (25.0));   // deep stopband
    const double lo   = gainToDb (fs.magnitudeAt (12.5));   // one octave lower

    // In the asymptotic stopband a third-order filter drops ~18 dB/octave.
    const double slopePerOct = hi - lo; // positive dB per octave
    CHECK_MSG (slopePerOct > 16.0 && slopePerOct < 20.0,
               "HPF slope not ~18 dB/oct in stopband");
    // Reference passband should be near 0 dB.
    CHECK_CLOSE (ref, 0.0, 0.5);
}

//==============================================================================
TEAL_TEST (filter_lpf_third_order_slope)
{
    // Use a low corner so a clean octave (4 kHz -> 8 kHz) sits in the
    // asymptotic stopband, clear of both the rounded corner and Nyquist.
    FilterStage::Params p;
    p.lpfOn = true;
    p.lpfHz = 2000.0;               // effective corner 2 kHz
    auto fs = makeStage (p);
    CHECK_CLOSE (fs.effectiveLpfHz(), 2000.0, 1.0e-9);

    const double lo = gainToDb (fs.magnitudeAt (4000.0));  // deep stopband
    const double hi = gainToDb (fs.magnitudeAt (8000.0));  // one octave up

    const double slopePerOct = lo - hi;
    CHECK_MSG (slopePerOct > 16.0 && slopePerOct < 20.0,
               "LPF slope not ~18 dB/oct in stopband");
}

//==============================================================================
TEAL_TEST (filter_x3_div3_shift_corner)
{
    // x3 triples the HPF corner.
    {
        FilterStage::Params base; base.hpfOn = true; base.hpfHz = 100.0;
        FilterStage::Params ext  = base; ext.hpfX3 = true;
        auto a = makeStage (base);
        auto b = makeStage (ext);
        CHECK_CLOSE (a.effectiveHpfHz(), 100.0, 1.0e-9);
        CHECK_CLOSE (b.effectiveHpfHz(), 300.0, 1.0e-9);
        // At 150 Hz the higher-corner HPF attenuates more.
        CHECK (b.magnitudeAt (150.0) < a.magnitudeAt (150.0));
    }

    // ÷3 divides the LPF corner.
    {
        FilterStage::Params base; base.lpfOn = true; base.lpfHz = 6000.0;
        FilterStage::Params ext  = base; ext.lpfDiv3 = true;
        auto a = makeStage (base);
        auto b = makeStage (ext);
        CHECK_CLOSE (a.effectiveLpfHz(), 6000.0, 1.0e-9);
        CHECK_CLOSE (b.effectiveLpfHz(), 2000.0, 1.0e-9);
        // At 4 kHz the lower-corner LPF attenuates more.
        CHECK (b.magnitudeAt (4000.0) < a.magnitudeAt (4000.0));
    }
}

//==============================================================================
TEAL_TEST (filter_clamp_ranges)
{
    // HPF base of 20 Hz with x3 -> 60 Hz (within [20,900]).
    {
        FilterStage::Params p; p.hpfOn = true; p.hpfHz = 20.0; p.hpfX3 = true;
        auto fs = makeStage (p);
        CHECK_CLOSE (fs.effectiveHpfHz(), 60.0, 1.0e-9);
    }
    // HPF base of 300 Hz with x3 -> 900 (the max of the extended range).
    {
        FilterStage::Params p; p.hpfOn = true; p.hpfHz = 300.0; p.hpfX3 = true;
        auto fs = makeStage (p);
        CHECK_CLOSE (fs.effectiveHpfHz(), 900.0, 1.0e-9);
    }
    // LPF base 30 kHz (top of range) with no ÷3 clamps to Nyquist region.
    {
        FilterStage::Params p; p.lpfOn = true; p.lpfHz = 30000.0;
        auto fs = makeStage (p);
        CHECK (fs.effectiveLpfHz() <= kSR * 0.5 * 0.99 + 1.0e-6);
        CHECK (fs.effectiveLpfHz() >= 1500.0);
    }
    // LPF base 4500 with ÷3 -> 1500 (bottom of range).
    {
        FilterStage::Params p; p.lpfOn = true; p.lpfHz = 4500.0; p.lpfDiv3 = true;
        auto fs = makeStage (p);
        CHECK_CLOSE (fs.effectiveLpfHz(), 1500.0, 1.0e-9);
    }
}

//==============================================================================
TEAL_TEST (filter_bypass_is_bit_identical)
{
    FilterStage::Params p; // both off by default
    auto fs = makeStage (p);

    Xorshift rng (12345u);
    std::vector<double> L (256), R (256), Lref (256), Rref (256);
    for (int i = 0; i < 256; ++i)
    {
        const double l = rng.nextBipolar();
        const double r = rng.nextBipolar();
        L[i] = Lref[i] = l;
        R[i] = Rref[i] = r;
    }

    fs.process (L.data(), R.data(), 256);

    for (int i = 0; i < 256; ++i)
    {
        CHECK (L[i] == Lref[i]); // exact — no processing when both bypassed
        CHECK (R[i] == Rref[i]);
    }
}

//==============================================================================
TEAL_TEST (filter_process_matches_magnitude_response)
{
    // Drive a sine through the real-time path and confirm the measured gain
    // agrees with magnitudeAt() — links the two code paths.
    FilterStage::Params p;
    p.hpfOn = true; p.hpfHz = 100.0;
    p.lpfOn = true; p.lpfHz = 8000.0;
    auto fs = makeStage (p);

    auto measureGain = [&] (double freqHz)
    {
        const int N = 8192;
        std::vector<double> L (N), R (N);
        for (int i = 0; i < N; ++i)
        {
            const double s = std::sin (kTwoPi * freqHz * i / kSR);
            L[i] = s; R[i] = s;
        }
        fs.reset();
        fs.process (L.data(), R.data(), N);
        // Peak over the settled tail.
        double peak = 0.0;
        for (int i = N / 2; i < N; ++i)
            peak = std::max (peak, std::abs (L[i]));
        return peak; // input amplitude is 1.0
    };

    for (double f : { 500.0, 1000.0, 3000.0 })
    {
        const double measured  = measureGain (f);
        const double predicted = fs.magnitudeAt (f);
        CHECK_CLOSE (measured, predicted, 0.03);
    }
}

//==============================================================================
TEAL_TEST (filter_stable_under_white_noise)
{
    FilterStage::Params p;
    p.hpfOn = true; p.hpfHz = 250.0; p.hpfX3 = true;   // 750 Hz
    p.lpfOn = true; p.lpfHz = 9000.0; p.lpfDiv3 = true; // 3 kHz
    auto fs = makeStage (p);

    Xorshift rng (0xC0FFEEu);
    std::vector<double> L (1024), R (1024);

    for (int block = 0; block < 200; ++block)
    {
        for (int i = 0; i < 1024; ++i)
        {
            L[i] = rng.nextBipolar();
            R[i] = rng.nextBipolar();
        }
        fs.process (L.data(), R.data(), 1024);

        for (int i = 0; i < 1024; ++i)
        {
            CHECK (std::isfinite (L[i]));
            CHECK (std::isfinite (R[i]));
            // Bounded: a passive filter cannot amplify white noise beyond a
            // modest factor; anything runaway indicates instability.
            CHECK (std::abs (L[i]) < 8.0);
            CHECK (std::abs (R[i]) < 8.0);
        }
    }
}

//==============================================================================
TEAL_TEST (filter_channels_are_independent)
{
    // Verify left/right have separate state: process only a left impulse and
    // confirm the right channel stays silent.
    FilterStage::Params p;
    p.hpfOn = true; p.hpfHz = 100.0;
    auto fs = makeStage (p);

    std::vector<double> L (64, 0.0), R (64, 0.0);
    L[0] = 1.0; // impulse on left only

    fs.process (L.data(), R.data(), 64);

    for (int i = 0; i < 64; ++i)
        CHECK (R[i] == 0.0);

    // Left must have a non-trivial response (impulse smeared by the filter).
    double energy = 0.0;
    for (int i = 0; i < 64; ++i) energy += L[i] * L[i];
    CHECK (energy > 0.0);
}

int main() { return ::tealtest::runAll(); }
