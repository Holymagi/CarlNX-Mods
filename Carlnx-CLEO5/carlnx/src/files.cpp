// Files and folders
#include "cleo.h"

#include <algorithm>
#include <set>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

struct Search {
    std::vector<std::string> names;
    size_t next;
};
static std::map<int, FILE *> g_files;
static std::set<FILE *> g_unsaved;  // written to since files_sync
static std::map<int, Search> g_searches;
static int g_next_handle = 0x60000001;  // away from every address

void files_sync()
{
    ini_sync();
    for (FILE *file : g_unsaved)
        if (fflush(file))
            asi_log("cleo: can't write a script's file: is the SD card full?");
    g_unsaved.clear();
}

void files_end()
{
    files_sync();
    for (auto &file : g_files)
        fclose(file.second);
    g_files.clear();
    g_searches.clear();
}

static FILE *file_of(Cmd &c, bool write = false)
{
    int handle = c.i();
    std::map<int, FILE *>::iterator file = g_files.find(handle);
    if (!c.failed && write && !handle) {  // from an open_file that failed: many scripts don't look, and write anyway
        c.warn("the file to write to wasn't opened");
        return NULL;
    }
    if (!c.failed && file == g_files.end())
        c.suspend("0x%X isn't an open file", handle);
    if (c.failed)
        return NULL;
    if (write) {
        ini_sync();  // it may be the same file
        g_unsaved.insert(file->second);
    } else if (g_unsaved.erase(file->second)) {
        fflush(file->second);  // between writing and reading
    }
    return file->second;
}

static bool is_folder(const std::string &path)
{
    struct stat info;
    return !stat(path.c_str(), &info) && S_ISDIR(info.st_mode);
}

static bool is_file(const std::string &path)
{
    struct stat info;
    return !stat(path.c_str(), &info) && !S_ISDIR(info.st_mode);
}

static bool remove_folder(const std::string &path)
{
    // the game's C library has only what the game uses: not rmdir, but the function it would call
    static int (*const plain)(const char *) = (int (*)(const char *))asi_sym("rmdir");
    static int (*const device)(void *, const char *) = (int (*)(void *, const char *))asi_sym("fsdev_rmdir");
    static char state[2048];  // its struct _reent, where it writes the error
    return plain ? !plain(path.c_str()) : device && !device(state, path.c_str());
}

static bool remove_all(const std::string &path)
{
    for (const std::string &name : list_folder(path)) {
        std::string inside = path + "/" + name;
        if (is_folder(inside) ? !remove_all(inside) : remove(inside.c_str()))
            return false;
    }
    return remove_folder(path);
}

static bool copy_file(const std::string &from, const std::string &to)
{
    FILE *in = fopen(from.c_str(), "rb"), *out = in ? fopen(to.c_str(), "wb") : NULL;
    bool good = out;
    static char block[32768];
    for (size_t got; good && (got = fread(block, 1, sizeof(block), in)) > 0;)
        good = fwrite(block, 1, got, out) == got;
    if (in)
        good = !ferror(in) && good, fclose(in);
    if (out)
        good = !fclose(out) && good;
    return good;
}

static bool copy_folder(const std::string &from, const std::string &to)
{
    if (!is_folder(from) || starts_with(to + "/", from + "/"))
        return false;
    mkdir(to.c_str(), 0777);
    bool good = is_folder(to);
    for (const std::string &name : list_folder(from)) {
        std::string a = from + "/" + name, b = to + "/" + name;
        good = good && (is_folder(a) ? copy_folder(a, b) : copy_file(a, b));
    }
    return good;
}

// The game's own folder must stay
static bool is_root(const std::string &path) { return same(path, asi_game_root()); }

// Whether a script may write all that is in `from` at the place `as`. Asked before anything is changed, so that a
// folder with one protected file in it isn't left half moved or half deleted
static bool all_writable(Cmd &c, const std::string &from, const std::string &as)
{
    if (!c.writable(as))
        return false;
    if (is_folder(from))
        for (const std::string &name : list_folder(from))
            if (!all_writable(c, from + "/" + name, as + "/" + name))
                return false;
    return true;
}

static void move(Cmd &c, bool (*is_kind)(const std::string &))
{
    std::string from = c.path(), to = c.path();
    c.result(!c.failed && !is_root(from) && !is_root(to) && is_kind(from) && all_writable(c, from, from) &&
             all_writable(c, from, to) && !rename(from.c_str(), to.c_str()));
}

static std::string mode_of(Cmd &c)
{
    std::string mode;
    if (is_text(c.peek())) {
        mode = c.str(15);
    } else {
        int letters = c.i();  // as CLEO 3 has them
        mode.assign((char *)&letters, strnlen((char *)&letters, 4));
    }
    // Windows' text mode would change line ends: these are the plain ones, and what C++ here doesn't know is left out
    std::string plain;
    for (char letter : mode)
        if (strchr("rwa+", letter))
            plain += letter;
        else if (!strchr("bcntxDRST", letter))
            return "";
    return plain.empty() || plain[0] == '+' ? "" : plain + "b";
}

/* ---- scanf ---- */

// "%ld" to "%d": what a script gives has 32 bits
static std::string short_format(const std::string &format)
{
    std::string result;
    bool field = false;
    for (char letter : format) {
        if (letter == '%')
            field = !field;
        else if (field && (letter == 'l' || letter == 'L'))
            continue;
        else if (field && !strchr("0123456789*h", letter))
            field = false;
        result += letter;
    }
    return result;
}

// The rest of the arguments, as places for the format's values
int scan(Cmd &c, const std::string &text, const std::string &wanted, int *length)
{
    std::string format = short_format(wanted);
    static char texts[16][512];
    Cmd::Out outs[16];
    void *to[17] = {};
    int count = 0, fields = 0;
    const char *at = format.c_str();
    for (; !c.failed && c.peek() != ARG_END; count++) {
        // the kind of the next field
        while (*at && (*at != '%' || at[1] == '%' || at[1] == '*'))
            at += *at == '%' ? 2 : 1;
        bool has = *at;
        at += has;
        while (*at >= '0' && *at <= '9')
            at++;
        bool text_field = has && (*at == 's' || is_text_variable(c.peek()));
        fields += has;
        if (count == 16) {
            c.suspend("more than 16 values to read");
        } else if (text_field) {
            outs[count] = c.out();
            to[count] = texts[count];
            memset(texts[count], 0, sizeof(texts[count]));
        } else {
            outs[count] = {NULL, 0, false};
            to[count] = c.var();
        }
    }
    c.rest();
    while (*at) {  // are there more fields than arguments?
        if (*at == '%' && at[1] != '%' && at[1] != '*')
            return c.suspend("the format '%s' has more fields than there are arguments", wanted.c_str()), 0;
        at += *at == '%' ? 2 : 1;
    }
    if (c.failed)
        return 0;
    if (length)
        to[fields] = length, format += "%n", *length = -1;
    int read = sscanf(text.substr(0, 511).c_str(), format.c_str(), to[0], to[1], to[2], to[3], to[4], to[5], to[6], to[7],
                      to[8], to[9], to[10], to[11], to[12], to[13], to[14], to[15], to[16]);
    for (int i = 0; i < count && i < read; i++)
        if (outs[i].data)
            c.put(outs[i], texts[i]);
    return read;
}

/* ---- the commands ---- */

COMMANDS(files) {
    {0x0A99, [](Cmd &c) {  // set_current_directory
        static const char *const known[] = {"root:", "user:", "."};
        if (is_text(c.peek())) {
            std::string path = c.path();
            if (!c.failed)
                c.x.work = path;
            return;
        }
        int which = c.i();
        if (which >= 0 && which < 3)
            c.x.work = which == 2 ? c.x.dir : resolve(c.x, known[which]);
        else
            c.warn("there is no folder %d", which);
    }},
    {0x0A9A, [](Cmd &c) {  // open_file <path> <mode> <result>
        std::string path = c.path(), mode = mode_of(c);
        bool good = !c.failed && !mode.empty() && !is_folder(path) && (mode == "rb" || c.writable(path));
        FILE *file = good ? fopen(path.c_str(), mode.c_str()) : NULL;
        if (file) {
            g_files[g_next_handle] = file;
            c.set(g_next_handle);
            g_next_handle += 2;
        } else {
            c.set(0);
        }
        c.result(file);
    }},
    {0x0A9B, [](Cmd &c) {  // close_file
        int handle = c.i();
        if (g_files.count(handle)) {
            g_unsaved.erase(g_files[handle]);
            fclose(g_files[handle]);
            g_files.erase(handle);
        } else {
            c.warn("0x%X isn't an open file", handle);
        }
    }},
    {0x0A9C, [](Cmd &c) {  // get_file_size
        FILE *file = file_of(c);
        if (!file)
            return;
        long at = ftell(file);
        fseek(file, 0, SEEK_END);
        c.set(ftell(file));
        fseek(file, at, SEEK_SET);
    }},
    {0x0A9D, [](Cmd &c) {  // read_from_file <file> <size> <result>
        FILE *file = file_of(c);
        int size = c.i(), *to = c.var();
        if (size < 0)
            c.suspend("a size of %d", size);
        // older scripts read whole structures into a run of variables: as far as these go
        uint32_t address = c.failed ? 0 : g_memory.address_of(to);
        if (!c.failed && size > 4 && (uint32_t)size > g_memory.left(address))
            c.suspend("%d bytes don't fit after that variable", size);
        if (c.failed)
            return;
        *to = 0;
        if (size)
            fread(to, 1, size, file);
    }},
    {0x0A9E, [](Cmd &c) {  // write_to_file <file> <size> <value>
        FILE *file = file_of(c, true);
        int size = c.i(), type = c.peek();
        std::string data;
        if (size < 0)
            return c.suspend("a size of %d", size);
        if (is_variable(type)) {
            const int *from = c.var();
            if (size > 4 && (uint32_t)size > g_memory.left(g_memory.address_of(from)))
                return c.suspend("there aren't %d bytes from that variable on", size);
            data.assign((const char *)from, size);
        } else if (is_text(type)) {
            data = c.str();
            data.resize(size);
        } else {
            int value = c.i();
            if (size > 4)
                return c.suspend("%d bytes of a number", size);
            data.assign((const char *)&value, size);
        }
        if (file)
            fwrite(data.data(), 1, size, file);
    }},
    {0x0AAB, [](Cmd &c) { c.result(is_file(c.path())); }},  // does_file_exist
    {0x0AD5, [](Cmd &c) {  // file_seek <file> <offset> <origin>
        FILE *file = file_of(c);
        int offset = c.i(), origin = c.i();
        c.result(file && origin >= 0 && origin < 3 && !fseek(file, offset, origin == 0 ? SEEK_SET : origin == 1 ? SEEK_CUR : SEEK_END));
    }},
    {0x0AD6, [](Cmd &c) { FILE *file = file_of(c); c.result(!file || ferror(file) || feof(file)); }},  // is_end_of_file_reached
    {0x0AD7, [](Cmd &c) {  // read_string_from_file <file> <result> <size>
        FILE *file = file_of(c);
        Cmd::Out out = c.out();
        int size = c.i();
        if (size < 0)
            c.suspend("a size of %d", size);
        if (c.failed)
            return;
        static char line[4096];
        bool good = !size || fgets(line, std::min<int>(size, sizeof(line)), file);
        if (size && good) {
            if (!c.legacy())
                line[strcspn(line, "\r\n")] = 0;
            c.put(out, line);
        }
        c.result(good);
    }},
    {0x0AD8, [](Cmd &c) {  // write_string_to_file <file> <text>
        FILE *file = file_of(c, true);
        std::string text = c.str(SIZE_MAX);
        c.result(file && fputs(text.c_str(), file) >= 0);
    }},
    {0x0AD9, [](Cmd &c) {  // write_formatted_string_to_file <file> <format> ...
        FILE *file = file_of(c, true);
        std::string text = c.format(c.str());
        if (file && !c.failed)
            fputs(text.c_str(), file);
    }},
    {0x0ADA, [](Cmd &c) {  // scan_file <file> <format> <count> <values>...
        FILE *file = file_of(c);
        std::string format = c.str();
        int *result = c.var(), length = -1;
        if (c.failed)
            return;
        // shortcut: the game has no fscanf, so one call reads at most 511 bytes; needs one if a script wants more
        char text[512];
        long at = ftell(file);
        size_t got = fread(text, 1, sizeof(text) - 1, file);
        text[got] = 0;
        int read = scan(c, text, format, &length);
        if (c.failed)
            return;
        *result = read;
        if (length >= 0 && (size_t)length < got)  // else it stopped at a value it couldn't read, or at the end
            fseek(file, at + length, SEEK_SET);
        c.result(true);
    }},
    {0x0AE4, [](Cmd &c) { c.result(is_folder(c.path())); }},  // does_directory_exist
    {0x0AE5, [](Cmd &c) { std::string path = c.write_path(); c.result(!path.empty() && !mkdir(path.c_str(), 0777)); }},  // create_directory
    {0x0AE6, [](Cmd &c) {  // find_first_file <path with * or ?> <handle> <name>
        std::string path = c.path();
        size_t slash = path.rfind('/');
        std::string folder = path.substr(0, slash), pattern = slash == std::string::npos ? "" : path.substr(slash + 1);
        Search search = {{}, 1};
        if (is_folder(folder)) {
            std::vector<std::string> names = list_folder(folder);
            names.insert(names.begin(), {".", ".."});  // Windows gives them too
            for (const std::string &name : names)
                if (matches(name.c_str(), pattern.c_str()))
                    search.names.push_back(name);
        }
        if (search.names.empty()) {
            c.set(-1);
            c.skip();
            return c.result(false);
        }
        g_searches[g_next_handle] = search;
        c.set(g_next_handle);
        g_next_handle += 2;
        c.set(search.names[0]);
        c.result(true);
    }},
    {0x0AE7, [](Cmd &c) {  // find_next_file <handle> <name>
        std::map<int, Search>::iterator search = g_searches.find(c.i());
        bool more = search != g_searches.end() && search->second.next < search->second.names.size();
        if (more)
            c.set(search->second.names[search->second.next++]);
        else
            c.skip();
        c.result(more);
    }},
    {0x0AE8, [](Cmd &c) { g_searches.erase(c.i()); }},  // find_close
    {0x0B00, [](Cmd &c) { std::string path = c.write_path(); c.result(!path.empty() && is_file(path) && !remove(path.c_str())); }},  // delete_file
    {0x0B01, [](Cmd &c) {  // delete_directory <path> <with what's inside>
        std::string path = c.path();
        bool all = c.b();
        c.result(!c.failed && !is_root(path) && is_folder(path) && all_writable(c, path, path) &&
                 (all ? remove_all(path) : remove_folder(path)));
    }},
    {0x0B02, [](Cmd &c) { move(c, is_file); }},
    {0x0B03, [](Cmd &c) { move(c, is_folder); }},
    {0x0B04, [](Cmd &c) {  // copy_file
        std::string from = c.path(), to = c.write_path();
        c.result(!to.empty() && is_file(from) && !same(from, to) && copy_file(from, to));
    }},
    {0x0B05, [](Cmd &c) {  // copy_directory
        std::string from = c.path(), to = c.path();
        c.result(!c.failed && is_folder(from) && all_writable(c, from, to) && copy_folder(from, to));
    }},
    {0x2300, [](Cmd &c) { FILE *file = file_of(c); c.set(file ? ftell(file) : 0); }},  // get_file_position
    {0x2301, [](Cmd &c) {  // read_block_from_file <file> <size> <address>
        FILE *file = file_of(c);
        int size = c.i();
        uint32_t address = c.u();
        void *to = g_memory.at(address, size);
        if (size < 0 || (size && !to))
            return c.suspend("%d bytes at 0x%X aren't the script's own memory", size, address);
        c.result(!size || (file && fread(to, 1, size, file) == (size_t)size));
    }},
    {0x2302, [](Cmd &c) {  // write_block_to_file <file> <size> <address>
        FILE *file = file_of(c, true);
        int size = c.i();
        uint32_t address = c.u();
        const void *from = g_memory.at(address, size);
        if (size < 0 || (size && !from))
            return c.suspend("%d bytes at 0x%X aren't the script's own memory", size, address);
        c.result(!size || (file && fwrite(from, 1, size, file) == (size_t)size));
    }},
    {0x2303, [](Cmd &c) { std::string path = c.path(); c.set(path); }},  // resolve_filepath
    {0x2304, [](Cmd &c) {  // get_script_filename <script> <with its folder> <result>
        uint32_t address = c.u();
        bool full = c.b();
        CRunningScript *script = address == ~0u ? c.s : script_at(address);
        if (script)
            c.set((full ? extra(script).dir + "/" : "") + extra(script).file);
        else
            c.skip();
        c.result(script);
    }},
    {0x2305, [](Cmd &c) {  // get_file_write_time <path> <year> <month> <day> <hour> <minute> <second> <millisecond>
        std::string path = c.path();
        struct stat info;
        struct tm when;
        time_t time;
        bool found = !c.failed && !stat(path.c_str(), &info) && !S_ISDIR(info.st_mode) && (time = info.st_mtime, localtime_r(&time, &when));
        if (found) {
            const int parts[] = {when.tm_year + 1900, when.tm_mon + 1, when.tm_mday, when.tm_hour, when.tm_min, when.tm_sec, 0};
            for (int part : parts)
                c.set(part);
        } else {
            c.skip(7);
        }
        c.result(found);
    }},
};
