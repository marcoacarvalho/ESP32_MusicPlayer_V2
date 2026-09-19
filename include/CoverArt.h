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

#ifndef COVERART_H
#define COVERART_H

#include <Arduino.h>
#include <Adafruit_GFX.h>

// Extracts an embedded front-cover JPEG from a FLAC file and renders it
// into an internal framebuffer matching the album frame on screen.
class CoverArt
{
public:
    // Interior size of the album frame on screen (frame border excluded).
    static constexpr uint16_t WIDTH = 118;
    static constexpr uint16_t HEIGHT = 118;

    CoverArt();

    // Parses the audio file for an embedded picture. Returns true when a
    // usable cover was rendered into the canvas.
    bool load(const char* audioPath);

    bool valid() const;

    const GFXcanvas16& canvas() const;

private:
    bool extractPicture(const char* path,
                        uint32_t& dataOffset,
                        uint32_t& dataLength) const;

    GFXcanvas16 _canvas;
    bool _valid;
};

#endif // COVERART_H
