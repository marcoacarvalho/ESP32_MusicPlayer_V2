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

#include "MetaData.h"

#include <SD.h>
#include <esp_heap_caps.h>

#include "Utils.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

namespace
{
    // FLAC metadata block carrying the Vorbis comment.
    constexpr uint8_t FLAC_BLOCK_VORBIS = 4;

    // Upper bound for the comment block we are willing to buffer.
    constexpr uint32_t MAX_COMMENT_BLOCK = 64u * 1024u;

    // Copies a tag value as display-safe ASCII (Unicode folded/dropped).
    void copyTag(char* dst, size_t size, const char* src, size_t len)
    {
        Utils::asciiSafeN(dst, src, size, len);
    }

    bool nameEquals(const char* entry,
                    size_t nameLen,
                    const char* name)
    {
        if (strlen(name) != nameLen)
            return false;

        for (size_t i = 0; i < nameLen; ++i)
        {
            if (tolower(static_cast<unsigned char>(entry[i])) !=
                tolower(static_cast<unsigned char>(name[i])))
            {
                return false;
            }
        }

        return true;
    }
}

bool MetaData::extract(const char* path, FlacTags& out) const
{
    out.title[0] = '\0';
    out.artist[0] = '\0';
    out.album[0] = '\0';
    out.replayGainDb = 0.0f;
    out.hasReplayGain = false;

    File f = SD.open(path);

    if (!f)
        return false;

    uint8_t magic[4] = {0};

    // Files may carry a 10-byte ID3v2 header before the fLaC magic;
    // its size field is synchsafe (7 bits per byte).
    if (f.read(magic, 3) == 3 && memcmp(magic, "ID3", 3) == 0)
    {
        uint8_t rest[7];

        if (f.read(rest, sizeof(rest)) != sizeof(rest))
        {
            f.close();
            return false;
        }

        const uint32_t id3Size =
            ((static_cast<uint32_t>(rest[3]) & 0x7F) << 21) |
            ((static_cast<uint32_t>(rest[4]) & 0x7F) << 14) |
            ((static_cast<uint32_t>(rest[5]) & 0x7F) << 7) |
            (static_cast<uint32_t>(rest[6]) & 0x7F);

        if (!f.seek(10 + id3Size))
        {
            f.close();
            return false;
        }
    }
    else
    {
        if (!f.seek(0))
        {
            f.close();
            return false;
        }
    }

    if (f.read(magic, 4) != 4 || memcmp(magic, "fLaC", 4) != 0)
    {
        f.close();
        return false;
    }

    bool ok = false;

    for (;;)
    {
        uint8_t hdr[4];

        if (f.read(hdr, 4) != 4)
            break;

        const bool last = (hdr[0] & 0x80) != 0;
        const uint8_t type = hdr[0] & 0x7F;
        const uint32_t len =
            (static_cast<uint32_t>(hdr[1]) << 16) |
            (static_cast<uint32_t>(hdr[2]) << 8) |
            hdr[3];

        if (type == FLAC_BLOCK_VORBIS && len >= 8 && len <= MAX_COMMENT_BLOCK)
        {
            uint8_t* buf = static_cast<uint8_t*>(
                heap_caps_malloc(len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));

            if (buf && f.read(buf, len) == static_cast<int>(len))
            {
                const uint8_t* p = buf;
                const uint8_t* end = buf + len;

                auto rd32 = [&p, end](uint32_t& v) -> bool
                {
                    if (end - p < 4)
                        return false;

                    v = static_cast<uint32_t>(p[0]) |
                        (static_cast<uint32_t>(p[1]) << 8) |
                        (static_cast<uint32_t>(p[2]) << 16) |
                        (static_cast<uint32_t>(p[3]) << 24);

                    p += 4;
                    return true;
                };

                uint32_t vendorLen;

                if (rd32(vendorLen) && vendorLen <= static_cast<uint32_t>(end - p))
                {
                    p += vendorLen;

                    uint32_t count;

                    if (rd32(count) && count < 10000u)
                    {
                        for (uint32_t i = 0; i < count && p < end; ++i)
                        {
                            uint32_t l;

                            if (!rd32(l) || l > static_cast<uint32_t>(end - p))
                                break;

                            const char* entry =
                                reinterpret_cast<const char*>(p);

                            p += l;

                            const char* eq =
                                static_cast<const char*>(memchr(entry, '=', l));

                            if (!eq)
                                continue;

                            const size_t nameLen = eq - entry;
                            const char* val = eq + 1;
                            const size_t valLen = l - nameLen - 1;

                            if (nameEquals(entry, nameLen, "TITLE"))
                            {
                                copyTag(out.title, sizeof(out.title), val, valLen);
                                ok = true;
                            }
                            else if (nameEquals(entry, nameLen, "ARTIST"))
                            {
                                copyTag(out.artist, sizeof(out.artist), val, valLen);
                                ok = true;
                            }
                            else if (nameEquals(entry, nameLen, "ALBUM"))
                            {
                                copyTag(out.album, sizeof(out.album), val, valLen);
                                ok = true;
                            }
                            else if (nameEquals(entry, nameLen, "REPLAYGAIN_TRACK_GAIN"))
                            {
                                // Values look like "-6.50 dB".
                                out.replayGainDb = atof(val);
                                out.hasReplayGain = true;
                            }
                        }
                    }
                }
            }

            free(buf);

            // The comment block is the only one we need.
            break;
        }

        if (!f.seek(f.position() + len))
            break;

        if (last)
            break;
    }

    f.close();

    return ok;
}
