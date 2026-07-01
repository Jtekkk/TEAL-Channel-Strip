# TEAL Channel Strip — Architecture

This document describes how the plugin is put together. The guiding principle is
a strict separation between a **portable, JUCE-independent DSP core** and a thin
**JUCE integration layer**. That split is what lets the entire audio-processing
core be unit-tested with a bare compiler (no JUCE, no host), and keeps the
algorithms auditable and reusable.

```
┌──────────────────────────────────────────────────────────────────────┐
│  JUCE layer (Source/plugin, Source/gui)                                │
│  • AudioProcessor / AudioProcessorEditor                               │
│  • APVTS parameter tree, oversampling coordination, state, presets     │
│  • LookAndFeel, components, spectrum & EQ displays                     │
└───────────────▲──────────────────────────────────────────────────────┘
                │ plain double* buffers, POD Params structs
┌───────────────┴──────────────────────────────────────────────────────┐
│  DSP core (Source/dsp) — pure C++17, no JUCE                           │
│  Core primitives + one class per processing stage                     │
└──────────────────────────────────────────────────────────────────────┘
```

## DSP core (`Source/dsp/`)

Every stage is a header-only class in namespace `teal`, built only on the C++
standard library and the shared primitives in `Core.h`. Internal processing is
64-bit `double`. Nothing allocates on the audio thread after `prepare()`, and
every recursive/feedback path is denormal-flushed (`teal::flush`).

| File | Responsibility |
|------|----------------|
| `Core.h` | Shared primitives: denormal flush, dB↔gain, log mappings, `SmoothedValue`, `OnePole`, `DcBlocker`, RBJ `Biquad` (+ coefficient factories & magnitude response), `EnvelopeFollower`, `Xorshift` RNG, waveshapers, radix-2 `RealFFT`. |
| `Oversampler.h` | Windowed-sinc half-band FIR (31 taps → 15-sample latency) 2× and 4× oversampling for the non-linear stages. |
| `Saturation.h` | Harmonic saturator used by the master THD control (odd/even blend, oversampled, DC-blocked). |
| `FilterStage.h` | Front-of-strip HPF + LPF, true 18 dB/oct (12 dB biquad + 6 dB one-pole), with the ×3 / ÷3 range extensions. |
| `GateExpander.h` | Gate/expander with sidechain HPF/LPF, hold, fixed attack bank, curved/linear release, key-listen, GR metering. |
| `Compressor.h` | Feed-forward compressor, soft/hard knee, auto-release, sidechain HP, parallel mix, ambience (difference) mode. |
| `Limiter.h` | Zero-latency brickwall limiter with a safety clip, plus an oversampled hard-clip mode and parallel mix. |
| `Equalizer.h` | Four-band EQ: HF/LF switchable shelf/peak (+sheen/glow), HMF/LMF peak/notch with Q and range shifts, ±18 dB. |
| `HarmonicExciter.h` | Independent even/odd harmonic generation (tanh-bounded, oversampled), tone tilt, drive, blend, parallel mix. |
| `CharacterGenerator.h` | Tape/Vinyl/Tube/Radio/Hum coloration: pitch-mod (wow/flutter), source saturation, transformer voicing, noise/hiss/crackle, age. |
| `StereoTools.h` | Mono maker (LR crossover fold), M/S stereo width, and M/S solo. |
| `NoiseGen.h` | Master "V-Gain" analog-style pink noise texture (decorrelated L/R). |
| `Metering.h` | Peak (+overload), quasi-peak PPM, VU, and gain-reduction meter ballistics, all with calibratable references. |
| `Tmt.h` | Per-channel tolerance modelling — deterministic component trims per profile for analog channel-to-channel variance. |
| `DelayLine.h` | Integer delay used for constant-latency compensation (see below). |

### Module contract

```cpp
struct Params { /* plain, de-normalised values: Hz, dB, seconds, ratios, enums */ };
void prepare (double sampleRate, int maxBlockSize);   // may allocate
void reset ();                                         // clears state
void setParams (const Params&);                        // per-block, allocation-free
void process (double* left, double* right, int n);     // in-place stereo
// + metering getters (gainReductionDb, latencySamples, magnitudeAt…) where relevant
```

Dynamics stages additionally accept an external key
(`process(L, R, keyL, keyR, n)`) so the router can feed them a filtered/EQ'd
sidechain.

## JUCE layer (`Source/plugin/`, `Source/gui/`)

- **`ParameterIDs.h`** — the single source of truth for every automatable ID
  (JUCE-free, so tests can check uniqueness too).
- **`Parameters.cpp`** — builds the `AudioProcessorValueTreeState` layout with
  proper ranges, log skews, units and defaults (~90 parameters).
- **`PluginProcessor`** — owns the DSP chain, converts the host's `float`
  buffers to/from the `double` core, maps APVTS → each module's `Params`, applies
  TMT per-channel trims, coordinates oversampling latency, manages A/B/C/D
  snapshots (message-thread apply via `AsyncUpdater`), undo, and state.
- **`TealLookAndFeel` / `Components` / `SectionComponent`** — the console UI: knobs,
  toggle switches, LEDs, level/GR meters, the FFT spectrum analyser and the EQ
  response curve. The whole UI is laid out at a fixed logical size and scaled by
  an affine transform for 100–200 % zoom.

### Signal flow

```
input gain
  → filters              (routing: Input / Sidechain / Post)
  → gate / expander       (keyed by the routed sidechain)
  → compressor            (keyed by the routed sidechain)
  → limiter
  → EQ                    (routing: Pre / Post / Sidechain)
  → THD saturation        (per-channel, TMT-trimmed)
  → harmonic exciter
  → character generator
  → V-gain noise
  → mono maker / stereo width / M-S solo
  → output gain, phase, mute
```

Metering taps the input or output (per the Meter Position control); the spectrum
analyser taps pre or post via a lock-free FIFO drained by the editor.

### Latency & PDC

Up to four oversampled non-linear stages run in series (THD, exciter, character,
limiter clip). Their combined latency at all sample rates is **75 samples**
(< the 128-sample budget). Because a stage only incurs its latency while
engaged, the processor reports a **fixed** latency (`kThdReserve + kExcReserve +
kCharReserve + kLimReserve = 76`) and tops up the shortfall each block with an
`IntegerDelay`, so the host always sees one stable PDC figure regardless of what
is switched on.

### Per-channel variation (TMT)

`TmtBank` deterministically derives a small set of realistic component trims
(level, filter/Q detune, saturation drive/bias, L/R imbalance, noise) from a
`(seed, profileIndex)` pair. In **Analog** stereo mode the two sides use
adjacent profiles for subtle width and depth; in **Digital** mode both sides
share one profile for a perfectly matched result. "Random One/All" reassign
profiles across one or every instance in the session.

## Real-time safety

- `juce::ScopedNoDenormals` around `processBlock`; core paths also flush.
- No heap allocation on the audio thread: working buffers are sized in
  `prepareToPlay`; parameter reads use a warmed `thread_local` key buffer;
  `parameterChanged` only stores an atomic and triggers an async update.
- The analyser uses a single-producer/single-consumer `AbstractFifo`.
