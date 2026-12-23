// CLEO's own commands: starting scripts, and script functions
#include "cleo.h"
#include "sandbox.h"

static int32_t *locals_of(CRunningScript *script)
{
    return script->ThisMustBeTheOnlyMissionRunning ? CTheScripts::LocalVariablesForCurrentMission : script->Locals;
}

static void gosub(Cmd &c, int label)
{
    if (c.s->StackDepth >= MAX_STACK_DEPTH)
        return c.suspend("more than %d gosubs inside each other", MAX_STACK_DEPTH);
    if (c.failed)
        return;
    c.s->PCStack[c.s->StackDepth++] = c.s->PCPointer;
    c.s->UpdatePC(label);
}

static void start(Cmd &c, bool mission)
{
    std::string path = c.path("cleo:") + (mission ? ".cm" : "");
    Script *script = c.failed ? NULL : load_script(path, mission, c.s);
    c.result(script);
    if (!script)
        return c.rest();
    start_script(script);
    CRunningScript *to = &script->run;
    if (mission) {
        // the arguments go in the mission's variables: a script whose Locals are those
        CTheScripts::WipeLocalVariableMemoryForMissionScript();
        to = (CRunningScript *)((char *)CTheScripts::LocalVariablesForCurrentMission - offsetof(CRunningScript, Locals));
    }
    c.s->ReadParametersForNewlyStartedScript(to);
}

static void call(Cmd &c)
{
    CRunningScript *s = c.s;
    Extra &x = c.x;
    int label = 0;
    std::string function;
    if (is_text(c.peek()))
        function = c.str();
    else
        label = c.i();
    if (x.calls.size() >= 0x400)
        return c.suspend("more than %d script functions inside each other", 0x400);
    Call call = {};
    call.base = s->BaseAddressOfThisScript;
    call.code = x.code;
    call.size = x.size;
    call.dir = x.dir;
    call.file = x.file;
    uint8_t *base = call.base, *code = x.code;
    uint32_t size = x.size;
    std::string path;
    if (!function.empty()) {
        size_t at = function.find('@');
        path = at == std::string::npos ? "" : resolve(x, function.substr(at + 1), ".");
        if (!path.empty() && !inside_folder(path, asi_game_root()))
            return c.suspend("the module '%s' is outside the game's folder", path.c_str());
        if (path.empty() || !find_export(path, function.substr(0, at), base, size, label))
            return c.suspend("there is no function '%s'", function.c_str());
        code = base;
    }
    int count = c.peek() == ARG_END ? 0 : c.i(), given = c.count(), values[32] = {};
    if (count < 0 || count > 32 || count > given)
        return c.suspend("%d arguments announced, but %d given", count, given);
    for (int i = 0; i < count && !c.failed; i++) {
        if (is_text(c.peek())) {
            std::string text = c.str();
            values[i] = g_memory.allocate(text.size() + 1);
            memcpy(g_memory.at(values[i], text.size() + 1), text.c_str(), text.size() + 1);
            call.texts.push_back(values[i]);
        } else {
            values[i] = c.i();
        }
    }
    int32_t *locals = locals_of(s);
    call.back = s->PCPointer;
    call.arguments = count;
    call.depth = s->StackDepth;
    call.condition = s->CmpFlag;
    call.andor = s->AndOrState;
    call.negated = s->NotForLatestExpression;
    memcpy(call.stack, s->PCStack, sizeof(call.stack));
    memcpy(call.locals, locals, sizeof(call.locals));
    x.calls.push_back(call);
    if (c.failed)
        return;
    memcpy(locals, values, (x.version >= 4 ? 32 : count) * 4);  // CLEO 3 left the other variables as they were
    s->StackDepth = 0;
    s->CmpFlag = s->NotForLatestExpression = false;
    s->AndOrState = 0;
    s->BaseAddressOfThisScript = base;
    x.code = code;
    x.size = size;
    if (!path.empty()) {
        x.dir = path.substr(0, path.rfind('/'));
        x.file = path.substr(path.rfind('/') + 1);
    }
    s->UpdatePC(label);
}

// Goes back to the caller, and gives it `count` of the arguments here
static void leave(Cmd &c, int count)
{
    CRunningScript *s = c.s;
    Extra &x = c.x;
    if (x.calls.empty())
        return c.suspend("a return outside of a function");
    if (count < 0 || count > 32 || count > c.count())
        return c.suspend("%d results announced, but fewer given", count);
    int values[32];
    std::string texts[32];
    bool text[32];
    for (int i = 0; i < count; i++) {
        text[i] = is_text(c.peek());
        if (text[i])
            texts[i] = c.str();
        else
            values[i] = c.i();
    }
    if (c.failed)
        return;
    Call call = x.calls.back();
    x.calls.pop_back();
    s->BaseAddressOfThisScript = call.base;
    s->PCPointer = call.back;
    s->StackDepth = call.depth;
    memcpy(s->PCStack, call.stack, sizeof(call.stack));
    memcpy(locals_of(s), call.locals, sizeof(call.locals));
    x.code = call.code;
    x.size = call.size;
    x.dir = call.dir;
    x.file = call.file;
    // the function's condition counts in the caller's "if", as any command's does
    bool condition = s->CmpFlag;
    s->CmpFlag = call.condition;
    s->AndOrState = call.andor;
    s->NotForLatestExpression = call.negated;
    s->UpdateCompareFlag(condition);
    int wanted = count ? c.count() : 0;
    if (count != wanted)
        c.warn("the function gave %d results, but %d were wanted", count, wanted);
    for (int i = 0; i < count && i < wanted; i++) {
        if (text[i])
            c.set(texts[i]);
        else if (is_text(c.peek()))  // the address of a text
            c.set(c.text_at(values[i]));
        else
            c.set(values[i]);
    }
    c.rest();
    for (uint32_t address : call.texts)
        g_memory.release(address);
}

static void condition(Cmd &c, bool value) { c.s->CmpFlag = value; }

COMMANDS(core) {
    {0x004E, [](Cmd &c) {  // terminate_this_script
        c.stop = true;
        if (is_custom(c.s))
            return remove_script(c.s);
        c.x.calls.clear();
        c.native();
    }},
    {0x004F, [](Cmd &c) {  // start_new_script: the game starts nothing but main.scm's
        if (c.x.code && *c.s->PCPointer != ARG_END && c.s->CollectNextParameterWithoutIncreasingPC() < 0)
            return c.suspend("a CLEO script can't start its own label as a script: use 0A92");
        c.native();
    }},
    {0x0050, [](Cmd &c) { gosub(c, c.i()); }},
    {0x0051, [](Cmd &c) {  // return
        if (c.s->StackDepth) {
            c.s->PCPointer = c.s->PCStack[--c.s->StackDepth];
            return;
        }
        if (c.legacy())
            return c.suspend("a return without a gosub");
        condition(c, false);
        leave(c, 0);
    }},
    {0x0A92, [](Cmd &c) { start(c, false); }},  // stream_custom_script
    {0x0A93, [](Cmd &c) {  // terminate_this_custom_script
        if (!is_custom(c.s) || c.s->IsThisAMissionScript)
            return c.warn("only for CLEO scripts that aren't missions: use 004E");
        c.stop = true;
        remove_script(c.s);
    }},
    {0x0A94, [](Cmd &c) { start(c, true); }},  // load_and_launch_custom_mission
    {0x0A95, [](Cmd &c) {  // save_this_custom_script
        if (is_custom(c.s))
            ((Script *)c.s)->save = true;
    }},
    {0x0AA0, [](Cmd &c) {  // gosub_if_false
        int label = c.i();
        if (!c.s->CmpFlag)
            gosub(c, label);
    }},
    {0x0AA1, [](Cmd &c) {  // return_if_false
        if (c.s->CmpFlag)
            return;
        if (!c.s->StackDepth)
            return c.suspend("a return without a gosub");
        c.s->PCPointer = c.s->PCStack[--c.s->StackDepth];
    }},
    {0x0AA9, [](Cmd &c) { c.result(true); }},  // is_game_version_original
    {0x0AB1, call},
    {0x0AB2, [](Cmd &c) {  // cleo_return <count> <results>
        leave(c, c.peek() == ARG_END ? 0 : c.i());
    }},
    {0x0AB3, [](Cmd &c) {  // set_cleo_shared_var
        int at = c.i(), value = c.i();
        if (at < 0 || at >= 0x400)
            return c.suspend("there is no shared variable %d", at);
        g_shared[at] = value;
    }},
    {0x0AB4, [](Cmd &c) {  // get_cleo_shared_var
        int at = c.i();
        if (at < 0 || at >= 0x400)
            return c.suspend("there is no shared variable %d", at);
        c.set(g_shared[at]);
    }},
    {0x0DD5, [](Cmd &c) { c.set(9); }},  // get_platform: Windows, whose file and key commands these are
    {0x2000, [](Cmd &c) {  // get_cleo_arg_count
        if (c.x.calls.empty())
            return c.suspend("outside of a function");
        c.set(c.x.calls.back().arguments);
    }},
    {0x2002, [](Cmd &c) {  // cleo_return_with <condition> <results>
        condition(c, c.b());
        leave(c, c.count());
    }},
    {0x2003, [](Cmd &c) {  // cleo_return_fail
        condition(c, false);
        leave(c, 0);
    }},
};
