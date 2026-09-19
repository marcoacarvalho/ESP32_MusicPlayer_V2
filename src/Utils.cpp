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

#include "Utils.h"

#include <ctype.h>
#include <string.h>

namespace Utils
{

int compareIgnoreCase(const char* a, const char* b)
{
    if (a == nullptr && b == nullptr)
        return 0;
    if (a == nullptr)
        return -1;
    if (b == nullptr)
        return 1;

    while (*a && *b)
    {
        const int ca = tolower(static_cast<unsigned char>(*a));
        const int cb = tolower(static_cast<unsigned char>(*b));

        if (ca != cb)
            return ca - cb;

        ++a;
        ++b;
    }

    return tolower(static_cast<unsigned char>(*a)) -
           tolower(static_cast<unsigned char>(*b));
}

bool endsWithIgnoreCase(const char* text, const char* extension)
{
    if (text == nullptr || extension == nullptr)
        return false;

    const size_t textLen = strlen(text);
    const size_t extLen  = strlen(extension);

    if (extLen > textLen)
        return false;

    return compareIgnoreCase(text + textLen - extLen, extension) == 0;
}

void trim(char* text)
{
    if (text == nullptr)
        return;

    char* start = text;

    while (*start && isspace(static_cast<unsigned char>(*start)))
        ++start;

    if (start != text)
        memmove(text, start, strlen(start) + 1);

    size_t len = strlen(text);

    while (len > 0 &&
           isspace(static_cast<unsigned char>(text[len - 1])))
    {
        text[--len] = '\0';
    }
}

void stripLineEnding(char* text)
{
    if (text == nullptr)
        return;

    size_t len = strlen(text);

    while (len > 0 &&
          (text[len - 1] == '\r' || text[len - 1] == '\n'))
    {
        text[--len] = '\0';
    }
}

void safeCopy(char* dst, const char* src, size_t dstSize)
{
    if (dst == nullptr || dstSize == 0)
        return;

    if (src == nullptr)
    {
        dst[0] = '\0';
        return;
    }

    strncpy(dst, src, dstSize - 1);
    dst[dstSize - 1] = '\0';
}

namespace
{
    struct CharMapEntry
    {
        uint32_t lo;
        uint32_t hi;
        const char* rep;
    };

    // Unicode codepoint ranges folded to ASCII. Anything not listed is
    // dropped: the built-in font has no glyphs for it and rendering its
    // raw UTF-8 bytes only produces garbage.
    const CharMapEntry CHAR_MAP[] = {
        {0x00A0, 0x00A0, " "},   // no-break space
        {0x00A1, 0x00A1, "!"},   // inverted exclamation
        {0x00BF, 0x00BF, "?"},   // inverted question mark
        {0x00C0, 0x00C5, "A"},   // À-Å
        {0x00C6, 0x00C6, "AE"},
        {0x00C7, 0x00C7, "C"},   // Ç
        {0x00C8, 0x00CB, "E"},   // È-Ë
        {0x00CC, 0x00CF, "I"},   // Ì-Ï
        {0x00D0, 0x00D0, "D"},   // Ð
        {0x00D1, 0x00D1, "N"},   // Ñ
        {0x00D2, 0x00D6, "O"},   // Ò-Ö
        {0x00D8, 0x00D8, "O"},   // Ø
        {0x00D9, 0x00DC, "U"},   // Ù-Ü
        {0x00DD, 0x00DD, "Y"},   // Ý
        {0x00DE, 0x00DE, "TH"},  // Þ
        {0x00DF, 0x00DF, "ss"},  // ß
        {0x00E0, 0x00E5, "a"},   // à-å
        {0x00E6, 0x00E6, "ae"},
        {0x00E7, 0x00E7, "c"},   // ç
        {0x00E8, 0x00EB, "e"},   // è-ë
        {0x00EC, 0x00EF, "i"},   // ì-ï
        {0x00F0, 0x00F0, "d"},   // ð
        {0x00F1, 0x00F1, "n"},   // ñ
        {0x00F2, 0x00F6, "o"},   // ò-ö
        {0x00F8, 0x00F8, "o"},   // ø
        {0x00F9, 0x00FC, "u"},   // ù-ü
        {0x00FD, 0x00FD, "y"},   // ý
        {0x00FE, 0x00FE, "th"},  // þ
        {0x00FF, 0x00FF, "y"},   // ÿ
        {0x2000, 0x200A, " "},   // general punctuation spaces
        {0x2010, 0x2015, "-"},   // hyphens, dashes, horizontal bar
        {0x2018, 0x201B, "'"},   // single quotes
        {0x201C, 0x201F, "\""},  // double quotes
        {0x2022, 0x2022, "-"},   // bullet
        {0x2026, 0x2026, "..."}, // ellipsis
        {0x2032, 0x2033, "'"},   // prime, double prime
    };

    const char* mapCodepoint(uint32_t cp)
    {
        for (const CharMapEntry& e : CHAR_MAP)
        {
            if (cp >= e.lo && cp <= e.hi)
                return e.rep;
        }

        return nullptr;
    }
}

void asciiSafe(char* dst, const char* src, size_t dstSize)
{
    asciiSafeN(dst, src, dstSize, src ? strlen(src) : 0);
}

void asciiSafeN(char* dst,
                const char* src,
                size_t dstSize,
                size_t srcLen)
{
    if (dst == nullptr || dstSize == 0)
        return;

    if (src == nullptr)
    {
        dst[0] = '\0';
        return;
    }

    size_t out = 0;
    size_t in = 0;
    const unsigned char* p =
        reinterpret_cast<const unsigned char*>(src);

    // Writes one byte; false once the destination is full. Keeps room
    // for the terminating NUL at all times.
    auto put = [&](char c) -> bool
    {
        if (out + 1 >= dstSize)
            return false;

        dst[out++] = c;
        return true;
    };

    while (in < srcLen && p[in])
    {
        const unsigned char lead = p[in];
        size_t seqLen = 0;
        uint32_t cp = 0;

        if (lead < 0x80)
        {
            // Printable ASCII passes through; other control bytes become
            // spaces so surrounding words stay separated.
            if (!put((lead >= 0x20 && lead != 0x7F)
                         ? static_cast<char>(lead)
                         : ' '))
            {
                break;
            }

            ++in;
            continue;
        }
        else if ((lead & 0xE0) == 0xC0)
        {
            seqLen = 2;
            cp = lead & 0x1F;
        }
        else if ((lead & 0xF0) == 0xE0)
        {
            seqLen = 3;
            cp = lead & 0x0F;
        }
        else if ((lead & 0xF8) == 0xF0)
        {
            seqLen = 4;
            cp = lead & 0x07;
        }
        else
        {
            // Stray continuation byte: drop it.
            ++in;
            continue;
        }

        // Truncated sequence at end of input: drop the lead byte.
        if (in + seqLen > srcLen)
        {
            ++in;
            continue;
        }

        bool valid = true;

        for (size_t i = 1; i < seqLen; ++i)
        {
            if ((p[in + i] & 0xC0) != 0x80)
            {
                valid = false;
                break;
            }

            cp = (cp << 6) | (p[in + i] & 0x3F);
        }

        if (!valid)
        {
            // Malformed sequence: drop just the lead byte and resync.
            ++in;
            continue;
        }

        in += seqLen;

        const char* rep = mapCodepoint(cp);

        if (!rep)
            continue;

        bool full = true;

        while (*rep)
        {
            if (!put(*rep++))
            {
                full = false;
                break;
            }
        }

        if (!full)
            break;
    }

    dst[out] = '\0';
}

const char* fileNameFromPath(const char* path)
{
    if (path == nullptr)
        return "";

    const char* slash = strrchr(path, '/');

    return (slash != nullptr) ? slash + 1 : path;
}

void removeExtension(char* filename)
{
    if (filename == nullptr)
        return;

    char* dot = strrchr(filename, '.');

    if (dot != nullptr)
        *dot = '\0';
}

} // namespace Utils