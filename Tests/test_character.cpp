/*
    Tests for CharacterGenerator.h — tape/vinyl/tube/radio/hum coloration,
    noise floor, band-limiting, pitch modulation, passthrough and stability.
*/

#include "TestHarness.h"
#include "../Source/dsp/CharacterGenerator.h"

using namespace teal;

static double rms (const std::vector<double>& v)
{
    double s = 0.0; for (double x : v) s += x * x;
    return std::sqrt (s / (double) v.size());
}

// Run a mono sine through the (stereo, in-place) generator; return left channel.
static void runSine (CharacterGenerator& cg, double freq, double sr, double amp,
                     std::vector<double>& outL, int n, int primeBlocks = 3)
{
    std::vector<double> l (n), r (n);
    for (int pass = 0; pass < primeBlocks; ++pass)
    {
        for (int i = 0; i < n; ++i) { const double s = amp * std::sin (kTwoPi * freq * i / sr); l[i] = s; r[i] = s; }
        cg.process (l.data(), r.data(), n);
    }
    for (int i = 0; i < n; ++i) { const double s = amp * std::sin (kTwoPi * freq * i / sr); l[i] = s; r[i] = s; }
    cg.process (l.data(), r.data(), n);
    outL = l;
}

static double bandEnergy (const std::vector<double>& x, double freq, double sr, int order)
{
    RealFFT fft (order);
    const int n = fft.size();
    std::vector<double> in (n, 0.0), mag (n / 2, 0.0);
    const int take = std::min ((int) x.size(), n);
    for (int i = 0; i < take; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (kTwoPi * i / (n - 1));
        in[i] = x[i] * w;
    }
    fft.magnitude (in.data(), mag.data());
    const int bin = (int) std::round (freq * n / sr);
    double e = 0.0;
    for (int k = std::max (0, bin - 2); k <= std::min (n / 2 - 1, bin + 2); ++k)
        e += mag[k] * mag[k];
    return e;
}

TEAL_TEST (character_off_is_passthrough)
{
    CharacterGenerator cg; cg.prepare (48000.0, 512);
    CharacterGenerator::Params p; p.on = false; p.source = CharacterGenerator::Source::Tape;
    p.wow = 1.0; p.noise = 1.0; p.hiss = 1.0; cg.setParams (p);

    Xorshift rng (3);
    double maxDiff = 0.0;
    for (int blk = 0; blk < 8; ++blk)
    {
        double l[64], r[64], lo[64], ro[64];
        for (int i = 0; i < 64; ++i) { l[i]=lo[i]=rng.nextBipolar()*0.5; r[i]=ro[i]=rng.nextBipolar()*0.5; }
        cg.process (l, r, 64);
        for (int i = 0; i < 64; ++i)
        {
            maxDiff = std::max (maxDiff, std::abs (l[i]-lo[i]));
            maxDiff = std::max (maxDiff, std::abs (r[i]-ro[i]));
        }
    }
    CHECK_MSG (maxDiff == 0.0, "on=false must be bit-exact passthrough");
}

TEAL_TEST (character_mix_zero_is_dry)
{
    CharacterGenerator cg; cg.prepare (48000.0, 512);
    CharacterGenerator::Params p; p.on = true; p.mix = 0.0;
    p.source = CharacterGenerator::Source::Tube; p.noise = 1.0; cg.setParams (p);

    Xorshift rng (9);
    double maxDiff = 0.0;
    for (int blk = 0; blk < 8; ++blk)
    {
        double l[64], r[64], lo[64], ro[64];
        for (int i = 0; i < 64; ++i) { l[i]=lo[i]=rng.nextBipolar()*0.5; r[i]=ro[i]=rng.nextBipolar()*0.5; }
        cg.process (l, r, 64);
        for (int i = 0; i < 64; ++i)
        {
            maxDiff = std::max (maxDiff, std::abs (l[i]-lo[i]));
            maxDiff = std::max (maxDiff, std::abs (r[i]-ro[i]));
        }
    }
    CHECK_MSG (maxDiff == 0.0, "mix=0 must leave the dry signal untouched");
}

TEAL_TEST (character_hum_injects_tone)
{
    const double sr = 48000.0; const int order = 14; const int n = 1 << order;
    CharacterGenerator cg; cg.prepare (sr, n);
    CharacterGenerator::Params p; p.on = true; p.source = CharacterGenerator::Source::Hum;
    p.humHz = 60.0; p.noise = 0.5; p.mix = 1.0; p.blend = 0.3; // artefact-biased
    cg.setParams (p);

    // Silent input so we measure only the generated hum.
    std::vector<double> l (n, 0.0), r (n, 0.0);
    for (int pass = 0; pass < 2; ++pass) { std::fill (l.begin(), l.end(), 0.0); std::fill (r.begin(), r.end(), 0.0); cg.process (l.data(), r.data(), n); }
    std::fill (l.begin(), l.end(), 0.0); std::fill (r.begin(), r.end(), 0.0);
    cg.process (l.data(), r.data(), n);

    const double e60  = bandEnergy (l, 60.0, sr, order);
    const double e500 = bandEnergy (l, 500.0, sr, order);
    CHECK_MSG (e60 > 1.0e-9, "Hum source must inject energy at the mains frequency");
    CHECK_MSG (e60 > e500 * 10.0, "hum energy must concentrate at 60 Hz, not broadband");
}

TEAL_TEST (character_radio_band_limits)
{
    const double sr = 48000.0; const int order = 14; const int n = 1 << order;
    auto energyThrough = [&] (double freq)
    {
        CharacterGenerator cg; cg.prepare (sr, n);
        CharacterGenerator::Params p; p.on = true; p.source = CharacterGenerator::Source::Radio;
        p.mix = 1.0; p.blend = 1.0; p.noise = 0.0; cg.setParams (p);
        std::vector<double> out; runSine (cg, freq, sr, 0.4, out, n, 3);
        return bandEnergy (out, freq, sr, order);
    };
    const double low  = energyThrough (60.0);    // below the 300 Hz HPF
    const double mid  = energyThrough (1000.0);  // in the pass band
    const double high = energyThrough (12000.0); // above the 3.5 kHz LPF
    CHECK_MSG (mid > low * 20.0,  "radio must attenuate sub-300 Hz vs the mid band");
    CHECK_MSG (mid > high * 20.0, "radio must attenuate >3.5 kHz vs the mid band");
}

TEAL_TEST (character_noise_raises_floor_on_silence)
{
    CharacterGenerator cg; cg.prepare (48000.0, 4096);
    CharacterGenerator::Params p; p.on = true; p.source = CharacterGenerator::Source::Tape;
    p.noise = 1.0; p.mix = 1.0; p.blend = 0.0; // all artefact
    cg.setParams (p);

    const int n = 48000;
    std::vector<double> l (n, 0.0), r (n, 0.0);
    cg.process (l.data(), r.data(), n);
    const double floorRms = rms (l);
    CHECK_MSG (floorRms > 1.0e-5, "noise>0 must raise the floor on a silent input");
    CHECK_MSG (gainToDb (floorRms) < -20.0, "noise floor should be subtle, not loud");
}

TEAL_TEST (character_wow_flutter_modulates_tone)
{
    CharacterGenerator cg; cg.prepare (48000.0, 4096);
    CharacterGenerator::Params p; p.on = true; p.source = CharacterGenerator::Source::Tape;
    p.wow = 1.0; p.flutter = 1.0; p.age = 1.0; p.noise = 0.0; p.hiss = 0.0;
    p.mix = 1.0; p.blend = 1.0; cg.setParams (p);

    std::vector<double> out; runSine (cg, 1000.0, 48000.0, 0.4, out, 4096, 4);
    // Not bit-identical to the input (pitch drift present), but bounded & finite.
    double peak = 0.0; bool finite = true; bool differs = false;
    for (int i = 0; i < 4096; ++i)
    {
        const double s = 0.4 * std::sin (kTwoPi * 1000.0 * i / 48000.0);
        if (! std::isfinite (out[i])) finite = false;
        if (std::abs (out[i] - s) > 1.0e-4) differs = true;
        peak = std::max (peak, std::abs (out[i]));
    }
    CHECK (finite);
    CHECK_MSG (differs, "wow/flutter must modulate a steady tone");
    CHECK_MSG (peak < 4.0, "modulated output must stay bounded");
}

TEAL_TEST (character_bounded_no_nan_under_noise)
{
    for (auto src : { CharacterGenerator::Source::Tape, CharacterGenerator::Source::Vinyl,
                      CharacterGenerator::Source::Tube, CharacterGenerator::Source::Radio,
                      CharacterGenerator::Source::Hum })
    {
        CharacterGenerator cg; cg.prepare (44100.0, 512);
        CharacterGenerator::Params p; p.on = true; p.source = src;
        p.wow = 1.0; p.flutter = 1.0; p.bias = 0.8; p.noise = 1.0; p.hiss = 1.0;
        p.age = 1.0; p.mix = 1.0; p.blend = 0.5; cg.setParams (p);

        Xorshift rng (24);
        double peak = 0.0; bool finite = true;
        for (int blk = 0; blk < 400; ++blk)
        {
            double l[128], r[128];
            for (int i = 0; i < 128; ++i) { l[i]=rng.nextBipolar(); r[i]=rng.nextBipolar(); }
            cg.process (l, r, 128);
            for (int i = 0; i < 128; ++i)
            {
                if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) finite = false;
                peak = std::max (peak, std::max (std::abs (l[i]), std::abs (r[i])));
            }
        }
        CHECK_MSG (finite, "no NaN/Inf under full-scale noise");
        CHECK_MSG (peak < 8.0, "output bounded under full-scale noise");
    }
}

TEAL_TEST (character_transformer_changes_lowend)
{
    const double sr = 48000.0; const int order = 14; const int n = 1 << order;
    auto lowEnergy = [&] (CharacterGenerator::Xfmr x)
    {
        CharacterGenerator cg; cg.prepare (sr, n);
        CharacterGenerator::Params p; p.on = true; p.source = CharacterGenerator::Source::Tape;
        p.transformer = x; p.mix = 1.0; p.blend = 1.0; p.noise = 0.0; cg.setParams (p);
        std::vector<double> out; runSine (cg, 80.0, sr, 0.4, out, n, 3);
        return bandEnergy (out, 80.0, sr, order);
    };
    const double steel = lowEnergy (CharacterGenerator::Xfmr::Steel);
    const double iron  = lowEnergy (CharacterGenerator::Xfmr::Iron);
    CHECK_MSG (iron > steel, "Iron transformer must add more low-end weight than Steel");
}

TEAL_TEST (character_latency_within_budget)
{
    CharacterGenerator cg; cg.prepare (48000.0, 512);
    CHECK (cg.latencySamples() >= 0.0);
    CHECK (cg.latencySamples() < 128.0);
}

int main() { return ::tealtest::runAll(); }
