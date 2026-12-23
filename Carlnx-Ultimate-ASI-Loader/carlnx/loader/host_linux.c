/* The PC test host: LD_PRELOAD=asi_host.so CARLNX_ROOT=<the game's folder> gta_sa --data <the same>, with CarlNX's
 * headless ARM64 Linux build (under qemu-aarch64). The loader's own code is the Switch's; only the mapping isn't. */
#define _GNU_SOURCE
#include "loader.h"

#include <dlfcn.h>
#include <link.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static FILE *s_log;

void loader_log(const char *format, ...)
{
    if (!s_log)
        return;
    va_list args;
    va_start(args, format);
    vfprintf(s_log, format, args);
    va_end(args);
    fputc('\n', s_log);
}

uint64_t platform_resolve(const char *name) { return (uint64_t)dlsym(RTLD_DEFAULT, name); }

void *platform_make_writable(uint64_t address, size_t size)
{
    uint64_t page = address & ~0xfffull;
    return mprotect((void *)page, ((address + size + 0xfff) & ~0xfffull) - page, 7) ? NULL : (void *)address;
}

void platform_done_writing(void *writable, uint64_t address, size_t size)
{
    __builtin___clear_cache((char *)address, (char *)address + size);
    (void)writable;
}

static int first_module(struct dl_phdr_info *info, size_t size, void *data)
{
    (void)size;
    uint64_t *range = data;
    range[0] = info->dlpi_addr;
    for (int i = 0; i < info->dlpi_phnum; i++)
        if (info->dlpi_phdr[i].p_type == PT_LOAD)
            range[1] = info->dlpi_addr + info->dlpi_phdr[i].p_vaddr + info->dlpi_phdr[i].p_memsz;
    return 1;
}

__attribute__((constructor)) static void start(void)
{
    const char *root = getenv("CARLNX_ROOT");
    char path[600];
    uint64_t game[2] = {0, 0};
    if (!root)
        return;
    loader_defaults(root);
    snprintf(path, sizeof(path), "%s/user/asi_loader.log", root);
    s_log = fopen(path, "w");
    dl_iterate_phdr(first_module, game);
    g_loader.gameBase = game[0];

    ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 20);
    size_t size;
    strcpy(path + (length > 0 ? length : 0), ".symbols.txt");
    char *text = (char *)loader_read_file(path, &size);
    if (!text || !symbols_parse(&g_loader.symbols, text, size)) {
        loader_log("no %s", path);
        return;
    }
    snprintf(path, sizeof(path), "%s/global.ini", root);
    char *ini = (char *)loader_read_file(path, &size);
    if (ini && (ini = realloc(ini, size + 1))) {
        ini[size] = '\0';
        loader_read_ini(ini);
    }

    size = loader_find_plugins(HOOK_POOL_SIZE);
    size = (size + 0xfff) & ~0xfffull;
    uint8_t *block = MAP_FAILED;
    for (uint64_t at = (game[1] - 0x7000000) & ~0xffffull; block == MAP_FAILED && at < game[0] + 0x7000000;
         at += 0x10000)
        block = mmap((void *)at, size, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (block == MAP_FAILED) {
        loader_log("no room next to the game");
        return;
    }
    uint8_t *source = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (source == MAP_FAILED)
        return;
    Image image = {source, (uint64_t)block, size};
    g_loader.pool = (Image){source, (uint64_t)block, HOOK_POOL_SIZE};
    loader_link_plugins(&image);
    uint8_t *main = (uint8_t *)loader_resolve("main");
    if (platform_make_writable((uint64_t)main, 4))
        loader_hook_main(main);
    /* as the Switch's kernel does, and Citron doesn't: what was mapped as code can't be read at its old place, and each
     * segment has only its own permissions */
    memcpy(block, source, size);
    mprotect(source, size, PROT_NONE);
    mprotect(block, size, PROT_NONE);
    mprotect(block, HOOK_POOL_SIZE, PROT_READ | PROT_EXEC);
    for (int i = 0; i < g_loader.numPlugins; i++)
        for (int j = 0; j < g_loader.plugins[i].numSegments; j++) {
            uint32_t flags = g_loader.plugins[i].segments[j].flags;
            mprotect((uint8_t *)g_loader.plugins[i].image.exec + g_loader.plugins[i].segments[j].offset,
                     g_loader.plugins[i].segments[j].size,
                     flags & 1 ? PROT_READ | PROT_EXEC : flags & 2 ? PROT_READ | PROT_WRITE : PROT_READ);
        }
    __builtin___clear_cache((char *)block, (char *)block + HOOK_POOL_SIZE);
    platform_done_writing(main, (uint64_t)main, 4);
    fclose(s_log);
    s_log = NULL;
}
