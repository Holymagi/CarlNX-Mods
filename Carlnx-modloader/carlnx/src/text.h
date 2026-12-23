// Small text helpers of this plugin
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

inline char lower(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
inline bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

inline std::string lower(std::string text)
{
    for (char &c : text)
        c = lower(c);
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

inline bool ends_with(const std::string &text, const char *end)
{
    size_t length = strlen(end);
    return text.size() >= length && !text.compare(text.size() - length, length, end);
}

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
