// modloader.asi: mods from modloader/ in place of the game's files, with nothing in the game's folder changed
#include "carlnx_asi.h"
#include "index.h"
#include "merge.h"
#include "text.h"

#include <algorithm>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#define SECTOR 2048LL
// Where the mods' files are in the image we give the game: no image is this long, so a read this far is always ours
#define FIRST_SECTOR 0x800000u
#define LAST_SECTOR 0xffffffu
#define IMAGE "modloader\\.data\\mods.img"

static Index g_index;
static std::string g_folder;  // modloader/

/* ---- whole files, and merged ones ---- */

static bool is_mods_image(const std::string &path) { return ends_with(path, ".img") && !is_whole_image(path.substr(path.rfind('/') + 1)); }

// A mod's gta.dat names its images too: what's in them is in ours already, and the game has room for few
static std::string without_images(const std::string &text)
{
    std::string kept;
    for (const std::string &line : lines_of(text)) {
        std::string path = lower(trim(line));
        bool image = !path.compare(0, 4, "img ");
        path = trim(path.substr(std::min<size_t>(4, path.size())));
        std::replace(path.begin(), path.end(), '\\', '/');
        if (!image || !is_mods_image(path) || g_index.find(path).empty())
            kept += line + "\n";
    }
    return kept;
}

static bool merged_file(const std::string &path, std::string &out)
{
    static std::map<std::string, std::string> done;
    std::map<std::string, std::string>::iterator known = done.find(path);
    if (known != done.end()) {
        out = known->second;
        return !out.empty();
    }
    std::string &result = done[path], original;
    std::vector<const File *> files = g_index.find(path);
    std::vector<Change> changes;
    int numWhole = files.size();
    for (size_t mod = 0; mod < g_index.mods.size(); mod++) {
        for (const File *file : files) {
            Change change = {"", true};
            if (file->mod == (int)mod && read_file(file->path, change.text)) {
                change.text = without_images(change.text);
                changes.push_back(change);
            }
        }
        for (const File &file : g_index.files) {
            Change change = {"", false};
            struct stat info;
            if (file.mod == (int)mod && ends_with(file.name, ".txt") && !stat(file.path.c_str(), &info) &&
                info.st_size < 256 * 1024 && read_file(file.path, change.text))
                changes.push_back(change);
        }
    }
    if (changes.empty() || !read_file(std::string(asi_game_root()) + "/" + path, original))
        return false;
    std::string text = merge(path, original, changes);
    if (!numWhole && text == merge(path, original, std::vector<Change>()))
        return false;  // no readme had a line for it
    std::string name = path;
    std::replace(name.begin(), name.end(), '/', '_');
    if (!write_file(g_folder + "/.data/" + name, text)) {
        asi_log("modloader: can't write modloader/.data/%s", name.c_str());
        return false;
    }
    asi_log("modloader: %s: merged from %d mods' files and the readmes", path.c_str(), numWhole);
    out = result = g_folder + "/.data/" + name;
    return true;
}

static int override_file(const char *asked, char *out, size_t size)
{
    std::string path = asked, result;
    for (const char *own : {"modloader/", "user/", "cleo/"})
        if (!path.compare(0, strlen(own), own))
            return 0;
    if (can_merge(path)) {
        if (!merged_file(path, result))
            return 0;
    } else {
        std::vector<const File *> files = g_index.find(path);
        if (files.empty() || is_mods_image(path))
            return 0;
        result = files[0]->path;
        asi_log("modloader: %s: %s's", path.c_str(), g_index.mods[files[0]->mod].name.c_str());
    }
    if (result.size() >= size)
        return 0;
    strcpy(out, result.c_str());
    return 1;
}

/* ---- the streaming's files ----
 * The game keeps the first directory entry it sees for a name. We give it an image of ours before its own: only a
 * directory, whose entries are past its end. The reads for those come to pread, which takes them from the mods. */

struct ImageEntry
{
    unsigned int position;
    unsigned short size, realSize;
    char name[24];
};

static std::vector<unsigned int> g_starts;  // each streamed file's first sector
static ssize_t (*g_pread)(int, void *, size_t, off_t);
static void (*g_loadDirectory)(const char *, int);

static bool make_image()
{
    unsigned int count = g_index.streamed.size(), next = FIRST_SECTOR;
    std::string image("VER2");
    for (const Streamed &item : g_index.streamed) {
        if (next + item.size > LAST_SECTOR) {
            asi_log("modloader: over 16 GB of models: the rest is left out");
            break;
        }
        ImageEntry entry = {next, (unsigned short)item.size, 0, ""};
        strncpy(entry.name, item.name.c_str(), sizeof(entry.name) - 1);
        if (g_starts.empty())
            image.append((const char *)&count, 4);
        image.append((const char *)&entry, sizeof(entry));
        g_starts.push_back(next);
        next += item.size;
    }
    count = g_starts.size();
    if (!count)
        return false;
    image.replace(4, 4, (const char *)&count, 4);
    image.resize((image.size() + SECTOR - 1) / SECTOR * SECTOR);
    return write_file(g_folder + "/.data/mods.img", image);
}

// Only the game's one streaming thread comes here
static ssize_t read_mods(void *buffer, size_t size, off_t offset)
{
    static int file = -1;
    static const std::string *opened;
    unsigned int sector = offset / SECTOR;
    size_t index = std::upper_bound(g_starts.begin(), g_starts.end(), sector) - g_starts.begin() - 1;
    if (index >= g_starts.size())
        return 0;
    const Streamed &item = g_index.streamed[index];
    off_t inside = offset - g_starts[index] * SECTOR, left = item.size * SECTOR - inside;
    if (left <= 0)
        return 0;
    if (!opened || *opened != item.path) {
        if (file >= 0)
            close(file);
        file = open(item.path.c_str(), O_RDONLY);
        opened = file < 0 ? NULL : &item.path;
        if (file < 0) {
            asi_log("modloader: can't read %s", item.path.c_str());
            return -1;
        }
    }
    if ((off_t)size > left)
        size = left;
    ssize_t got = lseek(file, item.offset * SECTOR + inside, SEEK_SET) < 0 ? -1 : read(file, buffer, size);
    if (got)
        return got;
    memset(buffer, 0, size);  // the last sector's rest
    return size;
}

static ssize_t Pread(int file, void *buffer, size_t size, off_t offset)
{
    return offset < FIRST_SECTOR * SECTOR ? g_pread(file, buffer, size, offset) : read_mods(buffer, size, offset);
}

struct CStreaming
{
    static int AddImageToList(const char *name, bool registerFiles);
    static void LoadCdDirectory(const char *name, int image);
};

static void LoadCdDirectory(const char *name, int image)
{
    if (image == 0) {  // gta3.img, the first
        g_loadDirectory(IMAGE, CStreaming::AddImageToList(IMAGE, false));
        asi_log("modloader: %zu models, textures and such", g_starts.size());
    }
    g_loadDirectory(name, image);
}

/* ---- .fxt: a key and its text on each line ---- */

struct CText
{
    char *Get(const char *key);
};

static std::map<std::string, std::string> g_texts;
static char *(*g_getText)(CText *, const char *);

static char *GetText(CText *text, const char *key)
{
    std::map<std::string, std::string>::iterator found = key ? g_texts.find(lower(key)) : g_texts.end();
    return found == g_texts.end() ? g_getText(text, key) : &found->second[0];
}

static void read_texts()
{
    std::string text;
    for (const File &file : g_index.files)
        if (ends_with(file.name, ".fxt") && read_file(file.path, text))
            for (const std::string &line : lines_of(text)) {
                size_t space = line.find_first_of(" \t");
                if (line[0] != '#' && line[0] != ';' && space != std::string::npos && space > 0)
                    g_texts.insert(std::make_pair(lower(line.substr(0, space)), line.substr(space + 1)));
            }
}

static void menu_text(char *text, size_t size)
{
    int count = g_index.mods.size(); // the version is the Mod Loader this follows (include/modloader/modloader.h)
    snprintf(text, size, "Mod Loader v0.3.11\n%d mod%s", count, count == 1 ? "" : "s");
}

extern "C" void InitializeASI()
{
    g_folder = std::string(asi_game_root()) + "/modloader";
    g_index.scan(g_folder);
    asi_menu_text(menu_text);
    for (const Mod &mod : g_index.mods)
        asi_log("modloader: %s (priority %d)", mod.name.c_str(), mod.priority);
    for (const std::string &file : g_index.skipped)
        asi_log("modloader: left out: %s", file.c_str());
    if (g_index.mods.empty()) {
        asi_log("modloader: no mods in modloader/");
        return;
    }
    mkdir((g_folder + "/.data").c_str(), 0777);
    if (!asi_override_files(100, override_file))
        asi_log("modloader: files can't be replaced");
    if (make_image() && asi_hook((void *)&pread, (void *)Pread, (void **)&g_pread))
        asi_hook((void *)&CStreaming::LoadCdDirectory, (void *)LoadCdDirectory, (void **)&g_loadDirectory);
    read_texts();
    if (!g_texts.empty())
        asi_hook(asi_sym("_ZN5CText3GetEPKc"), (void *)GetText, (void **)&g_getText);
}
