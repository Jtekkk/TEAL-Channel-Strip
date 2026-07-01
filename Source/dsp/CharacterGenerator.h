/*
    ==============================================================================
    TEAL Channel Strip — CharacterGenerator.h

    Adds the imperfections and colour of classic media and circuitry — the
    artefacts that make a recording feel like it passed through real gear rather
    than staying perfectly clean.

    Sources (each with its own artefact family and tonal signature):
      * Tape   — soft head saturation (odd), gentle head-bump low shelf, hiss.
      * Vinyl  — RIAA-ish tilt, surface noise + random crackle, wow/flutter.
      * Tube   — asymmetric warmth (even harmonics), bias-shifted.
      * Radio  — band-limited (~300 Hz–3.5 kHz) with light distortion.
      * Hum    — low-frequency mains hum at humHz + a couple of harmonics.

    Common controls:
      wow      — slow pitch drift (fractional-delay modulation, ~0.7 Hz)
      flutter  — fast pitch variation (~7 Hz)
      bias     — saturation bias (shifts even-harmonic content / drive response)
      noise    — generated noise-floor level (source-tinted)
      hiss     — high-frequency hiss layered on top (tape-style)
      xfmr     — modelled output transformer flavour (Steel / Nickel / Iron)
      mix      — wet/dry blend      (0 => bit-exact dry)
      blend    — coloration <-> noise/artefact balance (0 = noise, 1 = colour)
      age      — overall wear intensity, scaling all artefacts

    All internal processing is 64-bit double; the saturation stage is oversampled
    so its harmonics do not alias. Recursive state is denormal-flushed. Only
    prepare() allocates (the pitch-modulation delay lines). The noise generators
    are seeded in prepare() so a channel's character is reproducible.
    ==============================================================================
*/

#pragma once

#include "Core.h"
#include "Oversampler.h"

namespace teal
{

class CharacterGenerator
{
public:
    enum class Source { Tape, Vinyl, Tube, Radio, Hum };
    enum class Xfmr   { Steel, Nickel, Iron };

    //==========================================================================
    struct Params
    {
        bool   on = false;
        Source source = Source::Tape;
        double wow = 0.0, flutter = 0.0;   // 0..1 pitch-mod depths
        double bias = 0.5;                 // 0..1 saturation bias (0.5 neutral)
        double noise = 0.0, hiss = 0.0;    // 0..1 noise-floor / hiss levels
        Xfmr   transformer = Xfmr::Steel;
        double mix = 1.0, blend = 0.5, age = 0.0;
        double humHz = 60.0;               // mains frequency for the Hum source
    };

    //==========================================================================
    void prepare (double sampleRate, int /*maxBlockSize*/)
    {
        sr = sampleRate > 0.0 ? sampleRate : 48000.0;

        // Pitch-modulation delay lines: ~40 ms is ample for wow/flutter depth.
        delayLen = (int) std::ceil (sr * 0.04) + 4;
        for (auto& d : delay) d.assign ((size_t) delayLen, 0.0);
        writeIdx = { 0, 0 };

        for (auto& os : sat) os.setFactor (2);

        // Seed decorrelated per-channel noise (deterministic across sessions).
        rng[0].setSeed (0xC0FFEEu);
        rng[1].setSeed (0x1CEB00Du);

        centreDelay = sr * 0.010; // 10 ms nominal read offset

        reset();
        setParams (params);
    }

    void reset() noexcept
    {
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0);
        writeIdx = { 0, 0 };
        wowPhase = { 0.0, 0.35 };       // slight stereo offset
        flutterPhase = { 0.0, 1.7 };
        humPhase = 0.0;
        for (auto& b : bandHp) b.reset();
        for (auto& b : bandLp) b.reset();
        for (auto& b : xfmrShelf) b.reset();
        for (auto& b : hissHp) b.reset();
        for (auto& b : noiseTint) b.reset();
        for (auto& os : sat) os.reset();
        for (auto& d : dcBlock) d.prepare (sr, 8.0);
    }

    //==========================================================================
    void setParams (const Params& p) noexcept
    {
        params = p;

        mixN   = clampT (p.mix,   0.0, 1.0);
        blendN = clampT (p.blend, 0.0, 1.0);
        ageN   = clampT (p.age,   0.0, 1.0);
        wowN   = clampT (p.wow,   0.0, 1.0);
        flutterN = clampT (p.flutter, 0.0, 1.0);
        biasParam = (clampT (p.bias, 0.0, 1.0) - 0.5); // -0.5..+0.5
        noiseN = clampT (p.noise, 0.0, 1.0);
        hissN  = clampT (p.hiss,  0.0, 1.0);

        // Coloration <-> noise balance: at 0.5 both are unity, blend=1 => all
        // colour, blend=0 => all noise/artefact.
        colourScale    = clampT (2.0 * blendN,        0.0, 1.0);
        artefactScale  = clampT (2.0 * (1.0 - blendN), 0.0, 1.0);

        // Radio band-pass corners.
        for (auto& b : bandHp) b.setCoeffs (BiquadCoeffs::highpass (300.0,  sr, kInvSqrt2));
        for (auto& b : bandLp) b.setCoeffs (BiquadCoeffs::lowpass  (3500.0, sr, kInvSqrt2));

        // Transformer voicing: a low shelf plus a high-shelf trim.
        double loGain = 0.0, hiGain = 0.0;
        switch (p.transformer)
        {
            case Xfmr::Steel:  loGain =  0.0; hiGain =  1.5; break; // tight, bright
            case Xfmr::Nickel: loGain =  1.0; hiGain = -1.0; break; // smooth mids
            case Xfmr::Iron:   loGain =  3.0; hiGain = -2.0; break; // heavy low end
        }
        for (auto& b : xfmrShelf) b.setCoeffs (BiquadCoeffs::lowShelf (150.0, sr, kInvSqrt2, loGain));
        for (auto& b : xfmrHi)    b.setCoeffs (BiquadCoeffs::highShelf (6000.0, sr, kInvSqrt2, hiGain));

        // Hiss = high-passed noise around 4 kHz+.
        for (auto& b : hissHp) b.setCoeffs (BiquadCoeffs::highpass (4000.0, sr, kInvSqrt2));

        // Noise-floor tint: source dependent (tape/vinyl darker, radio band-limited).
        const double tintHz = (p.source == Source::Radio) ? 3000.0 : 8000.0;
        for (auto& b : noiseTint) b.setCoeffs (BiquadCoeffs::lowpass (tintHz, sr, kInvSqrt2));

        // Saturation drive & source flavour.
        driveGain = 1.0 + ageN * 2.0;

        // LFO increments.
        wowInc     = kTwoPi * 0.7 / sr;
        flutterInc = kTwoPi * 7.0 / sr;
        humInc     = kTwoPi * clampT (p.humHz, 40.0, 120.0) / sr;

        // Pitch-mod depths in samples (scaled by age for a more worn feel).
        wowDepthSamp     = wowN     * (0.0025 * sr) * (0.5 + 0.5 * ageN);
        flutterDepthSamp = flutterN * (0.0005 * sr) * (0.5 + 0.5 * ageN);
    }

    //==========================================================================
    void process (double* left, double* right, int numSamples) noexcept
    {
        if (! params.on)
            return; // passthrough

        processChannel (left,  0, numSamples);
        processChannel (right, 1, numSamples);
    }

    double latencySamples() const noexcept { return sat[0].latencySamples(); }

private:
    //==========================================================================
    inline double readDelay (int ch, double delaySamples) const noexcept
    {
        const auto& buf = delay[(size_t) ch];
        double readPos = (double) writeIdx[(size_t) ch] - delaySamples;
        while (readPos < 0.0) readPos += (double) delayLen;
        const int i0 = (int) readPos;
        const double frac = readPos - (double) i0;
        const int i1 = (i0 + 1) % delayLen;
        return lerp (buf[(size_t) i0], buf[(size_t) i1], frac);
    }

    inline void processChannel (double* buf, int ch, int numSamples) noexcept
    {
        auto& os     = sat[(size_t) ch];
        auto& dc     = dcBlock[(size_t) ch];
        auto& r      = rng[(size_t) ch];
        auto& tint   = noiseTint[(size_t) ch];
        auto& hiss   = hissHp[(size_t) ch];
        auto& bhp    = bandHp[(size_t) ch];
        auto& blp    = bandLp[(size_t) ch];
        auto& xlo    = xfmrShelf[(size_t) ch];
        auto& xhi    = xfmrHi[(size_t) ch];
        auto& wPh    = wowPhase[(size_t) ch];
        auto& fPh    = flutterPhase[(size_t) ch];

        const double dg   = driveGain;
        const double bias = biasParam;
        const Source src  = params.source;

        for (int n = 0; n < numSamples; ++n)
        {
            const double dry = buf[n];

            // ---- Pitch modulation (wow + flutter) via fractional delay ------
            delay[(size_t) ch][(size_t) writeIdx[(size_t) ch]] = dry;
            const double mod = wowDepthSamp * std::sin (wPh)
                             + flutterDepthSamp * std::sin (fPh);
            double coloured = readDelay (ch, centreDelay + mod);
            wPh += wowInc;         if (wPh >= kTwoPi) wPh -= kTwoPi;
            fPh += flutterInc;     if (fPh >= kTwoPi) fPh -= kTwoPi;
            if (++writeIdx[(size_t) ch] >= delayLen) writeIdx[(size_t) ch] = 0;

            // ---- Radio band-limiting ---------------------------------------
            if (src == Source::Radio)
                coloured = blp.process (bhp.process (coloured));

            // ---- Source saturation (oversampled) ---------------------------
            coloured = os.processSample (coloured, [dg, bias, src] (double s) noexcept
            {
                const double d = s * dg;
                switch (src)
                {
                    case Source::Tube:  // asymmetric warmth (even harmonics)
                        return shape::asymmetric (d, 0.3 + bias);
                    case Source::Tape:  // soft odd saturation + slight compression
                        return std::tanh (d * 1.2) * 0.9;
                    case Source::Vinyl: // gentle mixed saturation
                        return shape::asymmetric (d * 0.8, 0.15 + bias * 0.5);
                    case Source::Radio: // harder, grittier
                        return std::tanh (d * 1.8);
                    case Source::Hum:   // mostly clean carrier
                    default:
                        return std::tanh (d);
                }
            });
            coloured = dc.process (coloured);

            // ---- Transformer voicing ---------------------------------------
            coloured = xhi.process (xlo.process (coloured));

            // ---- Artefacts: hum, noise floor, hiss, vinyl crackle ----------
            double artefacts = 0.0;

            if (src == Source::Hum)
            {
                // Mains hum: fundamental + 2nd & 3rd harmonics. Audible base
                // level so selecting Hum is clearly heard; grows with noise/age.
                const double lvl = 0.06 + 0.30 * noiseN + 0.10 * ageN;
                artefacts += lvl * (std::sin (humPhase)
                                    + 0.35 * std::sin (2.0 * humPhase)
                                    + 0.18 * std::sin (3.0 * humPhase));
            }

            if (noiseN > 0.0 || src == Source::Vinyl)
            {
                // Source-tinted noise floor.
                const double white = r.nextBipolar();
                double floorLvl = noiseN * 0.02 * (0.5 + 0.5 * ageN);
                double nz = tint.process (white) * floorLvl;

                // Vinyl surface crackle: sparse random impulses.
                if (src == Source::Vinyl)
                {
                    const double density = 0.0006 * (0.3 + ageN);
                    if (r.nextUnipolar() < density)
                        nz += r.nextBipolar() * (0.15 + 0.35 * ageN);
                }
                artefacts += nz;
            }

            if (hissN > 0.0)
            {
                const double h = hiss.process (r.nextBipolar());
                artefacts += h * hissN * 0.03 * (0.5 + 0.5 * ageN);
            }

            // ---- Combine colour + artefacts, then wet/dry mix --------------
            const double wet = colourScale * coloured + artefactScale * artefacts;
            buf[n] = flush (lerp (dry, wet, mixN));

            humPhase += humInc; if (humPhase >= kTwoPi) humPhase -= kTwoPi;
        }
    }

    //==========================================================================
    double sr = 48000.0;
    Params params;

    int delayLen = 1;
    std::array<std::vector<double>, 2> delay;
    std::array<int, 2> writeIdx { 0, 0 };
    double centreDelay = 480.0;

    // Cached control values.
    double mixN = 1.0, blendN = 0.5, ageN = 0.0, wowN = 0.0, flutterN = 0.0;
    double biasParam = 0.0, noiseN = 0.0, hissN = 0.0;
    double colourScale = 1.0, artefactScale = 1.0, driveGain = 1.0;

    double wowInc = 0.0, flutterInc = 0.0, humInc = 0.0;
    double wowDepthSamp = 0.0, flutterDepthSamp = 0.0;

    // Running phases / state.
    std::array<double, 2> wowPhase { 0.0, 0.0 };
    std::array<double, 2> flutterPhase { 0.0, 0.0 };
    double humPhase = 0.0;

    std::array<Xorshift, 2>   rng;
    std::array<Oversampler, 2> sat;
    std::array<DcBlocker, 2>  dcBlock;
    std::array<Biquad, 2>     bandHp, bandLp, xfmrShelf, xfmrHi, hissHp, noiseTint;
};

} // namespace teal
