#include "MusicPlayer.h"

#include <esp_heap_caps.h>
#include "Utils.h"

namespace
{
    // A track that dies sooner than this is treated as broken and is
    // not auto-repeated (RepeatMode::One), preventing endless retries.
    constexpr uint32_t MIN_REPEAT_ONE_PLAYTIME_MS = 1000;

    // Settings changed by button input are written to NVS only after
    // this quiet period, so holding a volume key does not hammer flash.
    constexpr uint32_t SETTINGS_FLUSH_DELAY_MS = 2000;
}

MusicPlayer::MusicPlayer()
    : _currentTrack(0)
{
}

bool MusicPlayer::begin()
{

    //--------------------------------------------------------------------------
    // Display FIRST
    //--------------------------------------------------------------------------

    if (!_display.begin())
    {
        Serial.println("Display init failed");
        return false;
    }

    _display.showSplash();

    //--------------------------------------------------------------------------

    _display.showBootMessage("SD Card...");

    if (!_playlists.begin())
    {
        _display.showError(
            "SD ERROR",
            "Card not found");

        Serial.println("Playlist init failed");
        return false;
    }

    //--------------------------------------------------------------------------

    _display.showBootMessage("Audio...");

    if (!_audio.begin())
    {
        _display.showError(
            "AUDIO ERROR",
            "PCM5102");

        Serial.println("Audio init failed");
        return false;
    }

    //--------------------------------------------------------------------------

    _display.showBootMessage("Settings...");

    if (!_settings.begin())
    {
        _display.showError(
            "SETTINGS",
            "Preferences");

        Serial.println("Settings init failed");
        return false;
    }

    //--------------------------------------------------------------------------

    _display.showBootMessage("Buttons...");

    _buttons.begin();

    //--------------------------------------------------------------------------

    _display.showBootMessage("Loading...");

    _settings.load();

    _audio.setVolume(_settings.volume());

    //--------------------------------------------------------------------------

    _display.showBootMessage("Scanning...");

    _playlists.scanPlaylists();

    _display.invalidate();
    _display.showBootMessage("");   // optional
    _display.beginPlayerScreen();

    //--------------------------------------------------------------------------

    if (_playlists.playlistCount() > 0)
    {
        _autoAdvancing = true;

        uint16_t playlist = _settings.playlistIndex();

        if (playlist >= _playlists.playlistCount())
            playlist = 0;

        if (_playlists.loadPlaylist(playlist))
        {
            _currentTrack = _settings.trackIndex();

            if (_currentTrack >= _playlists.trackCount())
                _currentTrack = 0;

            if (!playTrack(_currentTrack))
            {
                playNext();
            }
        }
        else
        {
            _currentTrack = 0;
            playNext();
        }

        _autoAdvancing = false;
    }

    _display.setVolume(_audio.volume());
    _display.setRepeatMode(_settings.repeatMode());

    _display.invalidate();


    return true;
}

void MusicPlayer::update()
{
    _buttons.update();
    handleButtons();

    _audio.update();

    // Handle end-of-file transition
    if (_audio.eof())
    {
        _audio.clearEof();
        _nextTrackPending = true;
    }

    syncDisplay();
    _display.update();
    
    if (_nextTrackPending)
    {
        _nextTrackPending = false;

        _autoAdvancing = true;
        playNext(true);
        _autoAdvancing = false;
    }

    // Flush deferred settings once the value has been stable for a while.
    if (_settingsDirty &&
        millis() - _settingsDirtyAt >= SETTINGS_FLUSH_DELAY_MS)
    {
        _settingsDirty = false;
        _settings.save();
    }
}

bool MusicPlayer::playTrack(uint16_t index)
{
    Serial.print("playTrack(");
    Serial.print(index);
    Serial.println(")");

    if (index >= _playlists.trackCount())
    {
        return false;
    }

    char path[MAX_PATH_LENGTH];

    if (!_playlists.trackPath(index, path, sizeof(path)))
    {
        showTrackUnavailable(nullptr);
        return false;
    }

    Serial.println("calling _audio.play()");

    Serial.print("Trying: ");
    Serial.println(path);

    if (!_audio.play(path))
    {
        Serial.println("FAILED");

        showTrackUnavailable(path);

        return false;
    }

    Serial.println("OK");

    _currentTrack = index;
    _trackStartedAt = millis();

    _settings.setTrackIndex(_currentTrack);
    _settings.setPlaylistIndex(_playlists.currentPlaylistIndex());
    _settings.save();
    _settingsDirty = false;

    _display.setState(PlayerState::Playing);

    _display.setTitle(_audio.title());
    _display.setArtist(_audio.artist());
    _display.setAlbum(_audio.album());

    char format[32];
    _audio.formatInfo(format, sizeof(format));
    _display.setFormat(format);

    const auto* pl = _playlists.playlist(
        _playlists.currentPlaylistIndex());

    if (pl)
    {
        _display.setPlaylist(pl->name);
    }

    // Extract embedded cover art. Runs before the first audio feed, so it
    // only delays the start of playback (no mid-track glitch).
    _display.setCover(
        _cover.load(path) ? &_cover.canvas() : nullptr);

    _display.invalidate();

    return true;
}

void MusicPlayer::playNext(bool endOfTrack)
{
    const RepeatMode mode = _settings.repeatMode();

    // RepeatMode::One: a track that finished replays itself.
    // Manual skips still advance normally. Tracks that died almost
    // immediately are treated as broken and skipped instead.
    if (endOfTrack && mode == RepeatMode::One &&
        _playlists.trackCount() > 0 &&
        millis() - _trackStartedAt >= MIN_REPEAT_ONE_PLAYTIME_MS)
    {
        if (playTrack(_currentTrack))
            return;

        // The repeated track can no longer be played; fall through and
        // scan forward instead of getting stuck retrying it.
    }

    const uint16_t playlistCount = _playlists.playlistCount();

    if (playlistCount == 0)
        return;

    if (mode == RepeatMode::All)
    {
        // Playlist centric behavior: unplayable entries are skipped only
        // within the current playlist. Other playlists are entered solely
        // through the end-of-playlist boundary, never by hunting files.
        uint16_t hopTrack = _currentTrack + 1;
        uint16_t hopCount = _playlists.trackCount();

        // Empty/dead playlists are hopped over. When the scan circles all
        // the way back to the starting playlist it gets one more full
        // pass; only if that also yields nothing does the player stop.
        const uint16_t startPlaylist = _playlists.currentPlaylistIndex();
        bool circledOnce = false;

        for (;;)
        {
            if (hopTrack >= hopCount)
            {
                uint16_t next = _playlists.currentPlaylistIndex() + 1;

                if (next >= playlistCount)
                    next = 0;

                if (next == startPlaylist)
                {
                    if (circledOnce)
                    {
                        reportNoPlayableTracks();
                        return;
                    }

                    circledOnce = true;
                }

                _playlists.loadPlaylist(next);
                hopCount = _playlists.trackCount();
                hopTrack = 0;
                continue;
            }

            if (playTrack(hopTrack))
                return;

            ++hopTrack;
        }
    }

    const uint16_t count = _playlists.trackCount();

    if (count == 0)
        return;

    uint16_t nextTrack = _currentTrack + 1;
    uint16_t attempts = 0;

    while (attempts < count)
    {
        // End of playlist
        if (nextTrack >= count)
        {
            switch (mode)
            {
                case RepeatMode::None:
                case RepeatMode::One:
                default:
                    // RepeatMode::One never auto-advances past its track;
                    // reaching here means a manual skip past the last track
                    // (or the repeated track became unplayable).
                    // (RepeatMode::All is handled above and cannot occur.)
                    stopPlaybackUI();
                    return;

                case RepeatMode::Playlist:
                    nextTrack = 0;
                    break;
            }
        }

        if (playTrack(nextTrack))
            return;

        nextTrack++;
        attempts++;
    }

    reportNoPlayableTracks();
}

void MusicPlayer::playPrevious()
{
    const RepeatMode mode = _settings.repeatMode();

    const uint16_t playlistCount = _playlists.playlistCount();

    if (playlistCount == 0)
        return;

    if (mode == RepeatMode::All)
    {
        // Playlist centric behavior, mirrored: unplayable entries are
        // skipped backwards within the current playlist. Other playlists
        // are entered solely through the start-of-playlist boundary.
        int32_t hopTrack = static_cast<int32_t>(_currentTrack) - 1;
        uint16_t hopCount = _playlists.trackCount();

        // Mirrors playNext(): hop over dead playlists; one extra pass of
        // the starting playlist after a full circle, then stop.
        const uint16_t startPlaylist = _playlists.currentPlaylistIndex();
        bool circledOnce = false;

        for (;;)
        {
            if (hopTrack < 0)
            {
                uint16_t prev = _playlists.currentPlaylistIndex();

                if (prev == 0)
                    prev = playlistCount - 1;
                else
                    prev--;

                if (prev == startPlaylist)
                {
                    if (circledOnce)
                    {
                        reportNoPlayableTracks();
                        return;
                    }

                    circledOnce = true;
                }

                _playlists.loadPlaylist(prev);
                hopCount = _playlists.trackCount();
                hopTrack = static_cast<int32_t>(hopCount) - 1;
                continue;
            }

            if (playTrack(hopTrack))
                return;

            --hopTrack;
        }
    }

    const uint16_t count = _playlists.trackCount();

    if (count == 0)
        return;

    int32_t prevTrack = static_cast<int32_t>(_currentTrack) - 1;
    uint16_t attempts = 0;

    while (attempts < count)
    {
        // Start of playlist
        if (prevTrack < 0)
        {
            switch (mode)
            {
                case RepeatMode::None:
                case RepeatMode::One:
                default:
                    // Previous at the first track restarts it.
                    playTrack(_currentTrack);
                    return;

                case RepeatMode::Playlist:
                    prevTrack = count - 1;
                    break;
            }
        }

        if (playTrack(prevTrack))
            return;

        prevTrack--;
        attempts++;
    }

    reportNoPlayableTracks();
}

namespace
{
    const char* baseName(const char* path)
    {
        const char* slash = strrchr(path, '/');

        return slash ? slash + 1 : path;
    }

    uint16_t adjustTop(uint16_t cursor, uint16_t top, uint16_t total)
    {
        if (total <= BROWSER_VISIBLE_ROWS)
            return 0;

        if (cursor < top)
            return cursor;

        if (cursor >= top + BROWSER_VISIBLE_ROWS)
            return cursor - BROWSER_VISIBLE_ROWS + 1;

        return top;
    }
}

void MusicPlayer::enterBrowser()
{
    const uint16_t count = _playlists.playlistCount();

    if (count == 0)
        return;

    for (uint16_t i = 0; i < count; ++i)
    {
        const auto* pl = _playlists.playlist(i);

        _browseNames[i] = pl ? pl->name : "?";
    }

    _browsePlaylist = _playlists.currentPlaylistIndex();
    _browsePlTop = adjustTop(_browsePlaylist, _browsePlTop, count);

    loadBrowserTracks();

    _screen = UiScreen::Browser;

    _display.setBrowserActive(true);

    refreshBrowser();
}

void MusicPlayer::exitBrowser()
{
    free(_browserTrackList);
    _browserTrackList = nullptr;

    free(_browserTrackNames);
    _browserTrackNames = nullptr;

    _browserTrackCount = 0;

    _screen = UiScreen::Player;

    _display.setBrowserActive(false);

    _display.beginPlayerScreen();

    syncDisplay();
}

void MusicPlayer::loadBrowserTracks()
{
    free(_browserTrackList);
    _browserTrackList = nullptr;

    free(_browserTrackNames);
    _browserTrackNames = nullptr;

    _browserTrackCount =
        _playlists.readTrackList(_browsePlaylist, &_browserTrackList);

    if (_browserTrackCount > 0 && _browserTrackList)
    {
        _browserTrackNames = static_cast<const char**>(
            heap_caps_calloc(_browserTrackCount,
                             sizeof(const char*),
                             MALLOC_CAP_SPIRAM));

        if (_browserTrackNames)
        {
            for (uint16_t i = 0; i < _browserTrackCount; ++i)
                _browserTrackNames[i] =
                    baseName(_browserTrackList[i].path);
        }
        else
        {
            _browserTrackCount = 0;
        }
    }
    else
    {
        _browserTrackCount = 0;
    }

    _browseTrack = 0;
    _browseTrTop = 0;
}

void MusicPlayer::refreshBrowser()
{
    DisplayManager::BrowserPane left;

    left.items = _browseNames;
    left.total = _playlists.playlistCount();
    left.top = _browsePlTop;
    left.cursor = _browsePlaylist;
    left.playing = static_cast<int16_t>(_playlists.currentPlaylistIndex());

    DisplayManager::BrowserPane right;

    right.items = _browserTrackNames;
    right.total = _browserTrackCount;
    right.top = _browseTrTop;
    right.cursor = _browseTrack;
    right.playing =
        (_browsePlaylist == _playlists.currentPlaylistIndex())
            ? static_cast<int16_t>(_currentTrack) : -1;

    _display.showBrowser(left, right);
}

void MusicPlayer::browseMovePlaylist(int delta)
{
    const uint16_t count = _playlists.playlistCount();

    if (count == 0)
        return;

    int32_t next = static_cast<int32_t>(_browsePlaylist) + delta;

    if (next < 0)
        next = count - 1;
    else if (next >= static_cast<int32_t>(count))
        next = 0;

    if (static_cast<uint16_t>(next) == _browsePlaylist)
        return;

    _browsePlaylist = static_cast<uint16_t>(next);

    _browsePlTop = adjustTop(
        _browsePlaylist, _browsePlTop, count);

    loadBrowserTracks();

    refreshBrowser();
}

void MusicPlayer::browseMoveTrack(int delta)
{
    if (_browserTrackCount == 0)
        return;

    int32_t next = static_cast<int32_t>(_browseTrack) + delta;

    if (next < 0)
        next = _browserTrackCount - 1;
    else if (next >= static_cast<int32_t>(_browserTrackCount))
        next = 0;

    _browseTrack = static_cast<uint16_t>(next);

    _browseTrTop = adjustTop(_browseTrack, _browseTrTop, _browserTrackCount);

    refreshBrowser();
}

void MusicPlayer::browserCommit()
{
    if (!_playlists.loadPlaylist(_browsePlaylist))
    {
        _display.showTemporaryMessage(
            "Playlist",
            "is empty");

        return;
    }

    const uint16_t track =
        _browseTrack < _playlists.trackCount() ? _browseTrack : 0;

    playTrack(track);

    exitBrowser();
}

void MusicPlayer::showTrackUnavailable(const char* path)
{
    const auto* pl =
        _playlists.playlist(
            _playlists.currentPlaylistIndex());

    // The failing track has no art to show; drop back to the placeholder.
    _display.setCover(nullptr);

    if (_autoAdvancing)
        return;

    // Show only the file name, not the full SD path.
    const char* name = path ? strrchr(path, '/') : nullptr;
    name = name ? name + 1 : (path ? path : "");

    // Non-blocking: the overlay auto-expires via DisplayManager while
    // the scan continues immediately. The timeout is long enough that a
    // run of missing files does not strobe the screen during unattended
    // auto-advance.
    _display.showTemporaryMessage(
        "Track unavailable",
        name,
        pl ? pl->name : "",
        1200);

    // The skip scan runs inside MusicPlayer::update() and can chew
    // through many missing files before returning, starving the normal
    // display refresh. Paint the overlay now so it is actually visible.
    _display.update();
}

void MusicPlayer::stopPlaybackUI()
{
    _audio.stop();
    _display.setState(PlayerState::Stopped);
    _display.invalidate();
}

void MusicPlayer::reportNoPlayableTracks()
{
    _display.showError(
        "PLAYLIST",
        "No playable tracks");

    stopPlaybackUI();
}

void MusicPlayer::cycleRepeatMode()
{
    switch (_settings.repeatMode())
    {
        case RepeatMode::None:
            _settings.setRepeatMode(RepeatMode::One);
            break;

        case RepeatMode::One:
            _settings.setRepeatMode(RepeatMode::Playlist);
            break;

        case RepeatMode::Playlist:
            _settings.setRepeatMode(RepeatMode::All);
            break;

        case RepeatMode::All:
            _settings.setRepeatMode(RepeatMode::None);
            break;
    }

    _settings.save();
    _settingsDirty = false;

    const char* name;

    switch (_settings.repeatMode())
    {
        case RepeatMode::None:
            name = "OFF";
            break;

        case RepeatMode::One:
            name = "ONE";
            break;

        case RepeatMode::Playlist:
            name = "PLAYLIST";
            break;

        case RepeatMode::All:
            name = "ALL";
            break;
    }

    _display.setRepeatMode(_settings.repeatMode());
    _display.showTemporaryMessage("Repeat mode", name, 1200);
}

void MusicPlayer::markSettingsDirty()
{
    _settingsDirty = true;
    _settingsDirtyAt = millis();
}

void MusicPlayer::handleButtons()
{
    ButtonManager::Event event;

    while (_buttons.getEvent(event))
    {
        handleButtonEvent(event);
    }
}

void MusicPlayer::handleButtonEvent(const ButtonManager::Event& event)
{
    if (_screen == UiScreen::Browser)
    {
        switch (event.button)
        {
            case ButtonId::Play:
                if (event.type == ButtonEvent::Click)
                    browserCommit();
                else if (event.type == ButtonEvent::LongPress)
                    cycleRepeatMode();
                break;

            case ButtonId::Next:
                if (event.type == ButtonEvent::Click)
                    browseMoveTrack(1);
                else if (event.type == ButtonEvent::LongPress)
                    exitBrowser();
                break;

            case ButtonId::Previous:
                if (event.type == ButtonEvent::Click)
                    browseMoveTrack(-1);
                break;

            case ButtonId::VolumeUp:
                if (event.type == ButtonEvent::Click ||
                    event.type == ButtonEvent::Repeat)
                    browseMovePlaylist(1);
                break;

            case ButtonId::VolumeDown:
                if (event.type == ButtonEvent::Click ||
                    event.type == ButtonEvent::Repeat)
                    browseMovePlaylist(-1);
                break;
        }

        return;
    }

    switch (event.button)
    {
        case ButtonId::Play:
            if (event.type == ButtonEvent::Click)
            {
                if (_audio.isPlaying())
                {
                    _audio.pause();

                    _display.setState(PlayerState::Paused);
                    _display.invalidate();
                }
                else if (_audio.isPaused())
                {
                    _audio.resume();

                    _display.setState(PlayerState::Playing);
                    _display.invalidate();
                }
                else if (_audio.isStopped())
                {
                    // Restart the restored/current track.
                    playTrack(_currentTrack);
                }
            }
            else if (event.type == ButtonEvent::LongPress)
            {
                cycleRepeatMode();
            }
            break;
            
        case ButtonId::Next:
            if (event.type == ButtonEvent::Click ||
                event.type == ButtonEvent::Repeat)
            {
                playNext();
            }
            else if (event.type == ButtonEvent::LongPress)
            {
                enterBrowser();
            }
            break;

        case ButtonId::Previous:
            if (event.type == ButtonEvent::Click ||
                event.type == ButtonEvent::Repeat)
            {
                playPrevious();
            }
            break;

        case ButtonId::VolumeUp:
            if (event.type == ButtonEvent::Click ||
                event.type == ButtonEvent::Repeat)
            {
                uint8_t v = _audio.volume();
                _audio.setVolume(v + 1);
                _settings.setVolume(_audio.volume());
                markSettingsDirty();
                _display.setVolume(_audio.volume());
                _display.invalidate();
            }
            break;

        case ButtonId::VolumeDown:
            if (event.type == ButtonEvent::Click ||
                event.type == ButtonEvent::Repeat)
            {
                uint8_t v = _audio.volume();
                if (v > 0)
                {
                    _audio.setVolume(v - 1);
                    _settings.setVolume(_audio.volume());
                    markSettingsDirty();
                    _display.setVolume(_audio.volume());
                    _display.invalidate();
                }
            }
            break;

        default:
            break;
    }
}


void MusicPlayer::syncDisplay()
{
    _display.setTitle(_audio.title());

    _display.setArtist(_audio.artist());

    _display.setAlbum(_audio.album());

    const auto* pl =
        _playlists.playlist(
            _playlists.currentPlaylistIndex());

    if (pl)
    {
        _display.setPlaylist(pl->name);
    }


    if (_audio.isPlaying() || _audio.isPaused())
    {
        _display.setProgress(
            _audio.currentTime(),
            _audio.totalTime());
    }
    else
    {
        _display.setProgress(0, 0);
    }

    _display.setVolume(
        _audio.volume());
}
