/*
    ==============================================================================
    TEAL Channel Strip — DelayLine.h

    A minimal integer sample delay used for latency compensation. The strip
    chains several oversampled non-linear stages whose latency depends on which
    sections are engaged; to give the host a single, stable plugin-delay figure
    we report a fixed maximum and top up the shortfall with this delay so the
    total latency is constant regardless of what is switched on.

    Pure C++, allocation-free after prepare(), denormal-safe.
    ==============================================================================
*/

#pragma once

#include "Core.h"

namespace teal
{

class IntegerDelay
{
public:
    /** maxDelay is the largest delay (samples) that will ever be requested. */
    void prepare (int maxDelay)
    {
        size = std::max (1, maxDelay + 1);
        buffer.assign ((size_t) size, 0.0);
        writePos = 0;
        delaySamples = 0;
    }

    void reset() noexcept
    {
        std::fill (buffer.begin(), buffer.end(), 0.0);
        writePos = 0;
    }

    /** Set the current delay in samples (clamped to [0, maxDelay]). */
    void setDelay (int samples) noexcept
    {
        delaySamples = clampT (samples, 0, size - 1);
    }

    int getDelay() const noexcept { return delaySamples; }

    inline double process (double x) noexcept
    {
        buffer[(size_t) writePos] = x;
        int readPos = writePos - delaySamples;
        if (readPos < 0) readPos += size;
        const double y = buffer[(size_t) readPos];
        if (++writePos >= size) writePos = 0;
        return y;
    }

private:
    std::vector<double> buffer;
    int size = 1;
    int writePos = 0;
    int delaySamples = 0;
};

} // namespace teal
