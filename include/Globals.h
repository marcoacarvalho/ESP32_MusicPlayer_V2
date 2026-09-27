/*
 * Copyright (C) 2026 Marco Carvalho
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef GLOBALS_H
#define GLOBALS_H

#include <Arduino.h>

/// -----------------------------------------------------------------------------
// Hardware configuration - ESP32-S3 N16R8
// -----------------------------------------------------------------------------

// Shared SPI (TFT + SD)
constexpr uint8_t PIN_SD_SCK  = 12;
constexpr uint8_t PIN_SD_MOSI = 11;
constexpr uint8_t PIN_SD_MISO = 13;
constexpr uint8_t PIN_SD_CS   = 10;

// TFT
constexpr uint8_t PIN_TFT_CS  = 8;
constexpr uint8_t PIN_TFT_DC  = 9;
constexpr uint8_t PIN_TFT_RST = 4;
constexpr uint8_t PIN_TFT_BL  = 3;

// PCM5102A (I²S)
constexpr uint8_t PIN_I2S_BCLK = 5;
constexpr uint8_t PIN_I2S_LRC  = 6;
constexpr uint8_t PIN_I2S_DOUT = 7;

// Buttons
constexpr uint8_t PIN_BTN_PLAY     = 14;
constexpr uint8_t PIN_BTN_NEXT     = 18;
constexpr uint8_t PIN_BTN_PREV     = 17;
constexpr uint8_t PIN_BTN_VOL_UP   = 16;
constexpr uint8_t PIN_BTN_VOL_DOWN = 15;

// -----------------------------------------------------------------------------
// TFT Display
// -----------------------------------------------------------------------------

constexpr uint16_t TFT_WIDTH  = 170;
constexpr uint16_t TFT_HEIGHT = 320;

// -----------------------------------------------------------------------------
// Paths
// -----------------------------------------------------------------------------

constexpr const char PLAYLIST_DIRECTORY[] = "/playlists";

// -----------------------------------------------------------------------------
// Firmware identity
// -----------------------------------------------------------------------------

constexpr const char FIRMWARE_VERSION[] = "v1.0";

// -----------------------------------------------------------------------------
// Limits
// -----------------------------------------------------------------------------

constexpr size_t MAX_PLAYLISTS = 128;

// Rows visible per pane in the playlist browser; keep in sync between
// MusicPlayer (scroll windows) and DisplayManager (painting).
constexpr uint16_t BROWSER_VISIBLE_ROWS = 12;

constexpr size_t MAX_PATH_LENGTH     = 256;
constexpr size_t MAX_FILENAME_LENGTH = 128;
constexpr size_t MAX_TITLE_LENGTH    = 128;
constexpr size_t MAX_ARTIST_LENGTH   = 128;
constexpr size_t MAX_LINE_LENGTH     = 512;

// -----------------------------------------------------------------------------
// Audio
// -----------------------------------------------------------------------------

// Volume lives on a user-friendly 0–100% scale; it maps linearly onto
// the vendored decoder's fixed table of 22 steps (step 21 = unity gain,
// so 100% is full output, not a boost).
constexpr uint8_t DEFAULT_VOLUME = 50;
constexpr uint8_t MIN_VOLUME     = 0;
constexpr uint8_t MAX_VOLUME     = 100;

constexpr uint8_t DECODER_VOLUME_STEPS = 21;

// -----------------------------------------------------------------------------
// Power monitoring (LX-LCBST charger + boost board)
// -----------------------------------------------------------------------------

// Battery terminal voltage sense: BAT+ through a 100k/100k resistor
// divider, so the pin never sees more than 2.1 V.
constexpr uint8_t PIN_BATTERY_ADC = 2;

// Charger-present sense: LX-LCBST IN+ (charger input side, NOT the boost
// output) through a 68k/100k divider, giving ~2.9 V logic high.
constexpr uint8_t PIN_POWER_SENSE = 42;

// (Rtop + Rbottom) / Rbottom of the battery sense divider.
constexpr float BATTERY_DIVIDER_RATIO = 2.0f;

// Field calibration multiplier on top of the divider ratio: compensates
// for resistor tolerance and S3 ADC gain error so the reported terminal
// volts match a DMM. Measured: full cell reads 4.076 V on the DMM while
// the uncalibrated gauge reported ~3.97 V -> 4076/3970 ~= 1.027.
constexpr float BATTERY_ADC_SCALE = 1.027f;

constexpr uint32_t BATTERY_SAMPLE_INTERVAL_MS = 5000;

// The battery must read below the critical threshold for this many
// consecutive samples before shutting down, so brief SD-read voltage
// sags cannot trip it.
constexpr uint8_t BATTERY_CRITICAL_SAMPLES = 3;

constexpr uint8_t BATTERY_LOW_PERCENT      = 15;
constexpr uint8_t BATTERY_CRITICAL_PERCENT = 5;

// -----------------------------------------------------------------------------
// Button timing
// -----------------------------------------------------------------------------

constexpr uint32_t BUTTON_DEBOUNCE_MS     = 30;
constexpr uint32_t BUTTON_LONG_PRESS_MS   = 800;
constexpr uint32_t BUTTON_REPEAT_DELAY_MS = 400;
constexpr uint32_t BUTTON_REPEAT_RATE_MS  = 120;

// -----------------------------------------------------------------------------
// Display timing
// -----------------------------------------------------------------------------

constexpr uint32_t DISPLAY_REFRESH_MS = 33;
constexpr uint32_t SCROLL_INTERVAL_MS = 120;

// -----------------------------------------------------------------------------
// Preferences
// -----------------------------------------------------------------------------

constexpr const char PREF_NAMESPACE[]   = "player";
constexpr const char PREF_VOLUME[]      = "volume";
constexpr const char PREF_VOL_PERCENT[] = "volpct";
constexpr const char PREF_PLAYLIST[]    = "playlist";
constexpr const char PREF_TRACK[]       = "track";
constexpr const char PREF_REPEAT_MODE[] = "repeat";
constexpr const char PREF_TRACK_POSITION[] = "possec";

// -----------------------------------------------------------------------------
// Enums
// -----------------------------------------------------------------------------

enum class RepeatMode : uint8_t
{
    None = 0,
    One,
    Playlist,
    All,
    ShufflePlaylist,
    ShuffleAll
};

enum class ButtonId : uint8_t
{
    Play = 0,
    Next,
    Previous,
    VolumeUp,
    VolumeDown,
    Count
};

enum class ButtonEvent : uint8_t
{
    None = 0,
    Press,
    Release,
    Click,
    LongPress,
    Repeat
};

enum class PlayerState : uint8_t
{
    Stopped = 0,
    Playing,
    Paused
};

#endif // GLOBALS_H