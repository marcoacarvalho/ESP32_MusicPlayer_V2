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
| VCC | 3.3V |
| GND | GND |
| SCK | GPIO12 |
| MOSI | GPIO11 |
| MISO | GPIO13 |
| CS | GPIO10 |

---

# PCM5102A DAC (I²S)

| PCM5102A | ESP32-S3 GPIO |
|-----------|---------------|
| VIN | 3.3V |
| GND | GND |
| BCK | GPIO5 |
| LRCK | GPIO6 |
| DIN | GPIO7 |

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
| PCM5102A | 3.3V |
| MicroSD | 3.3V |

All grounds must be connected together.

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

# Planned User Interface

```text
+------------------------------------------------------+
| Album Art | Song Title                               |
|           | Artist                                   |
|           | Playlist                                 |
|           |------------------------------------------|
|           | ██████████████████████░░░░░░░            |
|           | 01:34                     04:52          |
|------------------------------------------------------|
| Vol:12   Repeat:Playlist   MP3 320kbps               |
+------------------------------------------------------+
```

## Future Features

- Album artwork
- Smooth scrolling text
- Color themes
- Volume overlay
- Playlist browser
- Settings menu
- Optional spectrum visualizer