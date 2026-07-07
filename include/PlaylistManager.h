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

    uint16_t currentPlaylistIndex() const;

    uint16_t currentTrackIndex() const;
    void setCurrentTrackIndex(uint16_t index);

    bool nextTrack(RepeatMode mode);
    bool previousTrack(RepeatMode mode);

private:
    bool addPlaylist(const char* path);

    void sortPlaylists();

    PlaylistEntry _playlists[MAX_PLAYLISTS];

    uint16_t _playlistCount;
    uint16_t _trackCount;

    uint16_t _currentPlaylist;
    uint16_t _currentTrack;
};

#endif
