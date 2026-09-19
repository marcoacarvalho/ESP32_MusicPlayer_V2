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

#ifndef METADATA_H
#define METADATA_H

#include <stddef.h>

// Tags extracted from a FLAC Vorbis-comment metadata block.
struct FlacTags
{
    char title[128];
    char artist[128];
    char album[128];
    float replayGainDb;
    bool hasReplayGain;
};

// Extracts FLAC Vorbis-comment tags (TITLE, ARTIST, ALBUM,
// REPLAYGAIN_TRACK_GAIN) from an audio file that may carry an ID3v2
// header before the "fLaC" magic. The audio library no longer parses
// this block itself (its substring scan corrupted names like ALBUM
// inside ALBUMARTIST), so this is the single source for FLAC tags.
class MetaData
{
public:
    bool extract(const char* path, FlacTags& out) const;
};

#endif // METADATA_H
