// What a script may write, move and delete: files in the game's folder, but not the game's own, the loader's or the
// saves. The loader runs any .asi as a program at the next start, so a script that could write one would be free of
// every other check here. Needs no game: tests/sandbox_test.cpp tries it.
//
// These rules are for the commands of scripts (Cmd::path, Cmd::write_path, Cmd::writable). CLEO's own files, as
// cleo/cleo_saves/ and cleo/keys.ini, are written with write_file and don't come through here.
#pragma once
#include "text.h"

// Both as normal_path gives them. The folder itself is inside too
inline bool inside_folder(const std::string &path, const std::string &folder) { return starts_with(path + "/", folder + "/"); }

// A name as the SD card's file system may take it: any case, and with no spaces and dots at its end
inline std::string plain_name(std::string name)
{
    while (!name.empty() && (name.back() == ' ' || name.back() == '.'))
        name.pop_back();
    for (char &c : name)
        c = lower(c);
    return name;
}

// The folder whose files the ASI loader puts in place of the game's: "update", or what global.ini says.
// Reads it as loader/runtime.c's loader_read_ini does
inline std::string replacements_folder(const std::string &global_ini)
{
    std::string folder = "update";
    for (const std::string &line : lines_of(global_ini)) {
        size_t equals = line.find('=');
        std::string key = trim(line.substr(0, equals));
        if (equals == std::string::npos || key.empty() || key[0] == ';' || !same(key.substr(0, key.find_first_of(" \t")), "OverloadFromFolder"))
            continue;
        std::string value = trim(line.substr(equals + 1));
        folder = value.substr(0, value.find_first_of(" \t;"));
    }
    return folder;
}

// Whether scripts must leave this path alone. `path` and `root` are as normal_path gives them, `replacements` as
// replacements_folder does. What isn't clear counts as protected
inline bool is_protected(const std::string &path, const std::string &root, const std::string &replacements)
{
    // programs, and what the loader finds the game's functions with: in any folder
    static const char *const ends[] = {".asi", ".nro", ".elf", ".symbols.txt"};
    static const char *const folders[] = {
        "scripts", "plugins",                                       // the loader starts the .asi files in these
        "update", "modloader",                                      // these replace the game's files
        "anim", "audio", "data", "models", "movies", "text",        // the game's own
        "cleo/cleo_saves",
    };
    static const char *const files[] = {
        "global.ini", "carlnx_install.log", "user/carlnx_install.log", "user/alsoft.ini", "user/settings.ini", "user/gta_sa.set",
    };
    if (!inside_folder(path, root))
        return true;

    std::string plain;  // from the game's folder on
    for (size_t at = root.size() + 1; at < path.size();) {
        size_t end = path.find('/', at);
        if (end == std::string::npos)
            end = path.size();
        std::string name = plain_name(path.substr(at, end - at));
        if (name.empty())
            return true;  // "..", or only spaces and dots
        for (const char *ending : ends)
            if (ends_with(name, ending))
                return true;
        // FAT's short names, as GTA_SA~1.NRO, stand for a file whose real name isn't seen here
        size_t tilde = name.rfind('~');
        if (tilde != std::string::npos && tilde + 1 < name.size() && name[tilde + 1] >= '0' && name[tilde + 1] <= '9')
            return true;
        plain += (plain.empty() ? "" : "/") + name;
        at = end + 1;
    }
    for (const char *folder : folders)
        if (inside_folder(plain, folder))
            return true;
    for (const char *file : files)
        if (plain == file)
            return true;
    std::string other = normal_path(replacements);
    if (!other.empty() && inside_folder(plain, other))
        return true;
    return starts_with(plain, "user/gtasasf") && ends_with(plain, ".b");  // the game's saves
}
