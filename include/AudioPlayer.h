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

#ifndef AUDIOPLAYER_H
#define AUDIOPLAYER_H

#include <Arduino.h>
#include <Audio.h>

#include "Globals.h"

class AudioPlayer
{
public:
    AudioPlayer();

    void setReplayGainDb(float db);

    bool begin();
    void update();

    bool play(const char* path);

    void stop();
    void pause();
    void resume();

    void setVolume(uint8_t volume);
    uint8_t volume() const;

    bool isPlaying() const;
    bool isPaused() const;
    bool isStopped() const;

    bool setTimeOffset(int sec);

    bool eof() const;
    void clearEof();

    uint32_t currentTime();
    uint32_t totalTime();

    const char* title() const;
    const char* artist() const;
    const char* album() const;

    // Codec identifier of the file currently loaded ("FLAC", "MP3", ...).
    const char* codec() const;

    // Quality summary of the file currently loaded (e.g.
    // "44.1kHz 16bit", "320kbps").
    void qualityInfo(char* out, size_t size);

    // Called from Audio library callbacks.
    void onTitle(const char* title);
    void onArtist(const char* artist);
    void onAlbum(const char* album);
    void onEof();

    // Gives the global callbacks access to the active instance.
    static AudioPlayer* instance();

    // --- Temporary preamp diagnostic (removed after resolution) ---
    // Peak sample magnitude as a fraction of full scale measured inside
    // the PCM callback at its input and after the gain is applied, plus
    // the gain value actually used.
    float pkIn() const { return _pkIn; }
    float pkOut() const { return _pkOut; }
    float cbGain() const { return _cbGain; }

private:

    static void pcmCallback(int16_t sample[2]);

    float _replayGain = 1.0f;

    float _pkIn = 0.0f;
    float _pkOut = 0.0f;
    float _cbGain = 1.0f;

    static AudioPlayer* s_instance;

    Audio _audio;

    PlayerState _state;
    bool _eof;

    uint8_t _volume;

    char _title[MAX_TITLE_LENGTH];
    char _artist[MAX_ARTIST_LENGTH];
    char _album[MAX_TITLE_LENGTH];
    char _ext[8];

    // First bitrate reported by the decoder for the current track. VBR
    // streams change it every frame; latching one value keeps the quality
    // text (and the display redraws it triggers) stable.
    uint32_t _latchedBitrate = 0;
};

// -----------------------------------------------------------------------------
// AudioI2S callback prototypes
// -----------------------------------------------------------------------------

void audio_info(const char* info);
void audio_id3data(const char* info);
void audio_showstreamtitle(const char* info);
void audio_showstreamartist(const char* info);
void audio_eof_mp3(const char* info);

#endif // AUDIOPLAYER_H