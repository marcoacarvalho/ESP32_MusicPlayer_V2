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

#ifndef PLAYLISTMANAGER_H
#define PLAYLISTMANAGER_H

#include <Arduino.h>
#include <FS.h>

#include "Globals.h"

class PlaylistManager
{
public:
    struct PlaylistEntry
    {
        char path[MAX_PATH_LENGTH];
        char name[MAX_FILENAME_LENGTH];
    };

    struct TrackEntry
    {
        char path[MAX_PATH_LENGTH];
    };

    PlaylistManager();

    bool begin();

    bool scanPlaylists();

    uint16_t playlistCount() const;

    const PlaylistEntry* playlist(uint16_t index) const;

    bool loadPlaylist(uint16_t index);

    uint16_t trackCount() const;

    bool trackPath(uint16_t index,
                   char* path,
                   size_t size) const;

    // Borrowed view into the PSRAM cache of the given playlist's
    // normalized track paths; nullptr when the playlist is missing or
    // empty. Valid until reboot, never owned by the caller.
    TrackEntry* tracks(uint16_t playlistIndex);

    uint16_t trackCount(uint16_t playlistIndex) const;

    uint16_t currentPlaylistIndex() const;

private:
    bool addPlaylist(const char* path);

    void sortPlaylists();

    void buildTrackCaches();

    uint16_t parseTrackList(uint16_t playlistIndex,
                            TrackEntry** entries) const;

    // PSRAM-allocated table of playlist metadata.
    PlaylistEntry* _playlists;

    uint16_t _playlistCount;

    // Per-playlist normalized track paths (PSRAM), parsed once during
    // scanPlaylists(). Playback, skipping and browser navigation are
    // pure-memory operations afterwards.
    TrackEntry** _trackCaches;
    uint16_t* _trackCacheCounts;

    // Borrowed pointer into _trackCaches for the loaded playlist.
    TrackEntry* _loadedTracks;

    uint16_t _trackCount;

    uint16_t _currentPlaylist;
    uint16_t _currentTrack;
};

#endif
