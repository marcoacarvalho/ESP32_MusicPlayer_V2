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

#ifndef SETTINGSMANAGER_H
#define SETTINGSMANAGER_H

#include <Arduino.h>
#include <Preferences.h>

#include "Globals.h"

class SettingsManager
{
public:
    SettingsManager();

    bool begin();
    void end();

    void load();
    void save();

    void setVolume(uint8_t volume);
    uint8_t volume() const;

    void setPlaylistIndex(uint16_t index);
    uint16_t playlistIndex() const;

    void setTrackIndex(uint16_t index);
    uint16_t trackIndex() const;

    void setRepeatMode(RepeatMode mode);
    RepeatMode repeatMode() const;

    void setTrackPosition(uint32_t position);
    uint32_t trackPosition() const;

    // Write only the position key without touching volume/track/playlist.
    void savePosition();

private:
    Preferences _preferences;

    uint8_t _volume;
    uint16_t _playlistIndex;
    uint16_t _trackIndex;
    RepeatMode _repeatMode;
    uint32_t _trackPosition;
};

#endif