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