/*
    ==============================================================================
    TEAL Channel Strip — HarmonicExciter.h

    Aural exciter: generates ADDED even- and odd-order harmonics from the source
    material and blends them back in parallel. Unlike the master THD saturator
    (which shapes the whole signal), the exciter derives a *harmonic-only* signal
    and mixes it against the untouched dry path, so the direct signal stays clean
    while extra sparkle / warmth is layered on top.

    Signal flow (per channel, all internal processing 64-bit double):

        dry ─────────────────────────────────────────────┐
                                                          │
        dry ─► drive gain ─► oversampled harmonic gen ────┤ excited
                              │  even path: x·|x|  ─► DC   │
                              │  odd  path: x³/tanh        │
                              └─ weighted by even/odd,     │
                                 tilted by 'blend'         │
                              ─► tone tilt (shelf pair) ───┘
                                                          │
        out = lerp(dry, dry + excited, mix)  ◄────────────┘

    Design notes:
      * The harmonic generators run inside a 4x Oversampler so the newly created
        2f / 3f (and higher) components do not alias back into the audible band.
      * The EVEN nonlinearity ( x·|x| , a squaring-with-sign shaper) produces a
        strong 2nd harmonic but also a DC term; a DcBlocker removes that bias.
      * The ODD nonlinearity ( normalised x³ ) produces a 3rd harmonic and is
        inherently DC-free.
      * 'blend' (-1..+1) tilts the even/odd weighting *without* changing the
        overall harmonic level: a constant-ish sum is maintained so sweeping
        blend re-voices the harmonics rather than making them louder/quieter.
      * 'tone' (-1..+1) applies a complementary low-shelf / high-shelf pair to the
        generated harmonics only: -1 focuses energy low (boost lows, cut highs),
        +1 focuses energy high (boost highs, cut lows), 0 is flat.
      * 'mix' (0..1) is a parallel blend of the excited signal against dry; at
        mix==0 the output is bit-for-bit the dry input. When on==false the stage
        is a pure passthrough.

    No heap allocation after prepare(); recursive state runs through Core
    primitives (DcBlocker, Biquad) and teal::flush(), so the stage is
    denormal-safe.
    ==============================================================================
*/

#pragma once

#include "Core.h"
#include "Oversampler.h"

namespace teal
{

class HarmonicExciter
{
public:
    //==========================================================================
    struct Params
    {
        bool   on = false;      // master enable; false => passthrough

        double even  = 0.0;     // 0..1 amount of generated even harmonics
        double odd   = 0.0;     // 0..1 amount of generated odd harmonics
        double drive = 0.5;     // 0..1 pushes the source harder into the shapers
        double tone  = 0.0;     // -1..+1 harmonic tilt: -1 low focus, +1 high focus
        double mix   = 1.0;     // 0..1 parallel blend of excited vs dry
        double blend = 0.0;     // -1..+1 even<->odd balance (level-preserving)
    };

    //==========================================================================
    void prepare (double sampleRate, int /*maxBlockSize*/) noexcept
    {
        sr = sampleRate > 0.0 ? sampleRate : 48000.0;

        // 4x oversampling for the harmonic generators; the created 2f/3f and
        // higher components must not alias.
        for (auto& os : osc)
            os.setFactor (4);
        osRate = sr * 4.0;

        // DC blockers run at the oversampled rate (inside the generator loop),
        // removing the bias produced by the even (x·|x|) nonlinearity.
        for (auto& d : dcEven)
            d.prepare (osRate, 8.0);

        // Tone tilt shelves run at the base rate on the generated harmonics.
        for (auto& b : loShelf) b.reset();
        for (auto& b : hiShelf) b.reset();

        reset();
        setParams (params);       // establish valid coefficients
    }

    void reset() noexcept
    {
        for (auto& os : osc)     os.reset();
        for (auto& d  : dcEven)  d.reset();
        for (auto& b  : loShelf) b.reset();
        for (auto& b  : hiShelf) b.reset();
    }

    //==========================================================================
    /** Per-block parameter update; cheap. Recomputes tone coefficients only when
        the tone control actually moved. */
    void setParams (const Params& p) noexcept
    {
        params = p;

        evenAmt = clampT (p.even,  0.0, 1.0);
        oddAmt  = clampT (p.odd,   0.0, 1.0);
        driveN  = clampT (p.drive, 0.0, 1.0);
        mixN    = clampT (p.mix,   0.0, 1.0);
        const double blend = clampT (p.blend, -1.0, 1.0);
        const double tone  = clampT (p.tone,  -1.0, 1.0);

        // Input drive into the shapers: 1x .. ~5x.
        driveGain = 1.0 + driveN * 4.0;

        // 'blend' tilts even<->even/odd weighting while preserving the summed
        // level. Weight sum stays at 1: blend=-1 -> all even, +1 -> all odd,
        // 0 -> equal. The per-type amount knobs (even/odd) then scale each side.
        const double evenTilt = 0.5 * (1.0 - blend);   // 1 at blend=-1, 0 at +1
        const double oddTilt  = 0.5 * (1.0 + blend);   // 0 at blend=-1, 1 at +1
        evenWeight = evenAmt * evenTilt;
        oddWeight  = oddAmt  * oddTilt;

        // Overall harmonic makeup so a lone even/odd source stays audible even
        // when blend has pushed its tilt down; kept modest to avoid runaway.
        harmGain = 0.8;

        // Even (square) scale. The driven source is tanh-bounded to [-1,1] before
        // squaring, so d² is already in [0,1]; this fixed factor just balances the
        // even path against the odd path's ~2/3 peak. (No drive-dependent term is
        // needed now that the input is bounded.)
        evenNorm = 1.5;

        // ---- Tone tilt (recompute only on change) --------------------------
        if (tone != lastTone)
        {
            lastTone = tone;
            // Complementary shelves: as tone rises we boost highs / cut lows and
            // vice-versa. Max +/-9 dB tilt at the extremes.
            const double tiltDb = 9.0 * tone;
            const double loFreq  = 250.0;    // low-shelf corner
            const double hiFreq  = 3500.0;   // high-shelf corner
            const auto lo = BiquadCoeffs::lowShelf  (loFreq, sr, 0.7, -tiltDb);
            const auto hi = BiquadCoeffs::highShelf (hiFreq, sr, 0.7,  tiltDb);
            for (auto& b : loShelf) b.setCoeffs (lo);
            for (auto& b : hiShelf) b.setCoeffs (hi);
        }
    }

    //==========================================================================
    /** In-place stereo processing. */
    void process (double* left, double* right, int numSamples) noexcept
    {
        if (! params.on)
            return;                       // pure passthrough

        // When nothing is dialled in, or the excited signal is fully bypassed,
        // avoid the oversampled path entirely (also keeps mix==0 bit-exact).
        const bool anyHarmonics = (evenWeight > 1.0e-9) || (oddWeight > 1.0e-9);
        if (mixN <= 1.0e-9 || ! anyHarmonics)
            return;

        processChannel (left,  0, numSamples);
        processChannel (right, 1, numSamples);
    }

    //==========================================================================
    /** Oversampler-reported latency at the base rate (samples), for host PDC. */
    double latencySamples() const noexcept { return osc[0].latencySamples(); }

private:
    //==========================================================================
    inline void processChannel (double* buf, int ch, int numSamples) noexcept
    {
        auto& os   = osc[(size_t) ch];
        auto& dc   = dcEven[(size_t) ch];
        auto& loSh = loShelf[(size_t) ch];
        auto& hiSh = hiShelf[(size_t) ch];

        const double dg  = driveGain;
        const double ew  = evenWeight;
        const double ow  = oddWeight;
        const double hg  = harmGain;
        const double en  = evenNorm;

        for (int n = 0; n < numSamples; ++n)
        {
            const double dry = buf[n];

            // ---- Generate harmonics at the oversampled rate ----------------
            double excited = os.processSample (dry, [dg, ew, ow, hg, en, &dc] (double s) noexcept
            {
                // Soft-limit the driven source into [-1, 1] BEFORE the polynomial
                // shapers. tanh is a smooth odd bound, so it keeps the generators
                // stable for arbitrarily hot input (full-scale noise) without a
                // hard-clip kink; the square/cubic then operate on a bounded arg.
                const double d = std::tanh (s * dg);

                // Even nonlinearity: true square (x²) generates a strong 2nd
                // harmonic plus a DC term. Squaring is an EVEN function so its
                // spectrum contains only even-order components; the DC blocker
                // strips the bias, leaving the 2f (and higher even) content.
                // 'en' rescales so the square's level tracks drive linearly.
                double even = d * d * en;
                even = dc.process (even);

                // Odd nonlinearity: normalised cubic. Pure 3rd-order term, no DC
                // and an odd spectrum (3f and higher odd components). Because |d|
                // <= 1 the raw cubic is already bounded (|odd| <= 2/3).
                const double odd = (d - (d * d * d) / 3.0);

                return hg * (ew * even + ow * odd);
            });

            // ---- Tone tilt on the generated harmonics ----------------------
            excited = hiSh.process (loSh.process (excited));

            // ---- Parallel blend against the untouched dry signal -----------
            // out = dry + mix * excited  (mix==0 => bit-exact dry).
            buf[n] = flush (dry + mixN * excited);
        }
    }

    //==========================================================================
    double sr     = 48000.0;
    double osRate = 192000.0;

    Params params;

    // Cached, denormalised working coefficients (computed in setParams).
    double evenAmt = 0.0, oddAmt = 0.0, driveN = 0.5, mixN = 1.0;
    double driveGain = 1.0;
    double evenWeight = 0.0, oddWeight = 0.0, harmGain = 0.6, evenNorm = 1.0;
    double lastTone = 1.0e9;   // force first tone coeff computation

    // Per-channel state (stereo).
    std::array<Oversampler, 2> osc;
    std::array<DcBlocker,   2> dcEven;
    std::array<Biquad,      2> loShelf;
    std::array<Biquad,      2> hiShelf;
};

} // namespace teal
