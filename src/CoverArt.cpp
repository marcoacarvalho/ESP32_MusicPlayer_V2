#include "CoverArt.h"

#include <Arduino.h>
#include <JPEGDEC.h>
#include <SD.h>
#include <esp_heap_caps.h>
#include <string.h>

namespace
{
    // FLAC metadata block carrying an embedded image.
    constexpr uint8_t FLAC_BLOCK_PICTURE = 6;

    // Refuse absurdly large embedded images (PSRAM is 8 MB).
    constexpr uint32_t MAX_COVER_BYTES = 2u * 1024u * 1024u;

    // Decoder state shared with the JPEG draw callback.
    GFXcanvas16* s_target = nullptr;

    int16_t s_scaledW;
    int16_t s_scaledH;

    int16_t s_targetW;
    int16_t s_targetH;
    int16_t s_offX;
    int16_t s_offY;

    // Nearest-neighbour source sample per destination column/row.
    uint16_t s_colMap[CoverArt::WIDTH];
    uint16_t s_rowMap[CoverArt::HEIGHT];

    // Static: the decoder embeds several KB of working buffers that would
    // otherwise overflow the Arduino loop task stack.
    JPEGDEC s_jpeg;

    // Walks the JPEG marker chain and returns the SOF marker byte
    // (0xC0/0xC1 = baseline), or 0 if none is found.
    uint8_t jpegSofType(const uint8_t* data, uint32_t len)
    {
        if (len < 4 || data[0] != 0xFF || data[1] != 0xD8)
            return 0;

        uint32_t i = 2;

        while (i + 3 < len && data[i] == 0xFF)
        {
            const uint8_t m = data[i + 1];

            if (m == 0x00 || m == 0xFF)
            {
                ++i;
                continue;
            }

            if (m >= 0xC0 && m <= 0xCF &&
                m != 0xC4 && m != 0xC8 && m != 0xCC)
                return m;

            if ((m >= 0xD0 && m <= 0xD9) || m == 0x01)
            {
                i += 2;
                continue;
            }

            const uint32_t segLen =
                (static_cast<uint32_t>(data[i + 2]) << 8) | data[i + 3];

            if (segLen < 2)
                return 0;

            i += 2 + segLen;
        }

        return 0;
    }

    void buildMaps(int srcW, int srcH)
    {
        s_scaledW = srcW;
        s_scaledH = srcH;

        // Fit the image inside the frame, preserving aspect ratio.
        if (static_cast<int64_t>(srcW) * CoverArt::HEIGHT >=
            static_cast<int64_t>(srcH) * CoverArt::WIDTH)
        {
            s_targetW = CoverArt::WIDTH;
            s_targetH = max(1, static_cast<int>(
                static_cast<int64_t>(srcH) * CoverArt::WIDTH / srcW));
        }
        else
        {
            s_targetH = CoverArt::HEIGHT;
            s_targetW = max(1, static_cast<int>(
                static_cast<int64_t>(srcW) * CoverArt::HEIGHT / srcH));
        }

        s_offX = (CoverArt::WIDTH - s_targetW) / 2;
        s_offY = (CoverArt::HEIGHT - s_targetH) / 2;

        for (int tx = 0; tx < s_targetW; ++tx)
        {
            const int sx =
                ((2 * tx + 1) * srcW) / (2 * s_targetW);

            s_colMap[tx] = static_cast<uint16_t>(
                sx < 0 ? 0 : (sx >= srcW ? srcW - 1 : sx));
        }

        for (int ty = 0; ty < s_targetH; ++ty)
        {
            const int sy =
                ((2 * ty + 1) * srcH) / (2 * s_targetH);

            s_rowMap[ty] = static_cast<uint16_t>(
                sy < 0 ? 0 : (sy >= srcH ? srcH - 1 : sy));
        }
    }

    int jpegDrawBlock(JPEGDRAW* draw)
    {
        auto* canvas = s_target;

        if (!canvas || !draw->pPixels)
            return 0;

        uint16_t* dstBase = canvas->getBuffer();

        for (int ly = 0; ly < draw->iHeight; ++ly)
        {
            const int sy = draw->y + ly;

            if (sy < 0 || sy >= s_scaledH)
                continue;

            const uint16_t* srcRow =
                draw->pPixels +
                static_cast<size_t>(ly) * draw->iWidth;

            for (int ty = 0; ty < s_targetH; ++ty)
            {
                if (s_rowMap[ty] != sy)
                    continue;

                uint16_t* dstRow = dstBase +
                    static_cast<size_t>(ty + s_offY) * CoverArt::WIDTH;

                for (int tx = 0; tx < s_targetW; ++tx)
                    dstRow[tx + s_offX] = srcRow[s_colMap[tx]];
            }
        }

        return 1;
    }
}

CoverArt::CoverArt() :
    _canvas(WIDTH, HEIGHT),
    _valid(false)
{
}

bool CoverArt::load(const char* audioPath)
{
    _valid = false;

    uint32_t offset = 0;
    uint32_t length = 0;

    if (!audioPath || !extractPicture(audioPath, offset, length))
        return false;

    uint8_t* data = static_cast<uint8_t*>(
        heap_caps_malloc(length, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));

    if (!data)
        return false;

    bool readOk = false;

    File f = SD.open(audioPath);

    if (f)
    {
        readOk = f.seek(offset) &&
                 f.read(data, length) == static_cast<int>(length);
        f.close();
    }

    if (!readOk)
    {
        free(data);
        return false;
    }

    // JPEGDEC only handles baseline; reject progressive or broken data
    // with a log instead of a silent decode failure.
    const uint8_t sof = jpegSofType(data, length);

    if (sof == 0 || sof > 0xC1)
    {
        Serial.printf("[CoverArt] unsupported JPEG (SOF 0x%02X): %s\n",
                      sof, audioPath);
        free(data);
        return false;
    }

    int decoded = 0;

    s_target = &_canvas;

    if (s_jpeg.openRAM(data, static_cast<int>(length), jpegDrawBlock))
    {
        const int w = s_jpeg.getWidth();
        const int h = s_jpeg.getHeight();

        if (w > 0 && h > 0)
        {
            // Pick the least lossy hardware scale whose output is still
            // at least one frame wide; nearest-neighbour resampling then
            // finishes the job.
            const int maxDim = max(w, h);
            int shift = 0;

            while (shift < 3 && (maxDim >> (shift + 1)) >= WIDTH)
                ++shift;

            const int options =
                shift == 0 ? 0 :
                shift == 1 ? JPEG_SCALE_HALF :
                shift == 2 ? JPEG_SCALE_QUARTER : JPEG_SCALE_EIGHTH;

            buildMaps(w >> shift, h >> shift);

            _canvas.fillScreen(0);

            decoded = s_jpeg.decode(0, 0, options);
        }

        s_jpeg.close();
    }

    s_target = nullptr;
    free(data);

    _valid = (decoded == 1);

    return _valid;
}

bool CoverArt::valid() const
{
    return _valid;
}

const GFXcanvas16& CoverArt::canvas() const
{
    return _canvas;
}

bool CoverArt::extractPicture(const char* path,
                              uint32_t& dataOffset,
                              uint32_t& dataLength) const
{
    File f = SD.open(path);

    if (!f)
        return false;

    bool found = false;

    char magic[4];

    if (f.read(reinterpret_cast<uint8_t*>(magic), 4) == 4)
    {
        // Some taggers prepend an ID3v2 chunk before the FLAC stream;
        // skip it so the "fLaC" magic can be found.
        uint32_t pos = 0;

        if (memcmp(magic, "ID3", 3) == 0)
        {
            uint8_t sizeBytes[4];

            // Syncsafe size occupies bytes 6..9 of the tag header.
            if (!f.seek(6) || f.read(sizeBytes, 4) != 4)
            {
                f.close();
                return false;
            }

            const uint32_t tagSize =
                ((static_cast<uint32_t>(sizeBytes[0]) & 0x7F) << 21) |
                ((static_cast<uint32_t>(sizeBytes[1]) & 0x7F) << 14) |
                ((static_cast<uint32_t>(sizeBytes[2]) & 0x7F) << 7) |
                (static_cast<uint32_t>(sizeBytes[3]) & 0x7F);

            pos = 10 + tagSize;

            if (!f.seek(pos))
            {
                f.close();
                return false;
            }

            if (f.read(reinterpret_cast<uint8_t*>(magic), 4) != 4)
            {
                f.close();
                return false;
            }
        }

        if (memcmp(magic, "fLaC", 4) == 0)
        {
        bool last = false;

        // Prefer a dedicated front cover (picture type 3); any other
        // usable picture is kept as fallback.
        bool haveFallback = false;
        uint32_t fallbackOffset = 0;
        uint32_t fallbackLength = 0;

        while (!last && f.available())
        {
            uint8_t header[4];

            if (f.read(header, 4) != 4)
                break;

            last = (header[0] & 0x80) != 0;
            const uint8_t type = header[0] & 0x7F;
            const uint32_t blockLen =
                (static_cast<uint32_t>(header[1]) << 16) |
                (static_cast<uint32_t>(header[2]) << 8) |
                header[3];

            if (type != FLAC_BLOCK_PICTURE)
            {
                if (!f.seek(f.position() + blockLen))
                    break;

                continue;
            }

            auto readU32 = [&f]() -> uint32_t
            {
                uint8_t b[4];

                if (f.read(b, 4) != 4)
                    return 0;

                return (static_cast<uint32_t>(b[0]) << 24) |
                       (static_cast<uint32_t>(b[1]) << 16) |
                       (static_cast<uint32_t>(b[2]) << 8) | b[3];
            };

            const uint32_t picType = readU32();

            char mime[32] = {0};
            const uint32_t rawMimeLen = readU32();
            const uint32_t mimeLen =
                min<uint32_t>(rawMimeLen, sizeof(mime) - 1);

            if (mimeLen > 0 && f.read(reinterpret_cast<uint8_t*>(mime), mimeLen) != mimeLen)
                break;

            const uint32_t descLen = readU32();

            if (!f.seek(f.position() + descLen))
                break;

            /* width, height, depth, colors */
            readU32();
            readU32();
            readU32();
            readU32();

            const uint32_t imgLen = readU32();
            const uint32_t imgOff = f.position();

            const bool isJpeg =
                strcasecmp(mime, "image/jpeg") == 0 ||
                strcasecmp(mime, "image/jpg") == 0;

            const bool usable =
                isJpeg &&
                imgLen > 0 &&
                imgLen <= MAX_COVER_BYTES &&
                imgOff <= f.size() &&
                imgLen <= f.size() - imgOff;

            if (usable)
            {
                if (picType == 3)
                {
                    dataOffset = imgOff;
                    dataLength = imgLen;
                    found = true;
                }
                else if (!haveFallback)
                {
                    fallbackOffset = imgOff;
                    fallbackLength = imgLen;
                    haveFallback = true;
                }
            }

            if (found || last)
                break;

            if (!f.seek(imgOff + imgLen))
                break;
        }

        if (!found && haveFallback)
        {
            dataOffset = fallbackOffset;
            dataLength = fallbackLength;
            found = true;
        }
        }
    }

    f.close();

    return found;
}