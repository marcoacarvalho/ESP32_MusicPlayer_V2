#include "MusicPlayer.h"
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
                showTrackUnavailable();

                playNext();
            }
        }
        else
        {
            _currentTrack = 0;
            playNext();
        }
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
        playNext(true);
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
        return false;
    }

    Serial.println("calling _audio.play()");

    Serial.print("Trying: ");
    Serial.println(path);

    if (!_audio.play(path))
    {
        Serial.println("FAILED");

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

    const auto* pl = _playlists.playlist(
        _playlists.currentPlaylistIndex());

    if (pl)
    {
        _display.setPlaylist(pl->name);
    }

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

        showTrackUnavailable();
        // The repeated track can no longer be played; fall through and
        // scan forward instead of getting stuck retrying it.
    }

    if (mode == RepeatMode::All)
    {
        const uint16_t playlistCount = _playlists.playlistCount();

        if (playlistCount == 0)
        {
            _display.showError(
                "PLAYLIST",
                "No playable tracks");

            _audio.stop();
            _display.setState(PlayerState::Stopped);
            _display.invalidate();
            return;
        }

        uint16_t playlist = _playlists.currentPlaylistIndex();
        uint16_t startTrack = _currentTrack + 1;
        uint16_t tracks = _playlists.trackCount();
        const uint16_t firstPlaylist = playlist;
        const uint16_t firstTrack = startTrack;
        bool searchLeadingTracks = (firstTrack > 0);

        if (startTrack >= tracks)
        {
            playlist++;

            if (playlist >= playlistCount)
                playlist = 0;

            startTrack = 0;
            searchLeadingTracks = false;
        }

        for (uint16_t checked = 0; checked < playlistCount; checked++)
        {
            if (_playlists.currentPlaylistIndex() != playlist ||
                checked > 0)
            {
                _playlists.loadPlaylist(playlist);
            }

            tracks = _playlists.trackCount();

            for (uint16_t track = startTrack; track < tracks; track++)
            {
                if (playTrack(track))
                    return;

                showTrackUnavailable();
            }

            playlist++;

            if (playlist >= playlistCount)
                playlist = 0;

            startTrack = 0;
        }

        if (searchLeadingTracks)
        {
            _playlists.loadPlaylist(firstPlaylist);
            tracks = _playlists.trackCount();

            if (firstTrack < tracks)
                tracks = firstTrack;

            for (uint16_t track = 0; track < tracks; track++)
            {
                if (playTrack(track))
                    return;

                showTrackUnavailable();
            }
        }

        _display.showError(
            "PLAYLIST",
            "No playable tracks");

        _audio.stop();
        _display.setState(PlayerState::Stopped);
        _display.invalidate();
        return;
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
                    _audio.stop();
                    _display.setState(PlayerState::Stopped);
                    _display.invalidate();
                    return;

                case RepeatMode::Playlist:
                    nextTrack = 0;
                    break;
            }
        }

        if (playTrack(nextTrack))
            return;

        showTrackUnavailable();

        nextTrack++;
        attempts++;
    }

    _display.showError(
        "PLAYLIST",
        "No playable tracks");

    _audio.stop();
    _display.setState(PlayerState::Stopped);
    _display.invalidate();
}

void MusicPlayer::playPrevious()
{
    const RepeatMode mode = _settings.repeatMode();

    if (mode == RepeatMode::All)
    {
        const uint16_t playlistCount = _playlists.playlistCount();

        if (playlistCount == 0)
        {
            _display.showError(
                "PLAYLIST",
                "No playable tracks");

            _audio.stop();
            _display.setState(PlayerState::Stopped);
            _display.invalidate();
            return;
        }

        // Walk backwards through the current playlist, then through the
        // previous playlists, wrapping from the first to the last one.
        int32_t playlist = _playlists.currentPlaylistIndex();
        int32_t startTrack = static_cast<int32_t>(_currentTrack) - 1;

        const int32_t firstPlaylist = playlist;

        if (startTrack < 0)
        {
            playlist--;

            if (playlist < 0)
                playlist = playlistCount - 1;

            startTrack = -1;   // begin visited playlists at their last track
        }

        for (uint16_t checked = 0; checked < playlistCount; checked++)
        {
            if (_playlists.currentPlaylistIndex() != playlist ||
                checked > 0)
            {
                _playlists.loadPlaylist(playlist);
            }

            int32_t tracks = _playlists.trackCount();

            if (startTrack >= tracks)
                startTrack = tracks - 1;

            for (int32_t track = startTrack; track >= 0; track--)
            {
                if (playTrack(track))
                    return;

                showTrackUnavailable();
            }

            playlist--;

            if (playlist < 0)
                playlist = playlistCount - 1;

            startTrack = -1;
        }

        // Full circle: try the tail of the starting playlist (the tracks
        // above the one we came from) before giving up.
        _playlists.loadPlaylist(firstPlaylist);

        const int32_t tracks = _playlists.trackCount();

        for (int32_t track = tracks - 1;
             track > static_cast<int32_t>(_currentTrack);
             track--)
        {
            if (playTrack(track))
                return;

            showTrackUnavailable();
        }

        _display.showError(
            "PLAYLIST",
            "No playable tracks");

        _audio.stop();
        _display.setState(PlayerState::Stopped);
        _display.invalidate();
        return;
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

        showTrackUnavailable();

        prevTrack--;
        attempts++;
    }

    _display.showError(
        "PLAYLIST",
        "No playable tracks");

    _audio.stop();
    _display.setState(PlayerState::Stopped);
    _display.invalidate();
}

void MusicPlayer::showTrackUnavailable()
{
    const auto* pl =
        _playlists.playlist(
            _playlists.currentPlaylistIndex());

    // Non-blocking: the overlay auto-expires via DisplayManager while
    // the scan continues immediately. If the scan lands on a playable
    // track the notice stays visible until its timeout elapses.
    _display.showTemporaryMessage(
        "Track unavailable",
        "Skipping...",
        pl ? pl->name : "");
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
                }   // <-- missing in your code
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
