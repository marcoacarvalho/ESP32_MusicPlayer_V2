#include "DisplayManager.h"

#include <string.h>

#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>

#include "Utils.h"

namespace
{
    constexpr uint16_t SCREEN_W = 320;
    constexpr uint16_t SCREEN_H = 170;

    constexpr uint16_t BG     = ST77XX_BLACK;
    constexpr uint16_t FG     = ST77XX_WHITE;
    constexpr uint16_t ACCENT = ST77XX_CYAN;
    constexpr uint16_t BAR    = ST77XX_GREEN;
    constexpr uint16_t FRAME  = 0x4208;

    constexpr int ART_X = 10;
    constexpr int ART_Y = 10;
    constexpr int ART_W = 120;
    constexpr int ART_H = 120;

    constexpr int INFO_X = 145;

    constexpr int TITLE_Y  = 15;
    constexpr int ARTIST_Y = 45;
    constexpr int ALBUM_Y  = 75;
    constexpr int PLAYLIST_Y = 95;
    constexpr int FORMAT_Y   = 115;

    constexpr int BAR_X = 10;
    constexpr int BAR_Y = 138;
    constexpr int BAR_W = 300;
    constexpr int BAR_H = 8;

    constexpr int TIME_Y   = 151;
    constexpr int STATUS_Y = 160;

    constexpr int META_W = SCREEN_W - INFO_X;

    // Redraw state that must survive across frames but reset on screen
    // transitions (boot splash / player screen repaint).
    uint8_t s_bootProgress = 0;
    uint16_t s_barFill = 0;
}

DisplayManager::DisplayManager() :
    _display(
        PIN_TFT_CS,
        PIN_TFT_DC,
        PIN_TFT_RST),
    _textCanvas(META_W, 22),
    _timeCanvas(SCREEN_W, 9)
{
    _title[0] = 0;
    _artist[0] = 0;
    _album[0] = 0;
    _playlist[0] = 0;
    _codec[0] = 0;
    _quality[0] = 0;

    _volume = 0;

    _currentTime = 0;
    _totalTime = 0;

    _state = PlayerState::Stopped;
    _repeatMode = RepeatMode::None;

    _dirty = true;
    _restorePlayerScreen = false;
    _errorScreen = false;
}

bool DisplayManager::begin()
{
    pinMode(PIN_TFT_BL, OUTPUT);
    digitalWrite(PIN_TFT_BL, HIGH);

    SPI.begin(
        PIN_SD_SCK,
        PIN_SD_MISO,
        PIN_SD_MOSI);

    // TFT and SD share one SPI bus and the audio decoder streams from SD
    // continuously during playback. At the library default of 40 MHz the
    // interleaved transactions corrupt pixels (visible as flicker on
    // large redraws like cover art), so run the TFT at a bus-safe clock.
    _display.setSPISpeed(27000000);

    _display.init(TFT_WIDTH, TFT_HEIGHT);
    _display.setRotation(1);

    _display.fillScreen(BG);

    drawAlbumFrame();

    _titleScroller.begin(META_W);
    _artistScroller.begin(META_W);
    _albumScroller.begin(META_W);
    _playlistScroller.begin(META_W);

    s_barFill = 0;

    _display.drawRect(
        BAR_X,
        BAR_Y,
        BAR_W,
        BAR_H,
        FG);

    _dirty = true;

    return true;
}

void DisplayManager::showSplash()
{
    _errorScreen = false;
    s_bootProgress = 0;

    _display.fillScreen(BG);

    _display.setTextColor(FG);
    _display.setTextSize(3);

    _display.setCursor(24,28);
    _display.println("ESP32");

    _display.setCursor(24,66);
    _display.println("Music");

    _display.setCursor(24,104);
    _display.println("Player");

    _display.drawRoundRect(
        18,
        145,
        284,
        10,
        3,
        FG);

    _display.fillRect(
        20,
        147,
        0,
        6,
        BAR);

    delay(500);

}

void DisplayManager::showBootMessage(const char* msg)
{
    if(s_bootProgress < 100)
        s_bootProgress += 20;

    _display.fillRect(
        20,
        118,
        280,
        20,
        BG);

    _display.setTextSize(2);
    _display.setTextColor(ACCENT);

    _display.setCursor(20,118);
    _display.print(msg);

    _display.fillRect(
        20,
        147,
        s_bootProgress * 280 / 100,
        6,
        BAR);
}

void DisplayManager::showError(
    const char* title,
    const char* message)
{
    _errorScreen = true;

    _display.fillScreen(ST77XX_RED);

    _display.setTextColor(ST77XX_WHITE);

    _display.setTextSize(3);
    _display.setCursor(15,20);
    _display.println(title);

    _display.drawLine(
        10,
        58,
        310,
        58,
        ST77XX_WHITE);

    _display.setTextSize(2);
    _display.setCursor(15,78);
    _display.println(message);
}

void DisplayManager::invalidate()
{
    if(!_errorScreen)
        _dirty = true;
}

void DisplayManager::setBrowserActive(bool active)
{
    if (_browserActive == active)
        return;

    _browserActive = active;
    _browserValid = false;
}

void DisplayManager::update()
{
    if(_errorScreen || _browserActive)
        return;

    // Cheap per-second progress refresh, skipped when a full repaint or
    // overlay is pending anyway.
    if (_progressDirty && !_dirty && !_tempMessageUntil)
    {
        drawProgress();

        _progressDirty = false;

        return;
    }

    bool titleScrolled = false;
    bool artistScrolled = false;
    bool albumScrolled = false;
    bool playlistScrolled = false;

    if (_tempMessageUntil == 0)
    {
        if (_titleScroller.isScrolling())
        {
            const int16_t previousOffset = _titleScroller.offset();
            _titleScroller.update();
            titleScrolled = (_titleScroller.offset() != previousOffset);
        }

        if (_artistScroller.isScrolling())
        {
            const int16_t previousOffset = _artistScroller.offset();
            _artistScroller.update();
            artistScrolled = (_artistScroller.offset() != previousOffset);
        }

        if (_albumScroller.isScrolling())
        {
            const int16_t previousOffset = _albumScroller.offset();
            _albumScroller.update();
            albumScrolled = (_albumScroller.offset() != previousOffset);
        }

        if (_playlistScroller.isScrolling())
        {
            const int16_t previousOffset = _playlistScroller.offset();
            _playlistScroller.update();
            playlistScrolled = (_playlistScroller.offset() != previousOffset);
        }
    }

    if(!_dirty)
    {
        if (titleScrolled)
        {
            drawTextLine(
                TITLE_Y,
                _title,
                2,
                ACCENT,
                _titleScroller);
        }

        if (artistScrolled)
        {
            drawTextLine(
                ARTIST_Y,
                _artist,
                2,
                FG,
                _artistScroller);
        }

        if (albumScrolled)
        {
            drawTextLine(
                ALBUM_Y,
                _album,
                1,
                FG,
                _albumScroller);
        }

        if (playlistScrolled)
        {
            drawTextLine(
                PLAYLIST_Y,
                _playlist,
                1,
                ST77XX_YELLOW,
                _playlistScroller);
        }

        return;
    }

    redraw();

    _dirty = false;
}

void DisplayManager::redraw()
{
    if (_tempMessageUntil)
    {
        if (millis() < _tempMessageUntil)
        {
            _display.fillScreen(ST77XX_BLACK);
            _restorePlayerScreen = true;

            drawCenteredText(
                0,
                72,
                _display.width(),
                _tempLine1,
                2,
                ST77XX_WHITE);

            drawCenteredText(
                0,
                102,
                _display.width(),
                _tempLine2,
                1,
                ST77XX_YELLOW);

            if (_tempLine3[0])
            {
                drawCenteredText(
                    0,
                    130,
                    _display.width(),
                    _tempLine3,
                    1,
                    ST77XX_WHITE);
            }

            return;
        }

        _tempMessageUntil = 0;

        if (_restorePlayerScreen)
        {
            // Restore the player screen incrementally: a full
            // beginPlayerScreen() here wipes the panel black and reads as
            // flicker when overlays fire repeatedly during auto-advance.
            _restorePlayerScreen = false;

            s_barFill = 0;
            _coverDirty = true;

            redraw();
            _dirty = false;

            return;
        }
    }

    // The album frame is only repainted when the cover changed; the rest
    // of the screen is refreshed around it.
    if (_coverDirty)
    {
        _coverDirty = false;

        drawAlbumFrame();
    }

    drawMetadata();
    drawProgress();
    drawStatus();

    _progressDirty = false;
}

void DisplayManager::drawAlbumFrame()
{
    _display.drawRect(
        ART_X,
        ART_Y,
        ART_W,
        ART_H,
        FRAME);

    if (_cover)
    {
        _display.drawRGBBitmap(
            ART_X + 1,
            ART_Y + 1,
            _cover->getBuffer(),
            CoverArt::WIDTH,
            CoverArt::HEIGHT);

        return;
    }

    _display.fillRect(
        ART_X + 1,
        ART_Y + 1,
        CoverArt::WIDTH,
        CoverArt::HEIGHT,
        BG);

    drawCenteredText(
        ART_X,
        ART_Y + 55,
        ART_W,
        "NO COVER",
        1,
        FRAME);
}
namespace
{
    constexpr int BR_HEADER_H = 14;
    constexpr int BR_ROW_H = 12;
    constexpr int BR_LEFT_W = 120;
    constexpr int BR_RIGHT_X = BR_LEFT_W + 2;
    constexpr int BR_VISIBLE = (SCREEN_H - BR_HEADER_H - 2) / BR_ROW_H;
}

void DisplayManager::paintBrowserPane(const BrowserPane& pane,
                                      int16_t x,
                                      int16_t w)
{
    const uint16_t visible =
        (pane.total < BROWSER_VISIBLE_ROWS) ? pane.total : BROWSER_VISIBLE_ROWS;

    for (uint16_t row = 0; row < visible; ++row)
    {
        drawBrowserRow(pane, pane.top + row, x, w);
    }
}

void DisplayManager::drawBrowserRow(const BrowserPane& pane,
                                    uint16_t index,
                                    int16_t x,
                                    int16_t w,
                                    bool forceUnselected)
{
    const uint16_t row = index - pane.top;
    const bool selected = !forceUnselected && (index == pane.cursor);
    const int16_t y = BR_HEADER_H + 2 + row * BR_ROW_H;

    if (selected)
    {
        _display.fillRect(x, y - 1, w, BR_ROW_H, FG);
    }
    else
    {
        // Rows are repainted in place when the cursor moves away; the
        // previous selection strip must be erased explicitly.
        _display.fillRect(x, y - 1, w, BR_ROW_H, BG);
    }

    // Accent bar marking the currently playing item.
    if (pane.playing >= 0 && index == static_cast<uint16_t>(pane.playing))
    {
        _display.fillRect(x, y - 1, 2, BR_ROW_H, BAR);
    }

    _display.setTextColor(selected ? BG : FG);
    _display.setTextSize(1);

    _display.setCursor(x + 2, y);
    _display.print(pane.items[index]);
}

void DisplayManager::showBrowser(const BrowserPane& left,
                                 const BrowserPane& right)
{

    if (!_browserValid)
    {
        _display.fillScreen(BG);

        _display.fillRect(0, 0, SCREEN_W, BR_HEADER_H, FRAME);

        _display.setTextColor(BG);
        _display.setTextSize(1);

        _display.setCursor(4, 4);

        _display.print("BROWSE");

        _display.drawFastVLine(
            BR_LEFT_W + 1,
            BR_HEADER_H,
            SCREEN_H - BR_HEADER_H,
            FRAME);

        paintBrowserPane(left, 2, BR_LEFT_W - 6);
        paintBrowserPane(
            right,
            BR_RIGHT_X,
            SCREEN_W - BR_RIGHT_X - 4);

        _drawnLeft = left;
        _drawnRight = right;
        _browserValid = true;

        return;
    }

    const bool leftFull =
        left.items != _drawnLeft.items ||
        left.total != _drawnLeft.total ||
        left.top != _drawnLeft.top ||
        left.playing != _drawnLeft.playing;

    const bool rightFull =
        right.items != _drawnRight.items ||
        right.total != _drawnRight.total ||
        right.top != _drawnRight.top ||
        right.playing != _drawnRight.playing;

    // A pane whose data scrolled or changed needs a full repaint of its
    // row area only; a plain cursor move just swaps two highlight strips.
    if (leftFull)
    {
        _display.fillRect(2, BR_HEADER_H + 1, BR_LEFT_W - 4, SCREEN_H - BR_HEADER_H - 2, BG);
        paintBrowserPane(left, 2, BR_LEFT_W - 6);
        _drawnLeft = left;
    }
    else if (left.cursor != _drawnLeft.cursor)
    {
        drawBrowserRow(_drawnLeft, _drawnLeft.cursor, 2, BR_LEFT_W - 6, true);
        _drawnLeft.cursor = left.cursor;
        drawBrowserRow(_drawnLeft, left.cursor, 2, BR_LEFT_W - 6);
    }

    if (rightFull)
    {
        _display.fillRect(BR_RIGHT_X, BR_HEADER_H + 1, SCREEN_W - BR_RIGHT_X - 2, SCREEN_H - BR_HEADER_H - 2, BG);
        paintBrowserPane(right, BR_RIGHT_X, SCREEN_W - BR_RIGHT_X - 4);
        _drawnRight = right;
    }
    else if (right.cursor != _drawnRight.cursor)
    {
        drawBrowserRow(_drawnRight, _drawnRight.cursor, BR_RIGHT_X, SCREEN_W - BR_RIGHT_X - 4, true);
        _drawnRight.cursor = right.cursor;
        drawBrowserRow(_drawnRight, right.cursor, BR_RIGHT_X, SCREEN_W - BR_RIGHT_X - 4);
    }
}

void DisplayManager::drawMetadata()
{
    drawTextLine(
        TITLE_Y,
        _title,
        2,
        ACCENT,
        _titleScroller);

    drawTextLine(
        ARTIST_Y,
        _artist,
        2,
        FG,
        _artistScroller);

    // Album
    drawTextLine(
        ALBUM_Y,
        _album,
        1,
        FG,
        _albumScroller);

    // Playlist
    drawTextLine(
        PLAYLIST_Y,
        _playlist,
        1,
        ST77XX_YELLOW,
        _playlistScroller);

    // Codec badge and quality summary
    _display.fillRect(
        INFO_X,
        FORMAT_Y - 4,
        META_W,
        20,
        BG);

    if (_codec[0] == 0)
        return;

    // Badge color per codec; unknown codecs stay neutral.
    uint16_t badgeColor = FG;

    if (strcmp(_codec, "FLAC") == 0)
        badgeColor = ACCENT;
    else if (strcmp(_codec, "MP3") == 0)
        badgeColor = ST77XX_ORANGE;

    constexpr int BADGE_PAD = 6;
    constexpr int BADGE_H = 18;
    constexpr int BADGE_Y = FORMAT_Y - 4;
    constexpr int BADGE_BASELINE = BADGE_H - 4;

    _display.setFont(&FreeSansBold9pt7b);
    // Custom fonts render scaled by the current text size; force 1x.
    _display.setTextSize(1);
    _display.setTextColor(badgeColor);

    int16_t gx = 0;
    int16_t gy = 0;
    uint16_t gw = 0;
    uint16_t gh = 0;

    _display.getTextBounds(_codec, 0, 0, &gx, &gy, &gw, &gh);

    const int badgeW = gw + BADGE_PAD * 2;

    _display.drawRoundRect(
        INFO_X,
        BADGE_Y,
        badgeW,
        BADGE_H,
        4,
        badgeColor);

    _display.setCursor(
        INFO_X + BADGE_PAD,
        BADGE_Y + BADGE_BASELINE);

    _display.print(_codec);

    if (_quality[0])
    {
        _display.setFont(&FreeSans9pt7b);
        _display.setTextSize(1);
        _display.setTextColor(FG);

        _display.setCursor(
            INFO_X + badgeW + 6,
            BADGE_Y + BADGE_BASELINE);

        _display.print(_quality);
    }

    // Restore the classic font for all other text.
    _display.setFont(nullptr);
}

void DisplayManager::drawProgress()
{
    constexpr uint16_t MAX_FILL = BAR_W - 2;
    uint16_t fill = 0;

    if (_totalTime > 0)
    {
        fill =
            ((_currentTime * MAX_FILL) /
             _totalTime);
    }

    if (fill > MAX_FILL)
        fill = MAX_FILL;

    if (fill > s_barFill)
    {
        _display.fillRect(
            BAR_X + 1 + s_barFill,
            BAR_Y + 1,
            fill - s_barFill,
            BAR_H - 2,
            BAR);
    }
    else if (fill < s_barFill)
    {
        _display.fillRect(
            BAR_X + 1 + fill,
            BAR_Y + 1,
            s_barFill - fill,
            BAR_H - 2,
            BG);
    }

    s_barFill = fill;

    // Render the time row offscreen and blit it in one transfer so the
    // erase/draw cycle is invisible.
    _timeCanvas.fillScreen(BG);
    _timeCanvas.setTextSize(1);
    _timeCanvas.setTextColor(FG);

    char left[8];
    char right[8];

    formatTime(
        _currentTime,
        left,
        sizeof(left));

    formatTime(
        _totalTime,
        right,
        sizeof(right));

    _timeCanvas.setCursor(10, 0);

    _timeCanvas.print(left);

    int16_t x1;
    int16_t y1;
    uint16_t w;
    uint16_t h;

    _timeCanvas.getTextBounds(
        right,
        0,
        0,
        &x1,
        &y1,
        &w,
        &h);

    _timeCanvas.setCursor(
        SCREEN_W - w - 10,
        0);

    _timeCanvas.print(right);

    _display.drawRGBBitmap(
        0,
        TIME_Y,
        _timeCanvas.getBuffer(),
        SCREEN_W,
        9);
}

void DisplayManager::drawStatus()
{
    _display.fillRect(
        0,
        STATUS_Y,
        SCREEN_W,
        10,
        BG);

    _display.setTextColor(FG);
    _display.setTextSize(1);

    _display.setCursor(
        10,
        STATUS_Y);

    switch (_state)
    {
        case PlayerState::Playing:
            _display.print("PLAY");
            break;

        case PlayerState::Paused:
            _display.print("PAUSE");
            break;

        default:
            _display.print("STOP");
            break;
    }

    _display.setCursor(
        90,
        STATUS_Y);

    _display.print("VOL ");
    _display.print(_volume);

    _display.setCursor(
        170,
        STATUS_Y);

    switch (_repeatMode)
    {
        case RepeatMode::None:
            _display.print("REP OFF");
            break;

        case RepeatMode::One:
            _display.print("REP ONE");
            break;

        case RepeatMode::Playlist:
            _display.print("REP LIST");
            break;

        case RepeatMode::All:
            _display.print("REP ALL");
            break;
    }
}

void DisplayManager::drawTextLine(int16_t y,
                                  const char* text,
                                  uint8_t size,
                                  uint16_t color,
                                  TextScroller& scroller)
{
    _textCanvas.fillScreen(BG);
    _textCanvas.setTextWrap(false);
    _textCanvas.setTextColor(color);
    _textCanvas.setTextSize(size);
    _textCanvas.setCursor(-scroller.offset(), 0);
    _textCanvas.print(text);

    if (scroller.isScrolling())
    {
        const int16_t repeatX =
            static_cast<int16_t>(textWidth(text, size) + TextScroller::GAP_PIXELS) -
            scroller.offset();

        _textCanvas.setCursor(repeatX, 0);
        _textCanvas.print(text);
    }

    // Strip height covers the glyph cell plus a little padding. Keeping
    // it tight matters for size-1 lines: an oversized playlist strip
    // would paint over the codec badge area below it on partial updates.
    const int16_t stripH = static_cast<int16_t>(8 * size + 6);

    _display.drawRGBBitmap(
        INFO_X,
        y,
        _textCanvas.getBuffer(),
        META_W,
        stripH);
}

uint16_t DisplayManager::textWidth(const char* text,
                                   uint8_t size)
{
    if (!text)
        text = "";

    int16_t x1;
    int16_t y1;
    uint16_t w;
    uint16_t h;

    // Measure without wrapping: the panel is 320 px wide, so at text
    // size 2 anything past ~26 characters would fold onto a second line
    // mid-measurement and report a shrunken width, while the marquee
    // canvas renders such text unwrapped/clipped. That divergence made
    // the scroll repeat overlap the tail of long titles/artists.
    // Wrapping stays off afterwards; this UI has no multi-line prints.
    _display.setTextWrap(false);
    _display.setTextSize(size);

    _display.getTextBounds(
        text,
        0,
        0,
        &x1,
        &y1,
        &w,
        &h);

    _display.setTextSize(1);

    return w;
}

namespace
{
    // Sanitizes incoming text into a scratch buffer before it reaches a
    // display line: Unicode outside the bitmap font's reach would render
    // as raw garbage bytes otherwise. Returns the cleaned text.
    const char* displaySafe(const char* text, char* buf, size_t size)
    {
        Utils::asciiSafe(buf, text ? text : "", size);
        return buf;
    }
}

void DisplayManager::setTitle(const char* title)
{
    if (!title)
        title = "";

    char clean[MAX_TITLE_LENGTH];
    title = displaySafe(title, clean, sizeof(clean));

    if (strcmp(_title, title) == 0)
        return;

    strncpy(
        _title,
        title,
        sizeof(_title) - 1);

    _title[sizeof(_title) - 1] = '\0';
    _titleScroller.setText(_title, textWidth(_title, 2));

    invalidate();
}

void DisplayManager::setArtist(const char* artist)
{
    if (!artist)
        artist = "";

    char clean[MAX_ARTIST_LENGTH];
    artist = displaySafe(artist, clean, sizeof(clean));

    if (strcmp(_artist, artist) == 0)
        return;

    strncpy(
        _artist,
        artist,
        sizeof(_artist) - 1);

    _artist[sizeof(_artist) - 1] = '\0';
    _artistScroller.setText(_artist, textWidth(_artist, 2));

    invalidate();
}

void DisplayManager::setAlbum(const char* album)
{
    if (!album)
        album = "";

    char clean[MAX_TITLE_LENGTH];
    album = displaySafe(album, clean, sizeof(clean));

    if (strcmp(_album, album) == 0)
        return;

    strncpy(
        _album,
        clean,
        sizeof(_album) - 1);
    _album[sizeof(_album) - 1] = '\0';

    _albumScroller.setText(_album, textWidth(_album, 1));

    invalidate();
}

void DisplayManager::setCodec(const char* codec,
                              const char* quality)
{
    if (!codec)
        codec = "";

    if (!quality)
        quality = "";

    if (strcmp(_codec, codec) == 0 &&
        strcmp(_quality, quality) == 0)
    {
        return;
    }

    strncpy(
        _codec,
        codec,
        sizeof(_codec) - 1);
    _codec[sizeof(_codec) - 1] = '\0';

    strncpy(
        _quality,
        quality,
        sizeof(_quality) - 1);
    _quality[sizeof(_quality) - 1] = '\0';

    invalidate();
}

void DisplayManager::setPlaylist(const char* playlist)
{
    if (!playlist)
        playlist = "";

    char clean[MAX_FILENAME_LENGTH];
    playlist = displaySafe(playlist, clean, sizeof(clean));

    if (strcmp(_playlist, playlist) == 0)
        return;

    strncpy(
        _playlist,
        playlist,
        sizeof(_playlist) - 1);

    _playlist[sizeof(_playlist) - 1] = '\0';

    _playlistScroller.setText(_playlist, textWidth(_playlist, 1));

    invalidate();
}

void DisplayManager::setVolume(uint8_t volume)
{
    if (_volume == volume)
        return;

    _volume = volume;

    invalidate();
}

void DisplayManager::setProgress(
    uint32_t currentSeconds,
    uint32_t totalSeconds)
{
    if (_currentTime == currentSeconds &&
        _totalTime == totalSeconds)
    {
        return;
    }

    _currentTime = currentSeconds;
    _totalTime = totalSeconds;

    // Progress ticks once a second; a full-screen invalidate here would
    // repaint every widget and read as flicker.
    _progressDirty = true;
}

void DisplayManager::setState(PlayerState state)
{
    if (_state == state)
        return;

    _state = state;

    invalidate();
}

void DisplayManager::setCover(const GFXcanvas16* cover)
{
    // The canvas pointer is stable across tracks (MusicPlayer reuses one
    // buffer), so its identity says nothing about the content; always
    // treat an update as a new picture.
    _cover = cover;
    _coverDirty = true;

    invalidate();
}

void DisplayManager::setRepeatMode(RepeatMode mode)
{
    if (_repeatMode == mode)
        return;

    _repeatMode = mode;

    invalidate();
}

void DisplayManager::drawCenteredText(
    int16_t x,
    int16_t y,
    int16_t w,
    const char* text,
    uint8_t size,
    uint16_t color)
{
    _display.setTextSize(size);
    _display.setTextColor(color);

    int16_t x1;
    int16_t y1;
    uint16_t tw;
    uint16_t th;

    _display.getTextBounds(
        text,
        0,
        0,
        &x1,
        &y1,
        &tw,
        &th);

    _display.setCursor(
        x + ((w - tw) / 2),
        y);

    _display.print(text);
}

void DisplayManager::formatTime(
    uint32_t seconds,
    char* buffer,
    size_t size)
{
    snprintf(
        buffer,
        size,
        "%02lu:%02lu",
        (unsigned long)(seconds / 60),
        (unsigned long)(seconds % 60));
}

void DisplayManager::beginPlayerScreen()
{
    s_barFill = 0;
    _coverDirty = false;

    _display.fillScreen(BG);

    drawAlbumFrame();

    _display.drawRect(
        BAR_X,
        BAR_Y,
        BAR_W,
        BAR_H,
        FG);

    _dirty = true;
}

void DisplayManager::showTemporaryMessage(const char* line1,
                                          const char* line2,
                                          uint32_t timeoutMs)
{
    if (_browserActive)
        return;

    Utils::safeCopy(_tempLine1, line1, sizeof(_tempLine1));
    Utils::safeCopy(_tempLine2, line2, sizeof(_tempLine2));
    _tempLine3[0] = '\0';

    _tempMessageUntil = millis() + timeoutMs;

    _dirty = true;
}

void DisplayManager::showTemporaryMessage(const char* line1,
                                          const char* line2,
                                          const char* line3,
                                          uint32_t timeoutMs)
{
    if (_browserActive)
        return;

    Utils::safeCopy(_tempLine1, line1, sizeof(_tempLine1));
    Utils::safeCopy(_tempLine2, line2, sizeof(_tempLine2));
    Utils::safeCopy(_tempLine3, line3 ? line3 : "", sizeof(_tempLine3));

    _tempMessageUntil = millis() + timeoutMs;

    _dirty = true;
}

void DisplayManager::clearTemporaryMessage()
{
    _tempMessageUntil = 0;
    _tempLine1[0] = '\0';
    _tempLine2[0] = '\0';
    _tempLine3[0] = '\0';

    if (_restorePlayerScreen)
    {
        _restorePlayerScreen = false;
        beginPlayerScreen();
    }
    else
    {
        invalidate();
    }
}
