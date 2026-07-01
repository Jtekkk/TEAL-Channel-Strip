/*
    ==============================================================================
    TEAL Channel Strip — Oversampler.h

    Polyphase-free, easy-to-verify FIR oversampling for the non-linear stages
    (THD saturation, exciter, character, limiter clip). A windowed-sinc half-band
    low-pass suppresses the images created by upsampling and the aliases folded
    back by downsampling.

    Provides 1x (bypass), 2x and 4x (cascaded 2x) factors. Latency is reported in
    samples at the base rate so the host can compensate; the whole strip keeps
    total latency well under 128 samples at every supported rate.

    JUCE-independent; internal processing is double precision.
    ==============================================================================
*/

#pragma once

#include "Core.h"

namespace teal
{

//==============================================================================
// FIR half-band low-pass (cutoff at 0.25 cycles/sample of the oversampled rate).
// Blackman-windowed sinc; odd length for exact linear phase.
//==============================================================================

class HalfBandFir
{
public:
    HalfBandFir() { design(); }

    // 31 taps keeps per-stage latency low (15 samples) so the whole strip — which
    // chains up to four oversampled non-linear stages in series (THD, exciter,
    // character, limiter clip) — stays comfortably under the 128-sample budget,
    // while a Blackman window still gives strong image/alias rejection.
    static constexpr int kLength = 31;              // odd -> linear phase
    static constexpr int kLatency = (kLength - 1) / 2;

    const std::array<double, kLength>& taps() const noexcept { return h; }

private:
    void design()
    {
        const double fc = 0.25;                     // normalised cutoff (of OS rate)
        const int    M  = kLength - 1;
        double sum = 0.0;
        for (int i = 0; i < kLength; ++i)
        {
            const int    k = i - M / 2;
            const double sinc = (k == 0) ? (2.0 * fc)
                                         : std::sin (kTwoPi * fc * k) / (kPi * k);
            // Blackman window
            const double w = 0.42 - 0.5 * std::cos (kTwoPi * i / M)
                                  + 0.08 * std::cos (2.0 * kTwoPi * i / M);
            h[(size_t) i] = sinc * w;
            sum += h[(size_t) i];
        }
        // Normalise to unity DC gain.
        for (auto& t : h) t /= sum;
    }

    std::array<double, kLength> h {};
};

//==============================================================================
// Single-stage 2x oversampler operating one base-rate sample at a time.
//==============================================================================

class Stage2x
{
public:
    void reset() noexcept
    {
        upState.fill (0.0);
        downState.fill (0.0);
        upPos = downPos = 0;
    }

    /** Latency introduced by this stage, measured at the base (input) rate. */
    static double latencyBaseSamples() noexcept
    {
        // Two FIR passes (interpolation + decimation) at the OS rate; each adds
        // kLatency OS samples. Total OS latency = 2*kLatency -> /2 at base rate.
        return (double) HalfBandFir::kLatency; // 2*L /2 = L base-rate samples
    }

    /** Process one base-rate sample: upsample, apply fn at 2x, downsample. */
    template <typename Fn>
    inline double processSample (double x, Fn&& fn) noexcept
    {
        double u0, u1;
        upsample (x, u0, u1);
        u0 = fn (u0);
        u1 = fn (u1);
        return downsample (u0, u1);
    }

private:
    static const HalfBandFir& fir() { static HalfBandFir f; return f; }

    // Zero-stuffing interpolator: push x then 0, filter each -> two OS samples.
    inline void upsample (double x, double& out0, double& out1) noexcept
    {
        out0 = pushFir (upState, upPos, x)   * 2.0; // energy compensation
        out1 = pushFir (upState, upPos, 0.0) * 2.0;
    }

    // Decimator: filter both OS samples, keep the second (phase aligned) output.
    inline double downsample (double a, double b) noexcept
    {
        pushFir (downState, downPos, a);
        return pushFir (downState, downPos, b);
    }

    // Shared circular-buffer FIR convolution.
    static inline double pushFir (std::array<double, HalfBandFir::kLength>& state,
                                  int& pos, double x) noexcept
    {
        const auto& h = fir().taps();
        state[(size_t) pos] = x;
        double acc = 0.0;
        int idx = pos;
        for (int k = 0; k < HalfBandFir::kLength; ++k)
        {
            acc += h[(size_t) k] * state[(size_t) idx];
            if (--idx < 0) idx = HalfBandFir::kLength - 1;
        }
        if (++pos >= HalfBandFir::kLength) pos = 0;
        return flush (acc);
    }

    std::array<double, HalfBandFir::kLength> upState {};
    std::array<double, HalfBandFir::kLength> downState {};
    int upPos = 0, downPos = 0;
};

//==============================================================================
// Oversampler — factor 1 (off), 2, or 4 (two cascaded 2x stages).
//==============================================================================

class Oversampler
{
public:
    void setFactor (int factor) noexcept
    {
        f = (factor >= 4) ? 4 : (factor >= 2 ? 2 : 1);
        reset();
    }

    int factor() const noexcept { return f; }

    void reset() noexcept { s1.reset(); s2.reset(); }

    /** Reported latency at the base rate (samples), for host PDC. */
    double latencySamples() const noexcept
    {
        if (f == 1) return 0.0;
        if (f == 2) return Stage2x::latencyBaseSamples();
        // 4x: outer stage at base rate + inner stage at 2x (half base cost).
        return Stage2x::latencyBaseSamples() + Stage2x::latencyBaseSamples() * 0.5;
    }

    /** Apply the non-linear functor fn at the oversampled rate to one sample. */
    template <typename Fn>
    inline double processSample (double x, Fn&& fn) noexcept
    {
        if (f == 1)
            return fn (x);
        if (f == 2)
            return s1.processSample (x, fn);
        // 4x: outer 2x wraps an inner 2x that wraps fn.
        return s1.processSample (x, [this, &fn] (double y)
        {
            return s2.processSample (y, fn);
        });
    }

private:
    int f = 1;
    Stage2x s1, s2;
};

} // namespace teal
