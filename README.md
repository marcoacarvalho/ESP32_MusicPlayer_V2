# ESP32 Music Player V2

A standalone, battery-powered FLAC/MP3 music player on an ESP32-S3 (N16R8), with a
color TFT UI, SD-card playlists, embedded cover art, ReplayGain, and an SD-card
firmware-update path (no USB needed once installed).

## Features

- **Audio** — FLAC and MP3 playback via an I2S PCM5102A DAC. Linear volume
  0–100 %, a fixed +10 dB PCM preamp for passive line-in headphones, and
  ReplayGain support applied per track.
- **Playlists** — reads `.m3u` playlists from an SD card; all playlists are
  parsed once at boot into PSRAM so navigation never touches the SD during
  playback. Relative, absolute, and `/media/music`-prefixed paths are
  normalized automatically.
- **Repeat modes** — None → One → Playlist → All → Shuffle List → Shuffle All,
  cycled by long-pressing Play. Shuffle modes are no-repeat and never retry
  dead tracks.
- **UI** — 320×170 landscape ST7789 TFT: track title/artist scrolling,
  progress bar, codec/quality badge, embedded cover art (FLAC `PICTURE` and
  MP3 `APIC`), a full playlist browser, and a battery gauge with a recurring
  low-battery reminder (a few seconds of alert every couple of minutes — the
  power switch and the battery's own protection handle the real shutdown).
- **Persistence** — volume, playlist, track position, and repeat mode are
  restored on boot from NVS. Track position is saved regularly while playing
  and resumed at the stored offset.
- **Over-the-SD firmware updates** — drop `firmware.bin` into `/00update/` on
  the SD card; the bootloader flashes the inactive OTA slot and reboots into
  it. No USB or disassembly required for the enclosed, battery-only board.

## Hardware

- **MCU:** ESP32-S3 devkit, 16 MB flash, octal PSRAM (`N16R8`)
- **DAC:** PCM5102A I²S breakout (5 V module with onboard 3.3 V regulator)
- **Display:** ST7789 TFT (170×320 panel, used in 320×170 landscape)
- **Storage:** microSD reader (5 V module)
- **Power:** single 3.7 V Li-ion cell → LX-LCBST charger + boost board (5 V)

Full wiring tables, power notes, and conventions live in
[`ESP32-S3_N16R8_Pinout.md`](ESP32-S3_N16R8_Pinout.md).

> [!IMPORTANT]
> All pins are defined in `include/Globals.h` — never hardcode GPIOs elsewhere.
> The TFT and SD share one SPI bus (SCK 12, MOSI 11, MISO 13); the TFT runs at
> 27 MHz and the bus is shared to keep streaming glitch-free.

## SD card layout

```
/playlists/*.m3u     Playlists (parsed at boot)
/00update/firmware.bin   Firmware image for OTA update (optional)
```

Track paths inside `.m3u` files may be absolute, `/media/music`-prefixed, or
relative to the playlist. The on-device FatFS cannot open non-ASCII UTF-8
paths, so keep layouts ASCII-only.

## Controls

| Button | Click | Long-press |
|---|---|---|
| Play | play/pause | cycle repeat mode |
| Next | next track | toggle playlist browser |
| Prev | previous track | previous track |
| Vol+ / Vol− | louder / quieter | auto-repeat adjust |

In the playlist browser: Vol+/Vol− move between playlists, Next moves the
track cursor up, Prev moves it down, Play loads the highlighted playlist and
plays the selected track, long-press Next exits the browser.

## Build

```sh
pio run              # build (esp32-s3-devkitc-1)
pio run -t upload    # flash via USB
pio device monitor   # 115200 baud, exception decoder enabled
```

Requires PlatformIO with the Arduino framework. The `esp32-s3-devkitc-1` env
must keep `qio_opi`, `16MB` flash size, and `-DBOARD_HAS_PSRAM` — they are
interdependent and removing any of them bricks boot or breaks PSRAM-backed
audio decoding.

## Firmware update over SD

1. Build and copy `.pio/build/esp32-s3-devkitc-1/firmware.bin` to the SD card as
   `/00update/firmware.bin`.
2. Boot the player. On boot it detects the file, flashes the inactive OTA
   slot, reboots into the new image, and removes the file.

The update slot is 3264 KB (`app1` @ 0x340000). USB flashing to `app0` remains
the recovery path if anything goes wrong.

## Architecture

`src/main.cpp` only constructs `MusicPlayer`; everything is orchestrated by
`MusicPlayer`, which owns these components:

- **AudioPlayer** — wraps the vendored `ESP32-audioI2S` library (`lib/`, a
  local copy), ReplayGain + preamp via PCM callback.
- **PlaylistManager** — mounts SD, scans and parses playlists into PSRAM.
- **DisplayManager** — dirty-flag ST7789 rendering with a modal playlist
  browser and message overlays.
- **ButtonManager** — debounced clicks/long-presses with repeat for volume.
- **CoverArt** — extracts and JPEG-decodes embedded art into PSRAM.
- **SettingsManager** — NVS persistence.
- **FirmwareUpdater** — SD-card OTA.
- **PowerManager** — battery gauge, charger detection, recurring low-battery reminder.

## Acknowledgments

Audio playback is built on the excellent
[**ESP32-audioI2S**](https://github.com/schreibfaul1/ESP32-audioI2S) library by
**schreibfaul1** (GPL-3.0). A local copy is vendored under `lib/ESP32-audioI2S`
so the player needs no network access and the source is always available —
thank you for the great work.

Other dependencies: Adafruit GFX / ST7735-ST7789 (TFT), bitbank2/JPEGDEC
(cover art).

## License

GPL-3.0 — see [`LICENSE`](LICENSE). The vendored audio library
(`lib/ESP32-audioI2S`, by schreibfaul1) is likewise GPL-3.0.