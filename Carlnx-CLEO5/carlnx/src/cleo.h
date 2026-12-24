// The script engine's inside, for the files with the commands
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

#include "Game/Control/script.h"
#include "Game/Objects/CutsceneObject.h"  // these two: for the pools in TxdStore.h
#include "Game/Peds/copped.h"
#include "Game/RwStuff/TxdStore.h"
#include "carlnx_asi.h"
#include "memory.h"
#include "text.h"
#undef min
#undef max
#undef fopen
#undef mkdir
#undef chdir

// What the script's bytes say an argument is
enum {
    ARG_END, ARG_INT32, ARG_GLOBAL, ARG_LOCAL, ARG_INT8, ARG_INT16, ARG_FLOAT, ARG_GLOBAL_ARRAY, ARG_LOCAL_ARRAY,
    ARG_TEXT8, ARG_GLOBAL_TEXT8, ARG_LOCAL_TEXT8, ARG_GLOBAL_TEXT8_ARRAY, ARG_LOCAL_TEXT8_ARRAY, ARG_LONG_TEXT,
    ARG_TEXT16, ARG_GLOBAL_TEXT16, ARG_LOCAL_TEXT16, ARG_GLOBAL_TEXT16_ARRAY, ARG_LOCAL_TEXT16_ARRAY,
};
inline bool is_variable(int type) { return type == ARG_GLOBAL || type == ARG_LOCAL || type == ARG_GLOBAL_ARRAY || type == ARG_LOCAL_ARRAY; }
inline bool is_text(int type) { return type >= ARG_TEXT8 && type <= ARG_LOCAL_TEXT16_ARRAY; }
inline bool is_text_literal(int type) { return type == ARG_TEXT8 || type == ARG_TEXT16 || type == ARG_LONG_TEXT; }
inline bool is_text_variable(int type) { return is_text(type) && !is_text_literal(type); }

// A script function (0AB1): what to go back to when it returns
struct Call {
    uint8_t *base, *code, *back, *stack[MAX_STACK_DEPTH];
    uint32_t size;
    int32_t locals[32];
    uint16_t depth, andor;
    uint8_t condition, negated, arguments;
    std::string dir, file;
    std::vector<uint32_t> texts;  // the addresses of its text arguments
};

struct Extra {
    int version = 5;  // the CLEO a script was made for: 3 for .cs3, 4 for .cs4
    bool debug = false, suspended = false;
    uint8_t *code = NULL;  // where it may run, besides main.scm
    uint32_t size = 0;
    uint32_t address = 0;  // what scripts know it by
    std::string dir, file, work;
    std::vector<Call> calls;
};

// The texts, rectangles and pictures on screen. The game has one set; each CLEO script gets its own
struct Drawing {
    uint8_t use = 0;
    uint16_t numTexts = 0, numRects = 0;
    intro_text_line texts[NUM_INTRO_TEXT_LINES];
    intro_script_rectangle rects[NUM_INTRO_RECTANGLES];
    RwTexture *sprites[NUM_SCRIPT_SPRITES] = {};
    RwTexDictionary *txd = NULL;
    int16_t refs = 0;
    std::map<std::string, std::pair<RwTexDictionary *, int16_t>> loaded;
};

#define SCRIPT_SPACE 0x41000  // 65536 numbers, and 1024 for the array's own place

struct Script {
    CRunningScript run;  // first: the game's pointers to it are ours to the Script
    Extra x;
    std::vector<uint8_t> data;
    uint32_t crc = 0;
    bool save = false;
    Drawing drawing;
    // What the script allocates, behind its variables at the same distance as the addresses it sees. Scripts with more
    // than 32 variables count on that: they reach allocated memory as 0@(31@,4i), from the difference of two addresses.
    // The game takes 16 bits of an index, so none gets past this
    alignas(16) uint8_t space[SCRIPT_SPACE];
};

// One command being run: its arguments, in order. After a wrong one the script is suspended: `failed` is set, and
// everything read after it is 0 or ""
class Cmd {
public:
    CRunningScript *s;
    Extra &x;
    uint8_t *start;
    int id;
    bool failed = false, stop = false;  // stop: the script ended or waits
    struct Out {
        char *data;
        size_t size;
        bool ended;  // the text must end with a 0
    };

    Cmd(CRunningScript *script, Extra &extra, int command) : s(script), x(extra), start(script->PCPointer), id(command) {}
    bool legacy() const { return x.version < 5; }
    int peek() const { return *s->PCPointer; }
    int i();
    uint32_t u() { return i(); }
    float f() { int value = i(); float result; memcpy(&result, &value, 4); return result; }
    bool b() { return i() != 0; }
    std::string str(size_t max = 255);
    std::string text_at(uint32_t address, size_t max = 255);
    // Always in the game's folder: another one suspends the script. The files there are as the scripts left them: see files_sync
    std::string path(const char *base = NULL);
    std::string write_path();  // the same, for a file to write or delete: "" for one that scripts must leave alone
    bool writable(const std::string &path);  // is it another one than those? Says so in the log if not
    int *var();
    Out out();
    void put(const Out &out, const std::string &text);
    void set(int value);
    void setf(float value) { int bits; memcpy(&bits, &value, 4); set(bits); }
    void set(const std::string &text) { Out to = out(); put(to, text); }
    void skip(int count = 1);
    int count();  // the arguments left in a list that ends with ARG_END
    void rest();  // skips them and the end
    std::string format(const std::string &format);
    void result(bool value) { if (!failed) s->UpdateCompareFlag(value); }
    void native();  // the game's own version of this command
    void suspend(const char *why, ...) __attribute__((format(printf, 2, 3)));
    void warn(const char *what, ...) __attribute__((format(printf, 2, 3)));
};

struct Command {
    int id;
    void (*run)(Cmd &c);
};
struct Commands {
    Commands(std::initializer_list<Command> list);
};
#define COMMANDS(name) static const Commands commands_##name =

extern Memory g_memory;
extern std::vector<Script *> g_scripts;  // with the mission, if one of ours runs
extern int32_t g_shared[0x400];  // 0AB3's variables

bool is_custom(const CRunningScript *script);
Extra &extra(CRunningScript *script);
Script *load_script(const std::string &path, bool mission, CRunningScript *parent);
void start_script(Script *script);
void remove_script(CRunningScript *script);
CRunningScript *script_named(const std::string &name, bool game, bool custom);
CRunningScript *script_at(uint32_t address);
std::string script_info(CRunningScript *script);
std::string resolve(const Extra &x, const std::string &path, const char *base = NULL);
std::vector<std::string> list_folder(const std::string &path);
bool find_export(const std::string &path, const std::string &name, uint8_t *&data, uint32_t &size, int &offset);
uint32_t script_allocate(CRunningScript *script, uint32_t size);
int random_below(int count);
int scan(Cmd &c, const std::string &text, const std::string &format, int *length);

// What each file with commands does around a game's start and end, and around a CLEO script's turn
void text_hooks();
void text_begin();
void text_end();
void text_frame();
void text_enter(Script *script);
void text_leave(Script *script);
void text_forget(Script *script);
// pc.cpp: the PC game's own addresses. `false`: there is nothing known at that one
void pc_begin();
void pc_frame();
void pc_hooks();
uint8_t *pc_at(uint32_t address, uint32_t size);
bool pc_read(uint32_t address, int size, int &value);  // what is a pointer here, so has no place to copy from
bool pc_write(uint32_t address, int size, int value);
void pc_wrote(Cmd &c, uint32_t address);
// Each write to a real SD card takes milliseconds, and scripts write files byte by byte and .ini files value by value.
// So what they write waits in memory: files_sync puts it on the card, after each frame and before a command that
// looks at files. ini_sync does so for the .ini file, and forgets it
void files_sync();
void ini_sync();
void files_end();
void input_begin();
void input_frame();
void game_forget(CRunningScript *script);
