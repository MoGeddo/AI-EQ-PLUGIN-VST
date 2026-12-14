# Changelog 1.4.2 → 1.5.18

Every version commit on the branch, what files it changed, and whether it touched the audio path.

## The direct answer first

**Only one release in this range changed what the plugin outputs: 1.4.3.**

1.4.3 added, inside `AeqAudioProcessor::processBlock`: if `isNonRealtime()` (an offline/render
call) and listen mode is on, it switches listen to Off; and when transport stops it does the
same. `setListen(Off)` changes the output - it is the difference between hearing the correction
and hearing the processed voice - so 1.4.3 is an audio-path change by any definition. It is the
change the user asked for in item (2): a render must not carry a listen mode into the exported
file.

**1.5.8 added code under `plugin/Source/dsp/` but changed no audio behaviour.** The additions are
`Analyzer::f0Confidence()`, `RestoreCore::liveCutDbNear()` (a reader of the stabilizer gains that
were already published), and three published fields (`medianF0`, `f0Confidence`, and
`m.f0Confidence`). Nothing in `processBlock` reads any of them; the audio path is byte-for-byte
the same filter and band code. This is the "display only, no audio change" version the user
authorised for item (5), and the diff supports that claim: 51 added lines across the three dsp headers
(31 of them code, the rest comments), none inside a processing function.

No other version commit between 1.4.2 and 1.5.18 touched `plugin/Source/dsp/` or
`PluginProcessor.cpp/h` at all.

## How the columns were produced

    git diff --name-only <prev> <this>          # the file list
    grep '/dsp/' and 'PluginProcessor'          # the audio-path question

## Per version

### 1.4.2  (released)  -  no audio path

*the dry sentence starts on the hero's first row, not the header's last*

5 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`, `ui_shot.cpp`

### 1.4.3  (commit only)  -  **AUDIO - processBlock changed** (listen auto-off in render + on transport stop)

*the gates that were written and never run, and an export that cannot contain a listen mode*

13 file(s): `build-windows.yml`, `check_stack_usage.py`, `1.4.2-listen-mode.png`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`, `PluginEditor.h`, `PluginProcessor.cpp`, `PluginProcessor.h`, `BoxRegistry.h`, `test_render.cpp`, `ui_shot.cpp`, `build_windows.ps1`

### 1.4.4  (commit only)  -  no audio path

*the first CI run that ran the new gates, and what it found*

6 file(s): `build-windows.yml`, `GATES.md`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PanelCopy.h`, `ui_shot.cpp`

### 1.4.5  (commit only)  -  no audio path

*two of the three listen keys could not have held a longer word*

4 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`

### 1.4.6  (commit only)  -  no audio path

*the margin probe was measuring the wrong thing, twice*

6 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`, `BoxRegistry.h`, `ui_shot.cpp`

### 1.4.7  (commit only)  -  no audio path

*the render gets a reference, and the margin probe stops guessing how boxes resize*

9 file(s): `build-windows.yml`, `check_ui_regression.py`, `ui-product.png`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`, `BoxRegistry.h`, `ui_shot.cpp`, `build_windows.ps1`

### 1.4.8  (commit only)  -  no audio path

*the fourth probe, and the law the first three were missing*

6 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`, `BoxRegistry.h`, `ui_shot.cpp`

### 1.4.9  (commit only)  -  no audio path

*stop simulating the text, ask the layout what it reserved*

6 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`, `BoxRegistry.h`, `ui_shot.cpp`

### 1.5.0  (commit only)  -  no audio path

*the minimum window is 1000x660, and the gate was testing 820x530*

4 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `ui_shot.cpp`

### 1.5.1  (commit only)  -  no audio path

*the header is 34 px over budget at the smallest window the product allows*

4 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `ui_shot.cpp`

### 1.5.2  (commit only)  -  no audio path

*the reserve was my guess, and the gate was enforcing my guess*

6 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`, `BoxRegistry.h`, `ui_shot.cpp`

### 1.5.3  (commit only)  -  no audio path

*two exemptions the containment check needed, both of them real rules*

5 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`, `ui_shot.cpp`

### 1.5.4  (commit only)  -  no audio path

*the MSVC half could not find its own compiler's headers*

4 file(s): `build-windows.yml`, `check_stack_usage.py`, `Geddo_AEQ.iss`, `CMakeLists.txt`

### 1.5.5  (commit only)  -  no audio path

*cl.exe was running in the wrong shell*

4 file(s): `build-windows.yml`, `check_stack_usage.py`, `Geddo_AEQ.iss`, `CMakeLists.txt`

### 1.5.6  (commit only)  -  no audio path

*the source gates all passed, and the reference was in the wrong directory*

4 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `build_windows.ps1`

### 1.5.7  (released)  -  no audio path

*the reference image is promoted, with the change named*

5 file(s): `build-windows.yml`, `README.md`, `ui-product.png`, `Geddo_AEQ.iss`, `CMakeLists.txt`

### 1.5.8  (released)  -  dsp touched, **no audio behaviour change** (measurement + reader + published fields)

*the pitch readout, the live cut bar, and two gates with no teeth until they were run*

12 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`, `PluginEditor.h`, `PluginProcessor.cpp`, `PluginProcessor.h`, `Analyzer.h`, `ProblemDetector.h`, `RestoreCore.h`, `PanelCopy.h`, `test_core.cpp`

### 1.5.9  (commit only)  -  no audio path

*the pitch line was printed through the +30 label, and the registry could not see it*

5 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`, `PluginEditor.h`

### 1.5.10  (commit only)  -  no audio path

*the gutter is asked for, not recomputed - third time is the one with a number in it*

4 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`

### 1.5.11  (commit only)  -  no audio path

*two rectangles, two coordinate systems, one sentence in the wrong one*

4 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`

### 1.5.12  (commit only)  -  no audio path

*the reference is promoted again, and the promotion is clustered rather than eyeballed*

5 file(s): `build-windows.yml`, `README.md`, `ui-product.png`, `Geddo_AEQ.iss`, `CMakeLists.txt`

### 1.5.13  (released)  -  no audio path

*one conversion between the curve's coordinates and the panel's*

5 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`, `PluginEditor.h`

### 1.5.14  (commit only)  -  no audio path

*plotArea() was empty until paint, so the layout arithmetic ran on a zero rect*

6 file(s): `build-windows.yml`, `README.md`, `ui-product.png`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `CurveView.h`

### 1.5.15  (commit only)  -  no audio path

*the label box claimed 303 px of height for 259 px of glyphs*

4 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`

### 1.5.16  (commit only)  -  no audio path

*the label box ran past the plot and under the banner*

4 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`

### 1.5.17  (released)  -  no audio path

*the listen banner was printed over the dB scale*

4 file(s): `build-windows.yml`, `Geddo_AEQ.iss`, `CMakeLists.txt`, `PluginEditor.cpp`

### 1.5.18  (released)  -  no audio path

*the reference is promoted from a render whose crop was read first*

5 file(s): `build-windows.yml`, `README.md`, `ui-product.png`, `Geddo_AEQ.iss`, `CMakeLists.txt`
