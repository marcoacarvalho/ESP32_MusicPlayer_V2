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

#ifndef DISPLAYMANAGER_H
#define DISPLAYMANAGER_H

#include <Arduino.h>
#include <SPI.h>

#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>

#include "Globals.h"
#include "CoverArt.h"
#include "TextScroller.h"

class DisplayManager
{
public:
    // One scrollable list pane of the playlist browser. Indexes are
    // absolute within the full item list; the display slices the window.
    struct BrowserPane
    {
        const char* const* items;
        uint16_t total;
        uint16_t top;
        uint16_t cursor;
        int16_t playing;
    };

    DisplayManager();

    bool begin();
    void update();
    bool _errorScreen = false;
    void beginPlayerScreen();

    //--------------------------------------------------------------------------
    // Boot / Error screens
    //--------------------------------------------------------------------------

    void showSplash();
    void showBootMessage(const char* message);
    void showError(const char* title,
                   const char* message);

    //--------------------------------------------------------------------------
    // Player UI
    //--------------------------------------------------------------------------

    void setTitle(const char* title);
    void setArtist(const char* artist);
    void setAlbum(const char* album);
    void setPlaylist(const char* playlist);

    // Codec badge ("FLAC", "MP3", ...) plus quality summary; either may
    // be empty/NULL to hide that part.
    void setCodec(const char* codec, const char* quality);

    // Shows the given cover inside the album frame; nullptr restores the
    // "NO COVER" placeholder. The pointed canvas must stay valid.
    void setCover(const GFXcanvas16* cover);

    void setVolume(uint8_t volume);

    void setProgress(uint32_t currentSeconds,
                     uint32_t totalSeconds);

    void setState(PlayerState state);
    void setRepeatMode(RepeatMode mode);

    // Battery gauge for the status row; percent < 0 hides the widget.
    void setBattery(int16_t percent,
                    bool charging);

    void invalidate();

    // Modal playlist browser (two panes). Painted immediately; the
    // caller repaints on every navigation event.
    void showBrowser(const BrowserPane& left,
                     const BrowserPane& right);

    // While active, the regular update/redraw pipeline (progress ticks,
    // overlays) is suspended so it cannot paint over the browser.
    void setBrowserActive(bool active);

    void showTemporaryMessage(const char* line1,
                              const char* line2,
                              uint32_t timeoutMs = 500);
    void showTemporaryMessage(const char* line1,
                              const char* line2,
                              const char* line3,
                              uint32_t timeoutMs = 500);
    void clearTemporaryMessage();

private:
    void paintBrowserPane(const BrowserPane& pane,
                          int16_t x,
                          int16_t w);

    void drawBrowserRow(const BrowserPane& pane,
                        uint16_t index,
                        int16_t x,
                        int16_t w,
                        bool forceUnselected = false);

private:

    void redraw();

    void drawAlbumFrame();
    void drawMetadata();
    void drawProgress();
    void drawStatus();
    void drawBattery();
    void drawTextLine(int16_t y,
                      const char* text,
                      uint8_t size,
                      uint16_t color,
                      TextScroller& scroller);

    uint16_t textWidth(const char* text,
                       uint8_t size);

    void drawCenteredText(
        int16_t x,
        int16_t y,
        int16_t w,
        const char* text,
        uint8_t size,
        uint16_t color);

    // Centers a single line in the given vector font at the given
    // baseline and restores the classic font afterwards.
    void drawCenteredVectorText(
        int16_t baselineY,
        const char* text,
        const GFXfont* font,
        uint16_t color);

    void formatTime(
        uint32_t seconds,
        char* buffer,
        size_t size);


    Adafruit_ST7789 _display;
    GFXcanvas16 _textCanvas;
    GFXcanvas16 _timeCanvas;
    const GFXcanvas16* _cover = nullptr;
    bool _coverDirty = false;

    char _title[MAX_TITLE_LENGTH];
    char _artist[MAX_ARTIST_LENGTH];
    char _album[MAX_TITLE_LENGTH];
    char _playlist[MAX_FILENAME_LENGTH];
    char _codec[8];
    char _quality[24];

    TextScroller _titleScroller;
    TextScroller _artistScroller;
    TextScroller _albumScroller;
    TextScroller _playlistScroller;

    uint8_t _volume;

    uint32_t _currentTime;
    uint32_t _totalTime;

    PlayerState _state;
    RepeatMode _repeatMode;

    int16_t _batteryPercent = -1;
    bool _batteryCharging = false;
    bool _batteryDirty = false;

    bool _dirty;
    bool _progressDirty = false;
    bool _browserActive = false;
    bool _tempCardDrawn = false;
    char _tempCardKey[48] = {0};
    bool _browserValid = false;
    BrowserPane _drawnLeft = {};
    BrowserPane _drawnRight = {};
    
    char _tempLine1[32];
    char _tempLine2[64];
    char _tempLine3[MAX_FILENAME_LENGTH];

    uint32_t _tempMessageUntil = 0;

};

#endif
