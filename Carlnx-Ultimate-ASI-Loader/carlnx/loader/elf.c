#include "loader.h"

#include <string.h>

typedef struct { uint8_t ident[16]; uint16_t type, machine; uint32_t version; uint64_t entry, phoff, shoff;
                 uint32_t flags; uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx; } Ehdr;
typedef struct { uint32_t type, flags; uint64_t offset, vaddr, paddr, filesz, memsz, align; } Phdr;
typedef struct { uint32_t name; uint8_t info, other; uint16_t shndx; uint64_t value, size; } Sym;
typedef struct { uint64_t offset, info; int64_t addend; } Rela;
typedef struct { int64_t tag; uint64_t value; } Dyn;

enum { PT_LOAD = 1, PT_DYNAMIC = 2, PT_TLS = 7 };
enum { DT_PLTRELSZ = 2, DT_HASH = 4, DT_STRTAB = 5, DT_SYMTAB = 6, DT_RELA = 7, DT_RELASZ = 8, DT_STRSZ = 10,
       DT_INIT = 12, DT_JMPREL = 23, DT_INIT_ARRAY = 25, DT_INIT_ARRAYSZ = 27, DT_RELR = 36 };
enum { R_ABS64 = 257, R_GLOB_DAT = 1025, R_JUMP_SLOT = 1026, R_RELATIVE = 1027 };

static bool within(uint64_t offset, uint64_t size, uint64_t limit) { return offset <= limit && size <= limit - offset; }

static const Phdr *headers(const Plugin *plugin) { return (const Phdr *)(plugin->file + ((const Ehdr *)plugin->file)->phoff); }

const char *elf_inspect(Plugin *plugin)
{
    const Ehdr *elf = (const Ehdr *)plugin->file;
    if (plugin->fileSize >= 2 && !memcmp(plugin->file, "MZ", 2))
        return "a Windows plugin: it needs a version built for CarlNX (ARM64)";
    if (plugin->fileSize < sizeof(Ehdr) || memcmp(elf->ident, "\177ELF\2\1", 6) || elf->machine != 183 ||
        elf->type != 3)
        return "not an ARM64 shared library";
    if (elf->phentsize != sizeof(Phdr) || (elf->phoff & 7) ||
        !within(elf->phoff, (uint64_t)elf->phnum * sizeof(Phdr), plugin->fileSize))
        return "a damaged file";

    uint64_t end = 0;
    plugin->numSegments = 0;
    for (int i = 0; i < elf->phnum; i++) {
        const Phdr *ph = headers(plugin) + i;
        if (ph->type == PT_TLS)
            return "it has thread-local variables, which the loader can't give it";
        if (ph->type != PT_LOAD || !ph->memsz)
            continue;
        if (!within(ph->offset, ph->filesz, plugin->fileSize) || ph->filesz > ph->memsz ||
            !within(ph->vaddr, ph->memsz, 0x4000000))
            return "a damaged file, or over 64 MB";
        uint64_t start = ph->vaddr & ~0xfffull, stop = (ph->vaddr + ph->memsz + 0xfff) & ~0xfffull;
        if (start < end || plugin->numSegments == MAX_SEGMENTS)
            return "its segments share pages (link it with sdk/asi.mk's options)";
        if ((ph->flags & 3) == 3)
            return "it has memory both writable and executable";
        plugin->segments[plugin->numSegments].offset = start;
        plugin->segments[plugin->numSegments].size = stop - start;
        plugin->segments[plugin->numSegments++].flags = ph->flags;
        end = stop;
    }
    if (!end)
        return "nothing to load";
    plugin->image.size = end;
    return NULL;
}

static bool relocate(Plugin *plugin, uint64_t table, uint64_t size, Resolver resolve, bool *linked)
{
    uint64_t limit = plugin->image.size;
    if (!within(table, size, limit) || (table & 7))
        return false;
    const Sym *symbols = plugin->symtab;
    for (uint64_t i = 0; i < size / sizeof(Rela); i++) {
        const Rela *rela = (const Rela *)(plugin->image.rw + table) + i;
        uint32_t type = (uint32_t)rela->info, index = rela->info >> 32;
        if (!within(rela->offset, 8, limit) || index >= plugin->numSymbols)
            return false;
        uint64_t value = 0;
        if (type == R_RELATIVE) {
            value = plugin->image.exec + rela->addend;
        } else if (type == R_ABS64 || type == R_GLOB_DAT || type == R_JUMP_SLOT) {
            const Sym *symbol = symbols + index;
            const char *name = plugin->strtab + symbol->name;
            if (symbol->shndx)
                value = plugin->image.exec + symbol->value;
            else if (!(value = resolve(name)) && symbol->info >> 4 != 2) { /* a weak one may be missing */
                loader_log("%s: the game has no \"%s\"", plugin->name, name);
                *linked = false;
            }
            if (value)
                value += rela->addend;
        } else if (type) {
            loader_log("%s: unknown relocation %u", plugin->name, type);
            return false;
        }
        if (type)
            memcpy(plugin->image.rw + rela->offset, &value, 8);
    }
    return true;
}

bool elf_link(Plugin *plugin, Resolver resolve)
{
    const Ehdr *elf = (const Ehdr *)plugin->file;
    uint64_t dynamic = 0, dynamicSize = 0, limit = plugin->image.size;
    for (int i = 0; i < elf->phnum; i++) {
        const Phdr *ph = headers(plugin) + i;
        if (ph->type == PT_LOAD)
            memcpy(plugin->image.rw + ph->vaddr, plugin->file + ph->offset, ph->filesz);
        else if (ph->type == PT_DYNAMIC)
            dynamic = ph->vaddr, dynamicSize = ph->memsz;
    }
    if (!dynamicSize || (dynamic & 7) || !within(dynamic, dynamicSize, limit)) {
        loader_log("%s: no dynamic section", plugin->name);
        return false;
    }

    uint64_t tags[37] = {0};
    for (const Dyn *dyn = (const Dyn *)(plugin->image.rw + dynamic);
         (uint8_t *)(dyn + 1) <= plugin->image.rw + dynamic + dynamicSize && dyn->tag; dyn++)
        if (dyn->tag > 0 && dyn->tag < 37)
            tags[dyn->tag] = dyn->value;
    if (tags[DT_RELR] || !tags[DT_HASH] || !within(tags[DT_HASH], 8, limit) || !tags[DT_STRTAB] ||
        !tags[DT_STRSZ] || !within(tags[DT_STRTAB], tags[DT_STRSZ], limit)) {
        loader_log("%s: linked with options the loader doesn't read (see sdk/asi.mk)", plugin->name);
        return false;
    }
    plugin->numSymbols = ((const uint32_t *)(plugin->image.rw + tags[DT_HASH]))[1]; /* nchain */
    plugin->symtab = plugin->image.rw + tags[DT_SYMTAB];
    plugin->strtab = (const char *)plugin->image.rw + tags[DT_STRTAB];
    bool good = within(tags[DT_SYMTAB], (uint64_t)plugin->numSymbols * sizeof(Sym), limit) &&
                !plugin->strtab[tags[DT_STRSZ] - 1];
    for (uint32_t i = 0; good && i < plugin->numSymbols; i++)
        good = ((const Sym *)plugin->symtab)[i].name < tags[DT_STRSZ];
    bool linked = true;
    good = good && relocate(plugin, tags[DT_RELA], tags[DT_RELASZ], resolve, &linked) &&
           relocate(plugin, tags[DT_JMPREL], tags[DT_PLTRELSZ], resolve, &linked) &&
           within(tags[DT_INIT_ARRAY], tags[DT_INIT_ARRAYSZ], limit) && tags[DT_INIT] < limit;
    if (!good)
        loader_log("%s: a damaged file", plugin->name);
    plugin->init = tags[DT_INIT];
    plugin->initArray = tags[DT_INIT_ARRAY];
    plugin->initCount = tags[DT_INIT_ARRAYSZ] / 8;
    return plugin->ready = good && linked;
}

uint64_t elf_export(const Plugin *plugin, const char *name)
{
    const Sym *symbols = plugin->symtab;
    for (uint32_t i = 1; i < plugin->numSymbols; i++)
        if (symbols[i].shndx && symbols[i].info >> 4 && !strcmp(plugin->strtab + symbols[i].name, name))
            return plugin->image.exec + symbols[i].value;
    return 0;
}
