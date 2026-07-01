# TEAL Channel Strip

**A professional console-style channel processor — VST3 / AU / Standalone — built with JUCE.**

TEKK Engineering Audio Labs

The TEAL Channel Strip models a complete front-to-back large-format analog
console channel: input conditioning, a gate/expander, a compressor, a limiter, a
four-band musical EQ, and a mastering-grade output stage with harmonic drive,
per-channel component variation, metering and stereo tools — plus a harmonic
exciter, a media/circuit character generator, and a real-time spectrum analyser.

![TEAL Channel Strip UI](teal_channel_strip_ui.png)

---

## Highlights

- **Full console signal path** — filters → gate/expander → compressor → limiter →
  4-band EQ → THD saturation → exciter → character → mono-maker/width → output.
- **64-bit internal processing** end to end, with denormal protection and
  click-free parameter smoothing throughout.
- **Oversampling** on every non-linear stage (THD, exciter, character, limiter
  clip) so generated harmonics don't alias — total added latency **75 samples**,
  well under the 128-sample target at 44.1 kHz–192 kHz, reported to the host as a
  single stable PDC figure.
- **Per-channel variation (TMT)** — each of 128 channel profiles applies subtle,
  realistic component tolerances; run Analog stereo for two profiles (width and
  depth) or Digital for a perfectly matched result. "Random One/All" spread
  variation across a whole mix.
- **Flexible routing** — filters can sit at the input, in the dynamics sidechain,
  or post-dynamics; the EQ can be pre, post, or into the sidechain.
- **Complete UI** — vector LookAndFeel with 100–200 % zoom, real-time spectrum
  analyser (pre/post, slope, peak-hold), live EQ response curve, PPM/VU/peak and
  gain-reduction metering, A/B/C/D snapshots, copy/paste, undo/redo.
- **Verified DSP** — the entire audio core is JUCE-independent and covered by
  **122 unit tests** that run on every push (Linux/macOS/Windows).

## Architecture at a glance

The project is split into a **portable, JUCE-free DSP core** (`Source/dsp/`) and
a thin **JUCE integration layer** (`Source/plugin/`, `Source/gui/`). That split
is what lets the whole audio core be unit-tested with a bare compiler and keeps
the algorithms auditable and reusable. See **[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)**.

```
Source/
  dsp/        pure C++17 DSP — one class per stage, header-only, no JUCE
  plugin/     AudioProcessor, APVTS parameters, state, presets, editor
  gui/        LookAndFeel, components, spectrum & EQ displays
Tests/        JUCE-free unit-test suite (built with a plain compiler)
docs/         architecture, build, testing, and the operation manual
```

## Build

JUCE 8 is fetched automatically.

```bash
# Full plugin (VST3 / AU / Standalone)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

# DSP unit tests only — no JUCE, no network
cmake -S . -B build-tests -DTEAL_BUILD_PLUGIN=OFF
cmake --build build-tests -j && ctest --test-dir build-tests --output-on-failure
```

Full details, options, offline builds and validation: **[docs/BUILDING.md](docs/BUILDING.md)**.

## Testing

122 behavioural unit tests across 12 suites, 100 % passing — see
**[docs/TESTING.md](docs/TESTING.md)**.

## Documentation

- **[Operation manual](docs/MANUAL.md)** — every control, section by section
  (also provided as a PDF).
- **[Architecture](docs/ARCHITECTURE.md)** — module map, signal flow, latency &
  PDC strategy, real-time-safety notes.
- **[Building](docs/BUILDING.md)** · **[Testing](docs/TESTING.md)**

## Requirements

CMake ≥ 3.20 and a C++17 compiler. On Linux, install the usual JUCE dev packages
(ALSA, X11, Freetype, WebKitGTK) for the plugin build; the DSP tests need none.

## Status & platforms

Windows, macOS and Linux. The DSP core is fully implemented and verified; the
JUCE plugin/UI layer builds against JUCE 8. Compiled installers are produced from
the standard CMake build above.

---

*TEKK Engineering Audio Labs — all product names and specifications are those of
the TEAL Channel Strip. This is original work.*
