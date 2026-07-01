/*
    ==============================================================================
    TEAL Channel Strip — Tmt.h  (Tolerance-Modelled Transistor / per-channel variation)

    A real analogue console is built from thousands of components, each within a
    manufacturing tolerance, so no two channels are electrically identical. This
    engine reproduces that: every "channel profile" in the bank applies a small,
    fixed, realistic set of component trims. Spreading different profiles across a
    mix reintroduces the subtle channel-to-channel spread of a real desk; locking
    both sides of a stereo instance to one profile gives a perfectly matched,
    fully-digital result.

    Fully deterministic: a given (baseSeed, profileIndex) always yields the same
    tolerances, so sessions recall identically.
    ==============================================================================
*/

#pragma once

#include "Core.h"

namespace teal
{

/** The set of per-channel component trims produced for one profile. All values
    are small multiplicative or additive offsets around unity/zero. */
struct ChannelTolerances
{
    double gainTrimDb   = 0.0;   // overall level trim         (~ +/- 0.15 dB)
    double freqTrimRatio = 1.0;  // filter/EQ corner multiplier(~ +/- 0.6 %)
    double qTrimRatio    = 1.0;  // resonance/Q multiplier     (~ +/- 4 %)
    double satTrimRatio  = 1.0;  // saturation drive multiplier(~ +/- 6 %)
    double satBiasTrim   = 0.0;  // even-harmonic bias offset  (~ +/- 0.03)
    double panTrimDb     = 0.0;  // L/R level imbalance         (~ +/- 0.10 dB)
    double noiseTrimRatio = 1.0; // noise-floor multiplier     (~ +/- 12 %)
};

class TmtBank
{
public:
    static constexpr int kNumProfiles = 128;

    void setBaseSeed (uint32_t seed) noexcept { baseSeed = seed == 0u ? 0xA5A5A5A5u : seed; }

    /** Overall spread scaler (0 = perfectly matched, 1 = full realistic tolerance). */
    void setDepth (double d) noexcept { depth = clampT (d, 0.0, 1.0); }
    double getDepth() const noexcept { return depth; }

    int numProfiles() const noexcept { return kNumProfiles; }

    /** Deterministically derive the tolerances for a profile index. */
    ChannelTolerances get (int profileIndex) const noexcept
    {
        const int idx = ((profileIndex % kNumProfiles) + kNumProfiles) % kNumProfiles;

        // Hash the (seed, index) pair into a well-mixed 32-bit RNG seed.
        uint32_t h = baseSeed;
        h ^= (uint32_t) (idx * 0x9E3779B9u);
        h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
        Xorshift rng (h == 0u ? 1u : h);

        ChannelTolerances t;
        t.gainTrimDb    =        0.15 * depth * rng.nextGaussian();
        t.freqTrimRatio = 1.0 + 0.006 * depth * rng.nextGaussian();
        t.qTrimRatio    = 1.0 + 0.04  * depth * rng.nextGaussian();
        t.satTrimRatio  = 1.0 + 0.06  * depth * rng.nextGaussian();
        t.satBiasTrim   =        0.03  * depth * rng.nextGaussian();
        t.panTrimDb     =        0.10  * depth * rng.nextGaussian();
        t.noiseTrimRatio = 1.0 + 0.12  * depth * rng.nextGaussian();

        // Clamp to strictly realistic bounds so an unlucky draw never misbehaves.
        t.freqTrimRatio  = clampT (t.freqTrimRatio,  0.97, 1.03);
        t.qTrimRatio     = clampT (t.qTrimRatio,     0.85, 1.15);
        t.satTrimRatio   = clampT (t.satTrimRatio,   0.80, 1.20);
        t.noiseTrimRatio = clampT (t.noiseTrimRatio, 0.60, 1.40);
        t.gainTrimDb     = clampT (t.gainTrimDb,    -0.5, 0.5);
        t.panTrimDb      = clampT (t.panTrimDb,     -0.4, 0.4);
        t.satBiasTrim    = clampT (t.satBiasTrim,   -0.1, 0.1);
        return t;
    }

private:
    uint32_t baseSeed = 0xA5A5A5A5u;
    double   depth = 1.0;
};

} // namespace teal
