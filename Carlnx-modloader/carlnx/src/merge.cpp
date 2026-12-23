#include "merge.h"
#include "text.h"

#include <map>
#include <set>

enum Format { HANDLING, IDE, CARCOLS, CARMODS, WEAPON, LEVEL, NONE };

static Format format_of(const std::string &path)
{
    static const struct { const char *path; Format format; } known[] = {
        {"data/handling.cfg", HANDLING}, {"data/vehicles.ide", IDE},   {"data/peds.ide", IDE},
        {"data/carcols.dat", CARCOLS},   {"data/carmods.dat", CARMODS}, {"data/weapon.dat", WEAPON},
        {"data/gta.dat", LEVEL}};
    for (const auto &file : known)
        if (path == file.path)
            return file.format;
    return NONE;
}

bool can_merge(const std::string &path) { return format_of(path) != NONE; }

struct Line
{
    std::string text;
    std::string kind;  // lines of one kind go together: the section, or the mark they start with
    std::string key;   // what the line is about. Empty: a comment, a section's start...
    std::vector<std::string> words;
};

static std::vector<std::string> words_of(const std::string &line)
{
    std::vector<std::string> words;
    std::string word;
    for (char c : line + "\n") {
        if (c == ';' || c == '#')
            c = '\n';
        if (!is_space(c) && c != ',')
            word += c == '/' ? '\\' : lower(c);  // paths have either
        else if (!word.empty())
            words.push_back(word), word.clear();
        if (c == '\n')
            break;
    }
    return words;
}

static bool is_number(const std::string &word)
{
    char *end;
    strtod(word.c_str(), &end);
    return !word.empty() && !*end;
}

static bool same(const Line &a, const Line &b)
{
    if (a.words.size() != b.words.size() || a.kind != b.kind)
        return false;
    for (size_t i = 0; i < a.words.size(); i++)
        if (a.words[i] != b.words[i] && !(is_number(a.words[i]) && is_number(b.words[i]) &&
                                          atof(a.words[i].c_str()) == atof(b.words[i].c_str())))
            return false;
    return true;
}

static bool sectioned(Format format) { return format == IDE || format == CARCOLS || format == CARMODS; }

// The kind and key of a line that has something on it. `kind` comes as the section
static void identify(Format format, Line &line)
{
    const std::vector<std::string> &words = line.words;
    if (format == HANDLING || format == WEAPON) {
        // "% PREDATOR ...", also "%PREDATOR ..."
        unsigned char mark = words[0][0];
        if (mark < 'a' || mark > 'z') {
            line.kind = std::string(1, mark);
            line.key = line.kind + " " + (words[0].size() > 1 ? words[0].substr(1) : words.size() > 1 ? words[1] : "");
        } else {
            line.kind = format == WEAPON ? words[0] : "main";
            line.key = "main " + words[0];
        }
    } else if (format == LEVEL) {
        line.kind = words[0];
        for (const std::string &word : words)
            line.key += word + " ";
    } else if (format == IDE) {
        line.key = "id " + words[0];
    } else if (format == CARCOLS) {
        line.key = line.kind == "col" ? "colour" : "car " + words[0];  // a mod may move one from car to car4
    } else if (format == CARMODS) {
        line.key = line.kind + " " + words[0] + (line.kind == "link" && words.size() > 1 ? " " + words[1] : "");
    }
}

static std::vector<Line> parse(Format format, const std::string &text)
{
    std::vector<Line> lines;
    std::map<std::string, int> seen;
    std::string section;
    for (const std::string &raw : lines_of(text)) {
        Line line;
        line.text = raw;
        line.words = words_of(raw);
        if (!line.words.empty() && sectioned(format)) {
            if (line.words[0] == "end") {
                line.kind = "end " + section;
                section.clear();
            } else if (section.empty()) {
                section = line.words[0];
            } else {
                line.kind = section;
                identify(format, line);
            }
        } else if (!line.words.empty()) {
            identify(format, line);
        }
        // weapons have a line for each skill, colours are known by their place
        if (!line.key.empty()) {
            int count = seen[line.key]++;
            if (count)
                line.key += " #" + std::to_string(count);
        }
        lines.push_back(line);
    }
    return lines;
}

// A readme's lines that are clearly this file's: about something the original has, in the same shape
static std::vector<Line> parse_readme(Format format, const std::string &text, const std::map<std::string, Line> &original)
{
    std::vector<Line> lines;
    std::map<std::string, int> seen;
    for (const std::string &raw : lines_of(text)) {
        Line line;
        line.text = raw;
        line.words = words_of(raw);
        if (line.words.size() < 2 || line.words[0].size() < 2 + (format == LEVEL))
            continue;
        if (format == LEVEL) {
            bool map = line.words.size() == 2 && !raw.compare(0, 1, "I") && (line.words[0] == "ide" || line.words[0] == "ipl");
            if (!map || line.words[1].compare(0, 4, "data"))
                continue;
        }
        line.kind = format == CARMODS ? "mods" : "";
        identify(format, line);
        int count = seen[line.key]++;
        if (count)
            line.key += " #" + std::to_string(count);
        std::map<std::string, Line>::const_iterator known = original.find(line.key);
        if (format != LEVEL) {
            if (known == original.end())
                continue;
            line.kind = known->second.kind;
            size_t words = line.words.size();
            bool good = words == known->second.words.size();
            if (format == CARCOLS)
                good = (words - 1) % (line.kind == "car4" ? 4 : 2) == 0;
            else if (format == CARMODS)
                good = true;
            for (size_t i = 1; good && i < words; i++) {
                if (format == CARCOLS)
                    good = is_number(line.words[i]);
                else if (format == CARMODS)
                    good = line.words[i].find('_') != std::string::npos;
                else
                    good = is_number(line.words[i]) == is_number(known->second.words[i]) || format == HANDLING;
            }
            if (!good)
                continue;
        }
        lines.push_back(line);
    }
    return lines;
}

static std::map<std::string, Line> by_key(const std::vector<Line> &lines)
{
    std::map<std::string, Line> keys;
    for (const Line &line : lines)
        if (!line.key.empty())
            keys.insert(std::make_pair(line.key, line));
    return keys;
}

std::string merge(const std::string &path, const std::string &original, const std::vector<Change> &changes)
{
    Format format = format_of(path);
    std::vector<Line> lines = parse(format, original);
    std::map<std::string, Line> originals = by_key(lines);
    std::vector<std::vector<Line>> parsed;
    std::vector<std::map<std::string, Line>> keys;
    for (const Change &change : changes) {
        parsed.push_back(change.complete ? parse(format, change.text) : parse_readme(format, change.text, originals));
        keys.push_back(by_key(parsed.back()));
    }

    // new lines, by the kind they go after
    std::vector<Line> added;
    std::vector<Line> merged;
    for (Line &line : lines) {
        if (line.key.empty()) {
            merged.push_back(line);
            continue;
        }
        const Line *changed = NULL;
        bool removed = false;
        for (size_t i = 0; i < changes.size(); i++) {
            std::map<std::string, Line>::const_iterator found = keys[i].find(line.key);
            if (found == keys[i].end())
                // a mod takes a map away by leaving out its line. A car can't go: its line stays
                removed |= format == LEVEL && changes[i].complete;
            else if (!changed && !same(line, found->second))
                changed = &found->second;
        }
        if (removed && !changed)
            continue;
        if (changed && changed->kind != line.kind)
            added.push_back(*changed);
        else
            merged.push_back(changed ? *changed : line);
    }
    std::set<std::string> have;
    for (const std::vector<Line> &change : parsed)
        for (const Line &line : change)
            if (!line.key.empty() && !originals.count(line.key) && have.insert(line.key).second)
                added.push_back(line);
    for (const Line &line : added) {
        size_t at = merged.size();
        bool found = false;
        for (size_t i = merged.size(); i-- > 0 && !found;) {
            if (merged[i].kind == "end " + line.kind)
                at = i, found = true;
            else if (!merged[i].kind.empty() && merged[i].kind == line.kind)
                at = i + 1, found = true;
        }
        if (!found && sectioned(format)) {
            Line start, end;
            start.text = line.kind;
            end.text = "end";
            end.kind = "end " + line.kind;
            merged.push_back(start);
            merged.push_back(line);
            merged.push_back(end);
            continue;
        }
        if (!found && format == LEVEL && line.kind != "ipl")
            at = 0;  // what maps need comes before them
        merged.insert(merged.begin() + at, line);
    }
    std::string text;
    for (const Line &line : merged)
        text += line.text + "\r\n";
    return text;
}
