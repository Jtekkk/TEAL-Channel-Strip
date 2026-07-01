# TEAL Channel Strip — Operation Manual

> This is the full operation manual (also provided as `TEAL_Channel_Strip_Manual (1).pdf`). For the project overview, build and test instructions, see the [README](../README.md).

# TEAL-Channel-Strip
A full-featured channel processor combining filtering, a flexible dynamics stage, a four-band musical
equalizer, and a mastering-grade output section — all in a single strip.
This manual describes every control on the strip and how the sections route together. Read it front-to-back the
first time, then keep it handy as a reference while you mix.
Operation Manual
TEKK Engineering Audio Labs
TEAL CHANNEL STRIP
Introduction
The TEAL Channel Strip is a complete front-to-back signal path modeled on the workflow of a large-format
analog console channel. It gives you input conditioning, a gate and expander, a compressor, a limiter, a
four-band equalizer, and an output stage with harmonic coloration and stereo tools — arranged so the signal
flows the way it would across a real desk.
Where the strip goes beyond a straightforward console emulation is in its per-instance component variation.
Rather than applying one identical transfer curve to every instance you open, the strip can model small, realistic
differences between channels, so a full mix built from many instances gains the subtle spread of width and
depth you get from a real console where no two channels are electrically identical.
What's in the strip
Reading left to right, the strip is organized into: high- and low-pass filters; a gate/expander with its own sidechain
filtering; a compressor with parallel mix and sidechain high-pass; a limiter with a clip mode; a four-band EQ with
shelf and peak options; and a master section with input/output gain, harmonic drive, channel selection,
metering, and mono/width tools. A lower row adds a harmonic exciter, a character generator for media and
circuit coloration, and a real-time spectrum analyzer.
Per-channel variation
The strip offers a large bank of selectable channel profiles. Each profile applies a slightly different set of
component values within real-world tolerance ranges, so every profile has its own subtle character. Spreading
different profiles across the tracks in a mix reintroduces the natural channel-to-channel variance of an analog
desk. In a stereo instance you can run two adjacent profiles — one per side — or lock both sides to the same
profile for a perfectly matched, fully digital result.
TEKK Engineering Audio Labs  —  Operation Manual
2
TEAL CHANNEL STRIP
Filters
The filter section sits at the front of the strip and removes unwanted energy at the frequency extremes before
the rest of the processing.
HPF On
Engages or bypasses the high-pass filter.
LPF On
Engages or bypasses the low-pass filter.
HPF Frequency
Sweeps the high-pass corner across a 20 Hz–300 Hz range, with an extended 60 Hz–900 Hz range available.
The slope is 18 dB/octave, steep enough to clear rumble and low-end mud cleanly.
LPF Frequency
Sweeps the low-pass corner across a 4.5 kHz–30 kHz range, with an extended 1.5 kHz–10 kHz range available.
Also 18 dB/octave, useful for taming harshness, hiss, and sizzle at the top.
HPF x3 / LPF ÷3
Range-shift switches that multiply the high-pass corner by three and divide the low-pass corner by three
respectively, opening up the extended frequency ranges noted above. These are strip-only conveniences that
expand the reach of each filter.
Filter Routing
Determines where the filters act in the signal path: immediately after the input stage, feeding the dynamics
sidechain, or after the compressor/gate. Routing the filters into the sidechain lets you shape what the dynamics
respond to without altering the audio itself.
TEKK Engineering Audio Labs  —  Operation Manual
3
TEAL CHANNEL STRIP
Gate / Expander
The gate/expander controls the level of the signal when it drops below a set threshold — either shutting it down
(gate) or gently reducing it (expander). A dedicated sidechain filter lets you fine-tune what triggers it.
Gate In
Engages or bypasses the gate/expander section.
Gate / Expand
Switches between hard gating and expansion. In expander mode the signal below threshold is reduced at a
variable ratio with a gentle, over-easy character rather than being cut off abruptly.
Invert
Flips the section's behavior so you hear the material that would normally be attenuated, and vice versa — handy
for isolating what the gate is removing.
Threshold
Sets the level below which attenuation begins. A separate range-shift option lowers the threshold window by 30
dB for very quiet material.
Range
Sets how deep the gating or expansion goes. Fully counter-clockwise (range at zero) disables the section
entirely.
Ratio / Hold
In expander mode this sets the reduction ratio below threshold, with the range control still capping the maximum
attenuation. In gate mode the same knob sets hold time — how long the gate stays open after the signal falls
below threshold before it starts to close.
Release
Sets how quickly level is reduced once the signal passes below threshold. A linear-release option gives a
constant dB-per-second slope across the whole reduction range, versus the default curve which moves faster at
first and eases off toward maximum reduction.
Attack
Three fixed settings. Medium is the all-purpose choice; fast preserves sharp transients on material like drums;
slow deliberately softens transients for smooth fade-ins.
Key Listen
Monitors the signal feeding the gate's sidechain so you can hear exactly what's triggering it, including any
sidechain filtering or routed EQ.
Sidechain HPF / LPF
Additional high-pass and low-pass filters in the gate sidechain, each with its own cutoff and a high-Q option that
emphasizes the frequencies just past the cutoff — useful for making the gate key off a specific part of the
spectrum.
TEKK Engineering Audio Labs  —  Operation Manual
4
TEAL CHANNEL STRIP
Compressor
The compressor reduces dynamic range above a threshold, with flexible knee, timing, and blending options
including parallel compression.
Comp In
Engages or bypasses the compressor.
Threshold
Sets the level at which gain reduction begins.
Ratio
Sets how firmly signal above the threshold is compressed.
Hard Knee
Changes the shape of the transition into compression. Off, the compressor eases in gradually and only reaches
the set ratio some distance above threshold (soft knee). On, the transition is more abrupt.
Attack
Sets how quickly compression engages once the signal rises above threshold.
Release
Sets how quickly the signal recovers once it falls back below threshold. An auto-release option replaces the
manual control with a program-dependent release.
Makeup Gain
Adds level after compression to compensate for the gain reduction.
Ambience
Outputs the difference between the compressed and uncompressed signal rather than the processed audio
itself. With no gain reduction occurring the two are identical, so the difference — and the output — is silence; as
the compressor works, you hear only what it is changing. This makes it easy to hear exactly what the
compressor is doing. Only the compressor drives this effect; makeup gain is applied afterward so you keep
intuitive level control.
Comp Mix
Blends the fully processed compressor path (including makeup gain and ambience) against the dry signal, for
parallel compression.
Comp HP
A high-pass filter at the start of the compressor sidechain, so low-frequency energy drives the compressor less.
TEKK Engineering Audio Labs  —  Operation Manual
5
TEAL CHANNEL STRIP
Limiter
The limiter catches peaks above its threshold and includes a clip mode for transient control plus a parallel mix.
Limiter In
Engages or bypasses the limiter.
Threshold
Sets the level at which limiting begins.
Release
Sets how quickly the signal recovers once it falls below threshold.
Fast Attack
Allows even very short transients to trigger gain reduction.
Makeup Gain
Adds level after limiting to compensate for reduction or to push the output harder.
Clip
Clips off very fast transients using ultra-fast attack and release, effectively bypassing the release setting. On
transient-heavy sources like drums this can shave peaks while leaving the body intact, often more transparently
than conventional limiting; on other sources it introduces audible distortion that can be used as an effect.
Engaging Fast Attack makes the clipping harder still.
Limiter Mix
Blends the fully processed limiter path (including makeup gain) against the unaffected signal.
Dynamics — Global Options
Ext Key
Routes an external sidechain signal (where your host supports it) to drive the compressor and gate instead of
the strip's own input.
Link
Links the two sides of a stereo instance so identical gain reduction is applied to both. For the compressor and
limiter the greater reduction across the pair is used; for the gate the lesser is used, so one side opening can
open both.
TEKK Engineering Audio Labs  —  Operation Manual
6
TEAL CHANNEL STRIP
Equalizer
A four-band equalizer with wide, musical curves. The two outer bands are switchable shelves; the two inner
bands are parametric peaks with a notch option. Each band offers up to ±18 dB of cut and boost.
HF — High Frequency
In / Gain / Frequency
Enables the band and sets its gain (±18 dB) and center frequency across a 2 kHz–21 kHz range.
Peak
Switches the band from a shelf to a peaking filter.
Sheen
Widens the bandwidth of the HF shelf or peak, turning the standard steeper curve into a broader, gentler slope
for smoother top end.
HMF — High-Mid Frequency
In / Gain / Frequency
Enables the band and sets its gain and frequency across a 500 Hz–4.5 kHz range, with an extended 1 kHz–9.5
kHz range. In notch mode the gain range becomes -19 dB to 0.
x2
Shifts the band's center frequency up by a factor of two to reach the extended range.
Q
Sets bandwidth from 0.65 to 2 — low for gentle, broad shaping, high for a narrow, resonant, surgical curve.
Notch
Switches the band from peak to notch for precise cuts.
LMF — Low-Mid Frequency
In / Gain / Frequency
Enables the band and sets its gain and frequency across a 100 Hz–1 kHz range, with an extended lower range.
In notch mode the gain range becomes -19 dB to 0.
÷2
Shifts the band's center frequency down by half to reach the extended range.
Q / Notch
Bandwidth from 0.65 to 2 as on the HMF band, with the same peak/notch switch.
LF — Low Frequency
In / Gain / Frequency
Enables the band and sets its gain (±18 dB) and frequency across a 30 Hz–300 Hz range.
Peak
Switches the band from a shelf to a peaking filter.
Glow
Widens the bandwidth of the LF shelf or peak for a broader, gentler low-end curve.
EQ Global
EQ In
Enables or bypasses the entire EQ section.
Auto Listen
TEKK Engineering Audio Labs  —  Operation Manual
7
TEAL CHANNEL STRIP
While you drag a band's frequency or Q, temporarily solos just that band's affected range so you can hear
precisely what you're tuning.
EQ Routing
Places the EQ before the compressor/gate, after it, or into its sidechain for dynamics-triggering duty.
TEKK Engineering Audio Labs  —  Operation Manual
8
TEAL CHANNEL STRIP
Master Section
Input Gain
Sets the level going into the strip.
V Gain
Adds a layer of artificially generated noise for analog-style texture.
THD
Adds harmonic saturation and density on a per-channel basis. The default is around -75 dB; push toward -30 dB
for aggressive, screaming distortion, or pull down toward -120 dB for an ultra-clean channel.
THD tip: heavier THD settings roughen up drums, guitars, and vocals in a way that suits a lot of aggressive and
heavy material. Don't be afraid to drive it.
Channel Select (L & R)
Chooses among the strip's bank of channel profiles. Each profile carries its own set of component values within
realistic tolerance ranges, giving it a distinct character. A stereo instance shows two adjacent profile numbers,
one per side.
Phase
Inverts the polarity of the output.
Mute
Silences the strip's output.
Stereo Mode (Analog / Digital)
On stereo instances, Analog uses two separately modeled profiles for left and right so their small inherent
differences create width and an analog feel. Digital uses one identical profile on both sides for a theoretically
perfect, matched result.
Random One / Random All
Random One assigns the current instance a fresh unused profile. Random All reassigns every instance of the
strip in the session to different profiles at once — a fast way to spread channel variation across a whole mix.
Meter Position
Switches metering between input and output.
Output Gain
Sets the level leaving the strip.
Workflow tip: once a mix is finished, try clicking Random All a few times. The overall timbre shifts subtly with each
combination — the more processing you've applied, the more noticeable it is. Bounce two or three variations and let
the client pick their favorite flavor.
TEKK Engineering Audio Labs  —  Operation Manual
9
TEAL CHANNEL STRIP
Mono Maker & Stereo Width
Mono Maker In
Enables or bypasses the mono maker.
Mono Maker Frequency
Folds everything at and below the set frequency to mono, sweepable from 20 Hz to 22 kHz. The usual setting is
100–200 Hz, keeping the low end centered and phase-coherent. It also doubles as a quick mono-compatibility
check for a whole mix.
Stereo Width In
Enables or bypasses the width control.
Stereo Width
Widens the stereo image without hollowing out the center, so kick and vocals stay solid and the result still
collapses cleanly to mono. If a correlation meter shows the image getting too wide, bring up the mono maker to
tighten the low end.
TEKK Engineering Audio Labs  —  Operation Manual
10
TEAL CHANNEL STRIP
Metering
Overload
Lights when the signal overloads.
PPM
Quasi-peak programme meter, referenced by default to 0 dBu = -20 dBFS. The reference is adjustable as a
global preference and can be reset to default.
VU
Referenced by default to 0 VU = -10 dBFS (equivalently 0 VU = +10 dBu). Also globally adjustable and
resettable.
Gain-Reduction Meters
Separate meters show gain reduction for the gate/expander, compressor, and limiter, each reflecting the
reduction itself independent of makeup gain and mix controls.
Meter Calibration
Both level-meter references can be edited in the info screen and are stored across all instances and sessions,
with one-click return to the defaults above.
TEKK Engineering Audio Labs  —  Operation Manual
11
TEAL CHANNEL STRIP
Harmonic Exciter
The harmonic exciter generates added harmonic content to bring presence, warmth, and edge to a source.
Even and odd harmonics are controlled independently so you can dial in the character you want.
On
Engages or bypasses the exciter.
Even
Sets the level of even-order harmonic content (second and fourth). Even harmonics tend to read as warmth,
fullness, and a rounder tone.
Odd
Sets the level of odd-order harmonic content (third and fifth). Odd harmonics add edge, bite, and a more
aggressive presence.
Drive
Sets how hard the source is pushed into the harmonic stage, increasing the overall intensity of the generated
harmonics.
Tone / Low / High
Shapes the tonal balance of the generated harmonics and lets you focus the effect toward the low or high end of
the spectrum.
Mix
Blends the excited signal against the dry signal, for parallel-style harmonic enhancement.
Blend
Sets the balance between the even and odd harmonic contributions so you can lean warmer or edgier without
changing overall level.
TEKK Engineering Audio Labs  —  Operation Manual
12
TEAL CHANNEL STRIP
Character Generator
The character generator adds the imperfections and coloration of classic media and circuitry — the artifacts that
make a recording feel like it passed through real gear rather than staying perfectly clean.
On
Engages or bypasses the character generator.
Source
Selects the type of coloration modeled: Tape, Vinyl, Tube, Radio, or Hum. Each source has its own family of
artifacts and tonal signature, from tape saturation and vinyl surface character to tube warmth, band-limited radio,
and low-frequency mains hum.
Wow
Adds slow pitch drift, the gradual wavering characteristic of tape and vinyl playback.
Flutter
Adds fast pitch variation, the quicker warble that sits on top of wow for a more worn, unstable feel.
Bias
Adjusts the modeled bias of the saturation stage, shifting how the coloration responds and how hard it drives.
Noise
Sets the level of the generated noise floor appropriate to the selected source.
Hiss
Sets the level of high-frequency hiss layered into the noise character, most associated with tape.
Transformer Type
Selects the modeled output transformer flavor — Steel, Nickel, or Iron — each imparting a different low-end
weight and harmonic coloration.
Mix / Blend / Age
Mix blends the character stage against the clean signal; Blend balances the coloration elements against the
noise/artifact elements; Age intensifies the overall sense of wear applied to the source.
TEKK Engineering Audio Labs  —  Operation Manual
13
TEAL CHANNEL STRIP
Spectrum Analyzer
The spectrum analyzer gives a real-time view of the signal's frequency content across the audible range, useful
for spotting buildups, resonances, and tonal balance while you work.
Display
Shows level against frequency on a logarithmic scale from roughly 20 Hz to 20 kHz, with a dB grid for reference.
Pre / Post
Switches the analysis point between the input to the strip (pre) and the processed output (post) so you can
compare before and after.
Peak Hold
Holds the highest level reached in each frequency region so brief peaks stay visible.
Slope
Applies a display tilt so the curve reads more naturally against how we perceive spectral balance, rather than
showing a raw downward slope.
TEKK Engineering Audio Labs  —  Operation Manual
14
TEAL CHANNEL STRIP
Toolbars
Top Toolbar
Undo / Redo
Steps backward and forward through control changes, up to 32 steps.
Settings A / B / C / D
Four internal snapshots stored with every preset, so one preset can hold up to four variations. The A/B/C/D
selection can be automated in your host to switch sounds between song sections without automating every
individual knob.
Copy / Paste
Copies one setting onto another so you can build variations quickly — copy A, paste into B, then adjust B from
there.
M / S Solo
On stereo channels, solos the mid (sum) or side (difference) signal; with both off you get standard L/R output.
THD All / V Gain All
Apply a global offset to the THD or V Gain of every instance of this strip in the session. The offset never pushes
a parameter past its normal range, and anything explicitly set to Off stays Off. These offsets affect only
instances of this same strip.
UI
Switches the interface between a clean and a worn cosmetic look and offers a dark mode. These choices are
purely visual and do not affect the sound.
Bottom Toolbar
Logo
Opens the product website in your browser when online.
License Type
Shows your license status; trial licenses display the days remaining, full licenses show no note.
Store Icon
On trial versions, opens the product's store page for purchase.
Key Icon
Opens the activation dialog to authorize devices or add licenses.
Help Icon
Opens a menu linking to this manual and other resources; a PDF reader is required to view the manual.
TEKK Engineering Audio Labs — all product names and specifications are those of the TEAL Channel Strip. This manual is original
documentation prepared for this product.
TEKK Engineering Audio Labs  —  Operation Manual
1
