# Fire truck siren + pneumatic air horn v4.4
 
<a href="https://powershell.one/Fire-Truck-Siren/"><img src="images/install-firmware.png" alt="Install Fire Truck Siren firmware in Chrome" width="300"></a>

[Open the Chrome firmware installer](https://powershell.one/Fire-Truck-Siren/). Connect the S2 Mini with a USB data cable, close serial monitors, click Install, hold BOOT, tap RESET and release BOOT, then select ESP32-S2 in the USB dialog.

v4.4 was confirmed working on the physical ESP32-S2 by the project owner. The v3.3 natural-coast quieting is intentionally not included.

PlatformIO project for LOLIN ESP32-S2 Mini, MAX98357A, 32 kHz signed 16-bit dual-mono I2S. Existing Q2 sound engine, acceleration, coast and audio synthesis are unchanged; braking adds constant deceleration and toggles on each press. New horn uses approved v0.6B: 153 phase-coherent partials, fitted release envelopes, generated band-limited noise. No recorded samples or original recordings included. Default horn reflections zero (v0.6B); optional environmental profiles remain in YAML for later implementation, not rendered for horn in this firmware.
## Wiring
GPIO33 DIN, GPIO35 BCLK, GPIO37 LRCLK, GPIO39 siren power, GPIO40 brake, **GPIO2 horn**, GPIO3/GPIO4/GPIO5 reserved additional buttons. All buttons active high to 3.3V, internal pulldowns. MAX98357A VIN to 5V, GND shared, speaker across amplifier outputs, neither terminal grounded. Do not apply 5V to GPIO.
GPIO38 is no longer configured or used. GPIO2–5 are ordinary non-strapping GPIOs on the ESP32-S2 and are exposed on the LOLIN S2 Mini. The three expansion inputs are debounced and reported by serial telemetry, but intentionally have no sound or other function assigned yet. The rest of the firmware is unchanged.

## Upload
Open this folder in PlatformIO. Default env lolin_s2_mini; compiled model headers supplied. No conversion necessary.
```powershell
py -m platformio run -e lolin_s2_mini -t upload
py -m platformio device monitor -b 115200
```
Hold horn to generate sound, release to hear pneumatic decay. Siren independently accelerates/coasts/brakes. Simultaneous playback is summed with fixed gains and 32-bit accumulator, saturating only as protection. Q2 volume unchanged; horn gain 0.75 relative to model PCM scale.
## Performance
Monitor line: R=... Q=... H=... S=.../... A=000 V=000. R is maximum total rendering time in microseconds (8000 us budget), Q siren time, H horn time, S deadline misses/total blocks. Each group of three digits corresponds to GPIO3,4,5 in that order. A is the current debounced state; V records whether each button was pressed since the last successfully sent status line. Goal max under 6000us, slow zero. Both voices and horn release must be tested. Host tests use identical portable DSP code, but desktop timing is NOT MCU timing. Arduino/PlatformIO toolchain and physical target were unavailable here, so target firmware compilation, flash and timing are not yet verified. If deadline misses occur, report the serial timing values; avoid per-sample floating point.
## Host tests
tests/Q2_v44_combined.wav exact portable C++ mixer PCM; tests/Q2_v44_horn_only.wav and siren_only.wav separate voices; tests/Q2_v44_horn_reference_AB.wav approved Python model then C++ horn. Combined is exactly the sum of independent voices, peak 12671/32767, no clipping in 12s test. GCC C++11/UBSan tests passed. Python and C++ normalized steady spectral energy deviations across six bands within 0.13 dB; original recording within 0.34 dB. Mechanical-only PCM is byte-identical to v4.2 before braking; horn-only PCM is byte-identical to v4.2. Original recording not bundled.
Timeline: horn .5–1s; siren power 1–6s; horn 2–3, 3.5–4, 5–6.5s; brake 9–10s, then silence. Diagnostic capture uses same timeline; diagnostic tone remains 1kHz for I2S verification.
To recreate host tests: install Python requirements and g++ on PATH, then python tools/validate_host.py.
## Actual board PCM capture
Upload diagnostic_capture env, reset board, close serial monitor, then python tools/capture_pcm.py COM7 (replace port). Compare captured actual device bytes to tests/Q2_v44_combined.wav. No I2S output in capture mode. Restore normal environment afterwards.
## Regenerate horn model
python tools/compile_horn.py models/horn_v06B.yaml include/horn_data.h
The control step is 32 samples (1ms). Fixed-point pressure envelopes and phase increments; generated noise and jitter tables. The compiler also generates horn_tables.h. The current generator is specialized to the approved 32kHz model. For Q2 model compilation see tools/compile_model.py. Horn and Q2 YAML are separate, and the original source recordings are excluded.

## v4.2 fix: render overload
v4.1 computed 153 partials per sample, even during the 1.8-second horn release. The reported distortion of BOTH voices during that window strongly indicates missed I2S DMA deadlines, not a bad acoustic model. v4.2 evaluates the same phase-coherent harmonic model through synthesized 1D tables for the two individual phase families and a 2D phase surface for cross-family partials. Each surface has 28 pressure-release snapshots, interpolated in phase and release time; no recorded PCM is used. Interpolation compensation preserves harmonic amplitudes. Re-presses crossfade residual release into the new attack over approximately 12ms; extremely brief interrupted blasts use an energy-equivalent family gain on release rather than exact independent partial states.

The additional flash tables occupy 480,256 bytes (28 x (256+128+8192) x 2); not allocated as writable RAM. C++11 portable host tests and UBSan passed. Isolated horn desktop benchmark (256 frames): v4.1 53.12 us attack/steady, 48.87 us release/silence; v4.2 6.39 us and 7.29 us. This is a relative host benchmark only, not a measurement of ESP32 timing. Target toolchain and physical board not available; actual flash size and worst-case latency remain to be checked. On the original recording and v4.2, release RMS at 120/220/350/550 ms (relative to steady) was -15.36/-18.78/-23.90/-29.63 dB and -17.22/-21.40/-25.88/-32.02 dB respectively. The retained baseline is slightly faster-fading than the recording, as it was before the optimization.

Benchmark: g++ -O2 -std=c++11 -Iinclude tests/benchmark_horn.cpp -o benchmark_horn (run executable). Optional recording comparison: python tools/compare_original.py PATH_TO_ORIGINAL_WAV (does not include or modify original).


## v4.3 brake dynamics
The previous brake used proportional viscous damping (2.5/s), which makes RPM decline exponentially. v4.3 adds a constant opposing torque, expressed as 750 acoustic Hz/s in YAML (not RPM/s). Passive linear and quadratic drag remain in effect. The braking equation is df/dt = -750 - B*f - C*f*f; speed clamps at zero and the phase is continuous. This is a tunable engineering starting point, not a measured brake torque. The original source recordings are excluded.
The test presses brake once at approximately 198, 392, 630, 863, and 996 acoustic Hz and releases the button after 1 ms. The stop times are respectively 0.263, 0.518, 0.822, 1.107 and 1.263 seconds. Fresh power cancels the brake. Test: g++ -O2 -std=c++11 -Iinclude tests/brake.cpp -o brake_test; run brake_test brake.raw. The included Q2_v44_brake_demo.wav is rendered using the real C++ engine.


## v4.4 brake button toggle
GPIO40 first debounced rising edge engages the brake only if moving; releasing the button does not disengage. A second press disengages the brake immediately and returns to natural coast (or powered acceleration if the power button is already held). A third press re-engages it. At zero speed the brake disengages automatically, even if the brake button is held. A fresh power press always cancels braking; when power was held throughout a complete stop, restart requires a fresh power press. Pressing brake at zero does not arm it. Existing GPIO assignments are unchanged. The C++ tests verify these state transitions and stopping times; host audio mixing is exact without clipping. Target compile and upload remain unverified here.


## Publish a firmware update
On GitHub, open **Actions → Publish firmware installer → Run workflow** and select the default branch. The workflow builds the source, publishes the browser installer, and refreshes the [local installer ZIP](https://powershell.one/Fire-Truck-Siren/Fire-Truck-Siren-Chrome-Installer.zip). Extract and run **Start installer.cmd** on Windows or run `python3 start.py` from the extracted directory.
