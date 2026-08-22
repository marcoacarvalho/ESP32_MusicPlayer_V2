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

    bool eof() const;
    void clearEof();

    uint32_t currentTime();
    uint32_t totalTime();

    const char* title() const;
    const char* artist() const;

    // Called from Audio library callbacks.
    void onTitle(const char* title);
    void onArtist(const char* artist);
    void onEof();

    // Gives the global callbacks access to the active instance.
    static AudioPlayer* instance();

private:

    static void pcmCallback(int16_t sample[2]);

    float _replayGain = 1.0f;

    static AudioPlayer* s_instance;

    Audio _audio;

    PlayerState _state;
    bool _eof;

    uint8_t _volume;

    char _title[MAX_TITLE_LENGTH];
    char _artist[MAX_ARTIST_LENGTH];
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