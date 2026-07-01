/*
    Tests for HarmonicExciter.h — added even/odd harmonic generation, parallel
    mix, tone tilt of the generated harmonics, level-preserving even/odd blend,
    passthrough and numerical stability.
*/

#include "TestHarness.h"
#include "../Source/dsp/HarmonicExciter.h"

using namespace teal;

//==============================================================================
// Helper: run a mono sine through the exciter and return the FFT magnitude
// spectrum. The exciter is stereo/in-place, so we duplicate into L and R and
// analyse the left channel. State is primed for several blocks first so the
// oversampler/DC blocker/shelf transients settle.
//==============================================================================
static void analyseSpectrum (HarmonicExciter& ex, double freq, double sr,
                             int fftOrder, std::vector<double>& magOut,
                             double amp = 0.4)
{
    RealFFT fft (fftOrder);
    const int n = fft.size();

    // Put the analysis frequency on an exact bin centre for coherent capture.
    const double binFreq = std::round (freq * n / sr) * sr / n;

    std::vector<double> l (n), r (n), in (n);

    // Prime: push a few blocks of the signal to flush start-up transients.
    for (int pass = 0; pass < 4; ++pass)
    {
        for (int i = 0; i < n; ++i)
        {
            const double s = amp * std::sin (kTwoPi * binFreq * i / sr);
            l[(size_t) i] = s; r[(size_t) i] = s;
        }
        ex.process (l.data(), r.data(), n);
    }

    // Capture block.
    for (int i = 0; i < n; ++i)
    {
        const double s = amp * std::sin (kTwoPi * binFreq * i / sr);
        l[(size_t) i] = s; r[(size_t) i] = s;
    }
    ex.process (l.data(), r.data(), n);

    // Hann window before the FFT to control leakage.
    for (int i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (kTwoPi * i / (n - 1));
        in[(size_t) i] = l[(size_t) i] * w;
    }
    magOut.assign ((size_t) (n / 2), 0.0);
    fft.magnitude (in.data(), magOut.data());
}

// Sum magnitude^2 energy in a small window of bins around a target frequency.
static double energyAt (const std::vector<double>& mag, double freq, double sr,
                        int n, int halfWidth = 2)
{
    const int bin = (int) std::round (freq * n / sr);
    double e = 0.0;
    for (int k = bin - halfWidth; k <= bin + halfWidth; ++k)
        if (k >= 0 && k < (int) mag.size())
            e += mag[(size_t) k] * mag[(size_t) k];
    return e;
}

//==============================================================================

TEAL_TEST (exciter_off_is_passthrough)
{
    HarmonicExciter ex; ex.prepare (48000.0, 512);
    HarmonicExciter::Params p; p.on = false; p.even = 1.0; p.odd = 1.0; p.drive = 1.0;
    ex.setParams (p);

    Xorshift rng (7);
    double maxDiff = 0.0;
    for (int blk = 0; blk < 8; ++blk)
    {
        double l[64], r[64], lo[64], ro[64];
        for (int i = 0; i < 64; ++i)
        {
            l[i] = lo[i] = rng.nextBipolar() * 0.5;
            r[i] = ro[i] = rng.nextBipolar() * 0.5;
        }
        ex.process (l, r, 64);
        for (int i = 0; i < 64; ++i)
        {
            maxDiff = std::max (maxDiff, std::abs (l[i] - lo[i]));
            maxDiff = std::max (maxDiff, std::abs (r[i] - ro[i]));
        }
    }
    CHECK_MSG (maxDiff == 0.0, "on=false must be a bit-exact passthrough");
}

TEAL_TEST (exciter_mix_zero_is_dry)
{
    HarmonicExciter ex; ex.prepare (48000.0, 512);
    HarmonicExciter::Params p; p.on = true; p.even = 1.0; p.odd = 1.0;
    p.drive = 1.0; p.mix = 0.0;
    ex.setParams (p);

    Xorshift rng (11);
    double maxDiff = 0.0;
    for (int blk = 0; blk < 8; ++blk)
    {
        double l[64], r[64], lo[64], ro[64];
        for (int i = 0; i < 64; ++i)
        {
            l[i] = lo[i] = rng.nextBipolar() * 0.5;
            r[i] = ro[i] = rng.nextBipolar() * 0.5;
        }
        ex.process (l, r, 64);
        for (int i = 0; i < 64; ++i)
        {
            maxDiff = std::max (maxDiff, std::abs (l[i] - lo[i]));
            maxDiff = std::max (maxDiff, std::abs (r[i] - ro[i]));
        }
    }
    CHECK_MSG (maxDiff == 0.0, "mix=0 must leave the dry signal untouched");
}

TEAL_TEST (exciter_even_creates_second_harmonic)
{
    const double sr = 48000.0, f = 1000.0;
    const int order = 14; // 16384
    const int n = 1 << order;

    // Baseline: odd-only should generate little 2nd-harmonic energy.
    HarmonicExciter exOdd; exOdd.prepare (sr, n);
    { HarmonicExciter::Params p; p.on = true; p.even = 0.0; p.odd = 1.0;
      p.drive = 1.0; p.mix = 1.0; p.blend = 1.0; exOdd.setParams (p); }
    std::vector<double> magOdd;
    analyseSpectrum (exOdd, f, sr, order, magOdd);

    // Even-only should generate strong 2nd-harmonic energy.
    HarmonicExciter exEven; exEven.prepare (sr, n);
    { HarmonicExciter::Params p; p.on = true; p.even = 1.0; p.odd = 0.0;
      p.drive = 1.0; p.mix = 1.0; p.blend = -1.0; exEven.setParams (p); }
    std::vector<double> magEven;
    analyseSpectrum (exEven, f, sr, order, magEven);

    const double e2_even = energyAt (magEven, 2.0 * f, sr, n);
    const double e2_odd  = energyAt (magOdd,  2.0 * f, sr, n);

    CHECK_MSG (e2_even > 1.0e-8, "even path must inject audible 2nd-harmonic energy");
    CHECK_MSG (e2_even > e2_odd * 50.0, "even path must dominate odd path at 2f");
}

TEAL_TEST (exciter_odd_creates_third_harmonic)
{
    const double sr = 48000.0, f = 1000.0;
    const int order = 14;
    const int n = 1 << order;

    // Even-only baseline: little 3rd-harmonic energy.
    HarmonicExciter exEven; exEven.prepare (sr, n);
    { HarmonicExciter::Params p; p.on = true; p.even = 1.0; p.odd = 0.0;
      p.drive = 1.0; p.mix = 1.0; p.blend = -1.0; exEven.setParams (p); }
    std::vector<double> magEven;
    analyseSpectrum (exEven, f, sr, order, magEven);

    // Odd-only: strong 3rd-harmonic energy.
    HarmonicExciter exOdd; exOdd.prepare (sr, n);
    { HarmonicExciter::Params p; p.on = true; p.even = 0.0; p.odd = 1.0;
      p.drive = 1.0; p.mix = 1.0; p.blend = 1.0; exOdd.setParams (p); }
    std::vector<double> magOdd;
    analyseSpectrum (exOdd, f, sr, order, magOdd);

    const double e3_odd  = energyAt (magOdd,  3.0 * f, sr, n);
    const double e3_even = energyAt (magEven, 3.0 * f, sr, n);

    CHECK_MSG (e3_odd > 1.0e-8, "odd path must inject audible 3rd-harmonic energy");
    CHECK_MSG (e3_odd > e3_even * 20.0, "odd path must dominate even path at 3f");
}

TEAL_TEST (exciter_blend_shifts_even_odd_ratio)
{
    const double sr = 48000.0, f = 1000.0;
    const int order = 14;
    const int n = 1 << order;

    // Both amounts fully up; sweep blend. Measure the 2f/3f energy ratio.
    auto ratioAtBlend = [&] (double blend)
    {
        HarmonicExciter ex; ex.prepare (sr, n);
        HarmonicExciter::Params p; p.on = true; p.even = 1.0; p.odd = 1.0;
        p.drive = 1.0; p.mix = 1.0; p.blend = blend;
        ex.setParams (p);
        std::vector<double> mag;
        analyseSpectrum (ex, f, sr, order, mag);
        const double e2 = energyAt (mag, 2.0 * f, sr, n);
        const double e3 = energyAt (mag, 3.0 * f, sr, n);
        return e2 / (e3 + 1.0e-20);
    };

    const double rEven = ratioAtBlend (-1.0); // even-biased -> high 2f/3f ratio
    const double rMid  = ratioAtBlend ( 0.0);
    const double rOdd  = ratioAtBlend (+1.0); // odd-biased  -> low 2f/3f ratio

    CHECK_MSG (rEven > rMid, "blend toward even must raise 2f/3f ratio");
    CHECK_MSG (rMid  > rOdd, "blend toward odd must lower 2f/3f ratio");
}

TEAL_TEST (exciter_tone_shifts_harmonic_balance)
{
    // Tone tilts the generated harmonics. Feed odd drive; compare the 3rd
    // harmonic (3 kHz) energy under a low-focus tone vs a high-focus tone.
    // The 3 kHz component sits above the shelf crossover, so high-focus (+1)
    // should boost it relative to low-focus (-1).
    const double sr = 48000.0, f = 1000.0;
    const int order = 14;
    const int n = 1 << order;

    auto energyAtTone = [&] (double tone)
    {
        HarmonicExciter ex; ex.prepare (sr, n);
        HarmonicExciter::Params p; p.on = true; p.even = 0.0; p.odd = 1.0;
        p.drive = 1.0; p.mix = 1.0; p.blend = 1.0; p.tone = tone;
        ex.setParams (p);
        std::vector<double> mag;
        analyseSpectrum (ex, f, sr, order, mag);
        return energyAt (mag, 3.0 * f, sr, n); // 3 kHz, above high-shelf corner
    };

    const double eLow  = energyAtTone (-1.0); // low focus -> high content cut
    const double eHigh = energyAtTone (+1.0); // high focus -> high content boosted

    CHECK_MSG (eHigh > eLow * 1.5,
               "high-focus tone must raise upper-harmonic (3 kHz) energy vs low-focus");
}

TEAL_TEST (exciter_bounded_no_nan_under_noise)
{
    HarmonicExciter ex; ex.prepare (48000.0, 512);
    HarmonicExciter::Params p; p.on = true; p.even = 1.0; p.odd = 1.0;
    p.drive = 1.0; p.mix = 1.0; p.tone = 0.5; p.blend = 0.3;
    ex.setParams (p);

    Xorshift rng (5);
    double peak = 0.0;
    bool finite = true;
    for (int blk = 0; blk < 300; ++blk)
    {
        double l[128], r[128];
        for (int i = 0; i < 128; ++i)
        {
            l[i] = rng.nextBipolar();     // full-scale noise
            r[i] = rng.nextBipolar();
        }
        ex.process (l, r, 128);
        for (int i = 0; i < 128; ++i)
        {
            if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) finite = false;
            peak = std::max (peak, std::abs (l[i]));
            peak = std::max (peak, std::abs (r[i]));
        }
    }
    CHECK_MSG (finite, "output must never be NaN/Inf under full-scale noise");
    CHECK_MSG (peak < 20.0, "output must stay bounded under full-scale noise");
}

TEAL_TEST (exciter_more_drive_more_harmonics)
{
    const double sr = 48000.0, f = 1000.0;
    const int order = 14;
    const int n = 1 << order;

    auto harmEnergyAtDrive = [&] (double drive)
    {
        HarmonicExciter ex; ex.prepare (sr, n);
        HarmonicExciter::Params p; p.on = true; p.even = 1.0; p.odd = 1.0;
        p.drive = drive; p.mix = 1.0; p.blend = 0.0;
        ex.setParams (p);
        std::vector<double> mag;
        analyseSpectrum (ex, f, sr, order, mag);
        return energyAt (mag, 2.0 * f, sr, n) + energyAt (mag, 3.0 * f, sr, n);
    };

    const double low  = harmEnergyAtDrive (0.2);
    const double high = harmEnergyAtDrive (1.0);
    CHECK_MSG (high > low, "more drive must generate more harmonic energy");
}

TEAL_TEST (exciter_latency_matches_oversampler)
{
    HarmonicExciter ex; ex.prepare (48000.0, 512);
    // 4x oversampled generators -> nonzero, but within the strip's budget.
    CHECK (ex.latencySamples() > 0.0);
    CHECK (ex.latencySamples() < 128.0);
}

int main() { return ::tealtest::runAll(); }
