#include "PlaylistManager.h"

#include <FS.h>
#include <SD.h>
#include <string.h>

#include "Utils.h"

PlaylistManager::PlaylistManager() :
    _playlistCount(0),
    _trackCount(0),
    _currentPlaylist(0)
{
}

bool PlaylistManager::begin()
{
    SPI.begin(
        PIN_SD_SCK,
        PIN_SD_MISO,
        PIN_SD_MOSI);

    return SD.begin(PIN_SD_CS, SPI, 20000000);
}

bool PlaylistManager::scanPlaylists()
{
    _playlistCount = 0;

    File dir = SD.open(PLAYLIST_DIRECTORY);

    if (!dir || !dir.isDirectory())
        return false;

    File file = dir.openNextFile();

    while (file)
    {
        if (!file.isDirectory())
        {
            const char* path = file.name();

            if (path &&
                Utils::endsWithIgnoreCase(path, ".m3u"))
            {
                addPlaylist(path);
            }
        }

        file.close();
        file = dir.openNextFile();
    }

    dir.close();

    sortPlaylists();

    return (_playlistCount > 0);
}

bool PlaylistManager::addPlaylist(const char* path)
{
    if (_playlistCount >= MAX_PLAYLISTS)
        return false;

    PlaylistEntry& p = _playlists[_playlistCount];

    snprintf(
        p.path,
        sizeof(p.path),
        "%s/%s",
        PLAYLIST_DIRECTORY,
        Utils::fileNameFromPath(path));

    const char* name =
        Utils::fileNameFromPath(path);

    Utils::safeCopy(
        p.name,
        name,
        sizeof(p.name));

    Utils::removeExtension(p.name);

    ++_playlistCount;

    return true;
}
void PlaylistManager::sortPlaylists()
{
    for (uint16_t i = 0; i < _playlistCount; i++)
    {
        for (uint16_t j = i + 1; j < _playlistCount; j++)
        {
            if (Utils::compareIgnoreCase(
                    _playlists[i].name,
                    _playlists[j].name) > 0)
            {
                PlaylistEntry t = _playlists[i];
                _playlists[i] = _playlists[j];
                _playlists[j] = t;
            }
        }
    }
}

bool PlaylistManager::loadPlaylist(uint16_t index)
{
    if (index >= _playlistCount)
        return false;

    _currentPlaylist = index;
    _trackCount = 0;

    File file = SD.open(_playlists[index].path);

    if (!file)
        return false;

    char line[MAX_LINE_LENGTH];

    while (file.available())
    {
        size_t len =
            file.readBytesUntil(
                '\n',
                line,
                sizeof(line) - 1);

        line[len] = 0;

        Utils::stripLineEnding(line);
        Utils::trim(line);

        if (line[0] == 0)
            continue;

        if (line[0] == '#')
            continue;

        ++_trackCount;
    }

    file.close();

    return (_trackCount > 0);
}

bool PlaylistManager::trackPath(uint16_t wanted,
                                char* path,
                                size_t size) const
{
    if (wanted >= _trackCount)
        return false;

    File file = SD.open(
        _playlists[_currentPlaylist].path);

    if (!file)
        return false;

    char line[MAX_LINE_LENGTH];

    uint16_t current = 0;

    while (file.available())
    {
        size_t len =
            file.readBytesUntil(
                '\n',
                line,
                sizeof(line) - 1);

        line[len] = 0;

        Utils::stripLineEnding(line);
        Utils::trim(line);

        if (line[0] == 0)
            continue;

        if (line[0] == '#')
            continue;

        if (current == wanted)
        {
            constexpr const char PREFIX[] = "/media/music";
            constexpr size_t PREFIX_LEN = sizeof(PREFIX) - 1;

            if (strncmp(line, PREFIX, PREFIX_LEN) == 0)
            {
                Utils::safeCopy(
                    path,
                    line + PREFIX_LEN,
                    size);

                if (path[0] == '\0')
                {
                    Utils::safeCopy(path, "/", size);
                }
            }
            else
            {
                Utils::safeCopy(
                    path,
                    line,
                    size);
            }

            file.close();
            return true;
        }

        ++current;
    }

    file.close();

    return false;
}

uint16_t PlaylistManager::playlistCount() const
{
    return _playlistCount;
}

const PlaylistManager::PlaylistEntry*
PlaylistManager::playlist(uint16_t index) const
{
    if (index >= _playlistCount)
        return nullptr;

    return &_playlists[index];
}

uint16_t PlaylistManager::trackCount() const
{
    return _trackCount;
}

uint16_t PlaylistManager::currentPlaylistIndex() const
{
    return _currentPlaylist;
}