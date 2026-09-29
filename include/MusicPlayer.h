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

#ifndef MUSICPLAYER_H
#define MUSICPLAYER_H

#include <Arduino.h>

#include "AudioPlayer.h"
#include "ButtonManager.h"
#include "CoverArt.h"
#include "DisplayManager.h"
#include "FirmwareUpdater.h"
#include "Globals.h"
#include "MetaData.h"
#include "PlaylistManager.h"
#include "PowerManager.h"
#include "SettingsManager.h"

class MusicPlayer
{
public:
    MusicPlayer();

    bool begin();

    void update();

private:
    bool playTrack(uint16_t index);

    // True while the player advances on its own (EOF/boot restore):
    // unavailable-track overlays are suppressed so unattended playback
    // through stretches of missing files cannot strobe the screen.
    bool _autoAdvancing = false;

    bool _nextTrackPending = false;

    uint32_t _trackStartedAt = 0;

    bool _settingsDirty = false;
    uint32_t _settingsDirtyAt = 0;
    uint32_t _pendingSeek = 0;
    uint32_t _positionSaveAt = 0;

    // endOfTrack=true when advancing because playback finished,
    // false for manual skips (button presses).
    void playNext(bool endOfTrack = false);

    void playPrevious();

    bool scanRepeatAll(int direction);

    // Random (no-repeat) playback. ShufflePlaylist randomizes within the
    // current playlist; ShuffleAll shuffles globally across every track
    // on the card. The played-set + history are RAM-only (restart fresh
    // on reboot / re-entry).
    bool pickRandomTrack();

    void resetShuffleState();
    bool isShuffleMode() const;

    // Global flat index space over all tracks across all playlists:
    // [0, globalTrackCount). Maps a global index back to its playlist
    // and in-playlist track index.
    uint32_t globalTrackCount() const;
    bool globalToTrack(uint32_t globalIndex,
                       uint16_t& playlist,
                       uint16_t& track) const;

    uint8_t* _playedBits = nullptr;   // PSRAM bitmap, bit i = global track i played
    uint32_t _playedBitsCapacity = 0; // bits allocated
    uint32_t _playedCount = 0;        // tracks played this session

    uint32_t* _playHistory = nullptr; // PSRAM stack of global indices (last = most recent)
    uint32_t _playHistoryCapacity = 0;
    uint32_t _playHistoryLen = 0;
    uint32_t _historyCursor = 0;      // position for Previous stepping

    void showTrackUnavailable(const char* path);

    void stopPlaybackUI();
    void reportNoPlayableTracks();

    void cycleRepeatMode();

    // Full-screen volume card; re-armed per key event so auto-repeat
    // holds it on screen.
    void showVolumeOverlay();

    void markSettingsDirty();

    // Battery gauge updates and the recurring low-battery reminder.
    void handlePower();

    void handleButtons();

    void handleButtonEvent(const ButtonManager::Event& event);

    // Playlist browser (modal screen)
    enum class UiScreen : uint8_t { Player, Browser };

    void enterBrowser();
    void exitBrowser();
    void refreshBrowser();
    void loadBrowserTracks();
    void browseMovePlaylist(int delta);
    void browseMoveTrack(int delta);
    void browserCommit();

    UiScreen _screen = UiScreen::Player;

    uint16_t _browsePlaylist = 0;
    uint16_t _browseTrack = 0;
    uint16_t _browsePlTop = 0;
    uint16_t _browseTrTop = 0;

    const char* _browseNames[MAX_PLAYLISTS];

    PlaylistManager::TrackEntry* _browserTrackList = nullptr;
    const char** _browserTrackNames = nullptr;
    uint16_t _browserTrackCount = 0;

    void syncDisplay();

    AudioPlayer _audio;
    CoverArt _cover;

    // FLAC Vorbis-comment tag extractor (the audio lib no longer
    // parses that block itself).
    MetaData _metadata;
    PlaylistManager _playlists;
    DisplayManager _display;
    ButtonManager _buttons;
    SettingsManager _settings;
    PowerManager _power;
    FirmwareUpdater _updater;

    // Last time the low-battery overlay was shown, so it repeats at a
    // fixed cadence instead of once per discharge. Zero = never warned in
    // this session, which makes the first low reading warn immediately.
    uint32_t _lastLowWarnAt = 0;

    // Temporary preamp diagnostic: last time the gain readout was pushed
    // to the display. Removed together with the diagnostic members.
    uint32_t _pkDiagAt = 0;

    uint16_t _currentTrack;
};

#endif // MUSICPLAYER_H
