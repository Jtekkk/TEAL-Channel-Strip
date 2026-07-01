/*
    ==============================================================================

    TEAL Channel Strip — DSP Core
    TEKK Engineering Audio Labs

    Core.h — Shared, JUCE-independent DSP primitives.

    This header is the single foundation that every processing stage builds on.
    Deliberately depends only on the C++ standard library so that the entire
    DSP core can be unit-tested with a plain compiler (no JUCE, no plugin host),
    and so the algorithms stay portable and auditable.

    Design rules honoured throughout the DSP core:
      * 64-bit (double) internal processing.
      * Denormal protection on every recursive/feedback path.
      * No heap allocation on the audio thread after prepare().
      * Coefficients computed from sample rate; 44.1 kHz .. 192 kHz supported.

    ==============================================================================
*/

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace teal
{

//==============================================================================
// Fundamental constants
//==============================================================================

constexpr double kPi      = 3.14159265358979323846;
constexpr double kTwoPi   = 2.0 * kPi;
constexpr double kSqrt2   = 1.41421356237309504880;
constexpr double kInvSqrt2 = 0.70710678118654752440; // 1/sqrt(2), Butterworth Q

// Smallest magnitude we allow to persist on a feedback path before flushing to
// zero. Values below this are treated as denormal candidates.
constexpr double kDenormalFloor = 1.0e-25;

// A tiny DC offset that can be injected to keep feedback paths out of the
// denormal range on platforms without FTZ/DAZ, applied then removed by a DC
// blocker where audible bias would matter.
constexpr double kAntiDenormal = 1.0e-18;

//==============================================================================
// Small numeric helpers
//==============================================================================

/** Flush denormals (and NaN/Inf) to zero. Cheap, branch-light. */
inline double flush (double x) noexcept
{
    // NaN/Inf guard: (x == x) is false for NaN; the magnitude check catches Inf.
    if (! (x == x) || std::abs (x) > 1.0e30)
        return 0.0;
    if (std::abs (x) < kDenormalFloor)
        return 0.0;
    return x;
}

/** Clamp helper (std::clamp requires <algorithm> and matching types). */
template <typename T>
inline T clampT (T v, T lo, T hi) noexcept
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/** Linear interpolation. */
inline double lerp (double a, double b, double t) noexcept
{
    return a + (b - a) * t;
}

/** Decibels -> linear gain. -inf maps to 0 via the floor. */
inline double dbToGain (double dB, double floorDb = -120.0) noexcept
{
    return dB <= floorDb ? 0.0 : std::pow (10.0, dB * 0.05);
}

/** Linear gain -> decibels, floored to avoid -inf. */
inline double gainToDb (double gain, double floorDb = -120.0) noexcept
{
    const double a = std::abs (gain);
    return a <= dbToGain (floorDb) ? floorDb : 20.0 * std::log10 (a);
}

/** Map a normalised [0,1] value onto a log/exponential range (e.g. Hz). */
inline double normToLog (double norm, double lo, double hi) noexcept
{
    norm = clampT (norm, 0.0, 1.0);
    return lo * std::pow (hi / lo, norm);
}

/** Inverse of normToLog. */
inline double logToNorm (double value, double lo, double hi) noexcept
{
    value = clampT (value, lo, hi);
    return std::log (value / lo) / std::log (hi / lo);
}

/** One-pole smoothing coefficient for a given time constant. */
inline double onePoleCoeff (double timeSeconds, double sampleRate) noexcept
{
    if (timeSeconds <= 0.0)
        return 0.0; // instantaneous
    return std::exp (-1.0 / (timeSeconds * sampleRate));
}

//==============================================================================
// SmoothedValue — click-free parameter ramping (linear over a fixed time).
//==============================================================================

class SmoothedValue
{
public:
    SmoothedValue() = default;

    void reset (double sampleRate, double rampSeconds) noexcept
    {
        sr        = sampleRate > 0.0 ? sampleRate : 48000.0;
        rampTime  = std::max (0.0, rampSeconds);
        stepsTotal = std::max<int> (1, (int) std::round (rampTime * sr));
        setImmediate (target);
    }

    /** Jump immediately to a value (used at prepare / preset load). */
    void setImmediate (double v) noexcept
    {
        current = target = v;
        stepsLeft = 0;
        increment = 0.0;
    }

    /** Set a new target; value ramps linearly over rampSeconds. */
    void setTarget (double v) noexcept
    {
        if (v == target)
            return;
        target = v;
        if (stepsTotal <= 1 || sr <= 0.0)
        {
            setImmediate (v);
            return;
        }
        stepsLeft = stepsTotal;
        increment = (target - current) / (double) stepsTotal;
    }

    /** Advance one sample and return the smoothed value. */
    inline double next() noexcept
    {
        if (stepsLeft <= 0)
            return current;
        current += increment;
        if (--stepsLeft == 0)
            current = target;
        return current;
    }

    inline double getCurrent() const noexcept { return current; }
    inline double getTarget()  const noexcept { return target; }
    inline bool   isSmoothing() const noexcept { return stepsLeft > 0; }

private:
    double sr = 48000.0;
    double rampTime = 0.02;
    double current = 0.0, target = 0.0, increment = 0.0;
    int    stepsTotal = 1, stepsLeft = 0;
};

//==============================================================================
// OnePole — first-order low-pass, used for parameter/envelope smoothing.
//==============================================================================

class OnePole
{
public:
    void setCoeff (double c) noexcept { a = clampT (c, 0.0, 0.9999999); }
    void setTime  (double seconds, double sampleRate) noexcept { setCoeff (onePoleCoeff (seconds, sampleRate)); }
    void reset (double v = 0.0) noexcept { z = v; }

    inline double process (double x) noexcept
    {
        z = flush (x + a * (z - x));
        return z;
    }

    inline double value() const noexcept { return z; }

private:
    double a = 0.0;
    double z = 0.0;
};

//==============================================================================
// DcBlocker — first-order high-pass at ~5 Hz to remove DC / anti-denormal bias.
//==============================================================================

class DcBlocker
{
public:
    void prepare (double sampleRate, double cutoffHz = 5.0) noexcept
    {
        R = 1.0 - (kTwoPi * cutoffHz / sampleRate);
        R = clampT (R, 0.9, 0.99999);
        reset();
    }

    void reset() noexcept { x1 = y1 = 0.0; }

    inline double process (double x) noexcept
    {
        const double y = x - x1 + R * y1;
        x1 = x;
        y1 = flush (y);
        return y1;
    }

private:
    double R = 0.9995;
    double x1 = 0.0, y1 = 0.0;
};

//==============================================================================
// Biquad — transposed direct form II, double coefficients.
// Coefficients follow the RBJ Audio-EQ Cookbook. Stable and click-free when
// coefficients are updated between blocks; use with parameter smoothing for
// per-sample sweeps.
//==============================================================================

struct BiquadCoeffs
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;

    // ---- RBJ cookbook factories (normalised so a0 == 1) --------------------

    static BiquadCoeffs lowpass (double freq, double sampleRate, double Q) noexcept
    {
        const double w0 = omega (freq, sampleRate);
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / (2.0 * std::max (1.0e-6, Q));
        const double a0 = 1.0 + alpha;
        BiquadCoeffs c;
        c.b0 = (1.0 - cw) * 0.5 / a0;
        c.b1 = (1.0 - cw) / a0;
        c.b2 = c.b0;
        c.a1 = (-2.0 * cw) / a0;
        c.a2 = (1.0 - alpha) / a0;
        return c;
    }

    static BiquadCoeffs highpass (double freq, double sampleRate, double Q) noexcept
    {
        const double w0 = omega (freq, sampleRate);
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / (2.0 * std::max (1.0e-6, Q));
        const double a0 = 1.0 + alpha;
        BiquadCoeffs c;
        c.b0 = (1.0 + cw) * 0.5 / a0;
        c.b1 = -(1.0 + cw) / a0;
        c.b2 = c.b0;
        c.a1 = (-2.0 * cw) / a0;
        c.a2 = (1.0 - alpha) / a0;
        return c;
    }

    static BiquadCoeffs bandpass (double freq, double sampleRate, double Q) noexcept
    {
        const double w0 = omega (freq, sampleRate);
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / (2.0 * std::max (1.0e-6, Q));
        const double a0 = 1.0 + alpha;
        BiquadCoeffs c;
        c.b0 = alpha / a0;
        c.b1 = 0.0;
        c.b2 = -alpha / a0;
        c.a1 = (-2.0 * cw) / a0;
        c.a2 = (1.0 - alpha) / a0;
        return c;
    }

    static BiquadCoeffs notch (double freq, double sampleRate, double Q) noexcept
    {
        const double w0 = omega (freq, sampleRate);
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / (2.0 * std::max (1.0e-6, Q));
        const double a0 = 1.0 + alpha;
        BiquadCoeffs c;
        c.b0 = 1.0 / a0;
        c.b1 = (-2.0 * cw) / a0;
        c.b2 = 1.0 / a0;
        c.a1 = (-2.0 * cw) / a0;
        c.a2 = (1.0 - alpha) / a0;
        return c;
    }

    static BiquadCoeffs allpass (double freq, double sampleRate, double Q) noexcept
    {
        const double w0 = omega (freq, sampleRate);
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / (2.0 * std::max (1.0e-6, Q));
        const double a0 = 1.0 + alpha;
        BiquadCoeffs c;
        c.b0 = (1.0 - alpha) / a0;
        c.b1 = (-2.0 * cw) / a0;
        c.b2 = (1.0 + alpha) / a0;
        c.a1 = (-2.0 * cw) / a0;
        c.a2 = (1.0 - alpha) / a0;
        return c;
    }

    static BiquadCoeffs peak (double freq, double sampleRate, double Q, double gainDb) noexcept
    {
        const double A  = std::pow (10.0, gainDb / 40.0);
        const double w0 = omega (freq, sampleRate);
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / (2.0 * std::max (1.0e-6, Q));
        const double a0 = 1.0 + alpha / A;
        BiquadCoeffs c;
        c.b0 = (1.0 + alpha * A) / a0;
        c.b1 = (-2.0 * cw) / a0;
        c.b2 = (1.0 - alpha * A) / a0;
        c.a1 = (-2.0 * cw) / a0;
        c.a2 = (1.0 - alpha / A) / a0;
        return c;
    }

    static BiquadCoeffs lowShelf (double freq, double sampleRate, double Q, double gainDb) noexcept
    {
        const double A  = std::pow (10.0, gainDb / 40.0);
        const double w0 = omega (freq, sampleRate);
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / (2.0 * std::max (1.0e-6, Q));
        const double twoSqrtAalpha = 2.0 * std::sqrt (A) * alpha;
        const double a0 = (A + 1.0) + (A - 1.0) * cw + twoSqrtAalpha;
        BiquadCoeffs c;
        c.b0 =        A * ((A + 1.0) - (A - 1.0) * cw + twoSqrtAalpha) / a0;
        c.b1 =  2.0 * A * ((A - 1.0) - (A + 1.0) * cw)                 / a0;
        c.b2 =        A * ((A + 1.0) - (A - 1.0) * cw - twoSqrtAalpha) / a0;
        c.a1 =    -2.0 * ((A - 1.0) + (A + 1.0) * cw)                 / a0;
        c.a2 =           ((A + 1.0) + (A - 1.0) * cw - twoSqrtAalpha) / a0;
        return c;
    }

    static BiquadCoeffs highShelf (double freq, double sampleRate, double Q, double gainDb) noexcept
    {
        const double A  = std::pow (10.0, gainDb / 40.0);
        const double w0 = omega (freq, sampleRate);
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / (2.0 * std::max (1.0e-6, Q));
        const double twoSqrtAalpha = 2.0 * std::sqrt (A) * alpha;
        const double a0 = (A + 1.0) - (A - 1.0) * cw + twoSqrtAalpha;
        BiquadCoeffs c;
        c.b0 =        A * ((A + 1.0) + (A - 1.0) * cw + twoSqrtAalpha) / a0;
        c.b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cw)                 / a0;
        c.b2 =        A * ((A + 1.0) + (A - 1.0) * cw - twoSqrtAalpha) / a0;
        c.a1 =     2.0 * ((A - 1.0) - (A + 1.0) * cw)                 / a0;
        c.a2 =           ((A + 1.0) - (A - 1.0) * cw - twoSqrtAalpha) / a0;
        return c;
    }

private:
    static double omega (double freq, double sampleRate) noexcept
    {
        // Clamp frequency to a safe fraction of Nyquist to keep coefficients stable.
        const double nyq = sampleRate * 0.5;
        freq = clampT (freq, 1.0, nyq * 0.999);
        return kTwoPi * freq / sampleRate;
    }
};

class Biquad
{
public:
    void setCoeffs (const BiquadCoeffs& c) noexcept { co = c; }
    const BiquadCoeffs& getCoeffs() const noexcept { return co; }

    void reset() noexcept { z1 = z2 = 0.0; }

    /** Transposed Direct Form II — good numerical behaviour with double state. */
    inline double process (double x) noexcept
    {
        const double y = co.b0 * x + z1;
        z1 = flush (co.b1 * x - co.a1 * y + z2);
        z2 = flush (co.b2 * x - co.a2 * y);
        return y;
    }

    /** Evaluate the magnitude response (linear) at a given frequency. */
    double magnitudeAt (double freq, double sampleRate) const noexcept
    {
        const double w = kTwoPi * freq / sampleRate;
        const double cw = std::cos (w), sw = std::sin (w);
        // e^{-jw} and e^{-2jw}
        const double cw2 = std::cos (2.0 * w), sw2 = std::sin (2.0 * w);
        const double numR = co.b0 + co.b1 * cw + co.b2 * cw2;
        const double numI = -(co.b1 * sw + co.b2 * sw2);
        const double denR = 1.0 + co.a1 * cw + co.a2 * cw2;
        const double denI = -(co.a1 * sw + co.a2 * sw2);
        const double num = std::sqrt (numR * numR + numI * numI);
        const double den = std::sqrt (denR * denR + denI * denI);
        return den > 1.0e-12 ? num / den : 0.0;
    }

private:
    BiquadCoeffs co;
    double z1 = 0.0, z2 = 0.0;
};

//==============================================================================
// EnvelopeFollower — attack/release detector with peak or RMS sensing.
// Times are in seconds; converted to per-sample one-pole coefficients.
//==============================================================================

class EnvelopeFollower
{
public:
    enum class Mode { Peak, Rms };

    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate > 0.0 ? sampleRate : 48000.0;
        reset();
    }

    void reset() noexcept { env = 0.0; }

    void setMode (Mode m) noexcept { mode = m; }

    void setAttack  (double seconds) noexcept { aCoeff = onePoleCoeff (seconds, sr); }
    void setRelease (double seconds) noexcept { rCoeff = onePoleCoeff (seconds, sr); }

    /** Feed a sample, returns the tracked envelope (linear magnitude). */
    inline double process (double x) noexcept
    {
        double in = (mode == Mode::Rms) ? (x * x) : std::abs (x);
        const double coeff = (in > env) ? aCoeff : rCoeff;
        env = flush (in + coeff * (env - in));
        return (mode == Mode::Rms) ? std::sqrt (std::max (0.0, env)) : env;
    }

    inline double value() const noexcept
    {
        return (mode == Mode::Rms) ? std::sqrt (std::max (0.0, env)) : env;
    }

private:
    double sr = 48000.0;
    double aCoeff = 0.0, rCoeff = 0.0;
    double env = 0.0;
    Mode mode = Mode::Peak;
};

//==============================================================================
// Deterministic RNG — xorshift128, for reproducible noise & TMT tolerances.
// Reproducibility matters: a given profile seed must always yield the same
// component tolerances, and noise generators must be resettable.
//==============================================================================

class Xorshift
{
public:
    explicit Xorshift (uint32_t seed = 0x9E3779B9u) noexcept { setSeed (seed); }

    void setSeed (uint32_t seed) noexcept
    {
        // Guard against the all-zero state.
        s = (seed == 0u) ? 0xDEADBEEFu : seed;
        // Warm up.
        for (int i = 0; i < 8; ++i)
            nextU32();
    }

    inline uint32_t nextU32() noexcept
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }

    /** Uniform double in [0, 1). */
    inline double nextUnipolar() noexcept
    {
        return (double) (nextU32() >> 8) * (1.0 / 16777216.0);
    }

    /** Uniform double in [-1, 1). */
    inline double nextBipolar() noexcept
    {
        return nextUnipolar() * 2.0 - 1.0;
    }

    /** Approx. Gaussian via central limit (sum of 4 uniforms), zero mean. */
    inline double nextGaussian() noexcept
    {
        double sum = 0.0;
        for (int i = 0; i < 4; ++i)
            sum += nextUnipolar();
        return (sum - 2.0) * (1.0 / 0.8164965809); // normalise to ~unit variance
    }

private:
    uint32_t s = 0x9E3779B9u;
};

//==============================================================================
// Saturators / waveshapers — static, allocation-free nonlinearities.
//==============================================================================

namespace shape
{
    /** Hyperbolic-tangent soft clip (smooth, symmetric — odd harmonics). */
    inline double tanhClip (double x, double drive = 1.0) noexcept
    {
        return std::tanh (x * drive);
    }

    /** Cubic soft clip, hard-limited beyond |x| > 1/drive. */
    inline double cubic (double x, double drive = 1.0) noexcept
    {
        const double xd = x * drive;
        if (xd >= 1.0)  return 2.0 / 3.0;
        if (xd <= -1.0) return -2.0 / 3.0;
        return xd - (xd * xd * xd) / 3.0;
    }

    /** Asymmetric shaper — introduces even harmonics via a DC-ish bias term. */
    inline double asymmetric (double x, double bias) noexcept
    {
        const double b = clampT (bias, -0.9, 0.9);
        return std::tanh (x + b) - std::tanh (b);
    }

    /** Hard clip to +/- ceiling. */
    inline double hardClip (double x, double ceil = 1.0) noexcept
    {
        return clampT (x, -ceil, ceil);
    }
} // namespace shape

//==============================================================================
// Radix-2 FFT (in-place, double) — for the spectrum analyser and offline tests.
// Not used on the audio thread's critical path; the analyser copies samples
// into a ring buffer and transforms on the message/timer thread.
//==============================================================================

class RealFFT
{
public:
    /** order gives a size of 2^order. */
    explicit RealFFT (int order = 11) { setOrder (order); }

    void setOrder (int order)
    {
        fftOrder = clampT (order, 2, 15);
        n = 1u << fftOrder;
        re.assign (n, 0.0);
        im.assign (n, 0.0);
        buildTwiddles();
    }

    int size() const noexcept { return (int) n; }

    /** Forward transform of real input (length n). Fills magnitude[] (length n/2). */
    void magnitude (const double* input, double* magOut) const
    {
        std::vector<double> r (re), i (im);
        for (size_t k = 0; k < n; ++k) { r[k] = input[k]; i[k] = 0.0; }
        transform (r.data(), i.data(), false);
        const size_t half = n / 2;
        const double norm = 2.0 / (double) n;
        for (size_t k = 0; k < half; ++k)
            magOut[k] = std::sqrt (r[k] * r[k] + i[k] * i[k]) * norm;
    }

    /** In-place complex transform (exposed for tests / round-trip checks). */
    void transform (double* r, double* i, bool inverse) const
    {
        // Bit-reversal permutation.
        for (size_t a = 1, b = 0; a < n; ++a)
        {
            size_t bit = n >> 1;
            for (; b & bit; bit >>= 1)
                b ^= bit;
            b ^= bit;
            if (a < b) { std::swap (r[a], r[b]); std::swap (i[a], i[b]); }
        }

        for (size_t len = 2; len <= n; len <<= 1)
        {
            const size_t half = len >> 1;
            const size_t step = n / len;
            for (size_t start = 0; start < n; start += len)
            {
                size_t tw = 0;
                for (size_t k = 0; k < half; ++k, tw += step)
                {
                    const double wr = cosT[tw];
                    const double wi = inverse ? sinT[tw] : -sinT[tw];
                    const size_t p = start + k, q = start + k + half;
                    const double xr = r[q] * wr - i[q] * wi;
                    const double xi = r[q] * wi + i[q] * wr;
                    r[q] = r[p] - xr; i[q] = i[p] - xi;
                    r[p] += xr;       i[p] += xi;
                }
            }
        }

        if (inverse)
        {
            const double inv = 1.0 / (double) n;
            for (size_t k = 0; k < n; ++k) { r[k] *= inv; i[k] *= inv; }
        }
    }

private:
    void buildTwiddles()
    {
        cosT.assign (n, 0.0);
        sinT.assign (n, 0.0);
        for (size_t k = 0; k < n; ++k)
        {
            const double ang = kTwoPi * (double) k / (double) n;
            cosT[k] = std::cos (ang);
            sinT[k] = std::sin (ang);
        }
    }

    int fftOrder = 11;
    size_t n = 2048;
    std::vector<double> re, im;   // scratch templates
    std::vector<double> cosT, sinT;
};

} // namespace teal
