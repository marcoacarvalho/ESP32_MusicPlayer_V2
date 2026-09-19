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

#ifndef UTILS_H
#define UTILS_H

#include <Arduino.h>

namespace Utils
{
    // Case-insensitive string comparison.
    int compareIgnoreCase(const char* a, const char* b);

    // True if filename ends with the specified extension (case-insensitive).
    bool endsWithIgnoreCase(const char* text, const char* extension);

    // Trim leading/trailing whitespace in-place.
    void trim(char* text);

    // Remove CR/LF characters from end of string.
    void stripLineEnding(char* text);

    // Copy string safely and always NUL terminate.
    void safeCopy(char* dst, const char* src, size_t dstSize);

    // Copies src into dst, folding Unicode punctuation to ASCII
    // equivalents (dashes, quotes, ellipsis), stripping diacritics from
    // common Latin letters, and dropping anything the bitmap font could
    // only render as garbage bytes.
    void asciiSafe(char* dst, const char* src, size_t dstSize);

    // Same, but reads at most srcLen bytes of src; for tag values that
    // are not NUL-terminated within their container.
    void asciiSafeN(char* dst,
                    const char* src,
                    size_t dstSize,
                    size_t srcLen);

    // Extract filename from a path.
    const char* fileNameFromPath(const char* path);

    // Remove extension from filename.
    void removeExtension(char* filename);

    // Clamp integer to range.
    template<typename T>
    constexpr T clamp(T value, T minimum, T maximum)
    {
        return (value < minimum)
                   ? minimum
                   : ((value > maximum) ? maximum : value);
    }

    // Milliseconds elapsed helper (handles overflow).
    inline bool elapsed(uint32_t& previous, uint32_t interval)
    {
        const uint32_t now = millis();
        if (now - previous >= interval)
        {
            previous = now;
            return true;
        }
        return false;
    }
}

#endif // UTILS_H