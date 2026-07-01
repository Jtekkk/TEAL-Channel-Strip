/*
    ==============================================================================
    TEAL Channel Strip — Saturation.h

    Harmonic saturation engine used by the master THD control and reused by the
    exciter/character stages. Blends odd- and even-order shaping and runs inside
    an oversampler so the generated harmonics do not alias.

    The master "THD" control is specified in dBFS-referred terms (default ~-75 dB,
    up to ~-30 dB for aggressive drive, down to ~-120 dB for an essentially clean
    channel). setThdDb() maps that target onto a musically useful drive curve.
    ==============================================================================
*/

#pragma once

#include "Core.h"
#include "Oversampler.h"

namespace teal
{

class Saturator
{
public:
    void prepare (double sampleRate, int oversampleFactor = 2) noexcept
    {
        sr = sampleRate;
        os.setFactor (oversampleFactor);
        dc.prepare (sampleRate * oversampleFactor, 8.0);
        reset();
    }

    void reset() noexcept { os.reset(); dc.reset(); }

    void setOversampling (int factor) noexcept { os.setFactor (factor); }

    double latencySamples() const noexcept { return os.latencySamples(); }

    /** Map the THD target (dBFS) onto a 0..1 drive amount. */
    void setThdDb (double thdDb) noexcept
    {
        // -120 dB -> essentially clean (amount 0); -30 dB -> full drive (amount 1).
        const double t = clampT ((thdDb - kThdMin) / (kThdMax - kThdMin), 0.0, 1.0);
        amount = t * t;                       // perceptual taper
    }

    /** Directly set the drive amount (0..1). */
    void setAmount (double a) noexcept { amount = clampT (a, 0.0, 1.0); }

    /** Bias shifts the odd/even balance toward even harmonics (warmth). */
    void setBias (double b) noexcept { bias = clampT (b, 0.0, 1.0); }

    inline double process (double x) noexcept
    {
        if (amount <= 1.0e-6)
            return x;

        const double a = amount;
        const double b = bias;
        double y = os.processSample (x, [a, b] (double s) noexcept
        {
            // Drive rises with the amount; keep it bounded for stability.
            const double drive = 1.0 + a * 8.0;
            const double odd  = std::tanh (s * drive) / std::tanh (drive);
            const double even = shape::asymmetric (s * drive, 0.35 * b) / std::tanh (drive);
            const double shaped = lerp (odd, 0.5 * (odd + even), b);
            // Blend dry/shaped so amount==0 is transparent.
            return lerp (s, shaped, a);
        });
        // Even-harmonic path can add a DC component; remove it.
        return dc.process (y);
    }

    double getAmount() const noexcept { return amount; }

    static constexpr double kThdMin = -120.0;
    static constexpr double kThdMax = -30.0;

private:
    double sr = 48000.0;
    double amount = 0.0;
    double bias = 0.0;
    Oversampler os;
    DcBlocker dc;
};

} // namespace teal
