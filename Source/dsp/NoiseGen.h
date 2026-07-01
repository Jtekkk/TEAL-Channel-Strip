/*
    ==============================================================================
    TEAL Channel Strip — NoiseGen.h

    The master "V GAIN" control adds a layer of artificially generated, analogue-
    style noise for texture. This is a low-level, gently-coloured (pink-ish) noise
    generator with decorrelated left/right streams so it contributes a touch of
    width rather than a dead-centre hiss.

    Deterministic (seeded) so a channel's texture is reproducible across sessions.
    ==============================================================================
*/

#pragma once

#include "Core.h"

namespace teal
{

/** Paul Kellet's economical pink-noise filter — turns white into ~-3 dB/oct. */
class PinkFilter
{
public:
    void reset() noexcept { b0 = b1 = b2 = b3 = b4 = b5 = b6 = 0.0; }

    inline double process (double white) noexcept
    {
        b0 = 0.99886 * b0 + white * 0.0555179;
        b1 = 0.99332 * b1 + white * 0.0750759;
        b2 = 0.96900 * b2 + white * 0.1538520;
        b3 = 0.86650 * b3 + white * 0.3104856;
        b4 = 0.55000 * b4 + white * 0.5329522;
        b5 = -0.7616 * b5 - white * 0.0168980;
        const double pink = b0 + b1 + b2 + b3 + b4 + b5 + b6 + white * 0.5362;
        b6 = white * 0.115926;
        return flush (pink * 0.11); // scale toward unit-ish level
    }

private:
    double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
};

class NoiseGen
{
public:
    struct Params
    {
        bool   on = false;
        double level = 0.0;      // 0..1 texture amount (maps to a low noise floor)
        double trimRatio = 1.0;  // TMT per-channel noise trim
    };

    void prepare (double sampleRate, uint32_t seed = 0x51A5E) noexcept
    {
        sr = sampleRate;
        rngL.setSeed (seed);
        rngR.setSeed (seed ^ 0x9E37u);
        reset();
    }

    void reset() noexcept { pinkL.reset(); pinkR.reset(); }

    void setParams (const Params& p) noexcept
    {
        on = p.on;
        // Map 0..1 onto roughly -inf .. -48 dBFS of pink noise (subtle texture).
        const double amt = clampT (p.level, 0.0, 1.0) * clampT (p.trimRatio, 0.0, 2.0);
        gain = on ? amt * dbToGain (-48.0) * 6.0 : 0.0; // headroom for pink scaling
        gain = on ? gain : 0.0;
    }

    void process (double* left, double* right, int n) noexcept
    {
        if (! on || gain <= 0.0)
            return;
        for (int i = 0; i < n; ++i)
        {
            left[i]  = flush (left[i]  + pinkL.process (rngL.nextBipolar()) * gain);
            right[i] = flush (right[i] + pinkR.process (rngR.nextBipolar()) * gain);
        }
    }

    double getGain() const noexcept { return gain; }

private:
    double sr = 48000.0;
    bool   on = false;
    double gain = 0.0;
    Xorshift rngL, rngR;
    PinkFilter pinkL, pinkR;
};

} // namespace teal
