# YodoMultiVerb

A stereo VST3 mixer for three parallel reverb returns. Load installed stereo VST3 effects or, on macOS, Audio Units. The reverbs shown are separate plugins.

![Three loaded reverbs](docs/loaded.png)

## Install on an Apple Silicon Mac

Close your DAW. Install Xcode Command Line Tools and CMake 3.22 or later. From the project directory run

```bash
bash scripts/build-sign-install-mac.sh
```

This builds and tests the wrapper, ad-hoc signs it and installs it to ~/Library/Audio/Plug-Ins/VST3/YodoMultiVerb.vst3. For an extracted Apple Silicon Actions build use `bash scripts/build-sign-install-mac.sh --install-only "/path/to/YodoMultiVerb.vst3"`. Reopen the DAW and rescan VST3. Use native arm64 or universal effects. Legacy VST2 is unsupported.

## Using the mixer

Click an empty slot or **Browse**. The [effect picker](docs/browser.png) searches names, companies, and categories using the metadata available on your machine, including REAPER tags. Filter by format and category or browse a custom VST3 folder. Double-click or press Return to load. Click a loaded name to open its own floating editor. All three windows can stay open. On macOS each editor stays above the window containing MultiVerb while you adjust the mixer. Plugins without a custom UI use JUCE's parameter editor.

Set each effect to **100% wet** to avoid mixing in more dry audio. Use Dry Level for the original signal, or set it to zero on a send. With no plugins loaded, the input passes through. Each slot has predelay before the effect, return gain and mute. Click the outlined millisecond value, type a number such as 12.3 or 12,3 and press Return. Reverb 1 covers 0–50 ms, Reverb 2 covers 0–250 ms and Reverb 3 covers 0–500 ms in 0.1 ms steps. Older saved values above the new limits are capped. Check existing DAW automation for the first two slots because normalised automation now spans shorter ranges. Muting keeps the reverb running. Leave headroom for the summed output.

| Return | Stereo placement |
| --- | --- |
| 1 | Mono centre, equal average of left and right |
| 2 | Symmetric spread of 30–70%, initially 50% |
| 3 | Hard left and right, retaining the stereo channels |

The graphic shows channel positions. Spread scales the stereo difference while preserving the mid signal. A mono return stays mono. Each return has its own Airwindows BiquadHiLo after the effect. High Pass is off at 20 Hz and reaches 350 Hz. Low Pass is off at 20 kHz and reaches 3 kHz. A cutoff at or above Nyquist is bypassed. Both filters default off. Click the values to type or double-click sliders to restore defaults.

Airwindows DeEss processes the shared stereo input to all three reverbs before predelay. Raise Intensity to tame sibilance in the reverb sends, use Max Reduction to cap the attenuation, and use Frequency to adjust the focus. Intensity defaults to 0%, which bypasses DeEss. The dry and Listen Original signals use the original input.

Each return has its own Airwindows ButterComp2 after the return filters. Comp sets the compression amount, Output sets the compressor gain, and Mix blends the compressed and uncompressed return. Mix defaults to 0%, which bypasses ButterComp2.

## Comparing setups

Play a representative passage and click Learn Match. Finish after three seconds of audible material or let it collect 15 seconds. The fixed correction compares the full mix with the latency-aligned input and is limited to ±24 dB. Relearn after changes. Listen Original compares against the unprocessed input.

Save A and Save B each store all three plugin identities and presets, mixer settings and learned correction. Blind Compare randomises their order and hides both the mixer and floating editors. Reveal identifies the selected setup. Reset Mix retains the loaded plugins. Sessions also save the UI size. Keep the same effects installed to recall projects. Missing effect data is preserved until you clear or replace the slot.

Effects run in the DAW process. Loading, replacing or recalling different plugins may interrupt audio. Wait for all effects to load before playback or bouncing. The host compensates reported plugin latency separately from intentional predelay.

## Build checks

Configure with CMake and optionally pass -DJUCE_PATH=/path/to/JUCE for a local JUCE 8.0.12 checkout. Build, then run CTest in the build directory. The checks cover routing, delay, filter response, loudness, blind controls and the native editor. On Linux with a display, pass three absolute VST3 reverb bundle paths to the checks executable to exercise the browser, processing and floating editors. See [third-party notices](THIRD_PARTY.md).
