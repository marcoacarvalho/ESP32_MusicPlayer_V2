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

#include "SettingsManager.h"

#include "Utils.h"

SettingsManager::SettingsManager()
    : _volume(DEFAULT_VOLUME),
      _playlistIndex(0),
      _trackIndex(0),
      _repeatMode(RepeatMode::None)
{
}

bool SettingsManager::begin()
{
    return _preferences.begin(PREF_NAMESPACE, false);
}

void SettingsManager::end()
{
    _preferences.end();
}

void SettingsManager::load()
{
    // Volume is stored as percent since the 0-100 remap. Devices
    // upgraded from firmware with the old 0-21 scale are migrated once:
    // their legacy step value converts to the nearest percent.
    if (_preferences.isKey(PREF_VOL_PERCENT))
    {
        _volume = Utils::clamp<uint8_t>(
            _preferences.getUChar(PREF_VOL_PERCENT, DEFAULT_VOLUME),
            MIN_VOLUME,
            MAX_VOLUME);
    }
    else if (_preferences.isKey(PREF_VOLUME))
    {
        uint8_t step = _preferences.getUChar(
            PREF_VOLUME,
            DECODER_VOLUME_STEPS);

        if (step > DECODER_VOLUME_STEPS)
            step = DECODER_VOLUME_STEPS;

        _volume = static_cast<uint8_t>(
            (step * MAX_VOLUME + DECODER_VOLUME_STEPS / 2) /
            DECODER_VOLUME_STEPS);
    }
    else
    {
        _volume = DEFAULT_VOLUME;
    }

    _playlistIndex = _preferences.getUShort(PREF_PLAYLIST, 0);
    _trackIndex = _preferences.getUShort(PREF_TRACK, 0);
    _trackPosition = _preferences.getUInt(PREF_TRACK_POSITION, 0);

    uint8_t mode = _preferences.getUChar(
        PREF_REPEAT_MODE,
        static_cast<uint8_t>(RepeatMode::None));

    if (mode <= static_cast<uint8_t>(RepeatMode::ShuffleAll))
        _repeatMode = static_cast<RepeatMode>(mode);
    else
        _repeatMode = RepeatMode::None;
}

void SettingsManager::save()
{
    _preferences.putUChar(PREF_VOL_PERCENT, _volume);
    _preferences.putUShort(PREF_PLAYLIST, _playlistIndex);
    _preferences.putUShort(PREF_TRACK, _trackIndex);
    _preferences.putUChar(
        PREF_REPEAT_MODE,
        static_cast<uint8_t>(_repeatMode));
    _preferences.putUInt(PREF_TRACK_POSITION, _trackPosition);
}

void SettingsManager::setVolume(uint8_t volume)
{
    _volume = Utils::clamp<uint8_t>(
        volume,
        MIN_VOLUME,
        MAX_VOLUME);
}

uint8_t SettingsManager::volume() const
{
    return _volume;
}

void SettingsManager::setPlaylistIndex(uint16_t index)
{
    _playlistIndex = index;
}

uint16_t SettingsManager::playlistIndex() const
{
    return _playlistIndex;
}

void SettingsManager::setTrackIndex(uint16_t index)
{
    _trackIndex = index;
}

uint16_t SettingsManager::trackIndex() const
{
    return _trackIndex;
}

void SettingsManager::setRepeatMode(RepeatMode mode)
{
    _repeatMode = mode;
}

RepeatMode SettingsManager::repeatMode() const
{
    return _repeatMode;
}

void SettingsManager::setTrackPosition(uint32_t position)
{
    _trackPosition = position;
}

uint32_t SettingsManager::trackPosition() const
{
    return _trackPosition;
}

void SettingsManager::savePosition()
{
    _preferences.putUInt(PREF_TRACK_POSITION, _trackPosition);
}