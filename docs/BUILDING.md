# Building the TEAL Channel Strip

## Requirements

- **CMake** ≥ 3.20
- A **C++17** compiler (GCC 9+, Clang 10+, MSVC 2019+, or Apple Clang)
- Git (the build fetches JUCE automatically)
- Platform toolkits for the plugin build:
  - **Linux:** ALSA, X11, Freetype, WebKitGTK dev packages, e.g.
    `sudo apt install libasound2-dev libx11-dev libxrandr-dev libxinerama-dev \
     libxcursor-dev libfreetype6-dev libcurl4-openssl-dev`
  - **macOS:** Xcode command-line tools
  - **Windows:** Visual Studio 2019/2022 with the Desktop C++ workload

## The two build configurations

The project intentionally separates the JUCE-free DSP core from the plugin, so
you can build either independently.

### 1. DSP unit tests only (no JUCE, no network)

Fast, dependency-free, and what CI runs on every push:

```bash
cmake -S . -B build-tests -DTEAL_BUILD_PLUGIN=OFF -DTEAL_BUILD_TESTS=ON
cmake --build build-tests -j
ctest --test-dir build-tests --output-on-failure
```

### 2. Full plugin (VST3 / AU / Standalone)

JUCE 8 is fetched automatically via `FetchContent`:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Build outputs land under `build/TealChannelStrip_artefacts/Release/`:

- `VST3/TEAL Channel Strip.vst3`
- `AU/TEAL Channel Strip.component` (macOS only)
- `Standalone/TEAL Channel Strip` (a runnable app for quick auditioning)

#### Options

| Option | Default | Meaning |
|--------|---------|---------|
| `TEAL_BUILD_PLUGIN` | `ON` | Build the JUCE plugin. |
| `TEAL_BUILD_TESTS`  | `ON` | Build the DSP unit-test suite. |
| `TEAL_BUILD_AU`     | `ON` | Build the AU format (macOS only). |
| `TEAL_JUCE_TAG`     | `8.0.4` | JUCE git tag to fetch. |
| `JUCE_DIR`          | — | Path to a local JUCE checkout for **offline** builds (skips the fetch). |

Offline example:

```bash
cmake -S . -B build -DJUCE_DIR=/path/to/JUCE -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

## Installing the built plugin

- **Linux:** copy the `.vst3` to `~/.vst3/`
- **macOS:** copy the `.vst3` to `~/Library/Audio/Plug-Ins/VST3/` and the
  `.component` to `~/Library/Audio/Plug-Ins/Components/`
- **Windows:** copy the `.vst3` to `C:\Program Files\Common Files\VST3\`

## Validating the plugin

[`pluginval`](https://github.com/Tracktion/pluginval) and Steinberg's
`VST3PluginTestHost` are the recommended validators:

```bash
pluginval --strictness-level 10 --validate "build/TealChannelStrip_artefacts/Release/VST3/TEAL Channel Strip.vst3"
```
