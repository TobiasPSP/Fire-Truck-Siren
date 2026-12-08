# Fire Truck Siren v5.4

A realistic, real-time fire truck sound generator and control panel for the **LOLIN ESP32-S2 Mini**.

Unlike a sample player, the firmware synthesizes three independent sounds from acoustic models. You can change the virtual motor speed, apply the brake, activate an air horn and run an electronic wail — individually or together. No original audio recordings are distributed.

[Listen to the synthesized audio preview](tests/Q2_v54_priority_mix.wav)

## Quick start

<a href="https://powershell.one/Fire-Truck-Siren/"><img src="images/install-firmware.png" alt="Install Fire Truck Siren firmware in Chrome" width="300"></a>

[Open the browser firmware installer](https://powershell.one/Fire-Truck-Siren/).

1. Connect the ESP32-S2 Mini using a USB data cable.
2. Close any serial monitor and click **Install** in the browser.
3. Hold **BOOT**, briefly press **RESET**, then release BOOT.
4. Select ESP32-S2 in the USB dialog and follow the prompts.

The browser installer reflects the most recently published workflow build. To build the current source directly, use [PlatformIO](#build-and-upload-with-platformio).

## Features

| Function | Description |
| --- | --- |
| Mechanical Federal Q2 | Realistic nonlinear acceleration and natural coast-down |
| Motor brake | Toggleable, speed-dependent stopping time; automatically releases at zero RPM |
| Pneumatic air horn | Continuous tone with natural pressure buildup and release |
| Electronic QSiren Wail | Independently latched repeating wail |
| Intelligent audio mixing | Smooth, non-cumulative priority attenuation |
| Control panel | Five push buttons and five active-high status LEDs |
| External lights | GPIO-controlled low-side MOSFET switch |
| OLED | Four graphical status icons and brake indicator |

## Parts list

The complete control panel uses commonly available modules. The display, status LEDs and lamp circuit can be omitted if not required.

| Qty | Component | Specification / notes |
| ---: | --- | --- |
| 1 | Microcontroller board | LOLIN ESP32-S2 Mini (3.3 V logic) |
| 1 | Digital audio amplifier | MAX98357A I²S mono amplifier module |
| 1 | Speaker | 4 Ω, 5 W recommended; 8 Ω also works at reduced output |
| 1 | OLED module | SSD1306, 0.96-inch, 128 × 64, four-pin I²C, 3.3 V compatible |
| 5 | Push buttons | Normally open, momentary; illuminated buttons may combine switch and LED |
| 5 | Indicator LEDs | High-efficiency, individual anode/cathode connections |
| 5 | LED resistors | 470 Ω recommended; 330 Ω–1 kΩ according to LED brightness |
| 1 | N-channel MOSFET | Logic-level, specified low RDS(on) at 2.5–3.3 V gate drive; rated for lamp voltage/current and inrush |
| 1 | Gate resistor | 100 Ω |
| 1 | Gate pulldown resistor | 10 kΩ |
| 2 | I²C pullup resistors | 4.7 kΩ each, only if not fitted to the display module |
| 1 | Regulated power supply | 5 V, 2 A recommended starting point for MCU and amplifier |
| As needed | External lights and supply | Optional low-voltage DC load; separate appropriately rated supply and fuse |
| As needed | Wiring, connectors, enclosure | USB data cable, speaker leads and control-panel wiring |

## Wiring overview

![Wiring overview with all module connections](images/wiring-overview.svg)

The diagram shows logical connections, not the physical order of pins on the board. Follow the actual board's printed GPIO numbers.

### GPIO assignments

All push buttons and LEDs are active HIGH. The buttons connect to **3.3 V**, not 5 V.

| Function | Button GPIO | LED GPIO | Behavior |
| --- | ---: | ---: | --- |
| Mechanical siren | 39 | 6 | Hold to power motor; 6 Hz blink when powered, solid while coasting/braking |
| Motor brake | 40 | 7 | Toggle brake; 2 Hz blink while engaged |
| Air horn | 2 | 8 | Hold for horn; LED solid |
| QSiren Wail | 3 | 9 | Toggle wail; LED solid while enabled |
| External lights | 4 | 10 | Toggle MOSFET; LED solid while enabled |

| GPIO | Connection | Direction |
| ---: | --- | --- |
| 5 | MOSFET gate via 100 Ω | Output |
| 13 | OLED SCL | I²C |
| 14 | OLED SDA | I²C |
| 33 | Amplifier DIN | I²S data |
| 35 | Amplifier BCLK | I²S clock |
| 37 | Amplifier LRC / LRCLK / WS | I²S word select |
| 11, 12 | Available | Unused |
| 38 | Unused | Former horn input |

### Push buttons and status LEDs

![Push button and source-current LED circuit](images/button-led-schematic.svg)

The firmware configures internal pulldowns and debounces each button for 10 ms. Wire each normally-open button between its input pin and 3.3 V.

The LEDs use **current sourcing**, not sinking. Connect each LED anode through its own resistor to the specified GPIO; the cathode connects to ground. Do not share one series resistor among multiple LEDs.

### Amplifier, OLED and MOSFET

![Audio, display and MOSFET wiring schematic](images/audio-display-lamp-schematic.svg)

#### MAX98357A audio amplifier

| Amplifier pin | Connect to |
| --- | --- |
| VIN | Regulated 5 V |
| GND | Common ground |
| DIN | GPIO 33 |
| BCLK | GPIO 35 |
| LRC / LRCLK | GPIO 37 |
| SPK+ / SPK− | Speaker terminals |

The MAX98357A provides a bridge-tied Class-D output. **Neither speaker terminal may connect to ground.** Leave the gain and shutdown/channel-select configuration at the module's normal enabled settings unless its documentation specifies otherwise.

The firmware outputs 32 kHz, signed 16-bit I²S with identical left and right channels. No external master clock is required.

#### SSD1306 OLED

| OLED pin | Connect to |
| --- | --- |
| VCC | 3.3 V |
| GND | Common ground |
| SCL | GPIO 13 |
| SDA | GPIO 14 |

I²C addresses 0x3C and 0x3D are detected automatically. Use pullups to **3.3 V** if the module does not already provide them. A missing or failed display does not stop audio, LEDs or lamp control.

#### External lamp output

GPIO 5 drives the gate of an N-channel MOSFET through a 100 Ω series resistor. A 10 kΩ gate-to-source pulldown keeps the MOSFET off during reset.

Connect the lamp between its positive DC supply and the MOSFET drain. Connect the source to the common ground. Choose the MOSFET, wiring, fuse and power supply for the actual lamp voltage, current and inrush. Check the MOSFET's actual pinout before connecting it.

**Do not power the lamps directly from GPIO 5.** Add a suitable flyback diode if switching an inductive load. Do not connect a higher-voltage lamp supply to the ESP32's 5 V or 3.3 V rail.

Use a regulated 5 V supply with adequate current for the amplifier; do not combine independent 5 V power sources without appropriate isolation. Keep all logic and low-side switch grounds common, and keep high-current lamp/speaker return paths away from sensitive logic wiring.

## Operating the control panel

| Control | Action |
| --- | --- |
| Mechanical siren | Press and hold to accelerate; release to coast naturally |
| Brake | First press engages, second disengages; stops automatically at zero speed |
| Horn | Press and hold; release to hear natural pressure decay |
| Wail | Press once to enable, again to disable |
| Lights | Press once to turn on, again to turn off; off at power-up |

A fresh mechanical power-button press cancels an active brake. Pressing the brake while stopped does not arm it.

### OLED indicators

![Actual OLED framebuffer preview](tests/SSD1306_status_preview.png)

Four 32 × 16 pixel icons occupy a centered row, ordered **Lights · Mechanical siren · Wail · Horn**.

- Inactive icons use spatial dithering to appear gray on the monochrome panel.
- Active icons are white and steady, even when the status LEDs blink.
- The mechanical icon stays white while the rotor moves.
- A horizontal bar below the mechanical icon indicates active braking.

### Audio mixing

All three sound engines continue running independently. The mixer changes their output amplitudes without resetting phase or motor speed.

| Mechanical speed | Wail without horn | Wail with horn |
| ---: | ---: | ---: |
| Below 5% | 100% | 50% |
| 10% | 90% | 50% |
| 25% | 75% | 50% |
| 50% | 50% | 50% |
| 60–100% | 40% | 40% |

When the horn is pressed, the mechanical siren is reduced to 50% of its normal amplitude. Wail amplitude is the lower of its RPM-dependent gain and 50%; the two attenuation rules never multiply. The horn always plays at its original amplitude.

All changes in gain are interpolated over an audio block (normally 8 ms), and RPM attenuation also applies during coasting and braking.

## Build and upload with PlatformIO

Open the repository folder in VS Code with PlatformIO installed. Compiled model headers are supplied; no audio conversion is necessary.

Use the default environment, `lolin_s2_mini`:

```powershell
py -m platformio run -e lolin_s2_mini -t upload
py -m platformio device monitor -b 115200
```

The normal firmware needs no additional graphics library.

## Verification and further development

| Resource | Purpose |
| --- | --- |
| [Technical guide](docs/technical-guide.md) | Model architecture, performance, validation and regeneration |
| [Models](models/) | YAML sound abstractions |
| [Host tests](tests/) | Portable C++ tests and generated audio previews |
| [Model tools](tools/) | Reference synthesizers and model compilers |

The v5.4 desktop tests passed at all 101 RPM percentages and in a 60-second randomized overlap test with zero clipped samples. The firmware was approved by the project owner; desktop timing is not a measurement of target CPU timing.

## Publish the browser installer

In GitHub, open **Actions → Publish firmware installer → Run workflow** and select the default branch.

The workflow builds the source, publishes the browser installer and refreshes the [local installer ZIP](https://powershell.one/Fire-Truck-Siren/Fire-Truck-Siren-Chrome-Installer.zip). Extract and run **Start installer.cmd** on Windows, or run `python3 start.py` from the extracted directory.

## Hardware references

- [LOLIN S2 Mini documentation and pinout](https://www.wemos.cc/en/latest/s2/s2_mini.html)
- [MAX98357A product information and datasheet](https://www.analog.com/en/products/MAX98357A.html)

This project is intended for private demonstrations and model applications. Do not use emergency signals on public roads without authorization.
