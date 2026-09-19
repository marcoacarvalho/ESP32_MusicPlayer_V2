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

- **AudioPlayer** — wraps the vendored `ESP32-audioI2S` lib (`lib/ESP32-audioI2S`, local copy, not a submodule). Playback from `SD`, pause/resume, volume 0–100 % mapped linearly onto the lib's 22-step table (step 21 = unity gain at 100 %). A fixed +6 dB digital preamp (`kPreampLinear`) is folded into the PCM callback gain so passive line-in headphones get headroom at normal volumes.
- **PlaylistManager** — mounts SD, scans `/playlists/*.m3u`, parses M3U. The playlist table is PSRAM-allocated; `scanPlaylists()` parses **every** .m3u once into per-playlist PSRAM track caches (`buildTrackCaches()`), so `loadPlaylist()`, `trackPath()` and browser navigation (`tracks()`/`trackCount(index)` borrowed views) are pure-memory operations — no SD access while audio streams.
- **DisplayManager** — ST7789 UI, dirty-flag redraw (`_dirty` full / `_progressDirty` time strip / `_coverDirty` album frame), temporary message overlay. `_browserActive` makes the playlist browser a modal screen: player redraws and overlays are suppressed until it closes. The codec badge uses vector fonts (`FreeSansBold9pt7b`/`FreeSans9pt7b`); any code that sets a custom font must restore the default with `setFont(nullptr)` afterwards, or all later text renders wrong.
- **ButtonManager** — debounce + click/long-press/repeat events into a small event queue. Auto-repeat is enabled **only** for Vol± (Next/Prev long-presses fire once).
- **CoverArt** — extracts embedded art from the FLAC `PICTURE` metadata block and from ID3v2 `APIC` frames (MP3; v2.2/2.3/2.4), skipping any ID3v2 tag prepended to a FLAC stream, then JPEG-decodes into a PSRAM-backed RGB565 canvas. `JPEGDEC` decodes baseline JPEG only; `CoverArt::jpegSofType()` sniffs the SOF marker right after the PSRAM read and logs `[CoverArt] unsupported JPEG (SOF 0x..): <file>` instead of attempting a doomed decode. The `JPEGDEC` object must stay file-scope/static: its ~6KB internal buffers overflow the loopTask stack otherwise.
- **SettingsManager** — persists volume/playlist/track/repeat mode via NVS `Preferences`.
- **FirmwareUpdater** — SD-card firmware update for the enclosed, battery-only board. At boot (right after the SD mounts, before audio, while the shared SPI bus is exclusive) it looks for `/00update/firmware.bin`; if present it writes it into the inactive OTA slot via `esp_ota_ops` and reboots into it. On the first boot of the swapped image it self-confirms (`esp_ota_mark_app_valid_cancel_rollback()`, best-effort), deletes/renames the file, and clears an NVS pending flag (`fwupdate` namespace; key `pending`/`from`). Missing OTA partitions, a bad magic byte, or `esp_ota_end`/`set_boot_partition` errors leave the old firmware running. The OTA partition layout (`otadata` + `app0`/`app1` @ 0x10000/0x340000, 3264K each) is the board's stock 8MB table — USB reflash to `app0` remains the recovery path. Only applies itself once USB-flashed with an updater-capable build; older firmware copied onto the SD won't install until that happens.
- **PowerManager** — battery gauge + charger-present detection for the LX-LCBST power board (see Pinout doc for dividers). Samples every 5 s with oversampling + EMA smoothing; `isCritical()` requires 3 consecutive sub-threshold readings so SD-read voltage sags can't trip it. Critical level → `MusicPlayer::powerCriticalShutdown()`: stop audio, flush settings, error screen, deep sleep (no wake source = off). Battery icon lives in the status row's right slot (`drawBattery()`); percent < 0 (not yet sampled) hides it.

## Button map

| Button | GPIO | Click | Long-press |
|---|---|---|---|
| Play | 14 | play/pause; restarts track if stopped | cycles repeat None → One → Playlist → All → Shuffle List → Shuffle All |
| Next | 18 | next track | toggles two-pane playlist browser |
| Prev | 17 | previous track | previous track (same as click) |
| Vol+ | 16 | louder | auto-repeat louder |
| Vol− | 15 | quieter | auto-repeat quieter |

Browser controls: Vol+ moves the playlist pane up, Vol− down (both with repeat sweep), Next/Prev clicks move the track cursor, Play loads the highlighted playlist and plays its highlighted track, Next long-press exits.

## Hardware conventions

- **All pins live in `include/Globals.h`.** Never hardcode GPIOs elsewhere. Full wiring table: `ESP32-S3_N16R8_Pinout.md`.
- TFT and SD share one SPI bus (SCK=12, MOSI=11, MISO=13); each has its own CS. TFT runs at 27MHz (`setSPISpeed`) because 40MHz caused pixel corruption while streaming from SD on the shared bus.
- Display is initialized as 170×320 portrait then `setRotation(1)` → logical screen is **320×170 landscape**. All layout coordinates are hardcoded pixels in the anonymous namespace at the top of `DisplayManager.cpp`.
- Power board is an **LX-LCBST** (TP4056 charger + adjustable boost): OUT must be preset to 5.00 V *before* connecting the devkit; the charger-present sense taps IN+ (input side), never the boost output — OUT stays 5 V whether or not USB power is present. GPIO1 reserved for future BT-TX enable, GPIO2 battery ADC, GPIO42 charger sense.
- While charging, the battery terminal sits at CV voltage, so the gauge reads ~full — that is expected, not a sensor fault.
- Both power-sense inputs tolerate being unwired: `PowerManager` detects a floating battery ADC each sample (internal pull-up vs pull-down delta ≥ ~2.4 V means nothing is wired) and disables the gauge (`percent = -1`, widget hidden, critical path disarmed); the charger-present pin is pulldown-biased so unwired reads "not charging". A wired-but-then-lost sense line logs `[Power] battery sense floating, gauge disabled` once.

## Audio-library callback pattern

The audio lib calls weak global C functions (`audio_id3data`, `audio_showstreamtitle`, `audio_eof_mp3`, ...), all implemented in `AudioPlayer.cpp` and routed through the `AudioPlayer::s_instance` singleton. New callbacks must follow this pattern. ID3 title/artist and ReplayGain arrive through these callbacks mid-playback; `play()` starts each track at unity gain until the tag is parsed.

## Known quirks

- M3U track paths may be absolute, `/media/music`-prefixed, or relative (e.g. `../Artist/Album/x.flac`); `PlaylistManager::trackPath()` normalizes all of them to absolute SD paths.
- Repeat mode is persisted in NVS and restored on boot; long-pressing Play cycles None → One → Playlist → All → Shuffle List → Shuffle All. In **All** mode skipping is playlist-centric: dead tracks are skipped only within the current playlist, other playlists are entered at their boundary; when the scan circles back to the starting playlist it gets one extra full pass before giving up (`MusicPlayer::scanRepeatAll()`).
- **Shuffle List** randomizes within the current playlist, **Shuffle All** shuffles globally across every track on the card (playlist boundaries ignored). Both are no-repeat: every track plays once, then playback stops and the session re-arms. The played-set and play history are **RAM-only** (PSRAM bitmap over a global flat track index space with per-playlist offsets) and restart fresh on reboot/re-entry — only the mode itself is persisted. Prev steps back through the play history stack; Next picks a new random unplayed track; dead files are skipped (marked, never retried). A manual browser load re-arms the session. (`MusicPlayer::pickRandomTrack()`/`resetShuffleState()`.)
- Auto-advance (EOF/boot restore) suppresses "Track unavailable" overlays via `_autoAdvancing`; manual skips keep them.
- `RepeatMode::One` only auto-repeats a track that survived `MIN_REPEAT_ONE_PLAYTIME_MS`, so broken files are skipped instead of looped.
- Volume is persisted as percent under NVS key `volpct`; the legacy 0–21 `volume` key is auto-migrated to percent on first boot after an upgrade.
- Track position is saved every 5 s while playing (and explicitly on pause, stop, and critical shutdown) under NVS `possec`; on boot, playback resumes from the saved offset via `setTimeOffset()` once the decoder initializes.
- The on-device FatFS **cannot open paths containing non-ASCII UTF-8 characters** (`Titãs`, en-dashes, mojibake like `FranÃ§ois`) even when the file exists — `SD.exists()` returns false. Stick layouts must therefore be ASCII-only (the pendrive.py sync script enforces this). When playback fails to start, AudioPlayer logs `[Play] connecttoFS failed: <path> (exists=N open=N)`: `exists=0` means invisible to FatFS (bad path), otherwise the decoder rejected the file.
- The vendored audio lib rejects FLAC streams whose STREAMINFO `maxFrameSize` exceeds the input-buffer block size (`m_frameSizeFLAC`, raised from the stock 16 KB to 32 KB in `Audio.h` because real-world rips reach ~17.5 KB — they fail with `FLAC maxFrameSize too large!`). `m_resBuffSizePSRAM` **must stay ≥ `m_frameSizeFLAC`**: it is the overrun tail that `getReadPtr()`'s ring-wrap memcpy writes into; shrinking it below the frame size corrupts the PSRAM heap and breaks all playback.
- Some FLAC files are shipped with an **ID3v2 tag prepended** (~4.6 KB, carrying cover art) before the `fLaC` marker. `Audio::read_FLAC_Header()` skips that tag before requiring the marker; `FLACDecode` NULL-guards its metadata block so a bad header can never dereference NULL (which used to panic Core 1 with a Guru Meditation). Quirk: these tags claim **v2.3** (%0xxxxxxx synchsafe size field is a v2.4 convention; plain big-endian is what v2.3 spec says) yet store the size **synchsafe** anyway — `CoverArt::locatePicture()` tries both `tagEnd` interpretations when deciding whether `fLaC` follows the tag, and `MetaData.cpp` always reads the size synchsafe.
- **Known, pre-existing crash (not fixed):** under sustained/rapid FLAC playback (easy to hit by hammering Next in any mode, more often in shuffle because skips cross playlist boundaries), Core 1 panics with a `LoadProhibited, EXCVADDR 0x6c` inside `FLACDecode()`'s `OUT_SAMPLES` loop — the decoder's global `FLACMetadataBlock` pointer is asynchronously corrupted to ~0x5c mid-decode (`numChannels` at struct offset 0x10). A defensive re-check at the top of the loop passed and the fault still hit a few instructions later, proving a concurrent actor on the other core corrupts the memory (a defensive check cannot catch it). The identical signature appeared in logs before the shuffle feature existed, so it is environmental S3 PSRAM/heap corruption, not shuffle logic. Left as-is per project decision.

## Style

Code comments in English; keep all new comments in English.
