// What's in the modloader/ folder: the mods modloader.ini lets in, and which file of theirs stands for which of the game's
#pragma once
#include <map>
#include <string>
#include <vector>

struct Mod
{
    std::string name;
    int priority;
};

struct File
{
    std::string path;      // full
    std::string relative;  // in the mod's folder: lower case, with '/'
    std::string name;      // the last part of relative
    int mod;
};

// A file for the game's streaming (what a .img holds): a file, or a part of a mod's own .img
struct Streamed
{
    std::string name;
    std::string path;
    unsigned int offset, size;  // in sectors of 2048 bytes: where in the file, how many
};

class Index
{
public:
    std::vector<Mod> mods;            // the first ones win
    std::vector<File> files;          // in the mods' order
    std::vector<Streamed> streamed;   // one for each name
    std::vector<std::string> skipped; // what this can't use, for the log

    void scan(const std::string &folder);  // modloader/'s full path
    // All the files for one of the game's (lower case, '/', from the game's folder), the winner first
    std::vector<const File *> find(const std::string &path) const;

private:
    std::multimap<std::string, int> byPath, byName;
    void add_folder(const std::string &path, const std::string &relative, int mod);
    void add_image(const File &file);
    void add_streamed(const Streamed &item);
    std::map<std::string, int> streamedNames;
    std::vector<std::string> ignoredFiles;
};

bool wildcard(const char *pattern, const char *text);
// An image the game reads with a directory of its own: replaced whole, not file by file
bool is_whole_image(const std::string &name);
