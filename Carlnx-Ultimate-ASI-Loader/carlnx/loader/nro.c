#include "loader.h"

#include <string.h>

bool nro_valid(const uint8_t *file, size_t length)
{
    const GameNro *nro = (const GameNro *)file;
    if (length < 0x80 || memcmp(nro->magic, "NRO0", 4) || nro->size > length || nro->bss > 0x10000000)
        return false;
    uint32_t end = 0;
    for (int i = 0; i < 3; i++) {
        uint32_t offset = nro->segments[i].offset, size = nro->segments[i].size;
        if (offset != end || (offset & 0xfff) || (size & 0xfff) || !size || size > nro->size - offset)
            return false;
        end = offset + size;
    }
    return nro->mod <= nro->segments[1].offset - 0x1c;
}

static void count(const uint8_t *image, const Symbols *symbols, uint64_t value, int *total, int *hits)
{
    const GameNro *nro = (const GameNro *)image;
    if (value >= 0x80 && value < nro->segments[0].size) {
        ++*total;
        *hits += symbols_has_offset(symbols, (uint32_t)value);
    }
}

int nro_symbols_match(const uint8_t *image, const Symbols *symbols)
{
    const GameNro *nro = (const GameNro *)image;
    uint32_t size = nro->size;
    int32_t toDynamic;
    if (memcmp(image + nro->mod, "MOD0", 4))
        return 0;
    memcpy(&toDynamic, image + nro->mod + 4, 4);
    uint32_t dynamic = nro->mod + toDynamic;
    uint64_t rela = 0, relaSize = 0, relr = 0, relrSize = 0;
    for (uint32_t at = dynamic; at <= size - 16; at += 16) {
        const uint64_t *entry = (const uint64_t *)(image + at);
        if (entry[0] == 0) break;
        if (entry[0] == 7) rela = entry[1];
        if (entry[0] == 8) relaSize = entry[1];
        if (entry[0] == 36) relr = entry[1];
        if (entry[0] == 35) relrSize = entry[1];
    }
    if (rela > size || relaSize > size - rela || relr > size || relrSize > size - relr)
        return 0;

    int total = 0, hits = 0;
    for (uint64_t i = 0; i + 24 <= relaSize; i += 24) {
        const uint64_t *entry = (const uint64_t *)(image + rela + i);
        if ((uint32_t)entry[1] == 1027) /* R_AARCH64_RELATIVE */
            count(image, symbols, entry[2], &total, &hits);
    }
    uint64_t where = 0;
    for (uint64_t i = 0; i + 8 <= relrSize; i += 8) {
        uint64_t entry = *(const uint64_t *)(image + relr + i);
        if (!(entry & 1)) {
            where = entry;
            if (where <= size - 8)
                count(image, symbols, *(const uint64_t *)(image + where), &total, &hits);
            where += 8;
        } else {
            for (int bit = 0; bit < 63; bit++)
                if ((entry >> (bit + 1)) & 1 && where + bit * 8 <= size - 8)
                    count(image, symbols, *(const uint64_t *)(image + where + bit * 8), &total, &hits);
            where += 63 * 8;
        }
    }
    return total ? (int)(hits * 100LL / total) : 0;
}
