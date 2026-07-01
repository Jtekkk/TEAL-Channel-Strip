/*
    Unit tests for dsp/Core.h — the shared DSP foundation.
*/

#include "TestHarness.h"
#include "../Source/dsp/Core.h"

using namespace teal;

TEAL_TEST (core_db_gain_roundtrip)
{
    for (double dB : { -60.0, -24.0, -6.0, 0.0, 6.0, 12.0, 18.0 })
        CHECK_CLOSE (gainToDb (dbToGain (dB)), dB, 1.0e-9);

    CHECK_CLOSE (dbToGain (0.0), 1.0, 1.0e-12);
    CHECK_CLOSE (dbToGain (-6.0206), 0.5, 1.0e-4);
    CHECK (dbToGain (-200.0) == 0.0); // floored
}

TEAL_TEST (core_flush_denormals)
{
    CHECK (flush (1.0e-30) == 0.0);
    CHECK (flush (-1.0e-30) == 0.0);
    CHECK (flush (0.5) == 0.5);
    CHECK (flush (std::numeric_limits<double>::quiet_NaN()) == 0.0);
    CHECK (flush (std::numeric_limits<double>::infinity()) == 0.0);
}

TEAL_TEST (core_log_mapping)
{
    CHECK_CLOSE (normToLog (0.0, 20.0, 20000.0), 20.0, 1.0e-9);
    CHECK_CLOSE (normToLog (1.0, 20.0, 20000.0), 20000.0, 1.0e-6);
    // midpoint is geometric mean
    CHECK_CLOSE (normToLog (0.5, 20.0, 20000.0), std::sqrt (20.0 * 20000.0), 1.0e-6);
    CHECK_CLOSE (logToNorm (normToLog (0.37, 20.0, 20000.0), 20.0, 20000.0), 0.37, 1.0e-9);
}

TEAL_TEST (core_smoothed_value_ramps)
{
    SmoothedValue s;
    s.reset (48000.0, 0.01); // 10 ms ramp -> 480 steps
    s.setImmediate (0.0);
    s.setTarget (1.0);
    CHECK (s.isSmoothing());
    double v = 0.0;
    for (int i = 0; i < 480; ++i)
        v = s.next();
    CHECK_CLOSE (v, 1.0, 1.0e-9);
    CHECK (! s.isSmoothing());
    // monotonic increase
    s.setImmediate (0.0); s.setTarget (1.0);
    double prev = -1.0;
    for (int i = 0; i < 480; ++i) { double c = s.next(); CHECK (c >= prev); prev = c; }
}

TEAL_TEST (core_biquad_lowpass_dc_gain)
{
    // A low-pass should pass DC (gain 1) and attenuate high frequency.
    auto c = BiquadCoeffs::lowpass (1000.0, 48000.0, kInvSqrt2);
    Biquad b; b.setCoeffs (c);
    CHECK_CLOSE (b.magnitudeAt (10.0, 48000.0), 1.0, 0.02);
    CHECK (b.magnitudeAt (12000.0, 48000.0) < 0.2);
}

TEAL_TEST (core_biquad_highpass_blocks_dc)
{
    auto c = BiquadCoeffs::highpass (1000.0, 48000.0, kInvSqrt2);
    Biquad b; b.setCoeffs (c);
    CHECK (b.magnitudeAt (10.0, 48000.0) < 0.05);
    CHECK_CLOSE (b.magnitudeAt (20000.0, 48000.0), 1.0, 0.05);
}

TEAL_TEST (core_biquad_peak_gain)
{
    // A +6 dB peak at 1 kHz should read ~6 dB at centre, ~0 dB far away.
    auto c = BiquadCoeffs::peak (1000.0, 48000.0, 2.0, 6.0);
    Biquad b; b.setCoeffs (c);
    CHECK_CLOSE (gainToDb (b.magnitudeAt (1000.0, 48000.0)), 6.0, 0.1);
    CHECK_CLOSE (gainToDb (b.magnitudeAt (60.0, 48000.0)), 0.0, 0.3);
}

TEAL_TEST (core_biquad_shelf_gain)
{
    auto lo = BiquadCoeffs::lowShelf (200.0, 48000.0, kInvSqrt2, 6.0);
    Biquad b; b.setCoeffs (lo);
    CHECK_CLOSE (gainToDb (b.magnitudeAt (20.0, 48000.0)), 6.0, 0.2);
    CHECK_CLOSE (gainToDb (b.magnitudeAt (18000.0, 48000.0)), 0.0, 0.2);

    auto hi = BiquadCoeffs::highShelf (5000.0, 48000.0, kInvSqrt2, -6.0);
    Biquad h; h.setCoeffs (hi);
    CHECK_CLOSE (gainToDb (h.magnitudeAt (20000.0, 48000.0)), -6.0, 0.3);
    CHECK_CLOSE (gainToDb (h.magnitudeAt (100.0, 48000.0)), 0.0, 0.2);
}

TEAL_TEST (core_biquad_processing_stable)
{
    // Feed white noise through an aggressive filter and confirm no blow-up.
    auto c = BiquadCoeffs::lowpass (500.0, 48000.0, 8.0);
    Biquad b; b.setCoeffs (c); b.reset();
    Xorshift rng (123);
    double peak = 0.0;
    for (int i = 0; i < 96000; ++i)
        peak = std::max (peak, std::abs (b.process (rng.nextBipolar())));
    CHECK (peak < 20.0);
    CHECK (peak > 0.0);
}

TEAL_TEST (core_envelope_follower_tracks)
{
    EnvelopeFollower env;
    env.prepare (48000.0);
    env.setAttack (0.001);
    env.setRelease (0.100);
    env.setMode (EnvelopeFollower::Mode::Peak);
    // Sustained level 0.5 -> envelope approaches 0.5.
    double v = 0.0;
    for (int i = 0; i < 4800; ++i)
        v = env.process (0.5);
    CHECK_CLOSE (v, 0.5, 0.01);
    // After exactly one release time constant (100 ms) the envelope should sit
    // near 1/e of its starting value (~0.184), confirming the release rate.
    for (int i = 0; i < 4800; ++i)
        v = env.process (0.0);
    CHECK_CLOSE (v, 0.5 / std::exp (1.0), 0.02);
    // After several more time constants it should be essentially zero.
    for (int i = 0; i < 24000; ++i)
        v = env.process (0.0);
    CHECK (v < 0.01);
}

TEAL_TEST (core_dcblocker_removes_dc)
{
    DcBlocker dc; dc.prepare (48000.0);
    double last = 0.0;
    for (int i = 0; i < 48000; ++i)
        last = dc.process (0.7); // constant DC
    CHECK (std::abs (last) < 0.01);
}

TEAL_TEST (core_rng_reproducible)
{
    Xorshift a (42), b (42);
    for (int i = 0; i < 1000; ++i)
        CHECK (a.nextU32() == b.nextU32());

    Xorshift g (7);
    double mean = 0.0; int N = 100000;
    for (int i = 0; i < N; ++i) mean += g.nextGaussian();
    mean /= N;
    CHECK (std::abs (mean) < 0.05); // ~zero mean
}

TEAL_TEST (core_fft_roundtrip)
{
    RealFFT fft (8); // size 256
    const int n = fft.size();
    std::vector<double> re (n), im (n), r0 (n);
    Xorshift rng (99);
    for (int i = 0; i < n; ++i) { re[i] = rng.nextBipolar(); r0[i] = re[i]; im[i] = 0.0; }
    fft.transform (re.data(), im.data(), false);
    fft.transform (re.data(), im.data(), true);
    for (int i = 0; i < n; ++i)
        CHECK_CLOSE (re[i], r0[i], 1.0e-9);
}

TEAL_TEST (core_fft_detects_tone)
{
    RealFFT fft (10); // 1024
    const int n = fft.size();
    const double sr = 48000.0;
    const double freq = sr * 32.0 / n; // exactly bin 32
    std::vector<double> in (n), mag (n / 2);
    for (int i = 0; i < n; ++i)
        in[i] = std::sin (kTwoPi * freq * i / sr);
    fft.magnitude (in.data(), mag.data());
    int peakBin = 0; double peak = 0.0;
    for (int k = 0; k < n / 2; ++k)
        if (mag[k] > peak) { peak = mag[k]; peakBin = k; }
    CHECK (peakBin == 32);
    CHECK_CLOSE (peak, 1.0, 0.05); // unit-amplitude sine
}

int main()
{
    return ::tealtest::runAll();
}
