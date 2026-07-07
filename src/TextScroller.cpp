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