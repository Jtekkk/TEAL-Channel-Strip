# Testing

## Approach

Because the DSP core (`Source/dsp/`) has **no JUCE dependency**, every audio-
processing algorithm is unit-tested with a plain C++17 compiler — no plugin
host, no audio device, no JUCE. Tests assert on real, measurable behaviour
(frequency responses via closed-form magnitude or FFT, gain-reduction curves,
harmonic content, latency budgets, denormal/NaN safety, and bit-exact bypass),
not just "it runs". This is what makes the algorithms trustworthy and is why the
suite runs on every push across Linux, macOS and Windows (see `.github/workflows/ci.yml`).

The harness is a tiny header (`Tests/TestHarness.h`) providing `TEAL_TEST`,
`CHECK`, `CHECK_MSG` and `CHECK_CLOSE` — no third-party framework.

## Running

```bash
cmake -S . -B build-tests -DTEAL_BUILD_PLUGIN=OFF
cmake --build build-tests -j
ctest --test-dir build-tests --output-on-failure
```

## Current results

**12 suites, 122 test cases, 100 % passing.**

| Suite | Cases | Covers |
|-------|------:|--------|
| `test_core` | 14 | dB↔gain, denormal flush, log maps, `SmoothedValue`, all biquad responses, envelope follower, DC blocker, RNG determinism, FFT round-trip & tone detection |
| `test_oversampler_sat` | 6 | oversampler passthrough & latency budget, THD cleanliness, harmonic generation, monotonic drive, boundedness |
| `test_support` | 12 | TMT determinism/bounds/depth, V-gain noise level & determinism, peak/PPM/VU/GR meter ballistics |
| `test_filter` | 10 | HPF/LPF cut, 18 dB/oct slope, ×3/÷3 shifts, bypass exactness, process-vs-response linkage, stability |
| `test_gate` | 13 | gate vs expander curves, range/threshold shift, key-listen, sidechain filtering, invert, GR metering |
| `test_compressor` | 11 | static curve, ratio monotonicity, knee shapes, makeup, parallel mix, ambience, external key |
| `test_limiter` | 12 | ceiling hold, clip mode bounds, makeup, mix, latency modes, stability under bursts |
| `test_eq` | 11 | per-band gain/centre, notch, Q width, sheen/glow, bypass, response-vs-process |
| `test_exciter` | 9 | even→2f / odd→3f generation, blend, tone tilt, drive scaling, boundedness, latency |
| `test_character` | 9 | passthrough, hum tone, radio band-limit, noise floor, wow/flutter modulation, transformer voicing, stability |
| `test_stereo` | 11 | width extremes, mono-maker fold, M/S solo, bypass exactness |
| `test_delay` | 4 | integer delay correctness and constant-latency compensation invariant |

## What is *not* covered here

The JUCE integration layer (`Source/plugin`, `Source/gui`) is not exercised by
this suite — it requires JUCE and a host. Validate it with a full plugin build
plus [`pluginval`](https://github.com/Tracktion/pluginval) and the VST3 test
host (see [BUILDING.md](BUILDING.md)). The DSP that the plugin layer drives is,
however, fully covered above.
