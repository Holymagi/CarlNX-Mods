/*
 * CarlNX-ASI.nro: starts sdmc:/switch/CarlNX/gta_sa.nro, as it is, with its .asi plugins.
 *
 * It does hbloader's work once more, inside the process hbloader made: the game goes in the heap, from there to a free
 * code address, and starts with what's left of the heap. The plugins and the hooks' code sit right after the game.
 */
#include "loader.h"

#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

#define ROOT "sdmc:/switch/CarlNX"
#define GAME ROOT "/gta_sa.nro"
#define LOADER_HEAP 0x4000000 /* the symbols file and the plugins, as files */

extern uint64_t g_exceptionEntry;
int launch_game(ConfigEntry *environment, uint64_t entry);
void NX_NORETURN __nx_exit(Result rc, LoaderReturnFn retaddr);

static ConfigEntry *s_environment; /* hbloader's, or NULL when an emulator started this */
static uint8_t *s_space;           /* the heap past the loader's own */
static size_t s_spaceSize;
static Handle s_process;
static FILE *s_log;

/* ---- libnx's start, in place of its defaults ---- */

/* envSetup writes hbloader's value here. libnx only has it with its applet service, which this doesn't use: without it
 * the write goes to address 0, which crashes a Switch and which Citron lets through */
u32 __nx_applet_type;

void newlibSetup(void);
void virtmemSetup(void);
void argvSetup(void);
void __libnx_init_thread(void);
void __libnx_init_cwd(void);
void __libc_init_array(void);

void __libnx_initheap(void)
{
    extern char *fake_heap_start, *fake_heap_end;
    void *heap = envGetHeapOverrideAddr();
    u64 size = envGetHeapOverrideSize();
    if (!envHasHeapOverride()) {
        u64 total = 0, used = 0;
        svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
        svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
        size = (total - used - 0x200000) & ~0x1FFFFFull;
        Result rc = svcSetHeapSize(&heap, size);
        if (R_FAILED(rc))
            diagAbortWithResult(rc);
    }
    if (size < 4 * LOADER_HEAP)
        diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_HeapAllocFailed));
    fake_heap_start = heap;
    fake_heap_end = fake_heap_start + LOADER_HEAP;
    s_space = (uint8_t *)(((uintptr_t)fake_heap_end + 0xfff) & ~0xfffull);
    s_spaceSize = ((uintptr_t)heap + size - (uintptr_t)s_space) & ~0xfffull;
}

/* Only files: the game opens the other services itself */
void __appInit(void)
{
    Result rc = smInitialize();
    if (R_FAILED(rc))
        diagAbortWithResult(rc);
    if (hosversionGet() == 0 && R_SUCCEEDED(setsysInitialize())) {
        SetSysFirmwareVersion fw;
        if (R_SUCCEEDED(setsysGetFirmwareVersion(&fw)))
            hosversionSet(MAKEHOSVERSION(fw.major, fw.minor, fw.micro));
        setsysExit();
    }
    rc = fsInitialize();
    if (R_FAILED(rc))
        diagAbortWithResult(rc);
    fsdevMountSdmc();
    __libnx_init_cwd();
}

void __appExit(void)
{
    fsdevUnmountAll();
    fsExit();
    smExit();
}

void __libnx_init(void *environment, Handle mainThread, void *returnAddress)
{
    s_environment = environment;
    envSetup(environment, mainThread, returnAddress);
    newlibSetup();
    virtmemSetup();
    __libnx_initheap();
    __libnx_init_thread();
    argvSetup();
    __appInit();
    __libc_init_array();
}

/* ---- what loader.h asks of the platform ---- */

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

uint64_t platform_resolve(const char *name)
{
    return lent_function(name);
}

/* Code is never writable in place: its page is mapped a second time to write to it */
void *platform_make_writable(uint64_t address, size_t size)
{
    (void)size;
    virtmemLock();
    uint8_t *alias = virtmemFindAslr(0x1000, 0x1000);
    Result rc = alias ? svcMapProcessMemory(alias, s_process, address & ~0xfffull, 0x1000) : 1;
    virtmemUnlock();
    return R_SUCCEEDED(rc) ? alias + (address & 0xfff) : NULL;
}

void platform_done_writing(void *writable, uint64_t address, size_t size)
{
    armDCacheFlush(writable, size);
    svcUnmapProcessMemory((void *)((uintptr_t)writable & ~0xfffull), s_process, address & ~0xfffull, 0x1000);
    armICacheInvalidate((void *)address, size);
}

/* ---- the start ---- */

static void receive_process(void *session)
{
    Handle handle = (Handle)(uintptr_t)session;
    s32 index = 0;
    hipcMakeRequestInline(armGetTls());
    if (R_SUCCEEDED(svcReplyAndReceive(&index, &handle, 1, INVALID_HANDLE, UINT64_MAX))) {
        HipcParsedRequest request = hipcParseRequest(armGetTls());
        if (request.meta.num_copy_handles == 1)
            s_process = request.data.copy_handles[0];
    }
    svcCloseHandle(handle);
}

/* This process's own handle, which the calls that map code want. hbloader gives it; without it, a message to oneself
 * turns the "this process" constant into one, as in hbloader's getOwnProcessHandle */
static bool find_process_handle(void)
{
    s_process = envGetOwnProcessHandle();
    if (s_process != INVALID_HANDLE)
        return true;
    Handle server, client;
    if (R_FAILED(svcCreateSession(&server, &client, 0, 0)))
        return false;
    Thread thread;
    if (R_SUCCEEDED(threadCreate(&thread, receive_process, (void *)(uintptr_t)server, NULL, 0x4000, 0x20, 0))) {
        threadStart(&thread);
        hipcMakeRequestInline(armGetTls(), .num_copy_handles = 1, ).copy_handles[0] = CUR_PROCESS_HANDLE;
        svcSendSyncRequest(client);
        threadWaitForExit(&thread);
        threadClose(&thread);
    }
    svcCloseHandle(client);
    return s_process != INVALID_HANDLE;
}

static bool read_game(void)
{
    FILE *file = fopen(GAME, "rb");
    if (!file) {
        loader_log("there is no " GAME);
        return false;
    }
    setvbuf(file, NULL, _IONBF, 0);
    size_t length = fread(s_space, 1, 0x8000000, file);
    fclose(file);
    if (!nro_valid(s_space, length)) {
        loader_log(GAME " isn't a homebrew this can start");
        return false;
    }
    return true;
}

/* The names of the game's functions. false: the game starts with no plugins */
static bool read_symbols(void)
{
    size_t size;
    char *text = (char *)loader_read_file(ROOT "/gta_sa.elf.symbols.txt", &size); /* its name in CarlNX's build */
    if (!text)
        text = (char *)loader_read_file(ROOT "/gta_sa.symbols.txt", &size);
    if (!text || !symbols_parse(&g_loader.symbols, text, size)) {
        loader_log("no plugins: there is no gta_sa.elf.symbols.txt next to gta_sa.nro (it comes with each CarlNX version)");
        return false;
    }
    int match = nro_symbols_match(s_space, &g_loader.symbols);
    loader_log("symbols: %zu, %d%% of the game's own pointers match", g_loader.symbols.count, match);
    if (match < 90) {
        loader_log("no plugins: gta_sa.elf.symbols.txt is another CarlNX version's than gta_sa.nro");
        return false;
    }
    return true;
}

static bool set_permission(uint64_t address, uint64_t size, u32 permission)
{
    Result rc = size ? svcSetProcessMemoryPermission(s_process, address, size, permission) : 0;
    if (R_FAILED(rc))
        loader_log("svcSetProcessMemoryPermission(0x%lx, 0x%lx, %u): 0x%x", address, size, permission, rc);
    return R_SUCCEEDED(rc);
}

static bool map_block(const Image *block, const GameNro *game, size_t gameSize)
{
    armDCacheFlush(block->rw, block->size);
    Result rc = svcMapProcessCodeMemory(s_process, block->exec, (u64)block->rw, block->size);
    if (R_FAILED(rc)) {
        loader_log("svcMapProcessCodeMemory: 0x%x", rc);
        return false;
    }
    bool good = set_permission(block->exec, game->segments[0].size, Perm_Rx) &&
                set_permission(block->exec + game->segments[1].offset, game->segments[1].size, Perm_R) &&
                set_permission(block->exec + game->segments[2].offset, gameSize - game->segments[2].offset, Perm_Rw) &&
                set_permission(g_loader.pool.exec, HOOK_POOL_SIZE, Perm_Rx);
    for (int i = 0; good && i < g_loader.numPlugins; i++)
        for (int j = 0; good && j < g_loader.plugins[i].numSegments; j++) {
            u32 flags = g_loader.plugins[i].segments[j].flags;
            good = set_permission(g_loader.plugins[i].image.exec + g_loader.plugins[i].segments[j].offset,
                                  g_loader.plugins[i].segments[j].size,
                                  flags & 1 ? Perm_Rx : flags & 2 ? Perm_Rw : Perm_R);
        }
    /* no armICacheInvalidate: the kernel does it with Perm_Rx, and it would crash on pages that have no permission */
    return good;
}

/* The heap goes back to hbloader whole, for the next homebrew */
static bool unmap_block(const Image *block)
{
    for (uint64_t at = block->exec; at < block->exec + block->size;) {
        MemoryInfo info;
        u32 page;
        if (R_FAILED(svcQueryMemory(&info, &page, at)))
            return false;
        uint64_t size = info.addr + info.size - at;
        if (size > block->exec + block->size - at)
            size = block->exec + block->size - at;
        if (R_FAILED(svcUnmapProcessCodeMemory(s_process, at, (u64)block->rw + (at - block->exec), size)))
            return false;
        at += size;
    }
    return true;
}

/* The game's start-up information: hbloader's own, with the smaller heap and the game's path */
static ConfigEntry *make_environment(uint8_t *heap, size_t heapSize)
{
    static ConfigEntry entries[34];
    static char arguments[] = GAME;
    int count = 0;
    for (ConfigEntry *entry = s_environment; entry && entry->Key != EntryType_EndOfList && count < 30; entry++)
        if (entry->Key != EntryType_OverrideHeap && entry->Key != EntryType_Argv)
            entries[count++] = *entry;
    if (!s_environment) {
        entries[count++] = (ConfigEntry){EntryType_MainThreadHandle, 0, {envGetMainThreadHandle(), 0}};
        entries[count++] = (ConfigEntry){EntryType_ProcessHandle, 0, {s_process, 0}};
        entries[count++] = (ConfigEntry){EntryType_AppletType, 0, {AppletType_Application, 0}};
        entries[count++] = (ConfigEntry){EntryType_SyscallAvailableHint, 0, {UINT64_MAX, UINT64_MAX}};
    }
    entries[count++] = (ConfigEntry){EntryType_OverrideHeap, EntryFlag_IsMandatory, {(u64)heap, heapSize}};
    entries[count++] = (ConfigEntry){EntryType_Argv, 0, {0, (u64)arguments}};
    entries[count] = (ConfigEntry){EntryType_EndOfList, 0, {0, 0}};
    return entries;
}

static int stop(void)
{
    if (s_log)
        fclose(s_log);
    s_log = NULL;
    return 1;
}

int main(void)
{
    s_log = fopen(ROOT "/user/asi_loader.log", "w");
    if (s_log)
        setvbuf(s_log, NULL, _IOLBF, 0); /* a crash leaves what was logged up to it */
    loader_log("CarlNX ASI loader " VERSION);
    loader_defaults(ROOT);
    size_t iniSize;
    char *ini = (char *)loader_read_file(ROOT "/global.ini", &iniSize);
    if (ini && (ini = realloc(ini, iniSize + 1))) {
        ini[iniSize] = '\0';
        loader_read_ini(ini);
    }
    if (!find_process_handle()) {
        loader_log("no handle of this process: the game can't be started");
        return stop();
    }
    if (!read_game())
        return stop();
    GameNro game = *(GameNro *)s_space;
    size_t gameSize = (game.segments[2].offset + game.segments[2].size + (size_t)game.bss + 0xfff) & ~0xfffull;
    memset(s_space + game.size, 0, gameSize + HOOK_POOL_SIZE - game.size);
    bool mods = g_loader.loadPlugins && read_symbols();

    Image block = {s_space, 0, gameSize + HOOK_POOL_SIZE};
    if (mods)
        block.size = loader_find_plugins(block.size);
    memset(s_space + gameSize, 0, block.size - gameSize);
    virtmemLock();
    block.exec = (uint64_t)virtmemFindCodeMemory(block.size, 0x1000);
    virtmemUnlock();
    g_loader.gameBase = block.exec;
    g_loader.pool = (Image){block.rw + gameSize, block.exec + gameSize, HOOK_POOL_SIZE};
    uint32_t mainOffset;
    if (mods && symbols_find(&g_loader.symbols, "main", &mainOffset)) {
        loader_link_plugins(&block);
        loader_hook_main(block.rw + mainOffset);
    }
    loader_log("gta_sa.nro at 0x%lx", block.exec);
    if (!map_block(&block, &game, gameSize))
        return stop();

    ConfigEntry *environment = make_environment(s_space + block.size, s_spaceSize - block.size);
    stop();
    __appExit();
    /* the game's libnx keeps its own thread data in the same place */
    uint8_t tls[0x200];
    memcpy(tls, armGetTls(), sizeof(tls));
    g_exceptionEntry = block.exec;
    int result = launch_game(environment, block.exec);
    g_exceptionEntry = 0;
    memcpy(armGetTls(), tls, sizeof(tls));
    if (!unmap_block(&block))
        svcOutputDebugString("CarlNX-ASI: the game is still mapped", 36);
    __nx_exit(result, envGetExitFuncPtr());
}
