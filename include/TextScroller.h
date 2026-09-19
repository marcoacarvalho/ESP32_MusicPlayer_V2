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

#ifndef TEXTSCROLLER_H
#define TEXTSCROLLER_H

#include <Arduino.h>

class TextScroller
{
public:
    // Pixels of blank space between repeats while scrolling. Must match
    // the repeat spacing used by the renderer (DisplayManager::drawTextLine).
    // Sized for size-2 text (12 px/glyph) so the repeat copy reads as a
    // clear restart instead of crowding the tail of the first pass.
    static constexpr uint8_t GAP_PIXELS = 60;

    TextScroller();

    void begin(uint16_t visiblePixels);

    void setText(const char* text, uint16_t textWidthPixels);

    void reset();

    void update();

    int16_t offset() const;

    bool isScrolling() const;

private:
    static constexpr uint16_t START_DELAY_MS = 1000;
    static constexpr uint16_t STEP_INTERVAL_MS = 40;
    static constexpr uint8_t STEP_PIXELS = 1;

    char _text[129];

    uint16_t _visibleWidth;
    uint16_t _textWidth;

    int16_t _offset;

    bool _scrolling;

    uint32_t _lastStep;
    uint32_t _pauseStart;
};

#endif // TEXTSCROLLER_H