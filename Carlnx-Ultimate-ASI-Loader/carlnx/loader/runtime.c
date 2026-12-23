/* What runs on both platforms: finding and linking the plugins, then their side of the game's process.
 *
 * From loader_main on, on the Switch, the process has two C libraries, the loader's own and the game's. Threads, files
 * and memory then belong to the game's: only its functions (g_*) may be called for them, besides pure ones (string.h). */
#include "loader.h"
#include "../sdk/carlnx_asi.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

Loader g_loader;

static struct {
    FILE *(*fopen)(const char *, const char *);
    int (*vfprintf)(FILE *, const char *, va_list);
    int (*fputs)(const char *, FILE *);
    int (*fflush)(FILE *);
    FILE *log;
} g_game;

/* ---- before the game ---- */

void loader_defaults(const char *root)
{
    snprintf(g_loader.root, sizeof(g_loader.root), "%s", root);
    strcpy(g_loader.overload, "update");
    g_loader.loadPlugins = true;
}

/* Ultimate ASI Loader's global.ini: the options that mean something here */
void loader_read_ini(char *text)
{
    for (char *line = strtok(text, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        line += strspn(line, " \t");
        char *value = strchr(line, '=');
        if (!value || *line == ';')
            continue;
        *value++ = '\0';
        value += strspn(value, " \t");
        value[strcspn(value, " \t;")] = '\0';
        line[strcspn(line, " \t")] = '\0';
        if (!strcasecmp(line, "LoadPlugins"))
            g_loader.loadPlugins = atoi(value) != 0;
        else if (!strcasecmp(line, "LoadFromScriptsOnly"))
            g_loader.scriptsOnly = atoi(value) != 0;
        else if (!strcasecmp(line, "OverloadFromFolder"))
            snprintf(g_loader.overload, sizeof(g_loader.overload), "%s", value);
    }
}

uint8_t *loader_read_file(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return NULL;
    fseek(file, 0, SEEK_END);
    long length = ftell(file);
    rewind(file);
    uint8_t *data = length > 0 ? malloc(length) : NULL;
    if (data && fread(data, 1, length, file) != (size_t)length) {
        free(data);
        data = NULL;
    }
    fclose(file);
    *size = data ? length : 0;
    return data;
}

static int by_plugin_name(const void *a, const void *b)
{
    return strcasecmp(((const Plugin *)a)->name, ((const Plugin *)b)->name);
}

size_t loader_find_plugins(size_t offset)
{
    static const char *const folders[] = {"", "/scripts", "/plugins"};
    for (int i = g_loader.scriptsOnly; g_loader.loadPlugins && i < 3; i++) {
        char folder[300], path[600];
        snprintf(folder, sizeof(folder), "%s%s", g_loader.root, folders[i]);
        int first = g_loader.numPlugins;
        DIR *dir = opendir(folder);
        for (struct dirent *entry; dir && (entry = readdir(dir));) {
            size_t length = strlen(entry->d_name);
            if (length < 5 || strcasecmp(entry->d_name + length - 4, ".asi") || entry->d_name[0] == '.')
                continue;
            if (g_loader.numPlugins == MAX_PLUGINS) {
                loader_log("over %d plugins: %s is left out", MAX_PLUGINS, entry->d_name);
                continue;
            }
            Plugin *plugin = &g_loader.plugins[g_loader.numPlugins];
            memset(plugin, 0, sizeof(*plugin));
            snprintf(plugin->name, sizeof(plugin->name), "%s", entry->d_name);
            snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
            plugin->file = loader_read_file(path, &plugin->fileSize);
            const char *problem = plugin->file ? elf_inspect(plugin) : "it can't be read";
            if (problem) {
                loader_log("%s is left out: %s", plugin->name, problem);
                free((void *)plugin->file);
            } else {
                g_loader.numPlugins++;
            }
        }
        if (dir)
            closedir(dir);
        qsort(g_loader.plugins + first, g_loader.numPlugins - first, sizeof(Plugin), by_plugin_name);
    }
    char overload[400];
    snprintf(overload, sizeof(overload), "%s/%s", g_loader.root, g_loader.overload);
    DIR *folder = g_loader.overload[0] ? opendir(overload) : NULL;
    if (folder)
        closedir(folder);
    else
        g_loader.overload[0] = '\0';
    for (int i = 0; i < g_loader.numPlugins; i++) {
        g_loader.plugins[i].image.rw = (uint8_t *)offset; /* loader_link_plugins adds the block's address */
        offset += g_loader.plugins[i].image.size;
    }
    return offset;
}

void loader_link_plugins(const Image *block)
{
    for (int i = 0; i < g_loader.numPlugins; i++) {
        Plugin *plugin = &g_loader.plugins[i];
        size_t offset = (size_t)plugin->image.rw;
        plugin->image.rw = block->rw + offset;
        plugin->image.exec = block->exec + offset;
        if (elf_link(plugin, loader_resolve))
            loader_log("%s at 0x%llx", plugin->name, (unsigned long long)plugin->image.exec);
        else
            loader_log("%s is left out", plugin->name);
        free((void *)plugin->file);
        plugin->file = NULL;
    }
    /* from here on they're looked up where they run: a real Switch locks `rw` once it's mapped as code */
    for (int i = 0; i < g_loader.numPlugins; i++) {
        Plugin *plugin = &g_loader.plugins[i];
        if (!plugin->ready)
            continue;
        plugin->symtab = (void *)(plugin->image.exec + ((uint8_t *)plugin->symtab - plugin->image.rw));
        plugin->strtab = (char *)(plugin->image.exec + ((uint8_t *)plugin->strtab - plugin->image.rw));
    }
}

uint64_t loader_resolve(const char *name)
{
    static const struct { const char *name; void *address; } own[] = {
        {"asi_hook", asi_hook}, {"asi_sym", asi_sym}, {"asi_log", asi_log}, {"asi_game_root", asi_game_root},
        {"asi_override_files", asi_override_files}, {"asi_menu_text", asi_menu_text}};
    for (size_t i = 0; i < sizeof(own) / sizeof(*own); i++)
        if (!strcmp(name, own[i].name))
            return (uint64_t)own[i].address;
    uint32_t offset;
    if (symbols_find(&g_loader.symbols, name, &offset))
        return g_loader.gameBase + offset;
    for (int i = 0; i < g_loader.numPlugins; i++) {
        uint64_t address = g_loader.plugins[i].ready ? elf_export(&g_loader.plugins[i], name) : 0;
        if (address)
            return address;
    }
    return platform_resolve(name);
}

static uint64_t next_slot(void)
{
    if ((g_loader.numHooks + 1) * HOOK_SLOT_SIZE > HOOK_POOL_SIZE)
        return 0;
    return g_loader.pool.exec + g_loader.numHooks++ * HOOK_SLOT_SIZE;
}

bool loader_hook_main(uint8_t *writableMain)
{
    uint64_t target = loader_resolve("main"), slot = next_slot();
    if (!hook_encode((uint32_t *)(g_loader.pool.rw + (slot - g_loader.pool.exec)), slot, target,
                     *(uint32_t *)writableMain, (uint64_t)loader_main, (uint32_t *)writableMain))
        return false;
    g_loader.gameMain = (int (*)(int, char **))(slot + 16);
    return true;
}

/* ---- in the game ---- */

int asi_hook(void *target, void *detour, void **original)
{
    uint64_t address = (uint64_t)target, slot = target && detour ? next_slot() : 0;
    uint32_t code[HOOK_SLOT_SIZE / 4] = {0}, branch;
    if (!slot || !hook_encode(code, slot, address, *(uint32_t *)address, (uint64_t)detour, &branch)) {
        asi_log("asi_hook: can't hook %p", target);
        return 0;
    }
    void *writable = platform_make_writable(slot, sizeof(code));
    if (!writable) {
        asi_log("asi_hook: can't write the code for %p", target);
        return 0;
    }
    memcpy(writable, code, sizeof(code));
    platform_done_writing(writable, slot, sizeof(code));
    if (original)
        *original = (void *)(slot + 16);
    if (!(writable = platform_make_writable(address, 4))) {
        asi_log("asi_hook: can't write at %p", target);
        return 0;
    }
    __atomic_store_n((uint32_t *)writable, branch, __ATOMIC_RELEASE);
    platform_done_writing(writable, address, 4);
    return 1;
}

void *asi_sym(const char *name) { return (void *)loader_resolve(name); }

const char *asi_game_root(void) { return g_loader.root; }

void asi_log(const char *format, ...)
{
    if (!g_game.log)
        return;
    va_list args;
    va_start(args, format);
    g_game.vfprintf(g_game.log, format, args);
    va_end(args);
    g_game.fputs("\n", g_game.log);
    g_game.fflush(g_game.log);
}

int loader_main(int argc, char **argv)
{
    g_game.fopen = asi_sym("fopen");
    g_game.vfprintf = asi_sym("vfprintf");
    g_game.fputs = asi_sym("fputs");
    g_game.fflush = asi_sym("fflush");
    if (g_game.fopen && g_game.vfprintf && g_game.fputs && g_game.fflush) {
        char path[300];
        strcpy(path, g_loader.root);
        strcat(path, "/user/asi_loader.log");
        g_game.log = g_game.fopen(path, "a");
    }
    overrides_start();
    for (int i = 0; i < g_loader.numPlugins; i++) {
        Plugin *plugin = &g_loader.plugins[i];
        if (!plugin->ready)
            continue;
        if (plugin->init)
            ((void (*)(void))(plugin->image.exec + plugin->init))();
        for (uint32_t j = 0; j < plugin->initCount; j++)
            ((void (**)(void))(plugin->image.exec + plugin->initArray))[j]();
        void (*start)(void) = (void (*)(void))elf_export(plugin, "InitializeASI");
        if (start)
            start();
        asi_log("%s: %s", plugin->name, start ? "started" : "it has no InitializeASI");
    }
    return g_loader.gameMain(argc, argv);
}
