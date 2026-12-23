// .ini files as Windows' GetPrivateProfileString and WritePrivateProfileString treat them
#pragma once
#include "text.h"

inline bool ini_section(const std::string &line, std::string &name)
{
    std::string text = trim(line);
    size_t end = text.find(']');
    if (text.empty() || text[0] != '[' || end == std::string::npos)
        return false;
    name = trim(text.substr(1, end - 1));
    return true;
}

inline bool ini_line(const std::string &line, std::string &key, std::string &value)
{
    size_t equals = line.find('=');
    key = trim(line.substr(0, equals));
    if (equals == std::string::npos || key.empty() || key[0] == ';')
        return false;
    value = trim(line.substr(equals + 1));
    if (value.size() >= 2 && (value[0] == '"' || value[0] == '\'') && value.back() == value[0])
        value = value.substr(1, value.size() - 2);
    return true;
}

inline bool ini_get(const std::string &ini, const std::string &section, const std::string &key, std::string &value)
{
    bool inside = false;
    std::string name, text;
    for (const std::string &line : lines_of(ini)) {
        if (ini_section(line, name))
            inside = same(name, trim(section));
        else if (inside && ini_line(line, name, text) && same(name, trim(key))) {
            value = text;
            return true;
        }
    }
    return false;
}

// The file with that value set; without the key for no `value`; without the whole section for no `key`
inline std::string ini_set(const std::string &ini, const std::string &section, const std::string *key, const std::string *value)
{
    std::string name, old, result;
    size_t end = std::string::npos;  // where a new line of the section goes
    bool inside = false, done = false;
    for (const std::string &line : lines_of(ini)) {
        if (ini_section(line, name)) {
            inside = same(name, trim(section));
            if (inside && !key)
                continue;
        } else if (inside && !key) {
            continue;
        } else if (inside && ini_line(line, name, old) && same(name, trim(*key))) {
            if (value && !done)
                result += *key + "=" + *value + "\r\n";
            done = true;
            continue;
        }
        result += line + "\r\n";
        if (inside && !trim(line).empty())
            end = result.size();
    }
    if (key && value && !done) {
        std::string line = *key + "=" + *value + "\r\n";
        if (end == std::string::npos)
            result += "[" + section + "]\r\n" + line;
        else
            result.insert(end, line);
    }
    return result;
}
