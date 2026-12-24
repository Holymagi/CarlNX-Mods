// The parts of the plugin that need no game
#include "ini.h"
#include "memory.h"
#include "text.h"
#undef NDEBUG
#include <assert.h>

static std::string get(const std::string &ini, const char *section, const char *key)
{
    std::string value = "-";
    ini_get(ini, section, key, value);
    return value;
}

int main()
{
    assert(normal_path("/a\\b/../c//./d") == "/a/c/d");
    assert(normal_path("/a/../../b") == "/../b");
    assert(matches("Script.CS", "*.cs") && matches("ab", "*.*") && matches("abc", "a?c") && !matches("abc", "a?"));
    assert(matches("aXbXc", "a*b*c") && !matches("aXbX", "a*b*c"));
    assert(crc32("123456789", 9) == 0xcbf43926);
    assert(lines_of("a\r\n\nb").size() == 3 && lines_of("a\r\n\nb")[0] == "a" && lines_of("a\n").size() == 1);
    assert(trim(" a b\r\n") == "a b" && ends_with("X.CS", ".cs") && !ends_with("cs", ".cs"));

    std::string ini = "; c\r\n[One]\r\nkey = 'v 1'\r\n\r\n[two]\nKEY=2\n";
    assert(get(ini, "ONE", "KEY") == "v 1" && get(ini, "Two", "key") == "2" && get(ini, "two", "other") == "-");
    std::string key = "new", value = "3";
    std::string more = ini_set(ini, "one", &key, &value);
    assert(get(more, "one", "new") == "3" && get(more, "two", "key") == "2" && more.find("new=3") < more.find("[two]"));
    assert(get(ini_set(more, "one", &key, NULL), "one", "new") == "-");
    assert(get(ini_set(more, "one", NULL, NULL), "one", "key") == "-" && get(ini_set(more, "one", NULL, NULL), "two", "key") == "2");
    assert(get(ini_set("", "x", &key, &value), "X", "new") == "3");

    Memory memory;
    uint8_t block[16] = {}, locals[8];
    uint32_t at = memory.add(block, sizeof(block)), script = memory.add(locals, sizeof(locals), 0x3c);
    assert(memory.at(at, 16) == block && memory.at(at + 15, 1) == block + 15);
    assert(!memory.at(at, 17) && !memory.at(at + 16, 1) && !memory.at(at - 1, 1) && !memory.at(0, 1) && !memory.at(at + 1, ~0u));
    assert(memory.address_of(block + 4) == at + 4 && !memory.address_of(&memory) && memory.left(at + 4) == 12);
    assert(memory.at(script + 0x3c, 8) == locals && !memory.at(script, 4));
    memory.add_at(0xa49960, block, 16);
    assert(memory.at(0xa49964, 4) == block + 4);
    uint32_t mine = memory.allocate(10);
    assert(mine && memory.at(mine, 10) && !memory.at(mine, 11) && !*memory.at(mine, 1));
    assert(!memory.release(at) && !memory.release(mine + 1) && memory.release(mine) && !memory.release(mine) && !memory.at(mine, 1));
    // a script's own space: the distance between two addresses is the one between the bytes
    alignas(16) uint8_t space[256];
    memset(space, 1, sizeof(space));
    uint32_t base = 0x60000100, one = memory.allocate_in(space, base, 256, 40), two = memory.allocate_in(space, base, 256, 40);
    assert(one == base && two >= one + 40 && memory.at(two, 40) == space + (two - base) && !*memory.at(two, 1));
    assert(!memory.allocate_in(space, base, 256, 200) && !memory.allocate_in(space, base, 256, ~0u) && memory.any(base, 256));
    assert(memory.release(one) && memory.allocate_in(space, base, 256, 8) == base);
    space[two - base] = 7;
    memory.leave(base, 256);
    assert(*memory.at(two, 1) == 7 && memory.at(two, 1) != space + (two - base) && memory.release(base) && memory.release(two) && !memory.any(base, 256));
    memory.allocate(5);
    memory.clear();
    puts("all good");
}
