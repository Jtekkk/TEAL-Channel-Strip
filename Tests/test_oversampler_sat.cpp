/*
    Tests for Oversampler.h and Saturation.h.
*/

#include "TestHarness.h"
#include "../Source/dsp/Oversampler.h"
#include "../Source/dsp/Saturation.h"

using namespace teal;

// Measure THD of a processed sine using the FFT: ratio of harmonic energy to
// fundamental energy, referred to dB.
static double measureThdDb (std::function<double(double)> proc, double freq, double sr)
{
    RealFFT fft (13); // 8192
    const int n = fft.size();
    std::vector<double> in (n), mag (n / 2);
    // Warm up state, then capture a coherent block (freq on a bin centre).
    const double binFreq = std::round (freq * n / sr) * sr / n;
    for (int i = 0; i < n; ++i)
        proc (0.0);
    for (int i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (kTwoPi * i / (n - 1)); // Hann
        in[i] = proc (0.5 * std::sin (kTwoPi * binFreq * i / sr)) * w;
    }
    fft.magnitude (in.data(), mag.data());
    const int fundBin = (int) std::round (binFreq * n / sr);
    double fund = 0.0, harm = 0.0;
    for (int k = 2; k < n / 2; ++k)
    {
        const double m2 = mag[k] * mag[k];
        // Fundamental +/- leakage bins.
        if (std::abs (k - fundBin) <= 2) fund += m2;
        else if (k > fundBin)            harm += m2;
    }
    if (fund <= 0.0) return -200.0;
    return 10.0 * std::log10 (harm / fund);
}

TEAL_TEST (oversampler_identity_passthrough)
{
    // With an identity functor the OS chain should reconstruct a low-freq sine
    // with small error and near-unity gain.
    Oversampler os; os.setFactor (2);
    const double sr = 48000.0, freq = 500.0;
    double maxOut = 0.0;
    // prime
    for (int i = 0; i < 4096; ++i)
        os.processSample (std::sin (kTwoPi * freq * i / sr), [] (double v) { return v; });
    for (int i = 0; i < 4096; ++i)
    {
        const double y = os.processSample (std::sin (kTwoPi * freq * i / sr), [] (double v) { return v; });
        maxOut = std::max (maxOut, std::abs (y));
    }
    CHECK_CLOSE (maxOut, 1.0, 0.05);
}

TEAL_TEST (oversampler_factors_and_latency)
{
    Oversampler os;
    os.setFactor (1); CHECK (os.factor() == 1); CHECK (os.latencySamples() == 0.0);
    os.setFactor (2); CHECK (os.factor() == 2); CHECK (os.latencySamples() > 0.0);
    os.setFactor (4); CHECK (os.factor() == 4);
    CHECK (os.latencySamples() < 128.0); // strip latency budget
}

TEAL_TEST (saturator_clean_when_low_thd)
{
    Saturator sat; sat.prepare (48000.0, 2);
    sat.setThdDb (-120.0); // clean
    const double thd = measureThdDb ([&] (double x) { return sat.process (x); }, 1000.0, 48000.0);
    CHECK_MSG (thd < -80.0, "clean setting should have very low THD");
}

TEAL_TEST (saturator_adds_harmonics_when_driven)
{
    Saturator sat; sat.prepare (48000.0, 4);
    sat.setThdDb (-32.0); // aggressive
    const double thd = measureThdDb ([&] (double x) { return sat.process (x); }, 1000.0, 48000.0);
    CHECK_MSG (thd > -45.0, "driven setting should produce measurable harmonics");
    CHECK_MSG (thd < 0.0, "should not be pure noise / unstable");
}

TEAL_TEST (saturator_thd_is_monotonic)
{
    auto thdAt = [] (double dB)
    {
        Saturator sat; sat.prepare (48000.0, 4);
        sat.setThdDb (dB);
        return measureThdDb ([&] (double x) { return sat.process (x); }, 1000.0, 48000.0);
    };
    const double low  = thdAt (-100.0);
    const double mid  = thdAt (-60.0);
    const double high = thdAt (-35.0);
    CHECK (mid > low);
    CHECK (high > mid);
}

TEAL_TEST (saturator_bounded_output)
{
    Saturator sat; sat.prepare (48000.0, 4);
    sat.setThdDb (-30.0);
    Xorshift rng (5);
    double peak = 0.0;
    for (int i = 0; i < 96000; ++i)
        peak = std::max (peak, std::abs (sat.process (rng.nextBipolar())));
    CHECK (peak < 4.0);
}

int main() { return ::tealtest::runAll(); }
