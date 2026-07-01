/* Tests for DelayLine.h — integer latency-compensation delay. */

#include "TestHarness.h"
#include "../Source/dsp/DelayLine.h"

using namespace teal;

TEAL_TEST (delay_zero_is_passthrough)
{
    IntegerDelay d; d.prepare (64); d.setDelay (0);
    for (int i = 0; i < 100; ++i)
    {
        const double x = std::sin (0.1 * i);
        CHECK_CLOSE (d.process (x), x, 1e-12);
    }
}

TEAL_TEST (delay_delays_by_n)
{
    IntegerDelay d; d.prepare (64); d.setDelay (10);
    std::vector<double> in (200), out (200);
    for (int i = 0; i < 200; ++i) { in[i] = (double) i; out[i] = d.process (in[i]); }
    // First 10 outputs are the initial zeros; thereafter out[i] == in[i-10].
    for (int i = 10; i < 200; ++i)
        CHECK_CLOSE (out[i], in[i - 10], 1e-12);
    for (int i = 0; i < 10; ++i)
        CHECK (out[i] == 0.0);
}

TEAL_TEST (delay_change_is_bounded)
{
    IntegerDelay d; d.prepare (100);
    d.setDelay (76);
    CHECK (d.getDelay() == 76);
    d.setDelay (1000);            // clamp to max
    CHECK (d.getDelay() == 100);
    d.setDelay (-5);
    CHECK (d.getDelay() == 0);
}

TEAL_TEST (delay_constant_total_latency)
{
    // Emulates the processor's use: a variable "engaged" latency plus a
    // compensation delay must sum to a constant reported latency.
    const int reported = 76;
    IntegerDelay comp; comp.prepare (reported);

    for (int engaged : { 0, 15, 38, 76 })
    {
        comp.reset();
        comp.setDelay (reported - engaged);
        // The compensation delay equals reported-engaged, so engaged+comp == reported.
        CHECK (engaged + comp.getDelay() == reported);
    }
}

int main() { return ::tealtest::runAll(); }
