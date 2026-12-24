// The 32-bit addresses scripts see. A script variable has no room for this console's 64-bit pointers, so each block of
// memory a script may touch gets an address here, and every use is checked against the block's end.
#pragma once
#include <map>
#include <stddef.h>
#include <stdint.h>

class Memory {
public:
    enum { NOT_A_SCRIPTS, HEAP, SPACE };
    struct Block {
        uint8_t *data;
        uint32_t size;
        uint8_t owner;  // whose it is: a script may free the last two
    };
    // Gives a block an address; `lead` bytes before it stay unused
    uint32_t add(void *data, uint32_t size, uint32_t lead = 0);
    void add_at(uint32_t address, void *data, uint32_t size) { m_blocks[address] = {(uint8_t *)data, size, NOT_A_SCRIPTS}; }
    uint32_t allocate(uint32_t size);  // zeroed; 0 with no memory left
    // The same from a script's own space, which `space` and `address` say where to find; 0 if it's full
    uint32_t allocate_in(uint8_t *space, uint32_t address, uint32_t room, uint32_t size);
    void leave(uint32_t address, uint32_t room);  // the space goes: what is still allocated there moves to the heap
    bool any(uint32_t address, uint32_t room) const;  // is something there?
    bool release(uint32_t address);    // what allocate() and allocate_in() gave
    void remove(uint32_t address) { m_blocks.erase(address); }
    void clear();
    // The memory at an address, or NULL if `size` bytes from there aren't all a script's to use
    uint8_t *at(uint32_t address, uint32_t size) const;
    uint32_t left(uint32_t address) const;  // how many bytes there are from there
    uint32_t address_of(const void *data) const;  // 0 if it has none

private:
    std::map<uint32_t, Block> m_blocks;
    uint32_t m_next = FIRST;
    // above the addresses the PC game itself uses, and below 2 GB: scripts compare addresses as signed numbers
    static const uint32_t FIRST = 0x10000000, LAST = 0x50000000;
};
