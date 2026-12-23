#include "index.h"
#include "text.h"

#include <algorithm>
#include <dirent.h>
#include <set>
#include <sys/stat.h>

#define SECTOR 2048

bool wildcard(const char *pattern, const char *text)
{
    for (; *pattern; pattern++, text++) {
        if (*pattern == '*') {
            while (pattern[1] == '*')
                pattern++;
            for (;; text++) {
                if (wildcard(pattern + 1, text))
                    return true;
                if (!*text)
                    return false;
            }
        }
        if (!*text || (*pattern != '?' && lower(*pattern) != lower(*text)))
            return false;
    }
    return !*text;
}

static bool any_wildcard(const std::vector<std::string> &patterns, const std::string &text)
{
    for (const std::string &pattern : patterns)
        if (wildcard(pattern.c_str(), text.c_str()))
            return true;
    return false;
}

/* ---- modloader.ini ---- */

typedef std::map<std::string, std::vector<std::pair<std::string, std::string>>> Ini;  // section: its keys, lower case

static Ini parse_ini(const std::string &text)
{
    Ini ini;
    std::string section;
    for (std::string line : lines_of(text)) {
        line = trim(line.substr(0, line.find(';')));
        if (line.empty())
            continue;
        if (line[0] == '[') {
            section = lower(line.substr(1, line.find(']') - 1));
            ini[section];
            continue;
        }
        size_t equals = line.find('=');  // the lists' lines have none
        std::string value = equals == std::string::npos ? "" : trim(line.substr(equals + 1));
        ini[section].push_back(std::make_pair(lower(trim(line.substr(0, equals))), value));
    }
    return ini;
}

static std::string ini_value(const Ini &ini, const std::string &section, const char *key)
{
    Ini::const_iterator found = ini.find(section);
    if (found != ini.end())
        for (const auto &entry : found->second)
            if (entry.first == key)
                return lower(entry.second);
    return "";
}

struct Profile
{
    std::map<std::string, int> priorities;
    std::vector<std::string> ignoredFiles, ignoredMods, includedMods;
    bool ignoreAll = false, excludeAll = false;
    std::set<std::string> names;  // with the parents'
};

static void read_profile(const Ini &ini, const std::string &name, Profile &profile)
{
    if (!profile.names.insert(name).second)
        return;
    std::string start = "profiles." + name + ".";
    if (profile.names.size() == 1) {
        profile.ignoreAll = ini_value(ini, start + "config", "ignoreallmods") == "true" ||
                            ini_value(ini, start + "config", "ignoreallfiles") == "true";
        profile.excludeAll = ini_value(ini, start + "config", "excludeallmods") == "true";
    }
    for (const auto &section : ini)
        for (const auto &entry : section.second) {
            if (section.first == start + "priority")
                profile.priorities.insert(std::make_pair(entry.first, atoi(entry.second.c_str())));
            std::string path = entry.first;
            std::replace(path.begin(), path.end(), '\\', '/');
            if (section.first == start + "ignorefiles")
                profile.ignoredFiles.push_back(path);
            if (section.first == start + "ignoremods")
                profile.ignoredMods.push_back(entry.first);
            if (section.first == start + "includemods")
                profile.includedMods.push_back(entry.first);
        }
    std::string parents = ini_value(ini, start + "config", "parents");
    if (parents.find("$none") != std::string::npos)
        return;
    for (size_t at = 0; at < parents.size();) {
        size_t end = std::min(parents.find(',', at), parents.size());
        std::string parent = trim(parents.substr(at, end - at));
        if (!parent.empty() && parent[0] != '$')
            read_profile(ini, parent, profile);
        at = end + 1;
    }
}

static bool wanted(const Ini &ini, const Profile &profile, const std::string &mod)
{
    if (profile.ignoreAll)
        return false;
    // a mod another profile keeps for itself
    bool ours = false, others = false;
    for (const auto &section : ini)
        if (section.first.compare(0, 9, "profiles.") == 0 && ends_with(section.first, ".exclusivemods"))
            for (const auto &entry : section.second)
                if (wildcard(entry.first.c_str(), mod.c_str()))
                    (profile.names.count(section.first.substr(9, section.first.size() - 9 - 14)) ? ours : others) = true;
    if (others && !ours)
        return false;
    if (profile.excludeAll)
        return any_wildcard(profile.includedMods, mod);
    std::map<std::string, int>::const_iterator priority = profile.priorities.find(mod);
    return !any_wildcard(profile.ignoredMods, mod) && (priority == profile.priorities.end() || priority->second != 0);
}

/* ---- the files ---- */

// Files the game opens by themselves, not from a .img, under names that the streaming would take too (std.fx's list)
static bool is_loose_model(const std::string &name)
{
    static const char *const names[] = {
        "loadscs.txd", "hud.txd", "particle.txd", "effectspc.txd", "fonts.txd", "pcbtns.txd", "fronten1.txd",
        "fronten2.txd", "fronten3.txd", "frontend.txd", "menu.txd", "fronten_pc.txd", "vehicle.txd", "plant1.txd",
        "misc.txd", "wheels.txd", "wheels.dff", "zonecylb.dff", "hoop.dff", "arrow.dff", "air_vlo.dff", "plant1.dff",
        "peds.col", "vehicles.col", "weapons.col", "ped.ifp", "intro1.txd", "intro2.txd", "intro4.txd", "outro.txd"};
    for (const char *loose : names)
        if (name == loose)
            return true;
    return wildcard("grass?_?.dff", name.c_str()) || wildcard("loadsc*.txd", name.c_str());
}

// Not kept in the game's streaming, but read as whole files with directories of their own
bool is_whole_image(const std::string &name)
{
    return name == "player.img" || name == "cuts.img" || name == "anim.img";
}

static bool has_mark(const std::string &path, const char *mark)
{
    char start[4] = "";
    if (FILE *file = fopen(path.c_str(), "rb")) {
        size_t got = fread(start, 1, 4, file);
        fclose(file);
        return got == 4 && !memcmp(start, mark, 4);
    }
    return false;
}

static bool is_streamed(const File &file)
{
    size_t folder = file.relative.rfind('/');
    std::string in = folder == std::string::npos ? "" : file.relative.substr(0, folder);
    if (in == "models/txd" || in == "txd" || ends_with(in, "/txd"))
        return false;
    bool inImage = ends_with(in, ".img");
    if (ends_with(file.name, ".dff") || ends_with(file.name, ".txd") || ends_with(file.name, ".col") ||
        ends_with(file.name, ".ifp"))
        return inImage || !is_loose_model(file.name);
    if (ends_with(file.name, ".ipl"))
        return inImage || has_mark(file.path, "bnry");
    if (ends_with(file.name, ".rrr"))
        return inImage || wildcard("carrec*", file.name.c_str());
    return inImage && (ends_with(file.name, ".dat") || ends_with(file.name, ".scm"));
}

void Index::add_streamed(const Streamed &item)
{
    size_t dot = item.name.find('.');
    if (dot == std::string::npos || dot > 20 || item.name.size() > 23) {
        skipped.push_back(item.path + " (" + item.name + "): the game takes names of 20 letters at most");
        return;
    }
    if (!item.size || item.size > 0xffff) {
        skipped.push_back(item.path + " (" + item.name + "): empty, or over 128 MB");
        return;
    }
    if (streamedNames.insert(std::make_pair(item.name, 0)).second)
        streamed.push_back(item);
}

void Index::add_image(const File &file)
{
    FILE *image = fopen(file.path.c_str(), "rb");
    char start[4];
    unsigned int count = 0;
    if (!image || fread(start, 1, 4, image) != 4 || memcmp(start, "VER2", 4) || fread(&count, 4, 1, image) != 1) {
        skipped.push_back(file.path + ": not a GTA San Andreas .img");
        count = 0;
    }
    struct { unsigned int position; unsigned short size, realSize; char name[24]; } entry;
    while (count-- && fread(&entry, sizeof(entry), 1, image) == 1) {
        entry.name[23] = 0;
        Streamed item = {lower(entry.name), file.path, entry.position, entry.realSize ? entry.realSize : entry.size};
        add_streamed(item);
    }
    if (image)
        fclose(image);
}

void Index::add_folder(const std::string &path, const std::string &relative, int mod)
{
    DIR *folder = opendir(path.c_str());
    if (!folder)
        return;
    std::vector<std::pair<std::string, bool>> entries;  // the name, whether it's a folder
    while (struct dirent *entry = readdir(folder)) {
        if (entry->d_name[0] == '.')
            continue;
        bool isFolder = entry->d_type == DT_DIR;
        if (entry->d_type != DT_DIR && entry->d_type != DT_REG) {
            struct stat info;
            isFolder = !stat((path + "/" + entry->d_name).c_str(), &info) && S_ISDIR(info.st_mode);
        }
        entries.push_back(std::make_pair(std::string(entry->d_name), isFolder));
    }
    closedir(folder);
    std::sort(entries.begin(), entries.end());
    for (const auto &entry : entries) {
        File file = {path + "/" + entry.first, relative + lower(entry.first), lower(entry.first), mod};
        if (any_wildcard(ignoredFiles, file.name) || any_wildcard(ignoredFiles, file.relative))
            continue;
        if (entry.second) {
            add_folder(file.path, file.relative + "/", mod);
            continue;
        }
        if (ends_with(file.name, ".img") && !is_whole_image(file.name)) {
            add_image(file);
            // kept too, for a gta.dat line that names it
        } else if (is_streamed(file)) {
            struct stat info;
            unsigned int size = stat(file.path.c_str(), &info) ? 0 : (info.st_size + SECTOR - 1) / SECTOR;
            Streamed item = {file.name, file.path, 0, size};
            add_streamed(item);
            continue;
        } else if (ends_with(file.name, ".asi") || ends_with(file.name, ".dll") || ends_with(file.name, ".cs") ||
                   ends_with(file.name, ".cleo")) {
            skipped.push_back(file.path + ": plugins go next to the game, scripts in cleo/");
            continue;
        }
        files.push_back(file);
    }
}

void Index::scan(const std::string &folder)
{
    std::string text;
    Ini ini;
    if (read_file(folder + "/modloader.ini", text))
        ini = parse_ini(text);
    std::string name = ini_value(ini, "folder.config", "profile");
    Profile profile;
    read_profile(ini, name.empty() ? "default" : name, profile);
    profile.ignoredMods.push_back("_ignore");
    ignoredFiles = profile.ignoredFiles;

    DIR *root = opendir(folder.c_str());
    if (!root)
        return;
    while (struct dirent *entry = readdir(root)) {
        struct stat info;
        if (entry->d_name[0] == '.' || !wanted(ini, profile, lower(entry->d_name)) ||
            stat((folder + "/" + entry->d_name).c_str(), &info) || !S_ISDIR(info.st_mode))
            continue;
        std::map<std::string, int>::iterator priority = profile.priorities.find(lower(entry->d_name));
        Mod mod = {entry->d_name, priority == profile.priorities.end() ? 50 : priority->second};
        mods.push_back(mod);
    }
    closedir(root);
    // the highest priority wins, and of equals the last by name
    std::sort(mods.begin(), mods.end(), [](const Mod &a, const Mod &b) {
        return a.priority != b.priority ? a.priority > b.priority : lower(a.name) > lower(b.name);
    });
    for (size_t i = 0; i < mods.size(); i++)
        add_folder(folder + "/" + mods[i].name, "", i);

    for (size_t i = 0; i < files.size(); i++) {
        // "some folder/data/maps/x.ide" is data/maps/x.ide
        const std::string &relative = files[i].relative;
        size_t start = std::string::npos;
        for (const char *top : {"data/", "models/", "text/", "audio/", "anim/", "movies/"}) {
            size_t at = !relative.compare(0, strlen(top), top) ? 0 : relative.find(std::string("/") + top);
            if (at != std::string::npos)
                start = std::min(start, at ? at + 1 : 0);
        }
        size_t folderEnd = relative.rfind('/');
        if (start != std::string::npos)
            byPath.insert(std::make_pair(relative.substr(start), i));
        else if (ends_with(files[i].name, ".txd") && folderEnd != std::string::npos &&
                 ends_with("/" + relative.substr(0, folderEnd), "/txd"))
            byPath.insert(std::make_pair("models/txd/" + files[i].name, i));
        // maps have many files of the same name: with a folder given, only that one
        bool map = ends_with(files[i].name, ".ide") || ends_with(files[i].name, ".ipl") || ends_with(files[i].name, ".zon");
        if (start == std::string::npos || !map)
            byName.insert(std::make_pair(files[i].name, i));
    }
}

std::vector<const File *> Index::find(const std::string &path) const
{
    std::vector<int> found;
    auto paths = byPath.equal_range(path);
    for (auto at = paths.first; at != paths.second; ++at)
        found.push_back(at->second);
    auto names = byName.equal_range(path.substr(path.rfind('/') + 1));
    for (auto at = names.first; at != names.second; ++at)
        if (std::find(found.begin(), found.end(), at->second) == found.end())
            found.push_back(at->second);
    std::sort(found.begin(), found.end());  // files is in the mods' order
    std::vector<const File *> result;
    for (int at : found)
        result.push_back(&files[at]);
    return result;
}
