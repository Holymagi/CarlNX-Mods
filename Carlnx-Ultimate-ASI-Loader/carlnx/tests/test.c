/* ARM64 Linux: make test. The hooks and the plugin linker, on real code */
#include "../loader/loader.h"
#include "../sdk/carlnx_asi.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

int call(void *function, long x1);
extern char t_plain[], t_b[], t_bl[], t_cbz[], t_cbnz[], t_tbz[], t_bcond[], t_adr[], t_adrp[], t_ldr_x[], t_ldr_w[],
    t_ldrsw[], t_ldr_s[], t_ldr_d[], t_ldr_q[];

static char s_lastLog[256];
void loader_log(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(s_lastLog, sizeof(s_lastLog), format, args);
    va_end(args);
}
uint64_t platform_resolve(const char *name) { (void)name; return 0; }
void overrides_start(void) {}
int asi_override_files(int priority, asi_file_override callback) { return !!callback * priority; }
void *platform_make_writable(uint64_t address, size_t size)
{
    uint64_t page = address & ~0xfffull;
    return mprotect((void *)page, address + size - page, 7) ? NULL : (void *)address;
}
void platform_done_writing(void *writable, uint64_t address, size_t size)
{
    (void)writable;
    __builtin___clear_cache((char *)address, (char *)address + size);
}

int s_calls;
int (*s_original)(long, long);
void detour(void); /* hooks.s: counts, and goes on to s_original with every register and flag as they were */

static void test_hooks(void)
{
    static const struct { const char *name; void *function; } all[] = {
        {"plain", t_plain}, {"b", t_b}, {"bl", t_bl}, {"cbz", t_cbz}, {"cbnz", t_cbnz}, {"tbz", t_tbz},
        {"b.cond", t_bcond}, {"adr", t_adr}, {"adrp", t_adrp}, {"ldr x", t_ldr_x}, {"ldr w", t_ldr_w},
        {"ldrsw", t_ldrsw}, {"ldr s", t_ldr_s}, {"ldr d", t_ldr_d}, {"ldr q", t_ldr_q}};
    for (size_t i = 0; i < sizeof(all) / sizeof(*all); i++) {
        assert(call(all[i].function, 0) == 1 && call(all[i].function, 1) == 2);
        assert(asi_hook(all[i].function, detour, (void **)&s_original));
        s_calls = 0;
        int zero = call(all[i].function, 0), one = call(all[i].function, 1);
        if (zero != 1 || one != 2 || s_calls != 2) {
            printf("hook of %s: %d %d, %d calls\n", all[i].name, zero, one, s_calls);
            exit(1);
        }
    }
    /* a second hook of one function calls the first */
    void *second;
    assert(asi_hook(t_plain, detour, &second));
    uint32_t code[16], branch;
    assert(!hook_encode(code, 0x10000000, 0, 0xd503201f, 0, &branch)); /* too far */
    assert(!hook_encode(code, 0x1000, 0, 0xd8000000, 0, &branch));     /* prfm */
}

static void test_symbols(void)
{
    char text[] = "# gta_sa.elf arm64 ELF, base 0x0, PIE, sha256 0\n00000010 _ZN1A1bEv\tA::b()\n00000020 twice\n"
                  "00000030 twice\n00000040 main\n00000040 alias\n00000050 cut";
    Symbols symbols;
    uint32_t offset;
    assert(symbols_parse(&symbols, text, strlen(text)) && symbols.count == 5);
    assert(symbols_find(&symbols, "_ZN1A1bEv", &offset) && offset == 0x10);
    assert(symbols_find(&symbols, "main", &offset) && offset == 0x40);
    assert(!symbols_find(&symbols, "twice", &offset) && !symbols_find(&symbols, "cut", &offset));
    assert(symbols_has_offset(&symbols, 0x30) && !symbols_has_offset(&symbols, 0x31));
}

static int host_add(int a, int b) { return a + b; }
static uint64_t resolve(const char *name) { return strcmp(name, "host_add") ? 0 : (uint64_t)host_add; }

static void test_plugin(const char *path)
{
    Plugin plugin = {.name = "plugin"};
    plugin.file = loader_read_file(path, &plugin.fileSize);
    assert(plugin.file && !elf_inspect(&plugin));
    plugin.image.rw = mmap(NULL, plugin.image.size, 7, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    plugin.image.exec = (uint64_t)plugin.image.rw;
    assert(!elf_link(&plugin, resolve) && strstr(s_lastLog, "missing")); /* host_missing */
    assert(!strstr(s_lastLog, "maybe"));                                 /* a weak one is only 0 */
    __builtin___clear_cache((char *)plugin.image.rw, (char *)plugin.image.rw + plugin.image.size);
    int (*run)(int) = (int (*)(int))elf_export(&plugin, "run");
    assert(run && run(5) == 5 + 7 + 100);
    assert(!elf_export(&plugin, "hidden") && plugin.initCount == 1);

    /* damaged files are refused, never read past */
    uint8_t *damaged = malloc(plugin.fileSize);
    srand(1);
    for (int round = 0; round < 20000; round++) {
        Plugin bad = {.name = "bad", .file = damaged, .fileSize = plugin.fileSize};
        memcpy(damaged, plugin.file, plugin.fileSize);
        for (int i = 0; i < 3; i++)
            damaged[rand() % (round % 2 ? 0x200 : plugin.fileSize)] = rand();
        if (!elf_inspect(&bad)) {
            bad.image.rw = calloc(1, bad.image.size);
            bad.image.exec = (uint64_t)bad.image.rw;
            elf_link(&bad, resolve);
            free(bad.image.rw);
        }
    }
    Plugin windows = {.file = (const uint8_t *)"MZ....", .fileSize = 6};
    assert(strstr(elf_inspect(&windows), "Windows"));
}

static void test_ini(void)
{
    char ini[] = "[GlobalSets]\r\nLoadPlugins = 0 ; off\r\n;LoadFromScriptsOnly=0\r\nLoadFromScriptsOnly=1\r\n"
                 "[FileLoader]\r\nOverloadFromFolder=mods\r\n";
    loader_defaults("/game");
    loader_read_ini(ini);
    assert(!g_loader.loadPlugins && g_loader.scriptsOnly && !strcmp(g_loader.overload, "mods"));
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    uint8_t *pool = MAP_FAILED;
    for (uint64_t at = ((uint64_t)main + 0x1000000) & ~0xffffull; pool == MAP_FAILED; at += 0x10000)
        pool = mmap((void *)at, HOOK_POOL_SIZE, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    g_loader.pool = (Image){pool, (uint64_t)pool, HOOK_POOL_SIZE};
    test_hooks();
    test_symbols();
    test_plugin(argv[1]);
    test_ini();
    puts("all passed");
    return 0;
}
