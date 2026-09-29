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

    // SD firmware update: if /00update/firmware.bin is present, flash the
    // inactive OTA slot and reboot into it. Runs here, before audio, so
    // the shared SPI bus belongs exclusively to the updater while streaming.
    switch (_updater.applyFromSd())
    {
    case FirmwareUpdater::Result::Applied:
        _display.showBootMessage("Flashing...");
        Serial.println("[Update] done, rebooting");
        delay(500);
        ESP.restart();
        break;

    case FirmwareUpdater::Result::Failed:
        _display.showError("UPDATE FAILED", "Keeping old firmware");
        Serial.println("Firmware update failed");
        return false;

    case FirmwareUpdater::Result::None:
    default:
        break;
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

    _display.showBootMessage("Power...");

    _power.begin();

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

            if (isShuffleMode())
            {
                // A shuffle session restarts fresh on boot: no track /
                // position resume, and a new no-repeat session begins.
                resetShuffleState();

                _autoAdvancing = true;
                if (!pickRandomTrack())
                    stopPlaybackUI();
                _autoAdvancing = false;
            }
            else
            {
                // Grab the saved position before playTrack() resets it to 0.
                uint32_t savedPos = _settings.trackPosition();

                if (!playTrack(_currentTrack))
                {
                    playNext();
                }
                else if (savedPos > 0)
                {
                    _pendingSeek = savedPos;
                }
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

    // Deferred seek after boot restore: the decoder needs a few frames
    // before setTimeOffset() can compute the byte position from bitrate.
    if (_pendingSeek > 0)
    {
        if (_audio.setTimeOffset(_pendingSeek))
        {
            Serial.printf("[Play] resumed at %us\n", _pendingSeek);
            _pendingSeek = 0;
        }
    }

    // Periodic position save (every 5 s while playing) via a
    // write-only NVS touch so it never clobbers a pending dirty flush.
    if (_audio.isPlaying() && millis() >= _positionSaveAt)
    {
        _positionSaveAt = millis() + 5000;
        _settings.setTrackPosition(_audio.currentTime());
        _settings.savePosition();
    }

    // Temporary preamp diagnostic: every 3 s while playing, push the
    // digital gain values measured inside the PCM callback to the screen
    // so the install/build question can be settled without serial.
    if (_audio.isPlaying() && millis() >= _pkDiagAt)
    {
        _pkDiagAt = millis() + 3000;

        char line1[24];
        char line2[24];

        snprintf(line1, sizeof(line1), "PK in %.2f out %.2f",
                 _audio.pkIn(), _audio.pkOut());
        snprintf(line2, sizeof(line2), "gain %.2fx",
                 _audio.cbGain());

        _display.showTemporaryMessage(line1, line2, 2000);
    }

    handlePower();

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

void MusicPlayer::handlePower()
{
    _power.update();

    const int16_t percent = _power.percent();

    if (percent >= 0)
        _display.setBattery(percent, _power.isCharging());

    // Recurring low-battery reminder: a few seconds of overlay every two
    // minutes, then back to the play screen. Real shutdown is handled by
    // the power switch and the battery's own protection, so playback just
    // keeps going while the user is kept informed.
    if (_power.isLow() && !_power.isCharging() &&
        _screen == UiScreen::Player &&
        (_lastLowWarnAt == 0 ||
         millis() - _lastLowWarnAt >= LOW_BATTERY_WARN_INTERVAL_MS))
    {
        _lastLowWarnAt = millis();

        _display.showTemporaryMessage(
            "BATTERY LOW",
            "Please recharge",
            3000);
    }
}

bool MusicPlayer::playTrack(uint16_t index)
{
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

    if (!_audio.play(path))
    {
        Serial.printf("[Play] failed: %s\n", path);

        showTrackUnavailable(path);

        return false;
    }

    _currentTrack = index;
    _trackStartedAt = millis();

    // FLAC tags: the audio library no longer parses Vorbis comments,
    // so pull them straight from the file before pushing to the UI.
    FlacTags tags;

    if (_metadata.extract(path, tags))
    {
        if (tags.title[0])
            _audio.onTitle(tags.title);

        if (tags.artist[0])
            _audio.onArtist(tags.artist);

        if (tags.album[0])
            _audio.onAlbum(tags.album);

        if (tags.hasReplayGain)
            _audio.setReplayGainDb(tags.replayGainDb);
    }

    // Persist the resume point for sequential modes. In shuffle modes the
    // track/position are meaningless (each session starts fresh), so skip
    // the synchronous NVS flash write — every shuffle skip otherwise hammers
    // flash, and the cache-disable during the write is a documented source of
    // PSRAM cache-error crashes on the S3.
    if (!isShuffleMode())
    {
        _settings.setTrackIndex(_currentTrack);
        _settings.setPlaylistIndex(_playlists.currentPlaylistIndex());
        _settings.setTrackPosition(0);
        _settings.save();
        _settingsDirty = false;
    }

    _display.setState(PlayerState::Playing);

    _display.setTitle(_audio.title());
    _display.setArtist(_audio.artist());
    _display.setAlbum(_audio.album());

    const auto* pl = _playlists.playlist(
        _playlists.currentPlaylistIndex());

    if (pl)
    {
        // Playlist name with a live track counter, e.g. "RockBrasil 30/150".
        char playlistLine[MAX_FILENAME_LENGTH + 16];
        snprintf(
            playlistLine,
            sizeof(playlistLine),
            "%s %u/%u",
            pl->name,
            _currentTrack + 1,
            _playlists.trackCount());

        _display.setPlaylist(playlistLine);
    }

    // Extract embedded cover art. Runs before the first audio feed, so it
    // only delays the start of playback (no mid-track glitch).
    _display.setCover(
        _cover.load(path) ? &_cover.canvas() : nullptr);

    _display.invalidate();

    return true;
}

// RepeatMode::All scanning shared by playNext()/playPrevious().
//
// Playlist centric behavior: unplayable entries are skipped only within
// the current playlist; other playlists are entered solely through the
// end/start-of-playlist boundary, never by hunting files. Dead playlists
// are hopped over. When the scan circles all the way back to the starting
// playlist it gets one more full pass; only if that also yields nothing
// does it give up and return false.
bool MusicPlayer::scanRepeatAll(int direction)
{
    const uint16_t playlistCount = _playlists.playlistCount();

    if (playlistCount == 0)
        return false;

    const uint16_t startPlaylist = _playlists.currentPlaylistIndex();
    bool circledOnce = false;

    uint16_t listIndex = startPlaylist;
    int32_t listLength = _playlists.trackCount();

    int32_t track = (direction > 0)
        ? static_cast<int32_t>(_currentTrack) + 1
        : static_cast<int32_t>(_currentTrack) - 1;

    for (;;)
    {
        const bool atBoundary =
            (direction > 0)
                ? (track >= listLength)
                : (track < 0);

        if (atBoundary)
        {
            uint16_t nextList = listIndex;

            if (direction > 0)
                nextList = (listIndex + 1 < playlistCount) ? listIndex + 1 : 0;
            else
                nextList = (listIndex > 0) ? listIndex - 1 : playlistCount - 1;

            if (nextList == startPlaylist)
            {
                if (circledOnce)
                    return false;

                circledOnce = true;
            }

            _playlists.loadPlaylist(nextList);
            listIndex = nextList;
            listLength = _playlists.trackCount();

            track = (direction > 0) ? 0 : listLength - 1;
            continue;
        }

        if (playTrack(static_cast<uint16_t>(track)))
            return true;

        track += direction;
    }
}

// ---------------------------------------------------------------------------
// Random (no-repeat) playback helpers
// ---------------------------------------------------------------------------

uint32_t MusicPlayer::globalTrackCount() const
{
    uint32_t total = 0;

    for (uint16_t i = 0; i < _playlists.playlistCount(); ++i)
        total += _playlists.trackCount(i);

    return total;
}

bool MusicPlayer::globalToTrack(uint32_t globalIndex,
                                uint16_t& playlist,
                                uint16_t& track) const
{
    uint32_t offset = 0;

    for (uint16_t i = 0; i < _playlists.playlistCount(); ++i)
    {
        const uint32_t count = _playlists.trackCount(i);

        if (globalIndex < offset + count)
        {
            playlist = i;
            track = static_cast<uint16_t>(globalIndex - offset);
            return true;
        }

        offset += count;
    }

    return false;
}

bool MusicPlayer::isShuffleMode() const
{
    const RepeatMode mode = _settings.repeatMode();

    return mode == RepeatMode::ShufflePlaylist ||
           mode == RepeatMode::ShuffleAll;
}

void MusicPlayer::resetShuffleState()
{
    if (_playedBits)
    {
        heap_caps_free(_playedBits);
        _playedBits = nullptr;
    }

    if (_playHistory)
    {
        heap_caps_free(_playHistory);
        _playHistory = nullptr;
    }

    _playedBitsCapacity = 0;
    _playedCount = 0;
    _playHistoryCapacity = 0;
    _playHistoryLen = 0;
    _historyCursor = 0;

    if (!isShuffleMode())
        return;

    // Bitmap over the global flat track space.
    const uint32_t total = globalTrackCount();

    if (total == 0)
        return;

    _playedBitsCapacity = total;
    const uint32_t bytes = (total + 7) / 8;
    _playedBits = static_cast<uint8_t*>(
        heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));

    if (!_playedBits)
    {
        _playedBitsCapacity = 0;
        return;
    }

    memset(_playedBits, 0, bytes);

    // History sized to the playlist cache ceiling; it only records
    // played tracks so modest size is plenty.
    const uint32_t hist = total;
    _playHistoryCapacity = hist;
    _playHistory = static_cast<uint32_t*>(
        heap_caps_malloc(hist * sizeof(uint32_t),
                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));

    if (!_playHistory)
        _playHistoryCapacity = 0;
}

// Picks and starts an unplayed track for the current shuffle scope.
// Returns false when the scope is exhausted (no unplayed candidates) or
// every candidate turned out unplayable.
bool MusicPlayer::pickRandomTrack()
{
    const RepeatMode mode = _settings.repeatMode();

    if (mode != RepeatMode::ShufflePlaylist &&
        mode != RepeatMode::ShuffleAll)
    {
        return false;
    }

    if (!_playedBits)
        return false;

    const uint32_t total = globalTrackCount();

    if (total == 0)
        return false;

    // Scope: [begin, end) in global index space.
    uint32_t begin = 0;
    uint32_t end = total;

    if (mode == RepeatMode::ShufflePlaylist)
    {
        const uint16_t cur = _playlists.currentPlaylistIndex();
        uint32_t offset = 0;

        for (uint16_t i = 0; i < cur; ++i)
            offset += _playlists.trackCount(i);

        const uint32_t len = _playlists.trackCount(cur);
        begin = offset;
        end = offset + len;

        if (len == 0)
            return false;
    }

    // Keep picking until a playable track is found; unplayable files are
    // marked and skipped, so a broken file is never retried forever.
    for (;;)
    {
        // Count unplayed candidates in scope.
        uint32_t candidates = 0;

        for (uint32_t g = begin; g < end; ++g)
        {
            if (!(_playedBits[g >> 3] & (1u << (g & 7))))
                ++candidates;
        }

        if (candidates == 0)
            return false; // exhausted

        const uint32_t pick = random(candidates);

        // Scan to the pick-th unplayed track.
        uint32_t n = 0;
        uint32_t chosen = 0;

        for (uint32_t g = begin; g < end; ++g)
        {
            if (_playedBits[g >> 3] & (1u << (g & 7)))
                continue;

            if (n == pick)
            {
                chosen = g;
                break;
            }

            ++n;
        }

        // Lock the chosen global track as played (even if it turns out
        // unplayable below).
        _playedBits[chosen >> 3] |= (1u << (chosen & 7));
        ++_playedCount;

        Serial.printf("[Shuffle] picked g=%lu played=%lu/%lu (scope %lu..%lu)\n",
                      (unsigned long)chosen,
                      (unsigned long)_playedCount,
                      (unsigned long)(end - begin),
                      (unsigned long)begin,
                      (unsigned long)end);

        // Record history.
        if (_playHistory && _playHistoryLen < _playHistoryCapacity)
        {
            _playHistory[_playHistoryLen++] = chosen;
            _historyCursor = _playHistoryLen;
        }

        // Map to playlist/track and load the owning playlist if needed.
        uint16_t playlist = 0;
        uint16_t track = 0;

        if (!globalToTrack(chosen, playlist, track))
            return false;

        if (_playlists.currentPlaylistIndex() != playlist &&
            !_playlists.loadPlaylist(playlist))
        {
            return false;
        }

        if (playTrack(track))
            return true;

        // Unplayable file: unwind this attempt and retry.
        _playedCount--;

        if (_playHistoryLen > 0)
            --_playHistoryLen;

        if (_historyCursor > _playHistoryLen)
            _historyCursor = _playHistoryLen;
    }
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

    // Shuffle modes: advance to a random unplayed track; stop once every
    // track in scope has been played (never repeat, never loop around).
    if (mode == RepeatMode::ShufflePlaylist ||
        mode == RepeatMode::ShuffleAll)
    {
        if (!pickRandomTrack())
        {
            Serial.println("[Shuffle] scope exhausted, stopping");
            stopPlaybackUI();
            resetShuffleState();
        }

        return;
    }

    if (mode == RepeatMode::All)
    {
        if (!scanRepeatAll(1))
            reportNoPlayableTracks();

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

    // Shuffle modes: step back through the played history (Previous).
    // The current track is the last history entry; rewinding replays
    // the one before it.
    if (mode == RepeatMode::ShufflePlaylist ||
        mode == RepeatMode::ShuffleAll)
    {
        if (!_playHistory || _playHistoryLen == 0)
        {
            // Nothing in history yet; restart the current track.
            if (_playlists.trackCount() > 0)
                playTrack(_currentTrack);

            return;
        }

        if (_historyCursor >= 2)
        {
            const uint32_t g = _playHistory[_historyCursor - 2];

            uint16_t playlist = 0;
            uint16_t track = 0;

            if (globalToTrack(g, playlist, track))
            {
                if (_playlists.currentPlaylistIndex() != playlist)
                    _playlists.loadPlaylist(playlist);

                if (playTrack(track))
                {
                    _historyCursor -= 1;
                    return;
                }
            }
        }

        // No earlier history (or it failed): restart the current track.
        if (_playlists.trackCount() > 0)
            playTrack(_currentTrack);

        return;
    }

    if (mode == RepeatMode::All)
    {
        // Mirrors playNext(): hop over dead playlists backwards; one extra
        // pass of the starting playlist after a full circle, then stop.
        if (!scanRepeatAll(-1))
            reportNoPlayableTracks();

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
    // _browserTrackList is borrowed from the PlaylistManager cache and
    // must not be freed here; only the basename table is ours.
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
    // Borrowed view into the PlaylistManager PSRAM cache: no SD access,
    // so navigation never stalls audio playback. Only the basename
    // pointer table is rebuilt here (pure CPU work).
    _browserTrackList = _playlists.tracks(_browsePlaylist);
    _browserTrackCount = _playlists.trackCount(_browsePlaylist);

    free(_browserTrackNames);
    _browserTrackNames = nullptr;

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

    // A manually chosen playlist/track starts a fresh no-repeat session
    // if a shuffle mode is active.
    if (isShuffleMode())
        resetShuffleState();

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
    _settings.setTrackPosition(_audio.currentTime());
    _settings.savePosition();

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
            _settings.setRepeatMode(RepeatMode::ShufflePlaylist);
            break;

        case RepeatMode::ShufflePlaylist:
            _settings.setRepeatMode(RepeatMode::ShuffleAll);
            break;

        case RepeatMode::ShuffleAll:
            _settings.setRepeatMode(RepeatMode::None);
            break;
    }

    // Starting/stopping a shuffle session re-arms the no-repeat set and
    // the play history.
    resetShuffleState();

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

        case RepeatMode::ShufflePlaylist:
            name = "SHUF LIST";
            break;

        case RepeatMode::ShuffleAll:
            name = "SHUF ALL";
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
                    browseMoveTrack(-1);
                else if (event.type == ButtonEvent::LongPress)
                    exitBrowser();
                break;

            case ButtonId::Previous:
                if (event.type == ButtonEvent::Click)
                    browseMoveTrack(1);
                break;

            case ButtonId::VolumeUp:
                if (event.type == ButtonEvent::Click ||
                    event.type == ButtonEvent::Repeat)
                    browseMovePlaylist(-1);
                break;

            case ButtonId::VolumeDown:
                if (event.type == ButtonEvent::Click ||
                    event.type == ButtonEvent::Repeat)
                    browseMovePlaylist(1);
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

                    _settings.setTrackPosition(_audio.currentTime());
                    _settings.savePosition();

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
                showVolumeOverlay();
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
                    showVolumeOverlay();
                }
            }
            break;

        default:
            break;
    }
}


void MusicPlayer::showVolumeOverlay()
{
    // Re-armed on every repeat tick, so holding the key keeps the card
    // up and it lingers briefly after release.
    char level[16];

    snprintf(
        level,
        sizeof(level),
        "%u / %u",
        _audio.volume(),
        MAX_VOLUME);

    _display.showTemporaryMessage("Volume", level, 700);
}

void MusicPlayer::syncDisplay()
{
    _display.setTitle(_audio.title());

    _display.setArtist(_audio.artist());

    _display.setAlbum(_audio.album());

    // Re-pushed every loop so the codec row converges once the decoder
    // reports the real sample rate / bit depth / bitrate (they are still
    // unknown right after play() starts).
    char quality[24];
    _audio.qualityInfo(quality, sizeof(quality));
    _display.setCodec(_audio.codec(), quality);

    const auto* pl =
        _playlists.playlist(
            _playlists.currentPlaylistIndex());

    if (pl)
    {
        char playlistLine[MAX_FILENAME_LENGTH + 16];
        snprintf(
            playlistLine,
            sizeof(playlistLine),
            "%s %u/%u",
            pl->name,
            _currentTrack + 1,
            _playlists.trackCount());

        _display.setPlaylist(playlistLine);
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
