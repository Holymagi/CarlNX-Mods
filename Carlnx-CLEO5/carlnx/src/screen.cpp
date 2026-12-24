// Texts, and what scripts draw on the screen
#include "cleo.h"
#include "Game/FrontEnd/Frontend.h"
#include "Game/FrontEnd/hud.h"
#include "Game/ModelInfo/ModelInfo.h"
#include "Game/ModelInfo/VehicleModelInfo.h"
#include "Game/Text/messages.h"
#include "Game/Text/text.h"

#include <algorithm>
#undef min
#undef max
#undef fopen

/* ---- texts by key: cleo/cleo_text/*.fxt, and the scripts' own ---- */

struct Entry {
    std::string text;
    bool from_file;  // scripts can't change it
};
static std::map<std::string, Entry> g_texts;
static std::map<std::string, uint32_t> g_given;  // the addresses 0ADE gave
static int g_label;  // the next key of 2605's
static char *(*g_get)(CText *all, const char *key);

static char *on_get(CText *all, const char *key)
{
    std::map<std::string, Entry>::iterator found = g_texts.empty() ? g_texts.end() : g_texts.find(upper(key));
    return found == g_texts.end() ? g_get(all, key) : (char *)found->second.text.c_str();
}

static bool add_text(const std::string &key, const std::string &text, bool from_file)
{
    std::map<std::string, Entry>::iterator known = g_texts.find(upper(key));
    if (known == g_texts.end())
        g_texts[upper(key)] = {text, from_file};
    else if (known->second.text == text)
        return true;
    else if (from_file || known->second.from_file)
        return false;
    else
        known->second.text = text;
    return true;
}

// How many texts a .fxt file added, or removed
static int read_texts(const std::string &path, bool from_file, bool remove)
{
    std::string file;
    int count = 0;
    if (!read_file(path, file))
        return 0;
    for (const std::string &line : lines_of(file)) {
        size_t space = line.find_first_of(" \t"), comment = std::min(line.find('#'), line.find("//"));
        if (space == std::string::npos || !space || comment < space)
            continue;
        std::string text = line.substr(space + 1);
        while (!text.empty() && is_space(text.back()))
            text.pop_back();
        count += remove ? g_texts.erase(upper(line.substr(0, space))) : add_text(line.substr(0, space), text, from_file);
    }
    return count;
}

/* ---- what's on the screen, a set for each script ---- */

static Drawing g_game, g_blank;  // the game's own, while a script of ours has its turn; and an empty one

static TxdDef *txd_slot()
{
    int slot = CTxdStore::FindTxdSlot("script");
    return CTxdStore::ms_pTxdPool->GetSlot(slot == -1 ? CTxdStore::AddTxdSlot("script") : slot);
}

static void take(Drawing &to)
{
    to.use = CTheScripts::UseTextCommands;
    to.numTexts = CTheScripts::NumberOfIntroTextLinesThisFrame;
    to.numRects = CTheScripts::NumberOfIntroRectanglesThisFrame;
    memcpy(to.texts, CTheScripts::IntroTextLines, sizeof(to.texts));
    memcpy(to.rects, CTheScripts::IntroRectangles, sizeof(to.rects));
    memcpy(to.sprites, CTheScripts::ScriptSprites, sizeof(to.sprites));
    to.txd = txd_slot()->pTxd;
    to.refs = txd_slot()->refCount;
}
static_assert(sizeof(CTheScripts::ScriptSprites) == sizeof(Drawing::sprites), "a sprite is its texture");

static void give(const Drawing &from)
{
    CTheScripts::UseTextCommands = from.use;
    CTheScripts::NumberOfIntroTextLinesThisFrame = from.numTexts;
    CTheScripts::NumberOfIntroRectanglesThisFrame = from.numRects;
    memcpy(CTheScripts::IntroTextLines, from.texts, sizeof(from.texts));
    memcpy(CTheScripts::IntroRectangles, from.rects, sizeof(from.rects));
    memcpy(CTheScripts::ScriptSprites, from.sprites, sizeof(from.sprites));
    txd_slot()->pTxd = from.txd;
    txd_slot()->refCount = from.refs;
}

static void empty(Drawing &drawing)
{
    drawing.numTexts = drawing.numRects = 0;
    memcpy(drawing.texts, g_blank.texts, sizeof(drawing.texts));
    memcpy(drawing.rects, g_blank.rects, sizeof(drawing.rects));
}

void text_enter(Script *script)
{
    take(g_game);
    empty(script->drawing);
    if (script->drawing.use == 1)  // turned off from the next frame on
        script->drawing.use = 0;
    give(script->drawing);
}

void text_leave(Script *script)
{
    take(script->drawing);
    give(g_game);
}

// Its pictures go with it
void text_forget(Script *script)
{
    Drawing &drawing = script->drawing, now;
    if (drawing.loaded.empty())
        return;
    take(now);
    give(drawing);
    for (int i = 0; i < NUM_SCRIPT_SPRITES; i++)
        CTheScripts::ScriptSprites[i].Delete();
    for (auto &txd : drawing.loaded) {
        txd_slot()->pTxd = txd.second.first;
        txd_slot()->refCount = 0;
        CTxdStore::RemoveTxd(CTxdStore::FindTxdSlot("script"));
    }
    give(now);
}

// A sprite there isn't, such as number -1, is a plain shape on PC: the memory before its table is empty
static void plain_sprites(Drawing &drawing)
{
    int none = std::find(drawing.sprites, drawing.sprites + NUM_SCRIPT_SPRITES, (RwTexture *)NULL) - drawing.sprites;
    for (int i = 0; i < drawing.numRects; i++)
        if (drawing.rects[i].ScriptSpriteIndex < 0 || drawing.rects[i].ScriptSpriteIndex >= NUM_SCRIPT_SPRITES)
            drawing.rects[i].ScriptSpriteIndex = none % NUM_SCRIPT_SPRITES;
}

static void (*g_draw)(Bool8 before_fade);

static void on_draw(Bool8 before_fade)
{
    g_draw(before_fade);
    bool any = false;
    for (Script *script : g_scripts) {
        if (!script->drawing.numTexts && !script->drawing.numRects)
            continue;
        if (!any)
            take(g_game);
        any = true;
        plain_sprites(script->drawing);
        give(script->drawing);
        g_draw(before_fade);
    }
    if (any)
        give(g_game);
}

void text_hooks()
{
    asi_hook(asi_sym("_ZN5CText3GetEPKc"), (void *)on_get, (void **)&g_get);
    asi_hook((void *)&CHud::DrawScriptText, (void *)on_draw, (void **)&g_draw);
}

void text_begin()
{
    take(g_blank);  // no script has run yet, so all of it is as CTheScripts::Init leaves it
    std::string folder = std::string(asi_game_root()) + "/cleo/cleo_text";
    for (const std::string &name : list_folder(folder))
        if (ends_with(name, ".fxt"))
            asi_log("cleo: %d texts from %s", read_texts(folder + "/" + name, true, false), name.c_str());
}

void text_end()
{
    g_texts.clear();
    g_given.clear();
}

void text_frame() { g_label = 0; }

/* ---- messages: the game keeps their address, so the texts stay here ---- */

static char g_messages[CMessages::MAX_NUM_BRIEF_MESSAGES][MAX_MESSAGE_LENGTH], g_briefs[MAX_NUM_PREVIOUS_BRIEFS][MAX_MESSAGE_LENGTH],
    g_big[NUM_BIG_MESSAGE_ROWS][256];

static char *keep(char *place, size_t size, const std::string &text)
{
    snprintf(place, size, "%s", text.c_str());
    return place;
}

static bool new_brief(const std::string &text)
{
    for (const CPreviousMessage &brief : CMessages::PreviousBriefs)
        if (brief.pMessage && text == brief.pMessage)
            return false;
    return CTheScripts::bAddNextMessageToPreviousBriefs;
}

static char *keep_brief(const std::string &text)
{
    static int next;
    char *place = g_briefs[next++ % MAX_NUM_PREVIOUS_BRIEFS];
    for (CPreviousMessage &brief : CMessages::PreviousBriefs)
        if (brief.pMessage == place)
            brief.pMessage = NULL;
    return keep(place, sizeof(g_briefs[0]), text);
}

static void help(Cmd &c, const std::string &text)
{
    if (c.failed)
        return;
    CHud::SetHelpMessage(text.c_str(), true, false, false);
    if (c.legacy())
        return;
    if (new_brief(text))
        CMessages::AddToPreviousBriefArray(keep_brief(text), -1, -1, -1, -1, -1, -1, NULL);
    CTheScripts::bAddNextMessageToPreviousBriefs = true;
}

static void message(Cmd &c, const std::string &text, int time, bool now)
{
    static int next;
    bool room = now;
    for (const auto &queued : CMessages::BriefMessages)
        room |= !queued.pMessage;
    if (c.failed)
        return;
    if (room && (c.legacy() || FrontEndMenuManager.m_PrefsShowSubtitles || !starts_with(text, "~z~"))) {
        bool brief = !c.legacy() && new_brief(text);
        char *kept = brief ? keep_brief(text) : keep(g_messages[next++ % CMessages::MAX_NUM_BRIEF_MESSAGES], sizeof(g_messages[0]), text);
        if (now)
            CMessages::AddMessageJumpQ(kept, time, 0, brief);
        else
            CMessages::AddMessage(kept, time, 0, brief);
    }
    if (!c.legacy())
        CTheScripts::bAddNextMessageToPreviousBriefs = true;
}

static void big(Cmd &c, const std::string &text, int time, int style)
{
    if (c.failed)
        return;
    int row = std::max(0, std::min(style - 1, NUM_BIG_MESSAGE_ROWS - 1));
    CMessages::AddBigMessage(keep(g_big[row], sizeof(g_big[row]), text), time, row);
}

// How two texts compare, by a third argument: with or without case
static void compare(Cmd &c, bool (*test)(const std::string &text, const std::string &part))
{
    std::string text = c.str(), part = c.str();
    bool any_case = c.b();
    c.result(any_case ? test(upper(text), upper(part)) : test(text, part));
}

COMMANDS(texts) {
    {0x0390, [](Cmd &c) {  // load_texture_dictionary
        if (!is_custom(c.s))
            return c.native();
        Drawing &drawing = ((Script *)c.s)->drawing;
        std::string name = upper(c.str());
        TxdDef *slot = txd_slot();
        if (c.failed)
            return;
        if (drawing.loaded.count(name)) {
            slot->pTxd = drawing.loaded[name].first;
            slot->refCount = drawing.loaded[name].second;
            return;
        }
        // not in the mission's list of what to unload: it goes when the script does
        bool mission = c.s->IsThisAMissionScript;
        c.s->IsThisAMissionScript = false;
        slot->pTxd = NULL;
        slot->refCount = 0;
        c.native();
        c.s->IsThisAMissionScript = mission;
        if (slot->pTxd)
            drawing.loaded[name] = {slot->pTxd, slot->refCount};
    }},
    {0x0391, [](Cmd &c) {  // remove_texture_dictionary
        if (!is_custom(c.s))
            c.native();
    }},
    {0x0ACA, [](Cmd &c) { help(c, c.str()); }},  // print_help_string
    {0x0ACB, [](Cmd &c) { std::string text = c.str(); int time = c.i(), style = c.i(); big(c, text, time, style); }},
    {0x0ACC, [](Cmd &c) { std::string text = c.str(); message(c, text, c.i(), false); }},
    {0x0ACD, [](Cmd &c) { std::string text = c.str(); message(c, text, c.i(), true); }},
    {0x0ACE, [](Cmd &c) { std::string format = c.str(); help(c, c.format(format)); }},
    {0x0ACF, [](Cmd &c) { std::string format = c.str(); int time = c.i(), style = c.i(); big(c, c.format(format), time, style); }},
    {0x0AD0, [](Cmd &c) { std::string format = c.str(); int time = c.i(); message(c, c.format(format), time, false); }},
    {0x0AD1, [](Cmd &c) { std::string format = c.str(); int time = c.i(); message(c, c.format(format), time, true); }},
    {0x0AD3, [](Cmd &c) { Cmd::Out out = c.out(); std::string format = c.str(); c.put(out, c.format(format)); }},  // string_format
    {0x0AD4, [](Cmd &c) {  // scan_string <text> <format> <count> <values>...
        std::string text = c.str(), format = c.str();
        int *result = c.var(), wanted = c.count(), read = scan(c, text, format, NULL);
        if (c.failed)
            return;
        *result = read;
        c.result(read == wanted);
    }},
    {0x0ADB, [](Cmd &c) {  // get_name_of_vehicle_model
        int model = c.i();
        CBaseModelInfo *info = model >= 0 && model < NUM_MODEL_INFOS ? CModelInfo::GetModelInfo(model) : NULL;
        if (!info || info->GetModelType() != MI_TYPE_VEHICLE)
            return c.suspend("model %d isn't a vehicle", model);
        const char *name = ((CVehicleModelInfo *)info)->GetGameName();
        c.set(std::string(name, strnlen(name, 8)));
    }},
    {0x0ADE, [](Cmd &c) {  // get_text_label_string
        std::string key = c.str(7), text = c.failed ? "" : TheText.Get(key.c_str());
        if (is_text(c.peek()))
            return c.set(text);
        // to a number: the text's address
        uint32_t &address = g_given[upper(key)];
        const char *given = (const char *)g_memory.at(address, 1);
        if (!given || text != given) {
            g_memory.release(address);
            address = g_memory.allocate(text.size() + 1);
            if (address)
                memcpy(g_memory.at(address, text.size() + 1), text.c_str(), text.size() + 1);
        }
        c.set(address);
    }},
    {0x0ADF, [](Cmd &c) {  // add_text_label
        std::string key = c.str(7), text = c.str();
        if (!c.failed && !add_text(key, text, false))
            c.warn("the text %s is a .fxt file's", key.c_str());
    }},
    {0x0AE0, [](Cmd &c) { g_texts.erase(upper(c.str(7))); }},  // remove_text_label
    {0x0AED, [](Cmd &c) {  // string_float_format <number> <format> <result>
        float value = c.f();
        std::string format = c.str();
        char text[64];
        // one field of a number, as it is the script's to write: anything else could read past this one value
        size_t field = format.find('%'), kind = format.find_first_not_of("0123456789.+- #", field + 1);
        if (field == std::string::npos || kind == std::string::npos || !strchr("aAeEfFgG", format[kind]) || format.find('%', kind) != std::string::npos)
            return c.suspend("the format '%s' isn't one for a number", format.c_str());
        snprintf(text, sizeof(text), format.c_str(), value);
        c.set(std::string(text));
    }},
    {0x2600, [](Cmd &c) { c.result(c.str().empty()); }},  // is_text_empty
    {0x2601, [](Cmd &c) { compare(c, [](const std::string &text, const std::string &part) { return text == part; }); }},
    {0x2602, [](Cmd &c) { compare(c, [](const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }); }},
    {0x2603, [](Cmd &c) { compare(c, [](const std::string &text, const std::string &part) { return !text.compare(0, part.size(), part); }); }},
    {0x2604, [](Cmd &c) {
        compare(c, [](const std::string &text, const std::string &part) {
            return text.size() >= part.size() && !text.compare(text.size() - part.size(), part.size(), part);
        });
    }},
    {0x2605, [](Cmd &c) {  // display_text_formatted <x> <y> <format> ...
        float x = c.f(), y = c.f();
        std::string format = c.str(), text = c.format(format);
        if (c.failed)
            return;
        if (CTheScripts::NumberOfIntroTextLinesThisFrame >= NUM_INTRO_TEXT_LINES)
            return c.warn("more than %d texts on the screen", NUM_INTRO_TEXT_LINES);
        // a key no text file can have
        char key[SCRIPT_TEXT_LABEL_LENGTH];
        snprintf(key, sizeof(key), "\1CL%04X", g_label++ & 0xffff);
        add_text(key, text, false);
        intro_text_line &line = CTheScripts::IntroTextLines[CTheScripts::NumberOfIntroTextLinesThisFrame++];
        line.ScriptTextAtX = x;
        line.ScriptTextAtY = y;
        memcpy(line.ScriptTextLabel, key, sizeof(key));
    }},
    {0x2606, [](Cmd &c) { std::string path = c.path(); c.result(!c.failed && read_texts(path, false, false)); }},  // load_fxt
    {0x2607, [](Cmd &c) { std::string path = c.path(); c.result(!c.failed && read_texts(path, false, true)); }},  // unload_fxt
    {0x2608, [](Cmd &c) { std::string text = c.str(); c.set((int)text.size()); }},  // get_text_length
    {0x2609, [](Cmd &c) {  // add_text_label_formatted <key> <format> ...
        std::string key = c.str(7), format = c.str(), text = c.format(format);
        if (!c.failed)
            add_text(key, text, false);
    }},
};
