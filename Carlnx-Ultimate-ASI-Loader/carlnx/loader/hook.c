#include "loader.h"

/* A jump or call anywhere: ldr x17, <the address after it>; br/blr x17. x16 and x17 are free at a function's entry. */
#define LDR_X17(words) (0x58000011u | (uint32_t)(words) << 5)
#define BR_X17 0xD61F0220u
#define BLR_X17 0xD63F0220u
#define B(words) (0x14000000u | ((uint32_t)(words) & 0x3ffffff))

static int64_t sign(uint64_t value, int bits) { return (int64_t)(value << (64 - bits)) >> (64 - bits); }

static uint32_t *put_address(uint32_t *out, uint64_t address)
{
    *out++ = (uint32_t)address;
    *out++ = (uint32_t)(address >> 32);
    return out;
}

static uint32_t *put_jump(uint32_t *out, uint64_t address)
{
    *out++ = LDR_X17(2);
    *out++ = BR_X17;
    return put_address(out, address);
}

/* The slot: 4 words that jump to the detour, then the moved first instruction and a jump back to the second one. The
 * longest move is 7 words and the jump back 4, so a slot's 16 are enough. */
bool hook_encode(uint32_t *slot, uint64_t slotAddress, uint64_t target, uint32_t first, uint64_t detour,
                 uint32_t *branch)
{
    int64_t distance = (int64_t)(slotAddress - target);
    if ((distance & 3) || distance < -0x8000000 || distance >= 0x8000000)
        return false;

    uint32_t *out = put_jump(slot, detour);
    if ((first & 0xFC000000) == 0x14000000) { /* b */
        out = put_jump(out, target + sign(first & 0x3ffffff, 26) * 4);
    } else if ((first & 0xFC000000) == 0x94000000) { /* bl */
        *out++ = LDR_X17(3);
        *out++ = BLR_X17;
        *out++ = B(3);
        out = put_address(out, target + sign(first & 0x3ffffff, 26) * 4);
    } else if ((first & 0xFF000000) == 0x54000000 || (first & 0x7E000000) == 0x34000000) { /* b.cond, cbz, cbnz */
        *out++ = (first & ~(0x7ffffu << 5)) | 2 << 5;
        *out++ = B(5);
        out = put_jump(out, target + sign(first >> 5 & 0x7ffff, 19) * 4);
    } else if ((first & 0x7E000000) == 0x36000000) { /* tbz, tbnz */
        *out++ = (first & ~(0x3fffu << 5)) | 2 << 5;
        *out++ = B(5);
        out = put_jump(out, target + sign(first >> 5 & 0x3fff, 14) * 4);
    } else if ((first & 0x1F000000) == 0x10000000) { /* adr, adrp */
        int64_t value = sign((first >> 5 & 0x7ffff) << 2 | (first >> 29 & 3), 21);
        *out++ = 0x58000000u | 2 << 5 | (first & 31); /* ldr xd, <the value> */
        *out++ = B(3);
        out = put_address(out, first >> 31 ? (target & ~0xfffull) + value * 4096 : target + value);
    } else if ((first & 0x3B000000) == 0x18000000) { /* ldr of a literal */
        uint32_t load;
        switch (first >> 24) {
        case 0x18: load = 0xB9400000; break; /* ldr w */
        case 0x58: load = 0xF9400000; break; /* ldr x */
        case 0x98: load = 0xB9800000; break; /* ldrsw */
        case 0x1C: load = 0xBD400000; break; /* ldr s */
        case 0x5C: load = 0xFD400000; break; /* ldr d */
        case 0x9C: load = 0x3DC00000; break; /* ldr q */
        default: return false;               /* prfm: no function starts with one */
        }
        *out++ = LDR_X17(3);
        *out++ = load | 17 << 5 | (first & 31);
        *out++ = B(3);
        out = put_address(out, target + sign(first >> 5 & 0x7ffff, 19) * 4);
    } else {
        *out++ = first;
    }
    put_jump(out, target + 4);
    *branch = B(distance / 4);
    return true;
}
