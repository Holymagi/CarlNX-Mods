// Reads and writes the arguments of a command
#include "cleo.h"
#include "sandbox.h"
#include <stdarg.h>

static int element_type(const uint8_t *pc) { return pc[6] & 3; }  // of an array argument: 0 int, 1 float, 2 and 3 text

void Cmd::suspend(const char *why, ...)
{
    if (failed)
        return;
    char text[600];
    va_list list;
    va_start(list, why);
    vsnprintf(text, sizeof(text), why, list);
    va_end(list);
    failed = x.suspended = true;
    asi_log("cleo: %s, command %04X: %s. The script is suspended", script_info(s).c_str(), id, text);
}

void Cmd::warn(const char *what, ...)
{
    static int said;
    if (legacy() || said > 200 || !++said)  // some scripts would say it each frame
        return;
    char text[600];
    va_list list;
    va_start(list, what);
    vsnprintf(text, sizeof(text), what, list);
    va_end(list);
    asi_log("cleo: %s, command %04X: %s", script_info(s).c_str(), id, text);
}

int Cmd::i()
{
    if (failed)
        return 0;
    if (peek() == ARG_END || peek() > ARG_LOCAL_ARRAY) {
        suspend(peek() == ARG_END ? "an argument is missing" : "a number was expected, but got a text");
        return 0;
    }
    s->CollectParameters(1);
    return ScriptParams[0];
}

int *Cmd::var()
{
    static int nowhere[4];
    if (!failed && !is_variable(peek()) && !is_text_variable(peek()))
        suspend("a variable was expected");
    return failed ? nowhere : s->GetPointerToScriptVariable(0);
}

void Cmd::set(int value)
{
    if (!failed && !is_variable(peek()))
        suspend("a variable was expected for the result");
    if (failed)
        return;
    ScriptParams[0] = value;
    s->StoreParameters(1);
}

void Cmd::skip(int count)
{
    static const uint8_t size[] = {0, 4, 2, 2, 1, 2, 4, 6, 6, 8, 2, 2, 6, 6, 0, 16, 2, 2, 6, 6};
    while (count-- > 0 && !failed) {
        int type = peek();
        if (type == ARG_END || type > ARG_LOCAL_TEXT16_ARRAY)
            return suspend(type == ARG_END ? "an argument is missing" : "an argument's bytes are broken");
        s->PCPointer += type == ARG_LONG_TEXT ? 2 + s->PCPointer[1] : 1 + size[type];
    }
}

int Cmd::count()
{
    uint8_t *pc = s->PCPointer;
    int count = 0;
    for (; !failed && peek() != ARG_END; count++)
        skip();
    s->PCPointer = pc;
    return count;
}

void Cmd::rest()
{
    skip(count());
    if (!failed)
        s->PCPointer++;
}

std::string Cmd::text_at(uint32_t address, size_t max)
{
    const char *text = (const char *)g_memory.at(address, 1);
    if (!text)
        suspend("0x%X isn't the address of a text this port can read", address);
    return text ? std::string(text, strnlen(text, std::min<size_t>(g_memory.left(address), max))) : "";
}

std::string Cmd::str(size_t max)
{
    if (failed)
        return "";
    int type = peek();
    const char *from;
    size_t size;
    if (type == ARG_LONG_TEXT) {
        size = s->PCPointer[1];
        from = (const char *)s->PCPointer + 2;
        skip();
    } else if (type == ARG_TEXT8 || type == ARG_TEXT16) {
        size = type == ARG_TEXT8 ? 8 : 16;
        from = (const char *)s->PCPointer + 1;
        skip();
    } else if (is_text(type)) {
        size = type < ARG_LONG_TEXT ? 8 : 16;
        from = (const char *)s->GetPointerToScriptVariable(0);
    } else if (type != ARG_END && type != ARG_FLOAT && !((type == ARG_GLOBAL_ARRAY || type == ARG_LOCAL_ARRAY) && element_type(s->PCPointer))) {
        return text_at(u(), max);
    } else {
        suspend(type == ARG_END ? "an argument is missing" : "a text was expected, but got a number");
        return "";
    }
    return std::string(from, strnlen(from, std::min(size, max)));
}

std::string Cmd::path(const char *base)
{
    std::string path = resolve(x, str(511), base), root = asi_game_root();
    if (!failed && !inside_folder(path, root))
        suspend("the file '%s' is outside the game's folder", path.c_str());
    if (!((id >= 0x0AF0 && id <= 0x0AF5) || id == 0x2800 || id == 0x2801))  // the .ini commands do it when they must
        files_sync();
    return failed ? "" : path;
}

static std::string read_replacements_folder()
{
    std::string ini;
    read_file(std::string(asi_game_root()) + "/global.ini", ini);
    return replacements_folder(ini);
}

bool Cmd::writable(const std::string &path)
{
    // read once, as scripts can't change it. Never deleted: a static object here would ask for the game's atexit
    static const std::string &replacements = *new std::string(read_replacements_folder());
    if (failed || !is_protected(path, asi_game_root(), replacements))
        return !failed;
    static int said;
    if (said < 200 && ++said)  // not warn(), which is silent for older scripts
        asi_log("cleo: %s, command %04X: scripts can't write, move or delete '%s'", script_info(s).c_str(), id, path.c_str());
    return false;
}

std::string Cmd::write_path()
{
    std::string to = path();
    return writable(to) ? to : "";
}

Cmd::Out Cmd::out()
{
    Out out = {NULL, 0, false};
    if (failed)
        return out;
    int type = peek();
    if (is_text_variable(type)) {
        out.size = type < ARG_LONG_TEXT ? 8 : 16;
        out.data = (char *)s->GetPointerToScriptVariable(0);
    } else if (is_text(type) || type == ARG_END || type == ARG_FLOAT) {
        suspend("a text variable was expected for the result");
    } else {
        uint32_t address = u();
        out.size = g_memory.left(address);
        out.data = (char *)g_memory.at(address, 1);
        out.ended = true;
        if (!out.data)
            suspend("0x%X isn't an address this port can write a text to", address);
    }
    return out;
}

void Cmd::put(const Out &out, const std::string &text)
{
    if (failed)
        return;
    size_t length = std::min(strnlen(text.c_str(), text.size()), out.size - out.ended);
    memcpy(out.data, text.data(), length);
    if (length < out.size)
        out.data[length] = 0;
}

void Cmd::native()
{
    s->PCPointer = start;
    if (!failed && s->ProcessOneCommand())
        stop = true;
}

std::string Cmd::format(const std::string &format)
{
    std::string result;
    for (const char *at = format.c_str(); *at && !failed;) {
        if (*at != '%' || at[1] == '%') {
            result += *at;
            at += *at == '%' ? 2 : 1;
            continue;
        }
        std::string spec = "%";
        for (at++; *at && strchr("0123456789.+- #*hl", *at); at++) {
            if (*at == '*')
                spec += std::to_string(i());
            else if (*at != 'h' && *at != 'l')  // every value here is 32 bits long
                spec += *at;
        }
        char kind = *at ? *at++ : 0, text[400] = "";
        if (kind && peek() == ARG_END) {
            suspend("the format '%s' has more fields than there are arguments", format.c_str());
        } else if (lower(kind) == 's') {
            spec += 's';
            snprintf(text, sizeof(text), spec.c_str(), str().c_str());
        } else if (lower(kind) == 'c') {
            text[0] = (char)i();
        } else if (lower(kind) == 'p') {
            snprintf(text, sizeof(text), kind == 'p' ? "%08x" : "%08X", u());
        } else if (kind && strchr("aAeEfFgG", kind)) {
            spec += kind;
            snprintf(text, sizeof(text), spec.c_str(), f());
        } else if (kind && strchr("dDiIoOuUxX", kind)) {
            spec += kind == 'X' ? kind : lower(kind);
            snprintf(text, sizeof(text), spec.c_str(), i());
        } else {
            suspend("the format '%s' isn't valid", format.c_str());
        }
        result += text;
    }
    rest();
    return result.substr(0, 510);
}
