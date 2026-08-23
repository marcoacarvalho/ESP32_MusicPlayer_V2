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

    // Reads and normalizes every track path of ANY playlist (not just the
    // loaded one) into a heap buffer the caller must free(). Lets the
    // browser preview playlists without changing playback state.
    uint16_t readTrackList(uint16_t playlistIndex,
                           TrackEntry** entries) const;

    uint16_t currentPlaylistIndex() const;

private:
    bool addPlaylist(const char* path);

    void sortPlaylists();

    // PSRAM-allocated table of playlist metadata.
    PlaylistEntry* _playlists;

    uint16_t _playlistCount;

    // Normalized track paths of the loaded playlist (PSRAM), so playback
    // and skipping never re-parse the .m3u file.
    TrackEntry* _loadedTracks;

    uint16_t _trackCount;

    uint16_t _currentPlaylist;
    uint16_t _currentTrack;
};

#endif
