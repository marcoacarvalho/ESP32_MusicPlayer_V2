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
constexpr uint8_t PIN_BTN_PLAY     = 18;
constexpr uint8_t PIN_BTN_NEXT     = 17;
constexpr uint8_t PIN_BTN_PREV     = 16;
constexpr uint8_t PIN_BTN_VOL_UP   = 15;
constexpr uint8_t PIN_BTN_VOL_DOWN = 14;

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
// Limits
// -----------------------------------------------------------------------------

constexpr size_t MAX_PLAYLISTS = 128;
constexpr size_t MAX_TRACKS    = 2048;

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

constexpr uint8_t DEFAULT_VOLUME = 12;
constexpr uint8_t MIN_VOLUME     = 0;
constexpr uint8_t MAX_VOLUME     = 21;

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
constexpr const char PREF_PLAYLIST[]    = "playlist";
constexpr const char PREF_TRACK[]       = "track";
constexpr const char PREF_REPEAT_MODE[] = "repeat";

// -----------------------------------------------------------------------------
// Enums
// -----------------------------------------------------------------------------

enum class RepeatMode : uint8_t
{
    None = 0,
    One,
    Playlist,
    All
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