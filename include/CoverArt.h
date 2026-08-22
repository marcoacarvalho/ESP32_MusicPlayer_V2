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
