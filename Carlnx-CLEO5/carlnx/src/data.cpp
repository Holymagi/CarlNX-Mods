// Numbers, memory and .ini files
#include "cleo.h"
#include "ini.h"

#include <math.h>
#undef min
#undef max
#undef fopen

template <class Work> static void math2(Cmd &c, Work work)
{
    int a = c.i(), b = c.i();
    c.set(work(a, b));
}

template <class Work> static void change(Cmd &c, Work work)
{
    int *value = c.var(), by = c.i();
    if (!c.failed)
        *value = work(*value, by);
}

// PC's processor takes a shift's low 5 bits
static int shift_left(int a, int b) { return (uint32_t)a << (b & 31); }
static int shift_right(int a, int b) { return a >> (b & 31); }

static int divide(Cmd &c, int a, int b, bool rest)
{
    if (!b)
        c.suspend("a division by zero");
    return !b ? 0 : rest ? (int)((int64_t)a % b) : (int)((int64_t)a / b);
}

static int bit(Cmd &c)
{
    int bit = c.i();
    if (bit < 0 || bit > 31)
        c.suspend("there is no bit %d", bit);
    return c.failed ? 0 : 1 << bit;
}

// One of the values before the last argument, which takes it
template <class Give> static void pick(Cmd &c, Give give)
{
    int values = c.count() - 1;
    if (values < 1)
        return c.suspend("no values to choose from");
    int at = random_below(values);
    c.skip(at);
    give(c, values - at - 1);
    c.rest();
}

COMMANDS(numbers) {
    {0x0A8E, [](Cmd &c) { math2(c, [](int a, int b) { return (int)((uint32_t)a + b); }); }},
    {0x0A8F, [](Cmd &c) { math2(c, [](int a, int b) { return (int)((uint32_t)a - b); }); }},
    {0x0A90, [](Cmd &c) { math2(c, [](int a, int b) { return (int)((uint32_t)a * b); }); }},
    {0x0A91, [](Cmd &c) { math2(c, [&c](int a, int b) { return divide(c, a, b, false); }); }},
    {0x0AEE, [](Cmd &c) { float base = c.f(), power = c.f(); c.setf(powf(base, power)); }},
    {0x0AEF, [](Cmd &c) { float value = c.f(), base = c.f(); c.setf(logf(value) / logf(base)); }},
    {0x0B10, [](Cmd &c) { math2(c, [](int a, int b) { return a & b; }); }},
    {0x0B11, [](Cmd &c) { math2(c, [](int a, int b) { return a | b; }); }},
    {0x0B12, [](Cmd &c) { math2(c, [](int a, int b) { return a ^ b; }); }},
    {0x0B13, [](Cmd &c) { int a = c.i(); c.set(~a); }},
    {0x0B14, [](Cmd &c) { math2(c, [&c](int a, int b) { return divide(c, a, b, true); }); }},
    {0x0B15, [](Cmd &c) { math2(c, shift_right); }},
    {0x0B16, [](Cmd &c) { math2(c, shift_left); }},
    {0x0B17, [](Cmd &c) { change(c, [](int a, int b) { return a & b; }); }},
    {0x0B18, [](Cmd &c) { change(c, [](int a, int b) { return a | b; }); }},
    {0x0B19, [](Cmd &c) { change(c, [](int a, int b) { return a ^ b; }); }},
    {0x0B1A, [](Cmd &c) { int *value = c.var(); *value = ~*value; }},
    {0x0B1B, [](Cmd &c) { change(c, [&c](int a, int b) { return divide(c, a, b, true); }); }},
    {0x0B1C, [](Cmd &c) { change(c, shift_right); }},
    {0x0B1D, [](Cmd &c) { change(c, shift_left); }},
    {0x0B1E, [](Cmd &c) {  // sign_extend
        int *value = c.var(), size = c.i();
        if (size < 1 || size > 4)
            return c.suspend("there is no number of %d bytes", size);
        if (*value & 1u << (8 * size - 1))
            *value |= ~0u << (8 * size - 1);
    }},
    {0x2700, [](Cmd &c) { int value = c.i(); c.result(value & bit(c)); }},
    {0x2701, [](Cmd &c) { int *value = c.var(); *value |= bit(c); }},
    {0x2702, [](Cmd &c) { int *value = c.var(); *value &= ~bit(c); }},
    {0x2703, [](Cmd &c) {
        int *value = c.var(), mask = bit(c);
        *value = c.b() ? *value | mask : *value & ~mask;
    }},
    {0x2704, [](Cmd &c) { c.result(is_text(c.peek()) ? !c.str().empty() : c.i() != 0); }},  // is_truthy
    {0x2705, [](Cmd &c) { pick(c, [](Cmd &c, int skip) { int value = c.i(); c.skip(skip); c.set(value); }); }},
    {0x2706, [](Cmd &c) { pick(c, [](Cmd &c, int skip) { int value = c.i(); c.skip(skip); c.set(value); }); }},
    {0x2707, [](Cmd &c) { pick(c, [](Cmd &c, int skip) { std::string text = c.str(); c.skip(skip); c.set(text); }); }},
    {0x2708, [](Cmd &c) { float chance = c.f(); c.result(random_below(1000000) / 10000.0f < chance); }},
};

/* ---- memory ---- */

static void write(Cmd &c, int size, uint8_t *to)
{
    int type = c.peek();
    char text[256] = "";
    const void *from = text;
    if (is_text_literal(type)) {
        if (size > 255)
            return c.suspend("%d bytes from a text of at most 255", size);
        std::string value = c.str();
        memcpy(text, value.data(), value.size());
    } else if (is_variable(type) || is_text(type)) {
        from = c.var();
    } else {
        int value = c.i();
        memcpy(text, &value, 4);
    }
    if (c.failed)
        return;
    if (is_text_literal(type) || size == 2 || size == 4)
        memcpy(to, from, size);
    else
        memset(to, *(const uint8_t *)from, size);  // other sizes are filled, as they always were
}

static void read(Cmd &c, int size, const uint8_t *from)
{
    int value = 0;
    if (size > 4)
        return c.suspend("a variable has no room for %d bytes", size);
    if (!c.failed)
        memcpy(&value, from, size);
    c.set(value);
}

static int size_of(Cmd &c)
{
    int size = c.i();
    if (size < 0)
        c.suspend("a size of %d", size);
    return c.failed ? 0 : size;
}

static uint8_t *memory(Cmd &c, uint32_t address, int size)
{
    static uint8_t nothing[1];
    uint8_t *data = size ? g_memory.at(address, size) : nothing;
    if (!data)
        data = pc_at(address, size);
    if (!data)
        c.suspend("%d bytes at 0x%X: this port doesn't know what the PC game has there", size, address);
    return data;
}

static void read_at(Cmd &c, uint32_t address, int size)
{
    int value;
    if (!c.failed && pc_read(address, size, value))
        return c.set(value);
    read(c, size, memory(c, address, size));
}

static void write_at(Cmd &c, uint32_t address, int size)
{
    uint8_t *pc = c.s->PCPointer;
    if (!c.failed && size == 4 && !is_text(c.peek()) && pc_write(address, size, c.i()))
        return;
    c.s->PCPointer = pc;
    write(c, size, memory(c, address, size));
    if (!c.failed)
        pc_wrote(c, address);
}

static void terminate_all(Cmd &c, bool game)
{
    std::string name = c.str();
    if (c.failed)
        return;
    while (CRunningScript *script = script_named(name, game, !game)) {
        c.stop |= script == c.s;
        remove_script(script);
    }
}

COMMANDS(memory) {
    {0x0004, [](Cmd &c) {  // set_var_int: with an index far out of the array, an old way to write to PC's memory
        intptr_t at = c.peek() == ARG_GLOBAL_ARRAY ? (uint8_t *)c.var() - CTheScripts::ScriptSpace : 0;
        if (!is_custom(c.s) || (at >= 0 && at + 4 <= SIZE_SCRIPT_SPACE))
            return c.native();
        write_at(c, 0xa49960 + at, 4);
    }},
    {0x0459, [](Cmd &c) { terminate_all(c, true); }},
    {0x0ABA, [](Cmd &c) { terminate_all(c, false); }},
    {0x0A8C, [](Cmd &c) {  // write_memory <address> <size> <value> <virtual protect>
        uint32_t address = c.u();
        int size = size_of(c);
        write_at(c, address, size);
        c.b();
    }},
    {0x0A8D, [](Cmd &c) {  // read_memory <address> <size> <virtual protect> <result>
        uint32_t address = c.u();
        int size = size_of(c);
        c.b();
        read_at(c, address, size);
    }},
    {0x0A9F, [](Cmd &c) { c.set(c.x.address); }},  // get_this_script_struct
    {0x0AAA, [](Cmd &c) {  // get_script_struct_named
        CRunningScript *script = script_named(c.str(), true, true);
        c.set(script ? extra(script).address : 0);
        c.result(script);
    }},
    {0x0AC6, [](Cmd &c) {  // get_label_pointer
        int label = c.i();
        c.set(g_memory.address_of(label < 0 ? c.s->BaseAddressOfThisScript - label : CTheScripts::ScriptSpace + label));
    }},
    {0x0AC7, [](Cmd &c) { const int *value = c.var(); c.set(g_memory.address_of(value)); }},  // get_var_pointer
    {0x0AC8, [](Cmd &c) {  // allocate_memory
        int size = size_of(c);
        uint32_t address = c.failed ? 0 : script_allocate(c.s, size);
        c.set(address);
        c.result(address);
    }},
    {0x0AC9, [](Cmd &c) {  // free_memory
        uint32_t address = c.u();
        if (address && !g_memory.release(address))
            c.warn("0x%X isn't allocated memory, or was freed before", address);
    }},
    {0x2400, [](Cmd &c) {  // copy_memory <from> <to> <size>
        uint32_t from = c.u(), to = c.u();
        int size = size_of(c);
        const uint8_t *data = memory(c, from, size);
        uint8_t *place = memory(c, to, size);
        if (!c.failed)
            memmove(place, data, size);
    }},
    {0x2401, [](Cmd &c) {  // read_memory_with_offset <address> <offset> <size> <result>
        uint32_t address = c.u() + c.u();
        int size = size_of(c);
        read_at(c, address, size);
    }},
    {0x2402, [](Cmd &c) {  // write_memory_with_offset <address> <offset> <size> <value>
        uint32_t address = c.u() + c.u();
        int size = size_of(c);
        write_at(c, address, size);
    }},
    {0x2403, [](Cmd &c) { c.u(); }},  // forget_memory: ours lasts as long as the game session anyway
    {0x2404, [](Cmd &c) { c.set(extra(CTheScripts::pActiveScripts).address); }},  // get_script_struct_just_created
    {0x2405, [](Cmd &c) {  // is_script_running
        CRunningScript *script = script_at(c.u());
        c.result(script && !extra(script).suspended);
    }},
    {0x2406, [](Cmd &c) {  // get_script_struct_from_filename
        std::string file = c.str();
        std::replace(file.begin(), file.end(), '\\', '/');
        CRunningScript *found = NULL;
        for (CRunningScript *script = CTheScripts::pActiveScripts; script && !found; script = script->pNext)
            if (ends_with("/" + extra(script).dir + "/" + extra(script).file, "/" + file))
                found = script;
        c.set(found ? extra(found).address : 0);
        c.result(found);
    }},
    {0x2407, [](Cmd &c) {  // is_memory_equal <a> <b> <size>
        uint32_t a = c.u(), b = c.u();
        int size = size_of(c);
        const uint8_t *first = memory(c, a, size), *second = memory(c, b, size);
        c.result(!c.failed && !memcmp(first, second, size));
    }},
    {0x2408, [](Cmd &c) {  // terminate_script
        CRunningScript *script = script_at(c.u());
        if (!script)
            return;
        c.stop = script == c.s;
        remove_script(script);
    }},
};

/* ---- .ini files ---- */

static struct {
    std::string path, text;
    bool found, unsaved;
} g_ini;  // the last one used in this frame

void ini_sync()
{
    if (g_ini.unsaved && !write_file(g_ini.path, g_ini.text))
        asi_log("cleo: can't write %s", g_ini.path.c_str());
    g_ini.unsaved = false;
    g_ini.path.clear();
}

static bool ini_load(const std::string &path)
{
    if (path != g_ini.path) {
        files_sync();
        g_ini.text.clear();
        g_ini.found = read_file(path, g_ini.text);
        g_ini.path = path;
    }
    return g_ini.found;
}

// The first change goes to the card at once, to know whether the file can be written
static bool ini_save(const std::string &section, const std::string *key, const std::string *value)
{
    g_ini.text = ini_set(g_ini.text, section, key, value);
    if (!g_ini.unsaved)
        g_ini.unsaved = g_ini.found = write_file(g_ini.path, g_ini.text);
    return g_ini.unsaved;
}

static bool ini_value(Cmd &c, std::string &value)
{
    std::string path = c.path(), section = c.str(), key = c.str();
    return !c.failed && ini_load(path) && ini_get(g_ini.text, section, key, value) && !value.empty();
}

// A 0 instead of a text: older scripts delete the key or section so
static bool none(Cmd &c)
{
    int type = c.peek();
    if (!c.legacy() || (type != ARG_INT8 && type != ARG_INT16 && type != ARG_INT32) || c.s->CollectNextParameterWithoutIncreasingPC())
        return false;
    c.skip();
    return true;
}

static void ini_write(Cmd &c, const std::string *value)
{
    std::string path = c.write_path(), section = c.str();
    bool whole = none(c);
    std::string key = whole ? "" : c.str();
    if (c.failed || path.empty())
        return c.result(false);
    ini_load(path);  // or a new one
    c.result(ini_save(section, whole ? NULL : &key, value));
}

static void ini_number(Cmd &c, bool real)
{
    std::string text;
    char *end = NULL;
    bool found = ini_value(c, text);
    const char *start = text.c_str();
    bool hex = found && starts_with(text, "0x");
    float value = 0;
    int whole = 0;
    if (hex)
        value = whole = strtoul(start += 2, &end, 16);
    else if (real)
        value = strtof(start, &end);
    else
        whole = strtol(start, &end, 10);
    found = found && (end != start || c.legacy());
    if (!found && real)
        c.skip();
    else if (!found && !c.legacy())
        c.skip();
    else if (real)
        c.setf(value);
    else
        c.set(found ? whole : (int)0x80000000);  // CLEO 4's "not found"
    c.result(found);
}

COMMANDS(ini) {
    {0x0AF0, [](Cmd &c) { ini_number(c, false); }},
    {0x0AF1, [](Cmd &c) { std::string value = std::to_string(c.i()); ini_write(c, &value); }},
    {0x0AF2, [](Cmd &c) { ini_number(c, true); }},
    {0x0AF3, [](Cmd &c) {
        char text[32];
        snprintf(text, sizeof(text), "%g", c.f());
        std::string value = text;
        ini_write(c, &value);
    }},
    {0x0AF4, [](Cmd &c) {
        std::string value;
        bool found = ini_value(c, value);
        if (found)
            c.set(value);
        else
            c.skip();
        c.result(found);
    }},
    {0x0AF5, [](Cmd &c) {
        bool remove = none(c);
        std::string value = remove ? "" : c.str();
        ini_write(c, remove ? NULL : &value);
    }},
    {0x2800, [](Cmd &c) {  // delete_section_from_ini_file
        std::string path = c.write_path(), section = c.str();
        c.result(!c.failed && !path.empty() && ini_load(path) && ini_save(section, NULL, NULL));
    }},
    {0x2801, [](Cmd &c) {  // delete_key_from_ini_file
        std::string path = c.write_path(), section = c.str(), key = c.str();
        c.result(!c.failed && !path.empty() && ini_load(path) && ini_save(section, &key, NULL));
    }},
};
