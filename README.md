# London Amp Suite

A guitar amp-sim plugin with a **standalone app** that talks directly to your audio interface, plus a **VST3** for DAWs. It's built with JUCE 8.

Signal chain: **Input → Gate → Comp → Drive → Fuzz → Amp (Glass / Velvet / Lead / NAM / FriedAmp) → Mod → 9-band EQ → Cab (built-in mic'd 1x12 or your own IRs) → Evenflow → Doubler → Tape Echo → Reverb → Output**, with a tuner and a metronome in the footer bar.

| Page    | Modules |
|---------|---------|
| Pre FX  | Opto **Comp** (sustain, tilt, mix, level) · mid-hump **Drive** (drive, tone, mid boost, level, symmetrical/asymmetrical clip switch) · **Fuzz** (smooth/spitty bias switch) · **Mod** (tremolo / chorus / vibrato, sine/triangle wave switch) |
| Amp     | 3 channels, each with its own Gain / Bass / Middle / Treble / Presence / Master · **Bright** switch and **Boost** jewel · input/output VU meters · 9-band graphic EQ with low and high cut |
| Amp: NAM | 4th amp channel that loads **Neural Amp Modeler** captures (`.nam`): **A2** (Full / Lite / slimmable) and **A1** WaveNet, plus LSTM / ConvNet. Has Input, Bass, Middle, Treble, Output and **Normalize** (level-matches captures using their stored loudness). Click **Load NAM...** or drag a `.nam` file onto the amp |
| Amp: FriedAmp | 5th amp channel: a BE-100 style head built around a capture of a Friedman BE-100 Deluxe, BE channel on drive. It is the same size as the London head and has the same channel pills on its plate. The capture includes the cab, so the **Cab** stage is bypassed on this channel. **Gain / Bass / Middle / Treble / Presence / Master** · **Bright** jewel and **Boost** toggle (the same Bright / Boost as the London head) · **FAT** (low-mid push) · **C45** (more gain and mids) · **SAT / VOICE** 3-way: SAT up (more gain, tighter lows), off in the centre, VOICE down (scooped mids); click above the toggle to move it up, below to move it down · input / output VU meters. Gain and the switches shape what drives the capture, and the tone stack and master act after it |
| Cab     | Speaker view where you drag the mic (centre ↔ edge, close ↔ far) · Dynamic / Ribbon / Condenser mics · Set **Source → IR File** for two IR slots (**A** and **B**) with an **A / B Mix** blend. Each slot can pick an IR from its folder list, step through the folder with **< >**, browse, or take a dropped .wav. Each slot has **Level**, **Low Cut**, **High Cut**, **Length** (trims the tail), **Delay** (time-aligns two IRs) and **Phase Inv**. IRs are level-matched to the built-in cab when they load |
| Post FX | Stereo **Doubler** · **Tape Echo** (time, repeats, tone, wow, ping-pong; the tail keeps ringing after you switch it off) · **Reverb** (Hall / Plate) · **Output routing**: *Stereo*, *Wet/Dry/Wet* (outputs 1/2 carry only the effects and output 3/4 the dry amp + cab; with two outputs the dry sits in the centre) or *Dry/Wet Split* (output 1 dry, output 2 effects), with **Dry** and **Wet** levels |
| Crazy   | **Evenflow** multi-algorithm pitch pedal. Pick an algorithm with the four buttons or the big encoder (click, drag or scroll): **Detune** (two voices a few cents down / up, plus a short delay, to thicken), **Harmony** (two voices at fixed intervals of ±12 semitones; Interval at centre = voice 2 off), **Octave** (separate levels for one octave down and one octave up) and **Shimmer** (a reverb-like wash whose repeats climb in pitch). The screen shows each knob's value. **Active** turns it on. **Tap / Hotswitch** glides every voice up an octave: tap to latch it, hold for a momentary jump. It sits before the doubler / echo / reverb, and in Wet/Dry/Wet its voices go to the wet outputs |

The amp, drive and fuzz run 4x oversampled. The footer holds the tuner (click **A440** to change the reference from 430 to 446 Hz), a **Metronome** with BPM (drag or scroll to change it, double-click to reset) and **Tap** tempo, and a CPU readout. There are 11 factory presets, including **80s Jazz Chorus**, **Rock**, **Jazz** and **FriedAmp BE**. **Save / Load** writes `.london` files to `Documents/London Amp Suite/Presets`.

## Using it with your audio interface (standalone)

1. Run `London Amp Suite` (the .exe on Windows).
2. Click **Audio Settings** at the top right, or **Options → Audio/MIDI Settings**.
3. Pick the driver and device:
   - Windows: Audio device type **ASIO**, then your interface's driver (for example *HOTONE AUDIO USB Audio Device* for an Ampero II Stomp). ASIO is built in by default because the build downloads Steinberg's ASIO SDK.
     If you build without ASIO, use **Windows Audio (Exclusive Mode)** and choose the interface's *Line (...)* input and *Speakers (...)* output.
   - macOS: CoreAudio. Linux: ALSA or JACK.
4. Turn on only the **input channel your guitar is plugged into**. The plugin processes input 1 and outputs stereo.
5. Set the buffer size to 64 or 128 samples for low latency.
6. Adjust **Input** until the meter peaks around the yellow zone when you play hard.

The app un-mutes the input automatically. Wear headphones, or keep the monitors low, the first time.

## NAM captures

1. Go to **Amp → NAM**, then click **Load NAM...** (or drag a `.nam` file onto the amp head).
2. The panel shows the capture's name, its generation (**NAM A2** or **A1**), the architecture, the training sample rate and the loudness.
3. If your interface runs at a different rate than the capture (for example 44.1 kHz with a 48 kHz capture), the plugin resamples automatically. It shows "(resampled)" when it does.
4. If the capture is amp-only, keep the **Cab** on. If it's a full-rig capture that already includes the cab, turn the **Cab** footswitch off.
5. The capture path is saved with your session and your `.london` presets.

The pre-effects (Comp / Drive / Fuzz) still sit in front of the capture, and Mod / EQ / Cab / Post FX come after it.
NAM support comes from the bundled [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore) (MIT), in `ThirdParty/`.

## Quick start: runners

Both runners build the app if needed (incrementally after code changes) and then launch it.

| | Windows | Linux |
|---|---|---|
| Build + run | `run.bat` | `./run.sh` |
| Clean rebuild | `run.bat --rebuild` | `./run.sh --rebuild` |
| Build only | `run.bat --build-only` | `./run.sh --build-only` |
| Without ASIO | `run.bat --no-asio` | n/a |
| Debug build | n/a | `./run.sh --debug` |

`run.bat` uses the CMake on your PATH, or the copy bundled with Visual Studio. `run.sh` checks for missing packages the first time and prints the `apt install` line to fix them.

## Windows packages (MSI + portable)

`make-installer.bat` builds the app and the VST3, with ASIO included, and writes two packages to `dist\`:

| File | What it is |
|---|---|
| `LondonAmpSuite-1.1.0-x64.msi` | Windows Installer package |
| `LondonAmpSuite-1.1.0-Portable-x64.zip` | no install: unzip anywhere and run `London Amp Suite.exe` |

The MSI:
- installs the standalone app to `C:\Program Files\London Amp Suite` and adds a Start Menu shortcut;
- installs the VST3 to `C:\Program Files\Common Files\VST3` (you can untick it on the *Custom Setup* page, which also lets you pick the install folder);
- appears under Settings → Apps for uninstalling. A newer MSI replaces an older one automatically;
- can be installed silently, for example `msiexec /i LondonAmpSuite-1.1.0-x64.msi /qn`, or `ADDLOCAL=Standalone` to leave out the VST3.

The portable zip holds the app, a `VST3\London Amp Suite.vst3` folder to copy into `C:\Program Files\Common Files\VST3` yourself if you want the plugin, the README and the notices. It writes nothing outside its folder except what the app always saves: audio settings in `%APPDATA%` and user presets in `Documents\London Amp Suite`.

Both packages need no extra runtime, because the C++ runtime is linked statically. They run on any 64-bit Windows 10/11 PC.

Requirements: Visual Studio 2022 Build Tools (see below), Git, and the .NET SDK (`winget install Microsoft.DotNet.SDK.8`). The script installs the **WiX Toolset 5** (`dotnet tool install --global wix --version 5.0.2` plus `WixToolset.UI.wixext`) itself when it is missing. WiX is pinned to 5.x on purpose: from v6 on, WiX binaries carry the Open Source Maintenance Fee EULA.

Files: `installer/LondonAmpSuite.wxs.in` (MSI definition), `installer/license.rtf` (the license page), `installer/msi_dialog.bmp` / `msi_banner.bmp` (wizard art, made from the Inno art by `Tools/build_msi_art.py`). Individual CMake targets: `msi`, `portable`, `dist` (both). To change the version, edit `project(... VERSION x.y.z)` in `CMakeLists.txt`. **Never change the MSI `UpgradeCode`**, because upgrades rely on it.

The older Inno Setup `.exe` installer is still available as the `installer` target (`installer/LondonAmpSuite.iss.in`, needs `winget install JRSoftware.InnoSetup`). Compile it with `/DPREVIEW` for a build that runs through every page without installing anything.

### Code signing

An unsigned MSI is not safer than an unsigned `.exe`. Windows SmartScreen and antivirus tools judge a download by its **signature and publisher reputation**, not by its file type, so an unsigned MSI or zipped `.exe` gets the same "Windows protected your PC / Unknown publisher" warning. To sign, set `LONDON_SIGN_ARGS` to the [signtool](https://learn.microsoft.com/windows/win32/seccrypto/signtool) arguments that select your certificate, then build:

```bat
:: certificate in the Windows certificate store / on a USB token
set LONDON_SIGN_ARGS=/sha1 0123456789ABCDEF0123456789ABCDEF01234567
:: or Azure Artifact Signing (formerly Trusted Signing)
set LONDON_SIGN_ARGS=/dlib C:\tools\Azure.CodeSigning.Dlib.dll /dmdf C:\tools\metadata.json
make-installer.bat
```

The build signs `London Amp Suite.exe` and the VST3 binary first (so the copies in the MSI and the zip are both signed), then the MSI itself. All signatures are SHA-256 and timestamped (`LONDON_TIMESTAMP_URL`, by default DigiCert), so they stay valid after the certificate expires. `signtool.exe` comes with the Windows SDK, which the Build Tools install. Check a result with `signtool verify /pa /v dist\LondonAmpSuite-1.1.0-x64.msi`.

## Building

Clone with the NeuralAmpModelerCore submodule:

```
git clone --recursive https://github.com/maarivera/london-amp-suite.git
```

(In an existing clone: `git submodule update --init --recursive`.) JUCE and the ASIO SDK are downloaded by CMake when they are missing.

### Windows (recommended for an audio interface)
Install **Visual Studio 2022** (or Build Tools) with the *Desktop development with C++* workload, plus **CMake** and **Git**. Then run:

```bat
build-windows.bat                      :: ASIO + WASAPI (ASIO SDK auto-downloaded)
build-windows.bat C:\SDKs\asiosdk      :: use a local ASIO SDK copy instead
```

The output goes to `build-win\LondonAmpSuite_artefacts\Release\`. Copy `London Amp Suite.vst3` to `C:\Program Files\Common Files\VST3` to use it in a DAW.

### Linux
```bash
sudo apt install build-essential cmake ninja-build pkg-config libasound2-dev libfreetype-dev \
  libfontconfig1-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev libxcomposite-dev
./build-linux.sh
```

### macOS
`cmake -B build -G Xcode && cmake --build build --config Release`. You can add `AU` to `FORMATS` in `CMakeLists.txt` if you want an Audio Unit.

JUCE is fetched automatically if there is no `./JUCE` folder.

### Offline test
`cmake -B build -DLONDON_TESTS=ON && cmake --build build`, then `./build/LondonNamTest file.nam ...` to load captures and render them at 44.1/48/96 kHz. `./build/LondonRenderTest <outdir>` renders a synthetic strum through every preset, checks for NaN or Inf, and writes WAV files plus UI screenshots (`./build/LondonRenderTest <outdir> flip` shows every switch, lamp and fader in its other state; `fried` / `fried-flip` show the Amp page on the FriedAmp). `./build/LondonIrTest <ir.wav>` compares level and tone of an IR with the built-in cab. `./build/LondonRoutingTest [outdir]` checks the output routing and the IR slots (blend, phase, length, delay, state), and can also save Cab and Post FX screenshots.

### UI skin
The amp, EQ panel, pedals and cabinets are photographic images made from the reference artwork. To rebuild them after changing the artwork:

```bash
python3 Tools/build_skin.py <folder with "HD AMP.webp", "HD pedal _ 01.webp", "HD post pedals.webp", cabinet/> Resources/skin Source/UI/SkinLayout.h
python3 Tools/upscale_skin.py <path to realesrgan-ncnn-vulkan(.exe)> Resources/skin 2
```

The FriedAmp head comes from its mockup too: `python3 Tools/build_friedamp.py ThisFriedMAN.png Resources/skin Source/UI/FriedAmpLayout.h [realesrgan-ncnn-vulkan(.exe)] [fonts dir]` (it resamples the head to the London head's size, so every amp shows at the same size). The capture it plays is `Resources/models/friedamp_be_drive.nam`, which is built into the plugin.

The Evenflow pedal comes from its own mockup: `python3 Tools/build_evenflow.py evenflow.png Resources/skin/pedal_evenflow.png [realesrgan-ncnn-vulkan(.exe)] [fonts dir]`.

The first script erases the live parts (pointers, needles, fader thumbs, dropdown text) from the artwork and writes their positions to `SkinLayout.h`. The second makes every image 2x with [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN) so the UI stays sharp with Windows display scaling.

## Layout
```
Source/PluginProcessor.*   parameters, signal chain, presets, IR/NAM loading, state
Source/DSP/NamEngine.*     NAM capture host (thread-safe loading, resampling, normalisation)
Source/DSP/Biquad.h        filters, smoothers, interpolated delay line
Source/DSP/Effects.h       gate, comp, drive, fuzz, mod, amp model, EQ, cab, doubler, echo
Source/PluginEditor.cpp    pages + layout (scales with window size)
Source/UI/Theme.h          palette + custom look-and-feel (knobs, sliders, buttons)
Source/UI/Components.h     knob, footswitch, pedal card, meter, speaker/mic view, tuner
Source/UI/FriedAmp.h       the FriedAmp head (Amp page, 5th channel): chicken-head knobs, mini toggles, Bright / Boost, VUs, pills
Source/UI/FriedAmpLayout.h positions on the FriedAmp artwork (generated by Tools/build_friedamp.py)
Source/UI/Evenflow.h       the Evenflow pedal (Crazy page): screen, rotating knob caps, algorithm buttons, footswitches
Source/UI/Skin.h           photographic skin: live knobs, toggles, lamps, VU needles, faders, dropdowns
Source/UI/SkinLayout.h     positions on the artwork (generated by Tools/build_skin.py)
```

## Windows prerequisites
The **Linux** build in `build/` does not run on Windows, and WSL cannot see USB audio interfaces. To build for Windows, install the Visual Studio 2022 Build Tools, which include the C++ compiler and CMake:

```
winget install Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --add Microsoft.VisualStudio.Component.VC.CMake.Project --includeRecommended"
```
Then run `run.bat`.
