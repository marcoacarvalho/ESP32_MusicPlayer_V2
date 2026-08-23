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