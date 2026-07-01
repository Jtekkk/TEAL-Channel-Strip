/*
    Tests for the support DSP modules: Tmt.h, NoiseGen.h, Metering.h.
*/

#include "TestHarness.h"
#include "../Source/dsp/Tmt.h"
#include "../Source/dsp/NoiseGen.h"
#include "../Source/dsp/Metering.h"

using namespace teal;

//==============================================================================
// TMT
//==============================================================================

TEAL_TEST (tmt_deterministic_and_bounded)
{
    TmtBank a, b;
    a.setBaseSeed (1234); b.setBaseSeed (1234);
    for (int i = 0; i < TmtBank::kNumProfiles; ++i)
    {
        auto ta = a.get (i);
        auto tb = b.get (i);
        CHECK (ta.gainTrimDb == tb.gainTrimDb);
        CHECK (ta.freqTrimRatio == tb.freqTrimRatio);
        // realistic bounds
        CHECK (ta.freqTrimRatio > 0.96 && ta.freqTrimRatio < 1.04);
        CHECK (ta.satTrimRatio  > 0.79 && ta.satTrimRatio  < 1.21);
        CHECK (std::abs (ta.gainTrimDb) <= 0.5);
    }
}

TEAL_TEST (tmt_profiles_differ)
{
    TmtBank bank; bank.setBaseSeed (42);
    // Different profiles should not all be identical.
    int distinct = 0;
    auto ref = bank.get (0);
    for (int i = 1; i < 16; ++i)
        if (bank.get (i).gainTrimDb != ref.gainTrimDb) ++distinct;
    CHECK (distinct >= 12);
}

TEAL_TEST (tmt_depth_zero_is_matched)
{
    TmtBank bank; bank.setBaseSeed (7); bank.setDepth (0.0);
    for (int i = 0; i < 8; ++i)
    {
        auto t = bank.get (i);
        CHECK_CLOSE (t.gainTrimDb, 0.0, 1.0e-12);
        CHECK_CLOSE (t.freqTrimRatio, 1.0, 1.0e-12);
        CHECK_CLOSE (t.satTrimRatio, 1.0, 1.0e-12);
    }
}

TEAL_TEST (tmt_depth_scales_spread)
{
    TmtBank full, half;
    full.setBaseSeed (99); full.setDepth (1.0);
    half.setBaseSeed (99); half.setDepth (0.5);
    double sf = 0.0, sh = 0.0;
    for (int i = 0; i < 32; ++i)
    {
        sf += std::abs (full.get (i).gainTrimDb);
        sh += std::abs (half.get (i).gainTrimDb);
    }
    CHECK (sf > sh); // less depth => smaller spread
}

//==============================================================================
// NoiseGen
//==============================================================================

TEAL_TEST (noise_off_is_silent)
{
    NoiseGen ng; ng.prepare (48000.0);
    NoiseGen::Params p; p.on = false; p.level = 1.0;
    ng.setParams (p);
    std::vector<double> l (256, 0.0), r (256, 0.0);
    ng.process (l.data(), r.data(), 256);
    double e = 0.0; for (double v : l) e += std::abs (v);
    CHECK (e == 0.0);
}

TEAL_TEST (noise_adds_low_level_texture)
{
    NoiseGen ng; ng.prepare (48000.0);
    NoiseGen::Params p; p.on = true; p.level = 1.0;
    ng.setParams (p);
    const int n = 48000;
    std::vector<double> l (n, 0.0), r (n, 0.0);
    ng.process (l.data(), r.data(), n);
    double ms = 0.0; for (double v : l) ms += v * v; ms /= n;
    const double rms = std::sqrt (ms);
    const double db = gainToDb (rms);
    CHECK_MSG (db < -30.0, "V-gain noise should be a subtle floor, not loud");
    CHECK_MSG (db > -90.0, "at full level it should still be audible texture");
    // L and R decorrelated -> not identical
    CHECK (l[1000] != r[1000]);
}

TEAL_TEST (noise_deterministic_with_seed)
{
    NoiseGen a, b;
    a.prepare (48000.0, 777); b.prepare (48000.0, 777);
    NoiseGen::Params p; p.on = true; p.level = 0.7; a.setParams (p); b.setParams (p);
    std::vector<double> la (64, 0.0), ra (64, 0.0), lb (64, 0.0), rb (64, 0.0);
    a.process (la.data(), ra.data(), 64);
    b.process (lb.data(), rb.data(), 64);
    for (int i = 0; i < 64; ++i) CHECK (la[i] == lb[i]);
}

//==============================================================================
// Metering
//==============================================================================

TEAL_TEST (peakmeter_tracks_and_overloads)
{
    PeakMeter m; m.prepare (48000.0);
    for (int i = 0; i < 1000; ++i) m.process (0.5);
    CHECK_CLOSE (m.getPeak(), 0.5, 1.0e-9);
    CHECK (! m.isOverload());
    m.process (1.5);
    CHECK (m.isOverload());
    CHECK_CLOSE (m.getPeakDb(), gainToDb (1.5), 1.0e-9);
    m.clearOverload();
    CHECK (! m.isOverload());
}

TEAL_TEST (peakmeter_decays)
{
    PeakMeter m; m.prepare (48000.0);
    m.process (1.0);
    const double afterHit = m.getPeak();
    for (int i = 0; i < 48000 * 3; ++i) m.process (0.0);
    CHECK (m.getPeak() < afterHit * 0.5); // has fallen back
}

TEAL_TEST (ppm_reference_and_reading)
{
    PpmMeter m; m.prepare (48000.0);
    CHECK_CLOSE (m.getReferenceDbfs(), PpmMeter::kDefaultRefDbfs, 1.0e-12);
    // Feed a -20 dBFS sine; PPM should read near 0 relative to a -20 dBFS ref.
    const double amp = dbToGain (-20.0);
    for (int i = 0; i < 48000; ++i)
        m.process (amp * std::sin (kTwoPi * 1000.0 * i / 48000.0));
    CHECK_CLOSE (m.getDbRelative(), 0.0, 1.5);
    m.setReferenceDbfs (-18.0);
    CHECK_CLOSE (m.getReferenceDbfs(), -18.0, 1e-12);
    m.resetReferenceToDefault();
    CHECK_CLOSE (m.getReferenceDbfs(), -20.0, 1e-12);
}

TEAL_TEST (vu_integration_reads_rms)
{
    VuMeter m; m.prepare (48000.0);
    // 0 VU default = -10 dBFS. Feed a -10 dBFS RMS sine (amp = sqrt(2)*10^(-10/20)).
    const double rmsTarget = dbToGain (-10.0);
    const double amp = rmsTarget * kSqrt2;
    for (int i = 0; i < 48000 * 2; ++i)
        m.process (amp * std::sin (kTwoPi * 1000.0 * i / 48000.0));
    CHECK_CLOSE (m.getVu(), 0.0, 0.5);
}

TEAL_TEST (gr_meter_grabs_and_recovers)
{
    GainReductionMeter m; m.prepare (48000.0);
    // Apply -6 dB GR for a while.
    for (int i = 0; i < 4800; ++i) m.push (-6.0);
    CHECK_CLOSE (m.getGrDb(), -6.0, 0.3);
    // Release back to 0.
    for (int i = 0; i < 48000; ++i) m.push (0.0);
    CHECK (m.getGrDb() > -0.5);
}

int main() { return ::tealtest::runAll(); }
