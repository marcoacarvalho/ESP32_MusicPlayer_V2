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

    // Refuse absurdly large embedded images (PSRAM is 8 MB; the
    // decoded canvas is only 118×118×2 = 28 KB regardless).
    constexpr uint32_t MAX_COVER_BYTES = 4u * 1024u * 1024u;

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

    uint32_t be32(const uint8_t* b)
    {
        return (static_cast<uint32_t>(b[0]) << 24) |
               (static_cast<uint32_t>(b[1]) << 16) |
               (static_cast<uint32_t>(b[2]) << 8) | b[3];
    }

    uint32_t syncsafe32(const uint8_t* b)
    {
        return ((static_cast<uint32_t>(b[0]) & 0x7F) << 21) |
               ((static_cast<uint32_t>(b[1]) & 0x7F) << 14) |
               ((static_cast<uint32_t>(b[2]) & 0x7F) << 7) |
               (static_cast<uint32_t>(b[3]) & 0x7F);
    }

    // Decodes an ID3v2 tag header at the current file position. On success
    // the file is left right after the 10-byte header; frameStart is where
    // frame parsing begins (past an optional extended header) and tagEnd is
    // the absolute offset just past the whole tag.
    bool id3Header(File& f, uint8_t& major,
                   uint32_t& frameStart, uint32_t& tagEnd)
    {
        // Callers may have already consumed the magic bytes.
        if (!f.seek(0))
            return false;

        uint8_t h[10];

        if (f.read(h, 10) != 10 ||
            memcmp(h, "ID3", 3) != 0 || h[3] == 0 || h[3] == 0xFF)
            return false;

        major = h[3];

        // v2.4 sizes are synchsafe; earlier revisions use plain big-endian.
        const uint32_t size = (major >= 4) ? syncsafe32(h + 6) : be32(h + 6);

        frameStart = 10;
        tagEnd = 10 + size;

        // Optional v2.4 footer mirrors the header.
        if (major >= 4 && (h[5] & 0x10))
            tagEnd += 10;

        // Extended header sits inside the tag; size semantics differ.
        if (h[5] & 0x40)
        {
            uint8_t eh[4];

            if (f.read(eh, 4) != 4)
                return false;

            frameStart += (major >= 4) ? syncsafe32(eh) : 4u + be32(eh);
        }

        return true;
    }

    // Records a candidate cover if it beats what we already have: a front
    // cover always wins, otherwise the first usable image is kept.
    void considerPicture(bool usable, bool front,
                         uint32_t off, uint32_t len,
                         uint32_t& selOff, uint32_t& selLen,
                         bool& haveFront, bool& haveFallback)
    {
        if (!usable)
            return;

        if (front)
        {
            selOff = off;
            selLen = len;
            haveFront = true;
        }
        else if (!haveFront && !haveFallback)
        {
            selOff = off;
            selLen = len;
            haveFallback = true;
        }
    }

    // Walks FLAC metadata blocks from the current position looking for
    // PICTURE blocks (prefer picture type 3).
    bool flacPictures(File& f, uint32_t& dataOffset, uint32_t& dataLength)
    {
        bool last = false;
        bool haveFront = false;
        bool haveFallback = false;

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

                return be32(b);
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

            considerPicture(usable, picType == 3, imgOff, imgLen,
                            dataOffset, dataLength, haveFront, haveFallback);

            if (haveFront || last)
                break;

            if (!f.seek(imgOff + imgLen))
                break;
        }

        return haveFront || haveFallback;
    }

    // Scans ID3v2 frames for an APIC (v2.3/v2.4) or PIC (v2.2) frame.
    bool id3Pictures(File& f, uint8_t major,
                     uint32_t frameStart, uint32_t tagEnd, uint32_t fileSize,
                     uint32_t& dataOffset, uint32_t& dataLength)
    {
        bool haveFront = false;
        bool haveFallback = false;

        uint32_t pos = frameStart;

        while (pos < tagEnd)
        {
            if (major == 2)
            {
                uint8_t fh[6];

                if (!f.seek(pos) || f.read(fh, 6) != 6 || fh[0] == 0)
                    break;

                const uint32_t fsz =
                    (static_cast<uint32_t>(fh[3]) << 16) |
                    (static_cast<uint32_t>(fh[4]) << 8) | fh[5];
                const uint32_t dp = pos + 6;

                if (fsz == 0 || dp > fileSize || fsz > fileSize - dp)
                    break;

                if (memcmp(fh, "PIC", 3) == 0)
                {
                    // PIC payload: encoding, 3-char format, type, desc, data.
                    uint8_t head[5];

                    if (f.seek(dp) && f.read(head, 5) == 5)
                    {
                        const bool isJpg =
                            memcmp(head + 1, "JPG", 3) == 0;

                        // Description follows; reuse the generic scan by
                        // pretending the format bytes were part of it.
                        uint32_t p = dp + 5;
                        const uint8_t enc = head[0];

                        if (enc == 1 || enc == 2)
                        {
                            while (p + 1 < dp + fsz)
                            {
                                uint8_t d[2];

                                if (!f.seek(p) || f.read(d, 2) != 2)
                                    break;

                                p += 2;

                                if (d[0] == 0 && d[1] == 0)
                                    break;
                            }
                        }
                        else
                        {
                            while (p < dp + fsz)
                            {
                                uint8_t c;

                                if (!f.seek(p) || f.read(&c, 1) != 1)
                                    break;

                                ++p;

                                if (c == 0)
                                    break;
                            }
                        }

                        if (p < dp + fsz)
                        {
                            const uint32_t len = dp + fsz - p;

                            considerPicture(
                                isJpg && len > 0 &&
                                    len <= MAX_COVER_BYTES &&
                                    p + len <= fileSize,
                                head[4] == 3, p, len,
                                dataOffset, dataLength,
                                haveFront, haveFallback);
                        }
                    }
                }

                if (haveFront)
                    break;

                pos = dp + fsz;
                continue;
            }

            uint8_t fh[10];

            if (!f.seek(pos) || f.read(fh, 10) != 10 || fh[0] == 0)
                break;

            const uint32_t fsz = (major >= 4) ? syncsafe32(fh + 4) : be32(fh + 4);
            const uint32_t dp = pos + 10;

            if (fsz == 0 || dp > fileSize || fsz > fileSize - dp)
                break;

            if (memcmp(fh, "APIC", 4) == 0)
            {
                const uint32_t de = dp + fsz;
                uint8_t enc;

                if (f.seek(dp) && f.read(&enc, 1) == 1)
                {
                    uint32_t p = dp + 1;

                    // MIME type: null-terminated Latin-1.
                    char mime[16] = {0};
                    uint32_t m = 0;

                    while (p < de && m < sizeof(mime) - 1)
                    {
                        uint8_t c;

                        if (!f.seek(p++) || f.read(&c, 1) != 1)
                            break;

                        if (c == 0)
                            break;

                        mime[m++] = static_cast<char>(c);
                    }

                    const bool isJpeg =
                        strcasecmp(mime, "image/jpeg") == 0 ||
                        strcasecmp(mime, "image/jpg") == 0;

                    uint8_t picType = 0;

                    if (f.seek(p) && f.read(&picType, 1) == 1)
                    {
                        ++p;

                        // Description: UTF-16 ends with 00 00, else 00.
                        if (enc == 1 || enc == 2)
                        {
                            while (p + 1 < de)
                            {
                                uint8_t d[2];

                                if (!f.seek(p) || f.read(d, 2) != 2)
                                    break;

                                p += 2;

                                if (d[0] == 0 && d[1] == 0)
                                    break;
                            }
                        }
                        else
                        {
                            while (p < de)
                            {
                                uint8_t c;

                                if (!f.seek(p++) || f.read(&c, 1) != 1)
                                    break;

                                if (c == 0)
                                    break;
                            }
                        }

                        if (p < de)
                        {
                            const uint32_t len = de - p;

                            considerPicture(
                                isJpeg && len > 0 &&
                                    len <= MAX_COVER_BYTES &&
                                    p + len <= fileSize,
                                picType == 3, p, len,
                                dataOffset, dataLength,
                                haveFront, haveFallback);
                        }
                    }
                }
            }

            if (haveFront)
                break;

            pos = dp + fsz;
        }

        return haveFront || haveFallback;
    }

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
        if (memcmp(magic, "ID3", 3) == 0)
        {
            uint8_t major;
            uint32_t frameStart;
            uint32_t tagEnd;

            // MP3 files (and FLACs with a prepended ID3v2 tag).
            if (id3Header(f, major, frameStart, tagEnd))
            {
                // v2.3 sizes are plain big-endian, but some files ship a
                // synchsafe size even though the tag claims v2.3. Try the
                // big-endian tagEnd first; if 'fLaC' does not follow it,
                // fall back to the synchsafe interpretation (which these
                // prepended-FLAC tags actually use).
                uint32_t synchsafeEnd = tagEnd;

                {
                    char h[10];

                    if (f.seek(0) && f.read(reinterpret_cast<uint8_t*>(h), 10) == 10)
                    {
                        const uint32_t sz =
                            (static_cast<uint32_t>(h[6]) << 21) |
                            (static_cast<uint32_t>(h[7]) << 14) |
                            (static_cast<uint32_t>(h[8]) << 7) |
                            h[9];

                        synchsafeEnd = 10 + sz;
                    }
                }

                bool flacAfterTag;
                uint32_t usedEnd = tagEnd;

                {
                    char post[4];
                    flacAfterTag =
                        f.seek(usedEnd) &&
                        f.read(reinterpret_cast<uint8_t*>(post), 4) == 4 &&
                        memcmp(post, "fLaC", 4) == 0;
                }

                if (!flacAfterTag && synchsafeEnd != tagEnd)
                {
                    char post[4];

                    if (f.seek(synchsafeEnd) &&
                        f.read(reinterpret_cast<uint8_t*>(post), 4) == 4 &&
                        memcmp(post, "fLaC", 4) == 0)
                    {
                        flacAfterTag = true;
                        usedEnd = synchsafeEnd;
                    }
                }

                if (flacAfterTag)
                    found = flacPictures(f, dataOffset, dataLength);
                else
                    found = id3Pictures(f, major, frameStart, usedEnd,
                                        f.size(), dataOffset, dataLength);
            }
        }
        else if (memcmp(magic, "fLaC", 4) == 0)
        {
            found = flacPictures(f, dataOffset, dataLength);
        }
    }

    f.close();

    return found;
}