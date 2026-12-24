// cleo.asi: runs the scripts in cleo/, and CLEO's commands in every script
#include "cleo.h"
#include "Game/Animation/CutsceneMgr.h"
#include "Game/Core/Timer.h"
#include "Game/FrontEnd/hud.h"
#include "Game/SaveLoad/GenericGameStorage.h"

#include <algorithm>
#include <dirent.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <time.h>

#define FIRST_CLEO_COMMAND 2700     // the game has none from here on
#define COMMANDS_A_FRAME 2000000    // a script that runs more has an endless loop
#define SAVE_SIGNATURE 0x31345653   // "SV41", as on PC

Memory g_memory;
std::vector<Script *> g_scripts;
int32_t g_shared[0x400];

static void (*g_commands[0x2900])(Cmd &c);
static std::vector<Script *> g_dead;  // removed, but the game may be in one's turn: deleted before the next turn
static std::set<uint32_t> g_stopped;  // saved scripts that ended: they don't start again in that save
static Extra g_extra[NUM_SCRIPTS];    // of the game's own scripts
static bool g_begun;
static int g_slot = -1;

static void (*g_init)(), (*g_frame)(), (*g_save)(), (*g_load)();
static void (*g_read_text)(CRunningScript *script, Char *text, UInt8 max);

Commands::Commands(std::initializer_list<Command> list)
{
    for (const Command &command : list)
        g_commands[command.id] = command.run;
}

/* ---- scripts ---- */

bool is_custom(const CRunningScript *script)
{
    return script < CTheScripts::ScriptsArray || script >= CTheScripts::ScriptsArray + NUM_SCRIPTS;
}

Extra &extra(CRunningScript *script)
{
    return is_custom(script) ? ((Script *)script)->x : g_extra[script - CTheScripts::ScriptsArray];
}

std::string script_info(CRunningScript *script)
{
    const Extra &x = extra(script);
    const uint8_t *base = is_custom(script) || script->BaseAddressOfThisScript ? script->BaseAddressOfThisScript : CTheScripts::ScriptSpace;
    char text[400];
    snprintf(text, sizeof(text), "script '%.8s' (%s) at %d", script->ScriptName, x.file.c_str(), (int)(script->PCPointer - base));
    return text;
}

CRunningScript *script_named(const std::string &name, bool game, bool custom)
{
    // the newest first, as the list has them
    for (CRunningScript *script = CTheScripts::pActiveScripts; script; script = script->pNext)
        if ((is_custom(script) ? custom : game) && !strncasecmp(name.c_str(), script->ScriptName, sizeof(script->ScriptName)))
            return script;
    return NULL;
}

CRunningScript *script_at(uint32_t address)
{
    for (CRunningScript *script = CTheScripts::pActiveScripts; script; script = script->pNext)
        if (address && extra(script).address == address)
            return script;
    return NULL;
}

int random_below(int count)
{
    static uint32_t state = (uint32_t)time(NULL) | 1;
    state ^= state << 13, state ^= state >> 17, state ^= state << 5;
    return count > 0 ? state % count : 0;
}

std::string resolve(const Extra &x, const std::string &path, const char *base)
{
    std::string root = asi_game_root(), text = path;
    std::replace(text.begin(), text.end(), '\\', '/');
    size_t slash = std::min(text.find('/'), text.size());
    std::string first = upper(text.substr(0, slash)), rest = text.substr(slash);
    if (starts_with(text + "/", root + "/"))
        return normal_path(text);
    if (first == "ROOT:")
        return normal_path(root + rest);
    if (first == "USER:")
        return normal_path(root + "/user" + rest);
    if (first == "CLEO:" || first == "CLEO")
        return normal_path(root + "/cleo" + rest);
    if (first == "MODULES:")
        return normal_path(root + "/cleo/cleo_modules" + rest);
    if (first == "." && x.version >= 5)
        return normal_path(x.dir + rest);
    if (text.find(':') != std::string::npos)
        return text;  // another drive
    return normal_path((base ? resolve(x, base) : x.work) + "/" + text);
}

std::vector<std::string> list_folder(const std::string &path)
{
    std::vector<std::string> names;
    if (DIR *folder = opendir(path.c_str())) {
        while (dirent *entry = readdir(folder))
            if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, ".."))
                names.push_back(entry->d_name);
        closedir(folder);
    }
    std::sort(names.begin(), names.end(), [](const std::string &a, const std::string &b) { return upper(a) < upper(b); });
    return names;
}

static bool is_file(const std::string &path)
{
    struct stat info;
    return !stat(path.c_str(), &info) && S_ISREG(info.st_mode);
}

#define SCRIPT_FIRST 0x60000000  // the addresses of scripts' structures, each with its space
#define SCRIPT_STRIDE 0x80000
#define SCRIPT_LOCALS 0x3c

static uint32_t space_address(Script *script)
{
    return script->x.address + SCRIPT_LOCALS + (uint32_t)(script->space - (uint8_t *)script->run.Locals);
}

Script *load_script(const std::string &wanted, bool mission, CRunningScript *parent)
{
    static const char *const older[] = {"4", "3"};  // .cs4 and .cs3: made for that CLEO
    int version = parent ? extra(parent).version : 5;
    std::string path = wanted, text;
    if (ends_with(path, ".cs"))
        for (const char *end : older)
            if ((version == atoi(end) || !is_file(path)) && is_file(wanted + end))
                path = wanted + end;
    if (ends_with(path, ".cs4"))
        version = 4;
    else if (ends_with(path, ".cs3"))
        version = 3;
    if (!read_file(path, text) || text.empty()) {
        asi_log("cleo: can't read the script %s", path.c_str());
        return NULL;
    }
    if (mission && CTheScripts::bAlreadyRunningAMissionScript) {
        asi_log("cleo: can't start %s: another mission is running", path.c_str());
        return NULL;
    }
    Script *script = new Script();
    script->crc = crc32(text.data(), text.size());
    script->data.assign(text.begin(), text.end());
    script->data.resize(text.size() + 32);  // for a command cut short by the file's end
    script->run.Init();
    size_t slash = path.rfind('/');
    std::string file = path.substr(slash + 1), name = file;
    if (ends_with(name, ".cs3") || ends_with(name, ".cs4"))
        name.pop_back();
    memset(script->run.ScriptName, 0, sizeof(script->run.ScriptName));
    memcpy(script->run.ScriptName, name.data(), std::min(name.size(), sizeof(script->run.ScriptName) - 1));
    script->run.BaseAddressOfThisScript = script->run.PCPointer = script->data.data();
    script->run.IsThisAMissionScript = script->run.ThisMustBeTheOnlyMissionRunning = mission;
    script->x.version = version;
    script->x.debug = parent && extra(parent).debug;
    script->x.code = script->data.data();
    script->x.size = text.size();
    script->x.dir = path.substr(0, slash);
    script->x.file = file;
    script->x.work = parent ? extra(parent).work : asi_game_root();
    g_memory.add(script->data.data(), text.size());
    // the variables are where PC's script structure has them, so the usual way to get at them works
    static uint32_t next;
    static_assert(sizeof(Script) < SCRIPT_STRIDE);
    do
        script->x.address = SCRIPT_FIRST + next++ % 1024 * SCRIPT_STRIDE;
    while (g_memory.any(script->x.address, SCRIPT_STRIDE));
    g_memory.add_at(script->x.address + SCRIPT_LOCALS, script->run.Locals, sizeof(script->run.Locals));
    return script;
}

uint32_t script_allocate(CRunningScript *script, uint32_t size)
{
    uint32_t address = 0;
    if (is_custom(script) && size <= SCRIPT_SPACE / 4) {
        Script *mine = (Script *)script;
        address = g_memory.allocate_in(mine->space, space_address(mine), SCRIPT_SPACE, size);
    }
    return address ? address : g_memory.allocate(size);
}

void start_script(Script *script)
{
    if (script->run.IsThisAMissionScript)
        CTheScripts::bAlreadyRunningAMissionScript = true;
    g_scripts.push_back(script);
    script->run.AddScriptToList(&CTheScripts::pActiveScripts);
    script->run.bActive = true;
}

static void drop_calls(Extra &x)
{
    for (const Call &call : x.calls)
        for (uint32_t text : call.texts)
            g_memory.release(text);
    x.calls.clear();
}

void remove_script(CRunningScript *script)
{
    CRunningScript *active = CTheScripts::pActiveScripts;
    while (active && active != script)
        active = active->pNext;
    if (!active)
        return;  // it ended before
    drop_calls(extra(script));
    if (script->IsThisAMissionScript)
        CTheScripts::bAlreadyRunningAMissionScript = false;
    script->RemoveScriptFromList(&CTheScripts::pActiveScripts);
    if (!is_custom(script)) {
        script->AddScriptToList(&CTheScripts::pIdleScripts);
        script->ShutdownThisScript();
        return;
    }
    Script *mine = (Script *)script;
    script->bActive = false;
    if (mine->save && !script->IsThisAMissionScript)
        g_stopped.insert(mine->crc);
    g_scripts.erase(std::find(g_scripts.begin(), g_scripts.end(), mine));
    g_dead.push_back(mine);
}

static void delete_script(Script *script)
{
    text_forget(script);
    game_forget(&script->run);
    g_memory.leave(script->x.address, SCRIPT_STRIDE);
    g_memory.remove(g_memory.address_of(script->data.data()));
    delete script;
}

static void delete_dead()
{
    for (Script *script : g_dead)
        delete_script(script);
    g_dead.clear();
}

/* ---- modules: files of functions, called with 0AB1 "function@file" ---- */

struct Module {
    std::vector<uint8_t> data;
    std::map<std::string, int> exports;
    uint32_t size;
};
static std::map<std::string, Module> g_modules;

static bool load_module(const std::string &path, Module &module)
{
    static const uint8_t jump[] = {0x02, 0x00, 0x01}, magic[] = {0xff, 0x7f, 0xfe, 0x00, 0x00};
    std::string text;
    if (!read_file(path, text) || text.size() < 12 || memcmp(text.data(), jump, 3) || memcmp(text.data() + 7, magic, 5))
        return false;
    int32_t header;
    memcpy(&header, text.data() + 3, 4);
    size_t end = header < 0 ? -(int64_t)header : 0;
    if (end > text.size())
        return false;
    for (size_t at = 12; at + 8 <= end;) {
        uint32_t size;
        memcpy(&size, text.data() + at + 4, 4);
        size_t next = at + 8 + size;
        if (next > end)
            return false;
        bool ours = !text.compare(at, 4, "EXPT");
        for (at += 8; ours && at < next;) {
            // the name, where it starts, and the types of its arguments and results
            std::string name = text.substr(at, strnlen(text.data() + at, next - at));
            at += name.size() + 1;
            int32_t offset;
            if (at + 5 > next)
                return false;
            memcpy(&offset, text.data() + at, 4);
            at += 5 + (uint8_t)text[at + 4];
            if (at >= next)
                return false;
            at += 1 + (uint8_t)text[at];
            module.exports[upper(trim(name))] = offset;
        }
        at = next;
    }
    module.size = text.size();
    module.data.assign(text.begin(), text.end());
    module.data.resize(text.size() + 32);
    return !module.exports.empty();
}

bool find_export(const std::string &path, const std::string &name, uint8_t *&data, uint32_t &size, int &offset)
{
    std::string key = upper(path);
    if (!g_modules.count(key)) {
        Module &module = g_modules[key];
        if (load_module(path, module))
            g_memory.add(module.data.data(), module.size);
        else
            asi_log("cleo: can't use the module %s", path.c_str());
    }
    Module &module = g_modules[key];
    std::map<std::string, int>::iterator found = module.exports.find(upper(trim(name)));
    if (found == module.exports.end())
        return false;
    data = module.data.data();
    size = module.size;
    offset = found->second;
    return true;
}

/* ---- saves: cleo/cleo_saves/cs<slot>.sav, laid out as on PC ---- */

struct Saved {
    uint32_t crc;
    int32_t locals[32], timers[2];
    uint8_t condition;
    uint32_t wait;
    uint16_t andor;
    uint8_t negated;
    int32_t at;
    char name[8];
};
static_assert(sizeof(Saved) == 164, "PC's size");

static int slot_of(const char *save)  // "...GTASAsf1.b" is slot 0
{
    const char *end = strrchr(save, '.');
    while (end && end > save && end[-1] >= '0' && end[-1] <= '9')
        end--;
    return end ? atoi(end) - 1 : -1;
}

static std::string save_path(int slot) { return std::string(asi_game_root()) + "/cleo/cleo_saves/cs" + std::to_string(slot) + ".sav"; }

static void save_scripts(int slot)
{
    std::string scripts, stopped;
    uint32_t header[3] = {SAVE_SIGNATURE, 0, 0}, now = CTimer::GetTimeInMilliseconds();
    for (Script *script : g_scripts) {
        // PC's file has no room for a function's caller: a script that waits in one starts anew
        if (!script->save || script->run.IsThisAMissionScript || !script->x.calls.empty())
            continue;
        const CRunningScript &run = script->run;
        Saved saved = {};
        saved.crc = script->crc;
        memcpy(saved.locals, run.Locals, sizeof(saved.locals));
        memcpy(saved.timers, run.Locals + 32, sizeof(saved.timers));
        saved.condition = run.CmpFlag;
        saved.wait = script->x.suspended ? ~0u : std::max<int>(run.ActivateTime - now, 0);
        saved.andor = run.AndOrState;
        saved.negated = run.NotForLatestExpression;
        saved.at = run.PCPointer - run.BaseAddressOfThisScript;
        memcpy(saved.name, run.ScriptName, sizeof(saved.name));
        scripts.append((char *)&saved, sizeof(saved));
        header[1]++;
    }
    for (uint32_t crc : g_stopped) {
        stopped.append((char *)&crc, sizeof(crc));
        header[2]++;
    }
    std::string path = save_path(slot), folder = path.substr(0, path.rfind('/'));
    mkdir(folder.substr(0, folder.rfind('/')).c_str(), 0777);
    mkdir(folder.c_str(), 0777);
    if (!write_file(path, std::string((char *)header, sizeof(header)) + std::string((char *)g_shared, sizeof(g_shared)) + scripts + stopped))
        asi_log("cleo: can't write %s", path.c_str());
}

static std::map<uint32_t, Saved> load_saved(int slot)
{
    std::map<uint32_t, Saved> scripts;
    std::string text;
    uint32_t header[3];
    memset(g_shared, 0, sizeof(g_shared));
    g_stopped.clear();
    if (slot < 0 || !read_file(save_path(slot), text))
        return scripts;
    if (text.size() >= sizeof(header))
        memcpy(header, text.data(), sizeof(header));
    if (text.size() < sizeof(header) + sizeof(g_shared) || header[0] != SAVE_SIGNATURE ||
        text.size() - sizeof(header) - sizeof(g_shared) != header[1] * (uint64_t)sizeof(Saved) + header[2] * (uint64_t)4) {
        asi_log("cleo: %s is broken: the scripts start anew", save_path(slot).c_str());
        return scripts;
    }
    const char *at = text.data() + sizeof(header);
    memcpy(g_shared, at, sizeof(g_shared));
    at += sizeof(g_shared);
    for (uint32_t i = 0; i < header[1]; i++, at += sizeof(Saved)) {
        Saved saved;
        memcpy(&saved, at, sizeof(saved));
        scripts[saved.crc] = saved;
    }
    for (uint32_t i = 0; i < header[2]; i++, at += 4) {
        uint32_t crc;
        memcpy(&crc, at, 4);
        g_stopped.insert(crc);
    }
    return scripts;
}

static void restore(Script *script, const Saved &saved)
{
    CRunningScript &run = script->run;
    script->save = true;
    if (saved.at < 0 || (uint32_t)saved.at >= script->x.size)
        return;
    memcpy(run.Locals, saved.locals, sizeof(saved.locals));
    memcpy(run.Locals + 32, saved.timers, sizeof(saved.timers));
    run.CmpFlag = saved.condition;
    script->x.suspended = saved.wait == ~0u;
    run.ActivateTime = CTimer::GetTimeInMilliseconds() + saved.wait;
    run.AndOrState = saved.andor;
    run.NotForLatestExpression = saved.negated;
    run.PCPointer = run.BaseAddressOfThisScript + saved.at;
    memcpy(run.ScriptName, saved.name, sizeof(saved.name));
}

/* ---- a game's start and end ---- */

// The order of `scripts`, behind the game's own
static void append(const std::vector<Script *> &scripts)
{
    CRunningScript *last = CTheScripts::pActiveScripts;
    while (last && last->pNext)
        last = last->pNext;
    for (Script *script : scripts) {
        script->run.pPrevious = last;
        script->run.pNext = NULL;
        (last ? last->pNext : CTheScripts::pActiveScripts) = &script->run;
        script->run.bActive = true;
        last = &script->run;
    }
}

static void begin()
{
    g_begun = true;
    std::string root = asi_game_root(), folder = root + "/cleo";
    // PC's addresses of the script variables, which scripts work out by hand
    g_memory.add_at(0xa49960, CTheScripts::ScriptSpace, SIZE_SCRIPT_SPACE);
    g_memory.add_at(0xa48960, CTheScripts::LocalVariablesForCurrentMission, NUM_MISSION_LOCAL_VARIABLES * 4);
    for (int i = 0; i < NUM_SCRIPTS; i++) {
        g_extra[i] = Extra();
        g_extra[i].address = 0xa8b430 + i * 0xe0;
        g_extra[i].dir = root + "/data/script";
        g_extra[i].file = "main.scm";
        g_extra[i].work = root;
        g_memory.add_at(g_extra[i].address + 0x3c, CTheScripts::ScriptsArray[i].Locals, sizeof(CTheScripts::ScriptsArray[i].Locals));
    }
    pc_begin();
    text_begin();
    input_begin();
    std::map<uint32_t, Saved> saved = load_saved(g_slot);
    for (const std::string &name : list_folder(folder)) {
        if (!ends_with(name, ".cs") && !ends_with(name, ".cs3") && !ends_with(name, ".cs4"))
            continue;
        Script *script = load_script(folder + "/" + name, false, NULL);
        if (!script)
            continue;
        if (g_stopped.count(script->crc)) {
            asi_log("cleo: %s ended in this save", name.c_str());
            delete_script(script);
            continue;
        }
        if (saved.count(script->crc))
            restore(script, saved[script->crc]);
        asi_log("cleo: %s started%s", name.c_str(), script->save ? " from the save" : "");
        g_scripts.push_back(script);
    }
    append(g_scripts);
}

static void end()
{
    if (!g_begun)
        return;
    g_begun = false;
    g_dead.insert(g_dead.end(), g_scripts.begin(), g_scripts.end());
    g_scripts.clear();
    delete_dead();
    for (Extra &x : g_extra)
        x = Extra();
    g_modules.clear();
    files_end();
    text_end();
    g_memory.clear();
}

/* ---- the hooks ---- */

static bool step(CRunningScript *script, Extra &x)
{
    const uint8_t *pc = script->PCPointer, *space = CTheScripts::ScriptSpace;
    uint16_t word = 0;
    bool readable = !x.code || (pc >= x.code && pc + 2 <= x.code + x.size) || (pc >= space && pc + 2 <= space + SIZE_SCRIPT_SPACE);
    if (readable)
        memcpy(&word, pc, 2);
    Cmd c(script, x, word & 0x7fff);
    if (!readable) {
        c.suspend("the script ran past its end");
    } else if (c.id < 0x2900 && g_commands[c.id]) {
        script->PCPointer += 2;
        script->NotForLatestExpression = word >> 15;
        CTheScripts::CommandsExecuted++;
        g_commands[c.id](c);
    } else if (c.id >= FIRST_CLEO_COMMAND && x.code) {
        c.suspend("this port doesn't have the command");
    } else {
        int result = (signed char)script->ProcessOneCommand();
        if (result == -1 && x.code)
            c.suspend("the game doesn't have the command");
        c.stop = result != 0;
    }
    return !c.failed && !c.stop;
}

// The game's CRunningScript::Process, with step() for its ProcessOneCommand
static void run(CRunningScript *script, Extra &x)
{
    if (script->EndOfScriptedCutscenePC && CCutsceneMgr::IsCutsceneSkipButtonBeingPressed()) {
        CHud::m_BigMessage[1][0] = 0;
        script->UpdatePC(script->EndOfScriptedCutscenePC);
        script->EndOfScriptedCutscenePC = 0;
        script->ActivateTime = 0;
    }
    if (script->IsThisAMissionScript && script->StackDepth)  // it returns from the mission's gosub
        script->DoDeatharrestCheck();
    if (script->ThisMustBeTheOnlyMissionRunning && CTheScripts::FailCurrentMission == 1 && script->StackDepth) {
        script->StackDepth = 0;
        script->PCPointer = script->PCStack[0];
    }
    CTheScripts::ReinitialiseSwitchStatementData();
    if (script->ActivateTime && (int32_t)(CTimer::GetTimeInMilliseconds() - script->ActivateTime) < 0)
        return;
    for (int commands = 0; step(script, x);)
        if (++commands == COMMANDS_A_FRAME)
            return Cmd(script, x, 0).suspend("it has an endless loop");
}

static Bool8 on_process(CRunningScript *script)
{
    delete_dead();
    if (!g_begun)
        begin();
    Extra &x = extra(script);
    if (x.suspended)
        return false;
    Script *mine = is_custom(script) ? (Script *)script : NULL;
    if (mine)
        text_enter(mine);
    run(script, x);
    if (mine)
        text_leave(mine);
    return false;
}

static void on_frame()
{
    text_frame();
    input_frame();
    pc_frame();
    g_frame();
    files_sync();
}

static void on_init()
{
    end();
    g_slot = -1;
    g_init();
}

static void on_load()
{
    g_load();  // calls Init
    g_slot = slot_of(CGenericGameStorage::ms_LoadFileName);
}

static void on_save()
{
    save_scripts(slot_of(CGenericGameStorage::ms_ValidSaveName));
    // the game saves its own scripts by their place in its array, which ours aren't in
    for (Script *script : g_scripts)
        script->run.RemoveScriptFromList(&CTheScripts::pActiveScripts);
    g_save();
    append(g_scripts);
}

// The game's commands take a text by its address too, and don't write past its end for a long one
static void on_read_text(CRunningScript *script, Char *text, UInt8 max)
{
    int type = *script->PCPointer;
    if (!extra(script).code || (type != ARG_LONG_TEXT && is_text(type)))
        return g_read_text(script, text, max);
    Cmd c(script, extra(script), 0);
    strncpy((char *)text, c.str().c_str(), max);
}

// PC's: the scripts are only there once a game has begun
static void menu_text(char *text, size_t size)
{
    int count = g_scripts.size();
    int length = snprintf(text, size, "CLEO v5.1.0"); // the CLEO this follows (cleo_sdk/CLEO.h)
    if (count)
        snprintf(text + length, size - length, "\n%d script%s", count, count > 1 ? "s" : "");
}

extern "C" void InitializeASI()
{
    struct stat info;
    if (stat((std::string(asi_game_root()) + "/cleo").c_str(), &info))
        return asi_log("cleo: there is no cleo folder");
    asi_hook((void *)&CTheScripts::Init, (void *)on_init, (void **)&g_init);
    asi_hook((void *)&CTheScripts::Process, (void *)on_frame, (void **)&g_frame);
    asi_hook((void *)&CTheScripts::Load, (void *)on_load, (void **)&g_load);
    asi_hook((void *)&CTheScripts::Save, (void *)on_save, (void **)&g_save);
    asi_hook(asi_sym("_ZN14CRunningScript7ProcessEv"), (void *)on_process, NULL);
    asi_hook(asi_sym("_ZN14CRunningScript23ReadTextLabelFromScriptEPch"), (void *)on_read_text, (void **)&g_read_text);
    text_hooks();
    pc_hooks();
    asi_menu_text(menu_text);
}
