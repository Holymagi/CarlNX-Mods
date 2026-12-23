// Several mods' changes to one of the game's data files, as one file
#pragma once
#include <string>
#include <vector>

// Whether the game's file (lower case, '/', from the game's folder) is one this can merge
bool can_merge(const std::string &path);

struct Change
{
    std::string text;
    bool complete;  // a whole file; false: a readme with lines for it among others
};

// `changes`: the winner's first. A line that a mod changed comes from the first mod that did.
std::string merge(const std::string &path, const std::string &original, const std::vector<Change> &changes);
