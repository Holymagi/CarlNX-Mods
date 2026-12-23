// Small text helpers of this plugin
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

inline char lower(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
inline char upper(char c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
inline bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f'; }

inline std::string upper(std::string text)
{
    for (char &c : text)
        c = upper(c);
    return text;
}

inline std::string trim(const std::string &text)
{
    size_t from = 0, to = text.size();
    while (from < to && is_space(text[from]))
        from++;
    while (to > from && is_space(text[to - 1]))
        to--;
    return text.substr(from, to - from);
}

inline bool same(const std::string &a, const std::string &b) { return upper(a) == upper(b); }

inline bool ends_with(const std::string &text, const std::string &end)
{
    return text.size() >= end.size() && same(text.substr(text.size() - end.size()), end);
}

inline bool starts_with(const std::string &text, const std::string &start) { return same(text.substr(0, start.size()), start); }

// The lines, with no line ends
inline std::vector<std::string> lines_of(const std::string &text)
{
    std::vector<std::string> lines;
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos)
            end = text.size();
        lines.push_back(text.substr(at, end - at - (end > at && text[end - 1] == '\r')));
        at = end + 1;
    }
    return lines;
}

inline bool read_file(const std::string &path, std::string &text)
{
    FILE *file = fopen(path.c_str(), "rb");
    if (!file)
        return false;
    char block[4096];
    text.clear();
    for (size_t got; (got = fread(block, 1, sizeof(block), file)) > 0;)
        text.append(block, got);
    fclose(file);
    return true;
}

inline bool write_file(const std::string &path, const std::string &data)
{
    FILE *file = fopen(path.c_str(), "wb");
    if (!file)
        return false;
    bool good = fwrite(data.data(), 1, data.size(), file) == data.size();
    return !fclose(file) && good;
}

// "a\b/../c" to "a/c". With more ".." than folders they stay, so the path is outside whatever it is checked against
inline std::string normal_path(const std::string &path)
{
    std::vector<std::string> parts;
    bool absolute = !path.empty() && (path[0] == '/' || path[0] == '\\');
    for (size_t at = 0; at <= path.size();) {
        size_t end = path.find_first_of("/\\", at);
        if (end == std::string::npos)
            end = path.size();
        std::string part = path.substr(at, end - at);
        if (part == ".." && !parts.empty() && parts.back() != "..")
            parts.pop_back();
        else if (!part.empty() && part != ".")
            parts.push_back(part);
        at = end + 1;
    }
    std::string result = absolute ? "/" : "";
    for (size_t i = 0; i < parts.size(); i++)
        result += (i ? "/" : "") + parts[i];
    return result;
}

// A file name against a Windows pattern with * and ?
inline bool matches(const char *name, const char *pattern)
{
    if (!strcmp(pattern, "*.*"))
        pattern = "*";
    for (; *pattern; pattern++, name++) {
        if (*pattern == '*') {
            for (;; name++) {
                if (matches(name, pattern + 1))
                    return true;
                if (!*name)
                    return false;
            }
        }
        if (!*name || (*pattern != '?' && lower(*pattern) != lower(*name)))
            return false;
    }
    return !*name;
}

inline uint32_t crc32(const void *data, size_t size)
{
    uint32_t crc = ~0u;
    for (const uint8_t *byte = (const uint8_t *)data; size--; byte++) {
        crc ^= *byte;
        for (int bit = 0; bit < 8; bit++)
            crc = crc >> 1 ^ (crc & 1 ? 0xedb88320u : 0);
    }
    return ~crc;
}
