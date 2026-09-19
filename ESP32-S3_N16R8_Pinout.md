# ESP32-S3 N16R8 Hardware Pinout

## Target Hardware

- ESP32-S3 N16R8
- 1.9" 320×170 ST7789 SPI TFT
- PCM5102A I²S DAC
- MicroSD card
- 5 push buttons

---

# Display (ST7789 SPI)

| Display Pin | ESP32-S3 GPIO | Notes |
|-------------|---------------|-------|
| VCC | 3.3V | Power |
| GND | GND | Ground |
| SCL | GPIO12 | SPI Clock |
| SDA | GPIO11 | SPI MOSI |
| CS | GPIO8 | Chip Select |
| DC | GPIO9 | Data / Command |
| RES | GPIO4 | Reset |
| BLK | GPIO3 | PWM Backlight |

---

# MicroSD Card (SPI)

| SD Pin | ESP32-S3 GPIO |
|---------|---------------|
| VCC | 5V |
| GND | GND |
| SCK | GPIO12 |
| MOSI | GPIO11 |
| MISO | GPIO13 |
| CS | GPIO10 |

Power the MicroSD **module** from 5V: the breakout board has an onboard
3.3V regulator, so feeding VCC 3.3V causes regulator dropout and the card
fails to initialize ("Card not found"). The ESP32-side logic pins (SCK/MOSI/
MISO/CS) are level-shifted by the module and connect to 3.3V GPIOs directly.

---

# PCM5102A DAC (I²S)

| PCM5102A | ESP32-S3 GPIO |
|-----------|---------------|
| VIN | 5V |
| GND | GND |
| BCK | GPIO5 |
| LRCK | GPIO6 |
| DIN | GPIO7 |

The PCM5102A breakout board has an onboard 3.3V regulator; power it from
5V. The I²S data pins (BCK/LRCK/DIN) are 3.3V logic and connect to GPIOs
directly.

---

# Push Buttons

Connect each button between the GPIO and GND.

Enable the ESP32 internal pull-up resistors.

| Function | GPIO |
|----------|------|
| Play / Pause | GPIO14 |
| Next Track | GPIO18 |
| Previous Track | GPIO17 |
| Volume + | GPIO16 |
| Volume - | GPIO15 |

---

# SPI Bus

## Shared Signals

| Signal | GPIO | Devices |
|---------|------|---------|
| MOSI | GPIO11 | TFT + SD |
| MISO | GPIO13 | SD only |
| SCK | GPIO12 | TFT + SD |

## Chip Selects

| Device | GPIO |
|--------|------|
| ST7789 | GPIO8 |
| MicroSD | GPIO10 |

---

# Power

| Device | Voltage |
|---------|----------|
| ESP32-S3 | USB / 5V |
| ST7789 TFT | 3.3V |
| PCM5102A | 5V (module has onboard 3.3V reg) |
| MicroSD | 5V (module has onboard 3.3V reg) |

All grounds must be connected together.

Note: this devkit has a solder pad that enables USB→5V rail passthrough. It is
**only** needed when powering via USB (without it, 5V-fed modules like the SD
reader/DAC get no power). When feeding the devkit's 5V pin from the battery
boost board, 5V is always present and the pad stays unbridged.

---

# Battery Power (LX-LCBST charger + boost board)

Single 3.7V Li-ion cell (18650/polymer), charged via the module's USB-C
input; boost output feeds the devkit 5V pin.

## LX-LCBST Connections

| LX-LCBST | Connects to |
|-----------|-------------|
| B+ / B− | Battery + / − |
| IN+ / IN− (back pads) | USB-C charger input 5 V |
| OUT+ / OUT− | DevKit **5V pin** and GND (**trimmer must be preset to 5.00 V before first power-up**) |

> **Power requirement:** the boost must hold ≥ ~4.6 V at the devkit's 5V pin
> under the SD-read load spikes. A weak/marginal boost (tiny inductor, MT3608-class
> foldback) sags ~1 V on battery-only SD reads → drops the devkit's 3.3 V
> regulator out of regulation → the display dims and the ESP freezes or
> BROWNOUT-resets. Symptom is battery-only; with USB the rail is held by the
> charger input. If that happens, the module is defective/undersized — swap it
> for a healthy 1S-capable boost (≥2 A at 5 V, input from ~2.5 V) rather than
> chasing caps. A 470 µF cap directly across the module output can also
> collapse an MT3608-class boost on startup.

Use the board variant **with discharge protection** unless the bare cell
has its own protection PCB. Never short the `T` pad on protected variants.

## Monitoring Lines

| Sense line | ESP32-S3 GPIO | Divider |
|-------------|---------------|---------|
| Battery terminal (B+) | GPIO2 (ADC) | 100k top / 100k bottom → ratio 2.0 |
| Charger present (IN+) | GPIO42 (digital) | 68k top / 100k bottom |

GPIO1 stays reserved for a future Bluetooth-TX enable.

---

# Firmware Configuration

- Display Controller: ST7789
- Resolution: **170 × 320**
- Interface: SPI
- Color: RGB565 (16-bit)
- Orientation: Landscape

Audio:

- PCM5102A
- I²S output

Storage:

- FAT32 microSD
- `/playlists/*.m3u`

---

# User Interface

Player screen, 320×170 landscape (all coordinates from `DisplayManager.cpp`):

```text
+--------------------------------------------------------------+
| +----------+  Song title (scrolling)                     x145 |
| |  Cover   |  Artist                                          |
| |  art     |  Album                                            |
| | 120x120  |  Playlist                                         |
| | (x10,y10)|  MP3 320kbps / FLAC 44.1kHz...                    |
| +----------+                                                  |
| ██████████████████████░░░░░░░░        progress (y138, 300px)  |
| 01:34                             04:52                       |
| PLAY  VOL 12  REP SHUF LIST                        [batt icon]|
+--------------------------------------------------------------+
```

Full-screen redraw is dirty-flag driven (album art, time strip, and status
updates redraw independently). A long-press of Next opens a modal two-pane
**playlist browser** (Vol± scrolls playlists, Next/Prev move the track
cursor, Play loads, long-press Next exits). The boot sequence shows a yellow
splash with a progress bar, followed by the player screen.

## Future Ideas

Album art, text scrolling, the volume overlay, and the playlist browser are
already implemented. Remaining ideas:

- Color themes
- Settings menu
- Optional spectrum visualizer