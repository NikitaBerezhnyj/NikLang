#pragma once
#include <cstdint>
#include <string>

// Code point of the first UTF-8 sequence in text, and how many bytes it takes; 0xFFFD for a malformed one.
inline int32_t decodeUtf8(const std::string &text, size_t at, size_t &size)
{
    unsigned char c = text[at];
    int extra = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
    size = 1;
    if (extra < 0 || at + extra >= text.size() + (extra == 0))
        return extra == 0 ? c : 0xFFFD;
    int32_t point = extra == 0 ? c : c & (0x3F >> extra);
    for (int i = 1; i <= extra; ++i)
    {
        unsigned char next = text[at + i];
        if ((next & 0xC0) != 0x80)
            return 0xFFFD;
        point = (point << 6) | (next & 0x3F);
    }
    size = extra + 1;
    return point;
}

inline size_t utf8Length(const std::string &text)
{
    size_t count = 0;
    for (unsigned char c : text)
        count += (c & 0xC0) != 0x80;
    return count;
}

inline void appendUtf8(std::string &out, int32_t point)
{
    if (point < 0x80)
        out += static_cast<char>(point);
    else if (point < 0x800)
        out += {static_cast<char>(0xC0 | point >> 6), static_cast<char>(0x80 | (point & 0x3F))};
    else if (point < 0x10000)
        out += {static_cast<char>(0xE0 | point >> 12), static_cast<char>(0x80 | (point >> 6 & 0x3F)),
                static_cast<char>(0x80 | (point & 0x3F))};
    else
        out += {static_cast<char>(0xF0 | point >> 18), static_cast<char>(0x80 | (point >> 12 & 0x3F)),
                static_cast<char>(0x80 | (point >> 6 & 0x3F)), static_cast<char>(0x80 | (point & 0x3F))};
}
