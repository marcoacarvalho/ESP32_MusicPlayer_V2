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

#include "AudioPlayer.h"

#include <SD.h>
#include <string.h>

#include "Utils.h"

// Fixed digital preamp (+17 dB) applied in the PCM callback. Compensates for
// driving passive line-in headphones at the DAC's 2.1 Vrms ceiling so that
// normal listening no longer needs max volume. Folded into the same gain
// factor as ReplayGain; clips at full scale rather than distorting.
static constexpr float kPreampLinear = 7.1f;

AudioPlayer* AudioPlayer::s_instance = nullptr;

AudioPlayer::AudioPlayer()
    : _state(PlayerState::Stopped),
      _eof(false),
      _volume(DEFAULT_VOLUME)
{
    _title[0] = '\0';
    _artist[0] = '\0';
}

bool AudioPlayer::begin()
{
    s_instance = this;

    bool ok = _audio.setPinout(
        PIN_I2S_BCLK,
        PIN_I2S_LRC,
        PIN_I2S_DOUT);

    _audio.setPCMCallback(pcmCallback);

    setVolume(_volume);

    return true;
}

void AudioPlayer::pcmCallback(int16_t sample[2])
{
    AudioPlayer* ap = AudioPlayer::instance();

    if (!ap)
        return;

    const float g = ap->_replayGain * kPreampLinear;

    const float inPeak = (float)max(abs(sample[0]), abs(sample[1])) / 32767.0f;

    int32_t left  = (int32_t)(sample[0] * g);
    int32_t right = (int32_t)(sample[1] * g);

    if (left > 32767) left = 32767;
    if (left < -32768) left = -32768;

    if (right > 32767) right = 32767;
    if (right < -32768) right = -32768;

    sample[0] = left;
    sample[1] = right;

    // Temporary diagnostic peak tracking, decayed so it reads fresh peaks.
    const float outPeak = (float)max(abs(left), abs(right)) / 32767.0f;

    ap->_pkIn  = max(ap->_pkIn  * 0.999f, inPeak);
    ap->_pkOut = max(ap->_pkOut * 0.999f, outPeak);
    ap->_cbGain = g;
}

void AudioPlayer::update()
{
    _audio.loop();

    // Decoder errors make the library stop internally without firing
    // the EOF callback; surface that as end-of-track so playback
    // continues with the next file instead of getting stuck.
    if (_state == PlayerState::Playing && !_audio.isRunning())
    {
        _state = PlayerState::Stopped;
        _eof = true;
    }
}

bool AudioPlayer::play(const char* path)
{
    if (path == nullptr || path[0] == '\0')
    {
        return false;
    }

    _replayGain = 1.0f;
    _latchedBitrate = 0;

    _audio.stopSong();

    _eof = false;
    _title[0] = '\0';
    _artist[0] = '\0';
    _album[0] = '\0';
    _ext[0] = '\0';

    if (!_audio.connecttoFS(SD, path))
    {
        // Distinguish "FatFS cannot see the file" from a decode failure.
        File probe = SD.open(path, FILE_READ);

        Serial.printf("[Play] connecttoFS failed: %s (exists=%d open=%d)\n",
                      path,
                      SD.exists(path) ? 1 : 0,
                      probe ? 1 : 0);

        if (probe)
            probe.close();

        _state = PlayerState::Stopped;
        return false;
    }

    // Extension decides how quality is reported (bit depth vs bitrate).
    const char* dot = strrchr(path, '.');

    if (dot && strlen(dot + 1) < sizeof(_ext))
    {
        size_t i = 0;

        for (; dot[1 + i] != '\0'; ++i)
            _ext[i] = toupper(dot[1 + i]);

        _ext[i] = '\0';
    }


    _state = PlayerState::Playing;
    return true;
}

void AudioPlayer::stop()
{
    _audio.stopSong();
    _state = PlayerState::Stopped;
    _eof = false;
}

void AudioPlayer::pause()
{
    if (_state != PlayerState::Playing)
    {
        return;
    }

    _audio.pauseResume();
    _state = PlayerState::Paused;
}

void AudioPlayer::resume()
{
    if (_state != PlayerState::Paused)
    {
        return;
    }

    _audio.pauseResume();
    _state = PlayerState::Playing;
}

void AudioPlayer::setVolume(uint8_t volume)
{
    _volume = Utils::clamp<uint8_t>(volume, MIN_VOLUME, MAX_VOLUME);

    // UI percent -> internal decoder step (step 21 = unity gain).
    _audio.setVolume(
        static_cast<uint8_t>(
            _volume * DECODER_VOLUME_STEPS / MAX_VOLUME));
}

uint8_t AudioPlayer::volume() const
{
    return _volume;
}

bool AudioPlayer::isPlaying() const
{
    return _state == PlayerState::Playing;
}

bool AudioPlayer::isPaused() const
{
    return _state == PlayerState::Paused;
}

bool AudioPlayer::isStopped() const
{
    return _state == PlayerState::Stopped;
}

bool AudioPlayer::eof() const
{
    return _eof;
}

void AudioPlayer::clearEof()
{
    _eof = false;
}

bool AudioPlayer::setTimeOffset(int sec)
{
    return _audio.setTimeOffset(sec);
}

uint32_t AudioPlayer::currentTime()
{
    return _audio.getAudioCurrentTime();
}

uint32_t AudioPlayer::totalTime()
{
    return _audio.getAudioFileDuration();
}

const char* AudioPlayer::title() const
{
    return _title;
}

const char* AudioPlayer::artist() const
{
    return _artist;
}

const char* AudioPlayer::album() const
{
    return _album;
}

const char* AudioPlayer::codec() const
{
    return _ext;
}

void AudioPlayer::qualityInfo(char* out, size_t size)
{
    if (size == 0)
        return;

    out[0] = '\0';

    const bool lossless =
        strcmp(_ext, "FLAC") == 0 ||
        strcmp(_ext, "WAV") == 0 ||
        strcmp(_ext, "AIFF") == 0;

    const uint32_t sampleRate = _audio.getSampleRate();
    const uint8_t bitsPerSample = _audio.getBitsPerSample();
    const uint32_t bitRate = _audio.getBitRate();

    size_t used = 0;

    if (lossless)
    {
        if (sampleRate > 0 && used < size)
            used += snprintf(out + used, size - used,
                             "%lu.%lukHz",
                             static_cast<unsigned long>(sampleRate / 1000),
                             static_cast<unsigned long>((sampleRate % 1000) / 100));

        if (bitsPerSample > 0 && used < size)
            snprintf(out + used, size - used,
                     " %ubit",
                     static_cast<unsigned>(bitsPerSample));
    }
    else if (bitRate > 0 && used < size)
    {
        // VBR: the decoder reports the current frame's bitrate, which
        // jitters frame by frame. Show one latched value per track so the
        // quality text doesn't change (and redraw) constantly.
        if (_latchedBitrate == 0)
            _latchedBitrate = bitRate;

        snprintf(out + used, size - used,
                 "%lukbps",
                 static_cast<unsigned long>((_latchedBitrate + 500) / 1000));
    }
}

void AudioPlayer::onTitle(const char* title)
{
    Utils::asciiSafe(_title,
                     title ? title : "",
                     sizeof(_title));
}

void AudioPlayer::onArtist(const char* artist)
{
    Utils::asciiSafe(_artist,
                     artist ? artist : "",
                     sizeof(_artist));
}

void AudioPlayer::onAlbum(const char* album)
{
    Utils::asciiSafe(_album,
                     album ? album : "",
                     sizeof(_album));
}

void AudioPlayer::onEof()
{
    _eof = true;
    _state = PlayerState::Stopped;
}

AudioPlayer* AudioPlayer::instance()
{
    return s_instance;
}

// -----------------------------------------------------------------------------
// Audio library callbacks
// -----------------------------------------------------------------------------

void audio_info(const char* info)
{
    if (!info)
        return;

    if (strstr(info, "error") ||
        strstr(info, "Error") ||
        strstr(info, "ERROR") ||
        strstr(info, "Failed") ||
        strstr(info, "failed"))
    {
        Serial.print("Audio: ");
        Serial.println(info);
    }
}

void audio_showstreamtitle(const char* info)
{

    if (AudioPlayer::instance())
        AudioPlayer::instance()->onTitle(info);
}

void audio_showstreamartist(const char* info)
{

    if (AudioPlayer::instance())
        AudioPlayer::instance()->onArtist(info);
}

void audio_id3data(const char* info)
{
    if (!AudioPlayer::instance() || !info)
        return;

    // The decoder reports tags as "Title: x" / "Artist: y" (and ID3v2.2
    // as "TT2"-style names), so compare case-insensitively.
    if (strncasecmp(info, "TITLE: ", 7) == 0)
    {
        AudioPlayer::instance()->onTitle(info + 7);
    }
    else if (strncasecmp(info, "ARTIST: ", 8) == 0)
    {
        AudioPlayer::instance()->onArtist(info + 8);
    }
    else if (strncasecmp(info, "ALBUM: ", 7) == 0)
    {
        AudioPlayer::instance()->onAlbum(info + 7);
    }

    static const char* rg = "REPLAYGAIN_TRACK_GAIN: ";

    if (strncmp(info, rg, strlen(rg)) == 0)
    {
        float gain = atof(info + strlen(rg));


        AudioPlayer::instance()->setReplayGainDb(gain);
    }
}

void audio_eof_mp3(const char*)
{
    if (AudioPlayer::instance() != nullptr)
    {
        AudioPlayer::instance()->onEof();
    }
}

void AudioPlayer::setReplayGainDb(float db)
{
    _replayGain = powf(10.0f, db / 20.0f);

}