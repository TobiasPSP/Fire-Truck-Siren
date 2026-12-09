# Technical guide — Fire Truck Siren v5.6

[Return to build guide](../README.md)

## Architecture

Three independently synthesized sound engines share 32 kHz, signed 16-bit dual-mono I²S. No original recordings or recorded-sample playback are included. The intrinsic mechanical and pneumatic acoustic models are unchanged, including the absence of the earlier natural-coast quieting. v5.5 changes only motor coast and brake physics; v5.6 refines the final natural coast-down.

| Engine | Model | Method |
| --- | --- | --- |
| Mechanical Q2 | Q2_v31.yaml | Speed-dependent spectral lookup tables, synthetic noise textures and reflection taps |
| Pneumatic horn | horn_v06B.yaml | 153 phase-coherent partials represented by optimized phase surfaces, pressure-release snapshots and noise |
| Electronic wail | Fire_QSiren_Wail.yaml | Phase-continuous interpolated waveform and harmonic envelopes |

### Mechanical siren and brake

Acceleration follows the original fitted nonlinear motor curve. v5.5 uses constant friction A=0.84864 Hz/s and quadratic drag C=0.00011982 (Hz s)^-1. Let r=f/1045, x=clamp(1-r/0.20,0,1). The passive drag multiplier is 1+0.65*(exp(3*x)-1)/(exp(3)-1). At or above 20% RPM it is exactly 1; at zero it approaches 1.65. Active brake adds 375 acoustic Hz/s independently of this multiplier (half the v5.4 torque). Integrate at 1 ms using the midpoint method, clamp at the existing 0.1 Hz stop threshold. The constant/quadratic terms were fitted to recording 1; the extra boost is a perceptual refinement rather than a measured physical friction law.

**v5.6 final coast:** when the unpowered, unbraked rotor reaches 6% of maximum speed (62.7 Hz), start a three-second time ramp that blends the existing instantaneous v5.5 boost toward +100% of base passive drag. The blend fraction increases linearly with elapsed time; after three seconds the multiplier is exactly 2 until standstill. Powered acceleration, active brake torque and acoustic synthesis (including noise) remain unchanged. The ramp state resets on power, active brake, or standstill. The final coast is a listening-guided correction.

Host verification of the v5.6 coast with the original acoustic tables: 3.5 s powered spin-up, threshold crossed at 81.839 s, complete stop at 114.091 s, peak 7494/32767. Rendered PCM matched the approved 6% preview byte-for-byte. Existing brake, priority mixer, stress and status host regressions passed. The 60-second overlap stress test had zero clipped samples. Target compilation and hardware validation remain separate.

The authoritative motor physics parameters reside in `include/motor_profile.h`, separate from the legacy acoustic model YAML and generated header. Regenerating the original acoustic tables therefore does not revert the new motor dynamics. The legacy B, C and BRAKE constants in the generated acoustic header are no longer used by the engine. Existing v5.4 PCM and timing results below are historical, not v5.5 target verification.

The brake toggles on debounced rising edges, only while the rotor is moving. A fresh power press cancels it. When braking to zero while power was held throughout, the next restart requires a fresh power press.

The calibrated top acoustic frequency is 1045 Hz. The mixer uses current acoustic frequency divided by this top frequency as normalized rotor speed.

### Pneumatic horn

The approved v0.6B sound uses 153 phase-coherent partials, fitted release envelopes and band-limited noise. Default horn reflections remain zero; optional environmental profiles are retained in YAML for later implementation.

To avoid the v4.1 overload, the v4.2 implementation evaluates precomputed 1D phase tables and a 2D phase surface across 28 pressure-release snapshots. The optimized tables occupy 480,256 bytes of flash and are not allocated as writable RAM. Re-presses crossfade residual release into the next attack over about 12 ms.

### Electronic wail

| Parameter | Value |
| --- | --- |
| Model | Fire QSiren Wail v0.2B |
| Table | 128 time rows × 256 phase points |
| Harmonic envelopes | 9 with relative phases |
| Waveform representation | Fixed-point Q13 |
| Oscillator phase / pattern position | 24-bit / 32-bit |
| Pattern period | Approximately 591 ms |
| Lower / upper pitch | 550 Hz / 1139.33 Hz |
| Rise / high hold / fall / low hold | 154 / 256 / 141 / 40 ms |
| Reflection taps | 20, 43, 76 ms |
| Reflection strength | 55% |
| Output gain | 0.145 |
| Additional tables / delay ring | 64 KiB / 4866 bytes |

Lower pitch and low hold are provisional: the source was a short clipped excursion. The model intentionally does not reconstruct distorted transition energy.

## Priority mixer

The mixer uses amplitude, not power. Define the normalized rotor speed as `r = frequency / 1045`.

```text
rpm_gain = 1.0                         if r < 0.05
rpm_gain = 1.0 - min(r, 0.60)          otherwise

motor_gain = 0.50                     if horn pressed
motor_gain = 1.00                     otherwise

wail_gain = min(0.50, rpm_gain)        if horn pressed
wail_gain = rpm_gain                  otherwise

horn_gain = 1.00
```

Gains interpolate linearly over each block (normally 256 samples / 8 ms). The horn release transition begins on button release; the natural pressure tail is untouched. Wail synthesis and reflections remain phase-continuous even during attenuation. The OLED and LEDs indicate enabled functions, not gain.

## OLED performance

The SSD1306 driver uses Arduino Wire at 400 kHz. After an audio block is queued, it transfers at most one dirty 32-byte framebuffer chunk (39 bytes including commands), only when rendering took less than 6000 µs.

The I²C timeout is configured to 2 ms. If communication fails, display updates are disabled until reset. There are no full-screen transfers in the audio loop or temporal dithering.

## Build-time model regeneration

The YAML models are compiled, not parsed at runtime. Reflection and gain defaults in YAML are compile-time parameters.

```sh
python -m pip install -r requirements.txt
python tools/compile_model.py models/Q2_v31.yaml include/model_data.h
python tools/compile_horn.py models/horn_v06B.yaml include/horn_data.h
python tools/compile_wail.py models/Fire_QSiren_Wail.yaml include/wail_data.h
python tools/draw_icons.py
```

The horn compiler also generates `horn_tables.h`.

## Host validation

The portable C++ DSP can be tested using g++ on PATH. The independent synthesis validator regenerates the v5.0 reference WAVs; use the v5.4 production mix test for current mixer behavior.

```sh
python -m pip install -r requirements.txt
python tools/validate_host.py
g++ -O2 -std=c++11 -Iinclude tests/priority_mix.cpp -o priority_test
./priority_test
g++ -O2 -std=c++11 -Iinclude -Itests/mock tests/status.cpp -o status_test
./status_test
g++ -O2 -std=c++11 -Iinclude tests/brake.cpp -o brake_test
./brake_test brake.raw
g++ -O2 -std=c++11 -Iinclude tests/stress.cpp -o stress
./stress
g++ -O2 -std=c++11 -Iinclude tests/priority_render.cpp -o priority_render
./priority_render priority.raw all
```

On Windows use the corresponding executable names. The status test also produces raw OLED framebuffers for visualization.

### Results

| Test | Result |
| --- | --- |
| Independent v5.0 three-voice sum | Exact; peak 15295/32767 |
| Legacy isolated PCM | Identical to v4.4 |
| Wail relative to approved Python v0.2B | RMS −0.025 dB; eight 350–11000 Hz bands within 0.062 dB |
| Original wail excerpt comparison | Whole RMS −0.83 dB; clean upper plateau +0.10 dB |
| v5.4 priority gain targets | All 101 RPM test points; capped, non-cumulative |
| v5.4 12-second mix | Peak 11348/32767; zero clipped samples |
| v5.4 60-second overlap stress | Peak 11820/32767; zero clipped samples |
| Status tests | Blink timing, rollover, phase reset, all 32 masks, latch, I²C fault isolation |
| C++11/UBSan | Host tests passed |

The [v5.6 browser audio demos](https://powershell.one/Fire-Truck-Siren/demo.html) are rendered from the current portable C++ firmware during the installer publishing workflow. The previous v5.4 WAV remains a historical reference. Run `python browser-installer/render_demo.py OUTPUT_DIRECTORY` locally on a system with g++ to regenerate the two WAVs (create the output directory first).

Optional original-recording comparison requires a user-supplied original WAV:

```sh
python tools/compare_original.py PATH_TO_ORIGINAL_WAV
python tools/compare_wail_original.py PATH_TO_ORIGINAL_WAV
```

### Diagnostic PCM capture

Upload the `diagnostic_capture` environment, reset the board, close serial monitor and run:

```powershell
python tools/capture_pcm.py COM7
```

Replace COM7 with the actual port. This captures PCM produced by the actual ESP32 rather than I²S output. The 12-second host reference uses identical event boundaries. Restore the normal environment afterwards. The `diagnostic_tone` environment generates a 1 kHz test sine wave for I²S verification.

| Voice / control | Test timeline |
| --- | --- |
| Wail | 0.25–7.5 s, then 8.5–11 s |
| Mechanical | 1–6 s power, then coast |
| Brake | 9–10 s |
| Horn | 0.5–1, 2–3, 3.5–4, 5–6.5 s |

## Real-time performance

Serial telemetry appears about every two seconds when the serial buffer permits.

| Field | Meaning |
| --- | --- |
| R | Maximum total rendering time (µs) |
| Q | Mechanical rendering time, including gain adjustment |
| H | Horn rendering time |
| W | Wail rendering time, including gain adjustment |
| S | Deadline misses / total blocks |
| L | Wail latch state |
| M | Lamp latch state |
| D | Display available |

The audio block budget is 8000 µs. Aim comfortably below 6000 µs with S=0. Desktop performance measurements are not ESP32 timing measurements; real-time behavior must be evaluated using target telemetry.

The source is approved by the project owner, but this documentation revision does not compile or flash the hardware. Target compilation and worst-case OLED/audio timing are not independently validated here.
