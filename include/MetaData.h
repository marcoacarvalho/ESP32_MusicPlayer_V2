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
