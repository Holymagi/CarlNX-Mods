#include "loader.h"

#include <stdlib.h>
#include <string.h>

static int by_name(const void *a, const void *b)
{
    return strcmp(((const struct SymbolEntry *)a)->name, ((const struct SymbolEntry *)b)->name);
}

/* CarlNX/tools/linksymbols.py's format: `hex-address name`, then maybe a tab and the readable name, by address */
bool symbols_parse(Symbols *symbols, char *text, size_t length)
{
    char *end = text + length;
    size_t lines = 1;
    for (char *c = text; c < end; c++)
        lines += *c == '\n';
    symbols->byName = malloc(lines * sizeof(*symbols->byName));
    symbols->offsets = malloc(lines * sizeof(*symbols->offsets));
    symbols->count = 0;
    if (!symbols->byName || !symbols->offsets)
        return false;

    for (char *line = text; line < end;) {
        char *next = memchr(line, '\n', end - line);
        if (!next)
            break; /* the file ends in a newline: anything else is cut short */
        *next = '\0';
        if (*line != '#') {
            char *name;
            unsigned long long offset = strtoull(line, &name, 16);
            if (name != line && *name == ' ' && offset <= UINT32_MAX) {
                name++;
                name[strcspn(name, "\t\r")] = '\0';
                symbols->byName[symbols->count].name = name;
                symbols->byName[symbols->count].offset = (uint32_t)offset;
                symbols->offsets[symbols->count++] = (uint32_t)offset;
            }
        }
        line = next + 1;
    }
    qsort(symbols->byName, symbols->count, sizeof(*symbols->byName), by_name);
    return symbols->count != 0;
}

bool symbols_find(const Symbols *symbols, const char *name, uint32_t *offset)
{
    struct SymbolEntry key = {name, 0};
    struct SymbolEntry *found =
        bsearch(&key, symbols->byName, symbols->count, sizeof(key), by_name);
    if (!found)
        return false;
    struct SymbolEntry *last = symbols->byName + symbols->count - 1;
    if ((found > symbols->byName && !strcmp(found[-1].name, name) && found[-1].offset != found->offset) ||
        (found < last && !strcmp(found[1].name, name) && found[1].offset != found->offset))
        return false; /* several files' statics of one name */
    *offset = found->offset;
    return true;
}

bool symbols_has_offset(const Symbols *symbols, uint32_t offset)
{
    size_t low = 0, high = symbols->count;
    while (low < high) {
        size_t middle = (low + high) / 2;
        if (symbols->offsets[middle] < offset)
            low = middle + 1;
        else
            high = middle;
    }
    return low < symbols->count && symbols->offsets[low] == offset;
}
