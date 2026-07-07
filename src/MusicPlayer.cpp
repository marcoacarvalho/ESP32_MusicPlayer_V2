#include "MusicPlayer.h"
#include "Utils.h"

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

    _settings.setRepeatMode(RepeatMode::All);
    _settings.save();
    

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
        playNext();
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

    _display.clearTemporaryMessage();

    _currentTrack = index;

    _settings.setTrackIndex(_currentTrack);
    _settings.setPlaylistIndex(_playlists.currentPlaylistIndex());
    _settings.save();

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

void MusicPlayer::playNext()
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
                    _audio.stop();
                    _display.setState(PlayerState::Stopped);
                    _display.invalidate();
                    return;

                case RepeatMode::Playlist:
                    nextTrack = 0;
                    break;

                case RepeatMode::All:
                {
                    uint16_t nextPlaylist =
                        _playlists.currentPlaylistIndex() + 1;

                    if (nextPlaylist >= _playlists.playlistCount())
                        nextPlaylist = 0;

                    if (!_playlists.loadPlaylist(nextPlaylist))
                    {
                        _audio.stop();
                        _display.setState(PlayerState::Stopped);
                        _display.invalidate();
                        return;
                    }

                    _settings.setPlaylistIndex(nextPlaylist);
                    _settings.save();

                    nextTrack = 0;
                    attempts = 0;

                    continue;
                }

                case RepeatMode::One:
                    nextTrack = _currentTrack;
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
    if (_playlists.trackCount() == 0) return;

    if (_currentTrack > 0)
    {
        playTrack(_currentTrack - 1);
    }
    else
    {
        playTrack(0);
    }
}

void MusicPlayer::showTrackUnavailable()
{
    const auto* pl =
        _playlists.playlist(
            _playlists.currentPlaylistIndex());

    _display.showTemporaryMessage(
        "Track unavailable",
        "Skipping...",
        pl ? pl->name : "");
    _display.update();
    delay(500);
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
                playPrevious();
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
                _settings.save();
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
                    _settings.save();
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
