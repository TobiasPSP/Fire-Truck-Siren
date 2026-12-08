# Fire Truck Siren v5.4 — three independent sound engines
PlatformIO for LOLIN ESP32-S2 Mini, MAX98357A, 32 kHz signed 16-bit dual mono I2S. Includes hardware-tested v4.4 mechanical Q2 and pneumatic air horn engine unchanged, plus Fire QSiren Wail v0.2B. No original recordings included.

## Install from Chrome

<a href="https://powershell.one/Fire-Truck-Siren/"><img src="images/install-firmware.png" alt="Install Fire Truck Siren firmware in Chrome" width="300"></a>

[Open the browser firmware installer](https://powershell.one/Fire-Truck-Siren/). Connect the S2 Mini with a USB data cable, close serial monitors, click Install, hold BOOT, tap RESET and release BOOT, then select ESP32-S2 in the USB dialog. The installer reflects the most recently published workflow build.

## Wiring
GPIO39 mechanical siren power (momentary), GPIO40 brake (toggle; auto disengage at zero RPM; fresh power press cancels), GPIO2 air horn (momentary), GPIO3 QSiren Wail toggle, GPIO4 lamp toggle, GPIO5 lamp MOSFET output. Buttons connect to 3.3V, internally pulled down, 10 ms debounce. GPIO33 DIN, GPIO35 BCLK, GPIO37 LRCLK. MAX98357A VIN to 5V, GND shared, speaker across amplifier outputs, neither terminal to ground. Do not apply 5V to GPIO.

| Function | Input (active high) | Status LED (active high) |
| --- | --- | --- |
| Mechanical siren | 39 | 6 (6 Hz powered; solid rotating) |
| Motor brake | 40 | 7 (2 Hz braking) |
| Pneumatic air horn | 2 | 8 |
| QSiren Wail | 3 | 9 |
| External lights | 4 | 10 |

| Other connection | GPIO |
| --- | --- |
| MOSFET output | 5 |
| OLED SCL | 13 |
| OLED SDA | 14 |
| I2S DIN | 33 |
| I2S BCLK | 35 |
| I2S LRCLK | 37 |

## Operation
GPIO3 press starts the repeating wail, second press stops it (8 ms fade and natural short reflection tail), third press restarts. Holding does not repeat-toggle. The other voices are independent at all times, including braking. Wail persists while the other buttons are operated. All three synthesize independently; the v5.4 output mixer applies non-cumulative priority gains as described below. Q2/horn PCM is bit-for-bit unchanged when Wail is off. Wail output gain 0.145, reflection default 0.55 as approved. No aggressive EQ, diffuse noise or original sample playback.

## Upload
Open this folder in PlatformIO. Default env lolin_s2_mini; compiled model headers supplied. No conversion necessary.
    py -m platformio run -e lolin_s2_mini -t upload
    py -m platformio device monitor -b 115200

## Wail model
Phase-continuous two-axis interpolated wavetable (128 time rows x 256 phase points), generated from nine harmonic envelopes and their relative phases. Fixed-point Q13 waveform, 24-bit oscillator phase and 32-bit pattern position. Three causal lowpass delay taps at 20,43,76 ms, reflection strength 55%. Added tables 64 KiB, delay ring 4866 bytes, plus small control/filter state. Timing default ~591 ms period with provisional 550 Hz lower pitch, 1139.33 Hz upper pitch, 154 ms rise, 256 ms high hold, 141 ms fall, 40 ms low hold. The original source is only one short clipped excursion; lower pitch and low hold are uncertain.
Model is compiled, not parsed in firmware. Regenerate with:
    python tools/compile_wail.py models/Fire_QSiren_Wail.yaml include/wail_data.h
The current compiler targets the approved model. Reflection and gain defaults in YAML are compile-time parameters.
Q2 and horn model generation as before:
    python tools/compile_model.py models/Q2_v31.yaml include/model_data.h
    python tools/compile_horn.py models/horn_v06B.yaml include/horn_data.h

## Host validation and timing
    python -m pip install -r requirements.txt
    python tools/validate_host.py
    g++ -O2 -std=c++11 -Iinclude tests/stress.cpp -o stress
    ./stress
Host test: exact sum of three independent sounds, peak 15295/32767; 60 s overlap/random-control stress, peak 16531/32767, zero clipped samples; GCC C++11/UBSan passed. Isolated legacy PCM identical to v4.4. Measured wail spectrum relative to approved Python v0.2B: RMS -0.025 dB, all eight 350–11000 Hz bands within 0.062 dB. Original excerpt comparison (firmware level normalized back to model): whole RMS -0.83 dB, clean upper plateau +0.10 dB; deliberately not reconstructing distorted transition energy of original. Original absent from archive, optional comparison using python tools/compare_wail_original.py PATH.
60 s mixed host test mean total render 22.8 us/block, wail mean 4.37 us/block (includes off intervals). Desktop timings are not MCU timings. Actual ESP32 target compile/flash/performance not validated here.
Monitor output R total / Q mechanical / H horn / W wail (maximum rendering microseconds per block), S deadline misses/blocks, L wail latch, M lamp latch, D display available. Deadline 8000 us, aim comfortably under 6000 us with S=0.
Diagnostic tone unchanged. Diagnostic_capture generates same 12 s PCM as tests/priority_render.cpp; capture with tools/capture_pcm.py COM7 (replace COM port). The host validator regenerates tests/Q2_v50_all.wav (combined), Q2_v50_wail.wav (wail only), and Q2_v50_wail_reference_AB.wav (approved Python then C++). The current v5.4 production mix preview is included in the repository.
Timeline: Wail on .25–7.5 s, then 8.5–11 s. Mechanical 1–6 s power then coast, brake 9–10 s. Horn .5–1, 2–3, 3.5–4, 5–6.5 s. Host and diagnostic capture use matching event boundaries.

## Brake dynamics unchanged
Constant deceleration 750 acoustic Hz/s plus passive drag, stops sooner at lower RPM. Existing v4.4 latch behavior unchanged. tests/brake.cpp verifies it.

## v5.2 controls and display
The working v5.0 DSP and button algorithms are unchanged. GPIO4 now toggles an external lamp MOSFET on GPIO5 (active high). GPIO5 is no longer an input. On boot all outputs are driven LOW; add a physical 10k gate pulldown to ensure the external MOSFET remains off during reset/flash. Use a 3.3V-compatible logic-level MOSFET, ~100 ohm series gate resistor, common GND, appropriate load protection. Never connect lamps directly to the ESP32.
Status LEDs (active HIGH): GPIO6 blinks at 6 Hz while motor power is applied, stays solid while RPM > 0 without power (including braking), and turns off at zero RPM. GPIO7 blinks at 2 Hz when brake is engaged, otherwise off. Both begin illuminated and use non-blocking timing. GPIO8 horn button held, GPIO9 wail latched, GPIO10 lamp latched. LEDs use individual current-limiting resistors. GPIO11/12 remain free.
SSD1306 OLED 128x64 I2C: SDA=14, SCL=13, VCC=3.3V and GND. Pullups to 3.3V, typically 4.7k if not already provided. Auto-detect 0x3C or 0x3D. A single centered row of four 32x16 pixel icons in order lights, mechanical rotor, sine wave, flared air horn; no text. Inactive icons use 25% spatial dither, active white. Rotor remains white at RPM > 0, brake indicated by a bar underneath it only while braking. OLED icons do not blink. Preview tests/SSD1306_status_preview.png shows the exact framebuffer cropped around the icon row, with the requested physical aspect ratio.
The driver uses Arduino Wire at 400kHz, one 39-byte dirty chunk transaction after an audio block has been queued, only if render time <6000 us. No full-screen transfer in audio loop. Timeout configured to 2ms; OLED missing or failed disables display updates without stopping audio or lamp/LED controls. Reset to retry. Telemetry R/Q/H/W/S/L unchanged; M lamp state and D display available replace A/V.
Host tests: g++ -std=c++11 -O2 -Iinclude -Itests/mock tests/status.cpp -o status_test; run status_test. Tests blink rates, rollover, phase reset, all 32 masks and exact icon positions, lamp latch, exact framebuffer writes, no redundant transfers and display failure isolation with mocked Wire. The v5.0 independent synthesis tests and their reference generation remain unchanged. Hardware compile, OLED display operation and worst-case audio timing are not yet verified.

## v5.4 non-cumulative priority mixer

| RPM | Wail without horn | Wail with horn |
| ---: | ---: | ---: |
| 0–4% | 100% | 50% |
| 25% | 75% | 50% |
| 50% | 50% | 50% |
| 60–100% | 40% | 40% |

![OLED framebuffer preview](tests/SSD1306_status_preview.png)

- When the horn button is held, mechanical siren amplitude is 50% (-6.02 dB); wail amplitude is the lower of 50% and its RPM-based gain. The horn itself remains at its original gain. Attenuations are never multiplied; activating the horn cannot boost the wail.
- Otherwise, mechanical siren amplitude is unchanged and wail amplitude is 100% below 5% rotor speed; at or above 5%, wail amplitude is 100% minus rotor speed percentage, capped at 60% attenuation (40% remaining amplitude from 60% RPM upward). Rotor speed is acoustic fundamental frequency divided by the calibrated top frequency (1045 Hz). Applies while coasting or braking as well as powered.
- Gains interpolate linearly over every audio block (normally 8 ms), including crossing the 5% threshold and switching horn priority. Horn-release transition begins when the button is released; the horn's existing natural pressure tail is untouched. Wail remains phase-continuous even when muted, and its reflections are attenuated with the dry signal.
- Controls, OLED, LEDs, model data and all three sound engines remain unchanged. The OLED and LEDs indicate enabled functions, not audible gain.
- Host validation: tests/priority_mix.cpp checks 101 RPM targets, non-cumulative horn ceiling, interpolated gains and continuous muted voice processing. tests/priority_render.cpp reproduces the diagnostic capture with the priority mixer. tests/Q2_v54_priority_mix.wav is the 12-second production mix preview (peak 11348/32767, no clipping). 60 second mixed stress test peak 11820/32767, no clipping. ESP32 target compilation and physical timing remain unverified.


## Publish a firmware update
On GitHub, open **Actions → Publish firmware installer → Run workflow** and select the default branch. The workflow builds the source, publishes the browser installer, and refreshes the [local installer ZIP](https://powershell.one/Fire-Truck-Siren/Fire-Truck-Siren-Chrome-Installer.zip). Extract and run **Start installer.cmd** on Windows or run `python3 start.py` from the extracted directory.
