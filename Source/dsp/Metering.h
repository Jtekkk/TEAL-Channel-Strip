/*
    ==============================================================================
    TEAL Channel Strip — Metering.h

    Meter ballistics for the strip's displays:
      * PeakMeter        — sample-peak with hold + decay and an overload flag.
      * PpmMeter         — quasi-peak programme meter (IEC-ish), 0 dBu = -20 dBFS default.
      * VuMeter          — 300 ms VU integration, 0 VU = -10 dBFS default.
      * GainReductionMeter — smoothed GR display for gate/comp/limiter.

    The PPM and VU references are user-calibratable (stored across sessions) with a
    one-click return to the defaults above.
    ==============================================================================
*/

#pragma once

#include "Core.h"

namespace teal
{

//==============================================================================
// Sample-peak meter with fast attack, slow decay, hold and overload latch.
//==============================================================================
class PeakMeter
{
public:
    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        // ~1.7 dB per 100 ms decay -> gentle fall-back.
        decayPerSample = std::pow (10.0, (-20.0 / (sr * 1.5)) * 0.05);
        reset();
    }

    void reset() noexcept { peak = 0.0; holdCounter = 0; overload = false; }

    inline void process (double x) noexcept
    {
        const double a = std::abs (x);
        if (a >= peak)
        {
            peak = a;
            holdCounter = (int) (sr * 0.75); // 750 ms hold
        }
        else if (holdCounter > 0)
        {
            --holdCounter;
        }
        else
        {
            peak *= decayPerSample;
        }
        if (a > 1.0) overload = true;      // full-scale overload latch
    }

    double getPeak()   const noexcept { return peak; }
    double getPeakDb() const noexcept { return gainToDb (peak); }
    bool   isOverload() const noexcept { return overload; }
    void   clearOverload() noexcept { overload = false; }

private:
    double sr = 48000.0;
    double peak = 0.0;
    double decayPerSample = 0.9999;
    int    holdCounter = 0;
    bool   overload = false;
};

//==============================================================================
// Quasi-peak programme meter (Type-II-ish): fast integration, slow fall-back.
//==============================================================================
class PpmMeter
{
public:
    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        // Integration ~10 ms attack, decay ~ 1.5 s over 24 dB.
        attackCoeff = onePoleCoeff (0.010, sr);
        releaseCoeff = onePoleCoeff (0.650, sr);
        reset();
    }

    void reset() noexcept { env = 0.0; }

    void  setReferenceDbfs (double dbfs) noexcept { refDbfs = dbfs; }
    double getReferenceDbfs() const noexcept { return refDbfs; }
    void  resetReferenceToDefault() noexcept { refDbfs = kDefaultRefDbfs; }

    inline void process (double x) noexcept
    {
        const double a = std::abs (x);
        const double c = (a > env) ? attackCoeff : releaseCoeff;
        env = flush (a + c * (env - a));
    }

    /** Reading in dBFS. */
    double getDbfs() const noexcept { return gainToDb (env); }
    /** Reading referred to the calibrated reference (0 = reference level, e.g. dBu). */
    double getDbRelative() const noexcept { return getDbfs() - refDbfs; }

    static constexpr double kDefaultRefDbfs = -20.0; // 0 dBu = -20 dBFS

private:
    double sr = 48000.0;
    double env = 0.0;
    double attackCoeff = 0.0, releaseCoeff = 0.0;
    double refDbfs = kDefaultRefDbfs;
};

//==============================================================================
// VU meter — ~300 ms RMS-style integration, symmetric.
//==============================================================================
class VuMeter
{
public:
    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        coeff = onePoleCoeff (0.300 / 2.2, sr); // ~300 ms rise-to-99% ballistic
        reset();
    }

    void reset() noexcept { meanSq = 0.0; }

    void  setReferenceDbfs (double dbfs) noexcept { refDbfs = dbfs; }
    double getReferenceDbfs() const noexcept { return refDbfs; }
    void  resetReferenceToDefault() noexcept { refDbfs = kDefaultRefDbfs; }

    inline void process (double x) noexcept
    {
        const double sq = x * x;
        meanSq = flush (sq + coeff * (meanSq - sq));
    }

    double getDbfs() const noexcept { return gainToDb (std::sqrt (std::max (0.0, meanSq))); }
    double getVu()   const noexcept { return getDbfs() - refDbfs; }

    static constexpr double kDefaultRefDbfs = -10.0; // 0 VU = -10 dBFS

private:
    double sr = 48000.0;
    double meanSq = 0.0;
    double coeff = 0.0;
    double refDbfs = kDefaultRefDbfs;
};

//==============================================================================
// Gain-reduction meter — smooths an instantaneous GR (dB, <= 0) for display,
// with a fast attack (grab) and slower release (recover).
//==============================================================================
class GainReductionMeter
{
public:
    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        attackCoeff  = onePoleCoeff (0.005, sr);
        releaseCoeff = onePoleCoeff (0.150, sr);
        reset();
    }

    void reset() noexcept { grDb = 0.0; }

    /** Feed the current gain-reduction in dB (0 = none, negative = reducing). */
    inline void push (double instantaneousGrDb) noexcept
    {
        instantaneousGrDb = std::min (0.0, instantaneousGrDb);
        // "More reduction" (more negative) should grab quickly; recovery is slow.
        const double c = (instantaneousGrDb < grDb) ? attackCoeff : releaseCoeff;
        grDb = flush (instantaneousGrDb + c * (grDb - instantaneousGrDb));
    }

    double getGrDb() const noexcept { return grDb; }

private:
    double sr = 48000.0;
    double grDb = 0.0;
    double attackCoeff = 0.0, releaseCoeff = 0.0;
};

} // namespace teal
