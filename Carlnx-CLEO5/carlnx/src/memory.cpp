#include "memory.h"
#include <stdlib.h>
#include <string.h>

uint32_t Memory::add(void *data, uint32_t size, uint32_t lead)
{
    uint32_t need = (lead + size + 31) & ~15u;  // with a gap, so that running over one block's end isn't the next one
    if (size > LAST - FIRST || lead > 4096)
        return 0;
    for (int turn = 0; turn < 2; turn++, m_next = FIRST) {
        std::map<uint32_t, Block>::const_iterator block = m_blocks.lower_bound(m_next);
        for (; block != m_blocks.end() && block->first < LAST && block->first - m_next < need; ++block)
            m_next = (block->first + block->second.size + 31) & ~15u;
        if (m_next + need <= LAST) {
            uint32_t address = m_next;
            m_blocks[address + lead] = {(uint8_t *)data, size, NOT_A_SCRIPTS};
            m_next += need;
            return address;
        }
    }
    return 0;
}

uint32_t Memory::allocate(uint32_t size)
{
    void *data = calloc(size ? size : 1, 1);
    uint32_t address = data ? add(data, size) : 0;
    if (address)
        m_blocks[address].owner = HEAP;
    else
        free(data);
    return address;
}

uint32_t Memory::allocate_in(uint8_t *space, uint32_t address, uint32_t room, uint32_t size)
{
    uint32_t need = (size + 31) & ~15u, at = address;
    if (size > room || need > room)
        return 0;
    for (auto block = m_blocks.lower_bound(address); block != m_blocks.end() && block->first < address + room; ++block) {
        if (block->first - at >= need)
            break;
        at = (block->first + block->second.size + 31) & ~15u;
    }
    if (at + need > address + room)
        return 0;
    memset(space + (at - address), 0, size);
    m_blocks[at] = {space + (at - address), size ? size : 1, SPACE};
    return at;
}

void Memory::leave(uint32_t address, uint32_t room)
{
    for (auto block = m_blocks.lower_bound(address); block != m_blocks.end() && block->first < address + room;) {
        uint8_t *copy = block->second.owner == SPACE ? (uint8_t *)malloc(block->second.size) : NULL;
        if (!copy) {
            block = m_blocks.erase(block);
            continue;
        }
        memcpy(copy, block->second.data, block->second.size);
        block->second.data = copy;
        block->second.owner = HEAP;
        ++block;
    }
}

bool Memory::any(uint32_t address, uint32_t room) const
{
    auto block = m_blocks.lower_bound(address);
    return block != m_blocks.end() && block->first < address + room;
}

bool Memory::release(uint32_t address)
{
    std::map<uint32_t, Block>::iterator block = m_blocks.find(address);
    if (block == m_blocks.end() || !block->second.owner)
        return false;
    if (block->second.owner == HEAP)
        free(block->second.data);
    m_blocks.erase(block);
    return true;
}

void Memory::clear()
{
    for (auto &block : m_blocks)
        if (block.second.owner == HEAP)
            free(block.second.data);
    m_blocks.clear();
    m_next = FIRST;
}

uint32_t Memory::left(uint32_t address) const
{
    std::map<uint32_t, Block>::const_iterator block = m_blocks.upper_bound(address);
    if (block == m_blocks.begin())
        return 0;
    --block;
    uint32_t offset = address - block->first;
    return offset < block->second.size ? block->second.size - offset : 0;
}

uint8_t *Memory::at(uint32_t address, uint32_t size) const
{
    uint32_t have = left(address);
    if (!have || size > have)
        return NULL;
    std::map<uint32_t, Block>::const_iterator block = m_blocks.upper_bound(address);
    --block;
    return block->second.data + (address - block->first);
}

uint32_t Memory::address_of(const void *data) const
{
    for (const auto &block : m_blocks)
        if (data >= block.second.data && data < block.second.data + block.second.size)
            return block.first + (uint32_t)((const uint8_t *)data - block.second.data);
    return 0;
}
