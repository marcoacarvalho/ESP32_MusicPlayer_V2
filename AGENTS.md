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

`src/main.cpp` only constructs `MusicPlayer` and calls `begin()`/`update()`. All orchestration lives in `MusicPlayer` (`MusicPlayer.cpp`), which owns these subsystems:

- **AudioPlayer** — wraps the vendored `ESP32-audioI2S` lib (`lib/ESP32-audioI2S`, local copy, not a submodule). Playback from `SD`, pause/resume, volume 0–21.
- **PlaylistManager** — mounts SD, scans `/playlists/*.m3u`, parses M3U. The playlist table and the loaded playlist's normalized track paths are **PSRAM-allocated**; `loadPlaylist()` caches tracks once and `trackPath()` serves from that cache (no per-skip .m3u re-parsing).
- **DisplayManager** — ST7789 UI, dirty-flag redraw (`_dirty` full / `_progressDirty` time strip / `_coverDirty` album frame), temporary message overlay. `_browserActive` makes the playlist browser a modal screen: player redraws and overlays are suppressed until it closes. The codec badge uses vector fonts (`FreeSansBold9pt7b`/`FreeSans9pt7b`); any code that sets a custom font must restore the default with `setFont(nullptr)` afterwards, or all later text renders wrong.
- **ButtonManager** — debounce + click/long-press/repeat events into a small event queue. Auto-repeat is enabled **only** for Vol± (Next/Prev long-presses fire once).
- **CoverArt** — extracts embedded art from the FLAC `PICTURE` metadata block and from ID3v2 `APIC` frames (MP3; v2.2/2.3/2.4), skipping any ID3v2 tag prepended to a FLAC stream, then JPEG-decodes into a PSRAM-backed RGB565 canvas. `JPEGDEC` decodes baseline JPEG only; `CoverArt::jpegSofType()` sniffs the SOF marker right after the PSRAM read and logs `[CoverArt] unsupported JPEG (SOF 0x..): <file>` instead of attempting a doomed decode. The `JPEGDEC` object must stay file-scope/static: its ~6KB internal buffers overflow the loopTask stack otherwise.
- **SettingsManager** — persists volume/playlist/track/repeat mode via NVS `Preferences`.

## Button map

| Button | GPIO | Click | Long-press |
|---|---|---|---|
| Play | 18 | play/pause; restarts track if stopped | cycles repeat None → One → Playlist → All |
| Next | 17 | next track | toggles two-pane playlist browser |
| Prev | 16 | previous track | previous track (same as click) |
| Vol+ | 15 | louder | auto-repeat louder |
| Vol− | 14 | quieter | auto-repeat quieter |

Browser controls: Vol± move the playlist pane (with repeat sweep), Next/Prev clicks move the track cursor, Play loads the highlighted playlist and plays its highlighted track, Next long-press exits.

## Hardware conventions

- **All pins live in `include/Globals.h`.** Never hardcode GPIOs elsewhere. Full wiring table: `ESP32-S3_N16R8_Pinout.md`.
- TFT and SD share one SPI bus (SCK=12, MOSI=11, MISO=13); each has its own CS. TFT runs at 27MHz (`setSPISpeed`) because 40MHz caused pixel corruption while streaming from SD on the shared bus.
- Display is initialized as 170×320 portrait then `setRotation(1)` → logical screen is **320×170 landscape**. All layout coordinates are hardcoded pixels in the anonymous namespace at the top of `DisplayManager.cpp`.

## Audio-library callback pattern

The audio lib calls weak global C functions (`audio_id3data`, `audio_showstreamtitle`, `audio_eof_mp3`, ...), all implemented in `AudioPlayer.cpp` and routed through the `AudioPlayer::s_instance` singleton. New callbacks must follow this pattern. ID3 title/artist and ReplayGain arrive through these callbacks mid-playback; `play()` sets a provisional gain of 0.5 until the tag is parsed.

## Known quirks

- M3U track paths may be absolute, `/media/music`-prefixed, or relative (e.g. `../Artist/Album/x.flac`); `PlaylistManager::trackPath()` normalizes all of them to absolute SD paths.
- Repeat mode is persisted in NVS and restored on boot; long-pressing Play cycles None → One → Playlist → All. In **All** mode skipping is playlist-centric: dead tracks are skipped only within the current playlist, other playlists are entered at their boundary; when the scan circles back to the starting playlist it gets one extra full pass before giving up (`MusicPlayer::scanRepeatAll()`).
- Auto-advance (EOF/boot restore) suppresses "Track unavailable" overlays via `_autoAdvancing`; manual skips keep them.
- `RepeatMode::One` only auto-repeats a track that survived `MIN_REPEAT_ONE_PLAYTIME_MS`, so broken files are skipped instead of looped.
- The on-device FatFS **cannot open paths containing non-ASCII UTF-8 characters** (`Titãs`, en-dashes, mojibake like `FranÃ§ois`) even when the file exists — `SD.exists()` returns false. Stick layouts must therefore be ASCII-only (the pendrive.py sync script enforces this). When playback fails to start, AudioPlayer logs `[Play] connecttoFS failed: <path> (exists=N open=N)`: `exists=0` means invisible to FatFS (bad path), otherwise the decoder rejected the file.
- The vendored audio lib rejects FLAC streams whose STREAMINFO `maxFrameSize` exceeds the input-buffer block size (`m_frameSizeFLAC`, raised from the stock 16 KB to 32 KB in `Audio.h` because real-world rips reach ~17.5 KB — they fail with `FLAC maxFrameSize too large!`). `m_resBuffSizePSRAM` **must stay ≥ `m_frameSizeFLAC`**: it is the overrun tail that `getReadPtr()`'s ring-wrap memcpy writes into; shrinking it below the frame size corrupts the PSRAM heap and breaks all playback.

## Style

Code comments in English; keep all new comments in English.
