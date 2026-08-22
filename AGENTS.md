# AGENTS.md

Standalone ESP32-S3 music player: reads M3U playlists from SD card, plays via PCM5102A I²S DAC, UI on ST7789 TFT. PlatformIO + Arduino framework.

## Commands

```sh
pio run                      # build (env esp32-s3-devkitc-1 is the only env)
pio run -t upload            # flash
pio device monitor           # 115200 baud, esp32_exception_decoder enabled
```

There are no tests, lint, or typecheck configs — `test/` is an empty placeholder. A clean build is the only automated verification.

## Board config (do not "fix")

Target is ESP32-S3 **N16R8** (16MB flash, octal PSRAM). These `platformio.ini` lines are required and interdependent:
- `board_build.arduino.memory_type = qio_opi`
- `board_build.flash_size = 16MB`
- `-DBOARD_HAS_PSRAM`

Removing any of them bricks boot or breaks PSRAM allocation used by the audio decoder.

## Architecture

`src/main.cpp` only constructs `MusicPlayer` and calls `begin()`/`update()`. All orchestration lives in `MusicPlayer` (`MusicPlayer.cpp`), which owns five subsystems:

- **AudioPlayer** — wraps the vendored `ESP32-audioI2S` lib (`lib/ESP32-audioI2S`, local copy, not a submodule). Playback from `SD`, pause/resume, volume 0–21.
- **PlaylistManager** — mounts SD, scans `/playlists/*.m3u`, parses M3U.
- **DisplayManager** — ST7789 UI, dirty-flag redraw, temporary message overlay.
- **ButtonManager** — debounce + click/long-press/repeat events into a small event queue.
- **SettingsManager** — persists volume/playlist/track/repeat mode via NVS `Preferences`.

## Hardware conventions

- **All pins live in `include/Globals.h`.** Never hardcode GPIOs elsewhere. Full wiring table: `ESP32-S3_N16R8_Pinout.md`.
- TFT and SD share one SPI bus (SCK=12, MOSI=11, MISO=13); each has its own CS.
- Display is initialized as 170×320 portrait then `setRotation(1)` → logical screen is **320×170 landscape**. All layout coordinates are hardcoded pixels in the anonymous namespace at the top of `DisplayManager.cpp`.

## Audio-library callback pattern

The audio lib calls weak global C functions (`audio_id3data`, `audio_showstreamtitle`, `audio_eof_mp3`, ...), all implemented in `AudioPlayer.cpp` and routed through the `AudioPlayer::s_instance` singleton. New callbacks must follow this pattern. ID3 title/artist and ReplayGain arrive through these callbacks mid-playback; `play()` sets a provisional gain of 0.5 until the tag is parsed.

## Known quirks

- `PlaylistManager::nextTrack()`, `previousTrack()`, `currentTrackIndex()`, `setCurrentTrackIndex()` are declared in the header but **not implemented** — calling them is a linker error. Track navigation logic lives in `MusicPlayer::playNext()/playPrevious()` instead.
- M3U track paths may be absolute, `/media/music`-prefixed, or relative (e.g. `../Artist/Album/x.flac`); `PlaylistManager::trackPath()` normalizes all of them to absolute SD paths.
- `trackCount()` counts non-comment M3U lines once, but `trackPath()` re-opens and re-scans the .m3u on every call (no cached list).
- Repeat mode is persisted in NVS and restored on boot; long-pressing Play cycles None → One → Playlist → All.

## Style

Code comments in English; `platformio.ini` comments are Portuguese. Keep new comments in English.
