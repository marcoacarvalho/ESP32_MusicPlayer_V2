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

#include "TextScroller.h"

#include <string.h>

TextScroller::TextScroller()
    : _visibleWidth(0),
      _textWidth(0),
      _offset(0),
      _scrolling(false),
      _lastStep(0),
      _pauseStart(0)
{
    _text[0] = '\0';
}

void TextScroller::begin(uint16_t visiblePixels)
{
    _visibleWidth = visiblePixels;
    reset();
}

void TextScroller::setText(const char* text, uint16_t textWidthPixels)
{
    if (text == nullptr)
    {
        _text[0] = '\0';
    }
    else
    {
        strncpy(_text, text, sizeof(_text) - 1);
        _text[sizeof(_text) - 1] = '\0';
    }

    _textWidth = textWidthPixels;
    reset();
}

void TextScroller::reset()
{
    _offset = 0;
    _lastStep = millis();
    _pauseStart = millis();
    _scrolling = (_textWidth > _visibleWidth);
}

void TextScroller::update()
{
    if (!_scrolling)
        return;

    const uint32_t now = millis();

    if (_offset == 0 && (now - _pauseStart) < START_DELAY_MS)
        return;

    if ((now - _lastStep) < STEP_INTERVAL_MS)
        return;

    _lastStep = now;
    _offset += STEP_PIXELS;

    const int16_t limit = static_cast<int16_t>(_textWidth + GAP_PIXELS);

    if (_offset >= limit)
    {
        _offset = 0;
        _pauseStart = now;
    }
}

int16_t TextScroller::offset() const
{
    return _offset;
}

bool TextScroller::isScrolling() const
{
    return _scrolling;
}