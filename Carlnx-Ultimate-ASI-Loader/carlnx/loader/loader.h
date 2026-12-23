/* The loader's own parts. Everything but main_switch.c and host_linux.c runs on both. */
#ifndef LOADER_H
#define LOADER_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One block for the game, the hooks' code and every plugin, so that one branch instruction (+-128 MB) reaches
 * anything in it. `rw` is where it's written now, `exec` where it runs. */
typedef struct Image {
    uint8_t *rw;
    uint64_t exec;
    size_t size;
} Image;

/* symbols.c: the game's names, from gta_sa.symbols.txt */
typedef struct Symbols {
    struct SymbolEntry { const char *name; uint32_t offset; } *byName;
    uint32_t *offsets; /* ascending */
    size_t count;
} Symbols;
bool symbols_parse(Symbols *symbols, char *text, size_t length); /* keeps pointers into text, and changes it */
bool symbols_find(const Symbols *symbols, const char *name, uint32_t *offset); /* false: none, or several */
bool symbols_has_offset(const Symbols *symbols, uint32_t offset);

/* nro.c: the game's file */
typedef struct GameNro {
    uint32_t start, mod, unused[2];
    char magic[4];
    uint32_t version, size, flags;
    struct { uint32_t offset, size; } segments[3]; /* text, rodata, data */
    uint32_t bss, reserved;
    uint8_t buildId[32];
} GameNro;
bool nro_valid(const uint8_t *file, size_t length);
/* How many of the NRO's own pointers into its code land on a function of `symbols`, in percent */
int nro_symbols_match(const uint8_t *image, const Symbols *symbols);

/* elf.c: the plugins */
#define MAX_SEGMENTS 8
typedef struct Plugin {
    char name[64];
    const uint8_t *file;
    size_t fileSize;
    Image image; /* its own part of the block */
    struct { uint32_t offset, size, flags; } segments[MAX_SEGMENTS]; /* whole pages */
    int numSegments;
    const void *symtab;
    const char *strtab;
    uint32_t numSymbols;
    uint32_t initArray, initCount, init;
    bool ready;
} Plugin;
/* The address of `name`, or 0. */
typedef uint64_t (*Resolver)(const char *name);
/* NULL, or why it can't be used. Fills `image.size`. */
const char *elf_inspect(Plugin *plugin);
/* Writes it to plugin->image and links it. false: a name is missing, each one logged. */
bool elf_link(Plugin *plugin, Resolver resolve);
uint64_t elf_export(const Plugin *plugin, const char *name);

/* hook.c */
#define HOOK_POOL_SIZE 0x10000
#define HOOK_SLOT_SIZE 64
/* The instructions of a hook of the function at `target`, whose first instruction is `first`: writes the slot, to run
 * at `slotAddress`, and the branch to put at `target`. The slot's second half is the original's entry, at +16.
 * false: that instruction can't be moved. */
bool hook_encode(uint32_t *slot, uint64_t slotAddress, uint64_t target, uint32_t first, uint64_t detour,
                 uint32_t *branch);

/* runtime.c: from the hook of the game's main() on */
#define MAX_PLUGINS 32
typedef struct Loader {
    Symbols symbols;
    uint64_t gameBase;
    Image pool;
    int numHooks;
    Plugin plugins[MAX_PLUGINS];
    int numPlugins;
    char root[256];   /* the game's folder */
    char overload[64]; /* global.ini's OverloadFromFolder */
    bool loadPlugins, scriptsOnly;
    int (*gameMain)(int argc, char **argv);
} Loader;
extern Loader g_loader;

void loader_defaults(const char *root);
void loader_read_ini(char *text);
uint8_t *loader_read_file(const char *path, size_t *size); /* malloc'ed; NULL: it can't be read, or it's empty */
/* Finds and reads the .asi files, and lays them out from `offset` of the block. The block's size so far. */
size_t loader_find_plugins(size_t offset);
/* With the block's addresses known: links the plugins. */
void loader_link_plugins(const Image *block);
uint64_t loader_resolve(const char *name);
/* Hooks at a time when the target can't be running or executable yet: `target` is where it's written. */
bool loader_hook_main(uint8_t *writableMain);
int loader_main(int argc, char **argv);
void overrides_start(void);

/* main_switch.c, host_linux.c */
void *platform_make_writable(uint64_t address, size_t size); /* within one page */
void platform_done_writing(void *writable, uint64_t address, size_t size);
uint64_t lent_function(const char *name);
uint64_t platform_resolve(const char *name);
/* The log before the game runs: the game's stdio takes over in loader_main */
void loader_log(const char *format, ...) __attribute__((format(printf, 1, 2)));

#ifdef __cplusplus
}
#endif
#endif
