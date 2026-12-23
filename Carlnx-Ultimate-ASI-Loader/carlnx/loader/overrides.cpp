// The files the game opens: every path goes through CarlNX's ResolvePath (port/linux/platform/win32.cpp), fopen's, the
// IMG archives' and the movies' alike.
#include "../sdk/carlnx_asi.h"
#include "loader.h"

#include <string.h>
#include <strings.h>
#include <sys/stat.h>

// The game's std::string, only ever made and read by the game: with no copy, the compiler must hand the caller's place
// for it straight on, and libstdc++'s points into itself
struct GameString
{
    GameString(const GameString &) = delete;
    ~GameString();
    alignas(8) char bytes[32];
};

static GameString (*g_resolvePath)(const char *path);
static char *(*g_getcwd)(char *, size_t);
static int (*g_stat)(const char *, struct stat *);

static struct { int priority; asi_file_override callback; } g_overrides[16];
static int g_numOverrides;

// The path from the game's folder, in lower case, "." and ".." taken out. false: it's outside
static bool from_root(const char *path, char *out, size_t size)
{
    char full[1024] = "";
    if (path[0] != '/' && !strstr(path, ":/") && !strstr(path, ":\\")) {
        if (!g_getcwd(full, 500))
            return false;
        strcat(full, "/");
    }
    if (strlen(full) + strlen(path) >= sizeof(full))
        return false;
    strcat(full, path);
    size_t length = 0;
    for (const char *part = full; *part;) {
        size_t partLength = strcspn(part, "/\\");
        if (partLength == 2 && part[0] == '.' && part[1] == '.') {
            while (length && out[--length] != '/') {}
        } else if (partLength && !(partLength == 1 && part[0] == '.')) {
            // as Windows and CarlNX do: a name from the game's text files has a space for its line's end
            size_t whole = partLength;
            while (partLength && (part[partLength - 1] == ' ' || part[partLength - 1] == '.'))
                partLength--;
            if (length + partLength + 2 > size)
                return false;
            if (part != full)
                out[length++] = '/';
            for (size_t i = 0; i < partLength; i++)
                out[length++] = part[i] >= 'A' && part[i] <= 'Z' ? part[i] + 32 : part[i];
            partLength = whole;
        }
        part += partLength;
        part += *part != 0;
    }
    out[length] = 0;
    size_t root = strlen(g_loader.root);
    if (length <= root + 1 || strncasecmp(out, g_loader.root, root) || out[root] != '/')
        return false;
    memmove(out, out + root + 1, length - root);
    return true;
}

static GameString ResolvePath(const char *path)
{
    char relative[512], replacement[512];
    if (path && *path && g_numOverrides && from_root(path, relative, sizeof(relative)))
        for (int i = 0; i < g_numOverrides; i++)
            if (g_overrides[i].callback(relative, replacement, sizeof(replacement)))
                return g_resolvePath(replacement);
    return g_resolvePath(path);
}

static bool in_overload_folder(const char *path, char *out, size_t size)
{
    if (strlen(g_loader.root) + strlen(g_loader.overload) + strlen(path) + 3 > size)
        return false;
    strcpy(out, g_loader.root);
    strcat(out, "/");
    strcat(out, g_loader.overload);
    if (path[0])
        strcat(strcat(out, "/"), path);
    return true;
}

static int from_overload_folder(const char *path, char *out, size_t size)
{
    // files only: the game also changes to folders by these paths
    struct stat info;
    return in_overload_folder(path, out, size) && !g_stat(out, &info) && S_ISREG(info.st_mode);
}

extern "C" int asi_override_files(int priority, asi_file_override callback)
{
    if (!g_resolvePath || g_numOverrides == 16)
        return 0;
    int i = g_numOverrides++;
    for (; i > 0 && g_overrides[i - 1].priority < priority; i--)
        g_overrides[i] = g_overrides[i - 1];
    g_overrides[i].priority = priority;
    g_overrides[i].callback = callback;
    return 1;
}

extern "C" void overrides_start(void)
{
    g_getcwd = (char *(*)(char *, size_t))asi_sym("getcwd");
    g_stat = (int (*)(const char *, struct stat *))asi_sym("stat");
    void *target = asi_sym("_Z11ResolvePathB5cxx11PKc");
    if (!g_getcwd || !g_stat || !target ||
        !asi_hook(target, (void *)ResolvePath, (void **)&g_resolvePath)) {
        asi_log("this CarlNX has no ResolvePath the loader knows: no file can be replaced");
        g_resolvePath = NULL;
        return;
    }
    // asked for every file the game opens: not when there is no such folder
    char folder[512];
    struct stat info;
    if (g_loader.overload[0] && in_overload_folder("", folder, sizeof(folder)) && !g_stat(folder, &info))
        asi_override_files(1000, from_overload_folder);
}
