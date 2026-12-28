// Vehicles, people and objects; keys; debugging
#include "cleo.h"
#include "ini.h"
#include "Game/Core/Pad.h"
#include "Game/Control/cheat.h"
#include "Game/Core/Pools.h"
#include "Game/Core/World.h"
#include "Game/Core/controllerconfig.h"
#include "Game/FrontEnd/Frontend.h"
#include "Game/FrontEnd/Radar.h"
#include "Game/ModelInfo/ModelInfo.h"
#include "Game/ModelInfo/VehicleModelInfo.h"
#include "Game/Objects/Object.h"
#include "Game/Peds/Ped.h"
#include "Game/Peds/PedIntelligence.h"
#include "Game/Peds/PlayerPed.h"
#include "Game/Vehicles/Vehicle.h"

#include <time.h>
#undef min
#undef max
#undef fopen

/* ---- entities ---- */

static CVehicle *vehicle(Cmd &c)
{
    int handle = c.i();
    CVehicle *found = c.failed ? NULL : CPools::ms_pVehiclePool->GetAt(handle);
    if (!found && !c.failed)
        c.suspend("no vehicle has the handle %d", handle);
    return found;
}

static std::map<CRunningScript *, int> g_next[3];  // where a script's search goes on: people, vehicles, objects

void game_forget(CRunningScript *script)
{
    for (auto &next : g_next)
        next.erase(script);
}

template <class Pool, class Skip> static void search(Cmd &c, int kind, Pool *pool, Skip skip)
{
    CVector center;
    center.x = c.f();
    center.y = c.f();
    center.z = c.f();
    float radius = c.f();
    bool next = c.b();
    int filter = kind == 2 ? 0 : c.i(), handle = -1;
    if (c.failed)
        return;
    int &from = g_next[kind][c.s];
    for (int i = next ? from : 0; i < pool->GetSize() && handle == -1; i++) {
        auto *entity = pool->GetSlot(i);
        if (!entity || skip(entity, filter) || (radius < 1000 && (entity->GetPosition() - center).Magnitude() > radius))
            continue;
        handle = pool->GetIndex(entity);
        from = i + 1;
    }
    if (handle == -1)
        from = 0;
    c.set(handle);
    c.result(handle != -1);
}

COMMANDS(entities) {
    {0x0AB5, [](Cmd &c) {  // store_closest_entities
        CPed *ped = CPools::GetPed(c.i());
        int car = -1, person = -1;
        if (c.failed)
            return;
        for (int i = 0; ped && ped->m_pPedIntelligence && i < CEntityScanner::MAX_NUM_ENTITIES; i++) {
            CVehicle *near_car = (CVehicle *)ped->m_pPedIntelligence->m_vehicleScanner.m_entities[i];
            CPed *near_ped = (CPed *)ped->m_pPedIntelligence->m_pedScanner.m_entities[i];
            if (car == -1 && near_car && near_car->VehicleCreatedBy != MISSION_VEHICLE && !near_car->m_nVehicleFlags.bFadeOut)
                car = CPools::ms_pVehiclePool->GetIndex(near_car);
            if (person == -1 && near_ped && near_ped->CharCreatedBy == RANDOM_CHAR && !near_ped->m_nPedFlags.bFadeOut)
                person = CPools::GetPedRef(near_ped);
        }
        c.set(car);
        c.set(person);
    }},
    {0x0AB6, [](Cmd &c) {  // get_target_blip_coords
        int blip = CRadar::GetActualBlipArrayIndex(FrontEndMenuManager.m_field2c);
        if (blip == -1) {
            c.skip(3);
            return c.result(false);
        }
        CVector at = CRadar::ms_RadarTrace[blip].position;
        c.setf(at.x);
        c.setf(at.y);
        c.setf(CWorld::FindGroundZForCoord(at.x, at.y));
        c.result(true);
    }},
    {0x0AB7, [](Cmd &c) { if (CVehicle *car = vehicle(c)) c.set(car->pHandling->Transmission.m_nNumberOfGears); }},
    {0x0AB8, [](Cmd &c) { if (CVehicle *car = vehicle(c)) c.set(car->m_nCurrentGear); }},  // get_car_current_gear
    {0x0ABD, [](Cmd &c) { if (CVehicle *car = vehicle(c)) c.result(car->m_nVehicleFlags.bSirenOrAlarm); }},
    {0x0ABE, [](Cmd &c) { if (CVehicle *car = vehicle(c)) c.result(car->m_nVehicleFlags.bEngineOn); }},
    {0x0ABF, [](Cmd &c) {  // cleo_set_car_engine_on
        CVehicle *car = vehicle(c);
        bool on = c.b();
        if (car && !c.failed)
            car->m_nVehicleFlags.bEngineOn = on;
    }},
    {0x0AD2, [](Cmd &c) {  // get_char_player_is_targeting
        int player = c.i();
        if (c.failed)
            return;
        CPlayerPed *ped = player == 0 || player == 1 ? FindPlayerPed(player) : NULL;
        CEntity *target = ped ? ped->m_pMouseLockOnRecruitPed : NULL;
        if (ped && !target)
            target = ped->m_pEntLockOnTarget;
        bool found = target && target->GetType() == ENTITY_TYPE_PED;
        c.set(found ? CPools::GetPedRef((CPed *)target) : -1);
        c.result(found);
    }},
    {0x0ADD, [](Cmd &c) {  // spawn_vehicle_by_cheating
        int model = c.i();
        CBaseModelInfo *info = !c.failed && model >= 0 && model < NUM_MODEL_INFOS ? CModelInfo::GetModelInfo(model) : NULL;
        if (!info || info->GetModelType() != MI_TYPE_VEHICLE)
            return;
        int type = ((CVehicleModelInfo *)info)->m_vehicleType;
        if (type >= 0 && type <= VEHICLE_TYPE_TRAILER && type != VEHICLE_TYPE_TRAIN && type != VEHICLE_TYPE_NOT_USED && type != VEHICLE_TYPE_FAKE_PLANE)
            CCheat::VehicleCheat(model);
    }},
    {0x0AE1, [](Cmd &c) {  // get_random_char_in_sphere_no_save_recursive
        search(c, 0, CPools::ms_pPedPool, [](CPed *ped, int filter) {
            return ped->m_nPedFlags.bFadeOut || (filter != -1 && ped->IsPlayer()) ||
                   (filter == 1 && (ped->m_nPedState == PED_DIE || ped->m_nPedState == PED_DEAD));
        });
    }},
    {0x0AE2, [](Cmd &c) {  // get_random_car_in_sphere_no_save_recursive
        search(c, 1, CPools::ms_pVehiclePool, [](CVehicle *car, int filter) {
            return car->m_nVehicleFlags.bFadeOut || (filter && (car->GetStatus() == STATUS_WRECKED || car->m_nVehicleFlags.bIsDrowning));
        });
    }},
    {0x0AE3, [](Cmd &c) {  // get_random_object_in_sphere_no_save_recursive
        search(c, 2, CPools::ms_pObjectPool, [](CObject *object, int) { return (bool)object->m_nObjectFlags.bFadeOut; });
    }},
};

/* ---- keys: the console has none, so cleo/keys.ini says which buttons stand for them ---- */

static const char DEFAULT_KEYS[] =
    "; Which buttons stand for the keyboard and mouse keys that CLEO scripts ask for.\r\n"
    "; KEY = BUTTON, or KEY = BUTTON+BUTTON to press together. When a script asks for a key that isn't here,\r\n"
    "; user/asi_loader.log says so.\r\n"
    ";\r\n"
    "; Keys: A-Z 0-9 F1-F12 NUM0-NUM9 UP DOWN LEFT RIGHT SPACE ENTER ESC TAB SHIFT CTRL ALT BACKSPACE INSERT DELETE\r\n"
    ";       HOME END PGUP PGDN LMB RMB MMB, or a Windows key code such as 0x7B\r\n"
    "; Buttons: A B X Y L R ZL ZR L3 R3 PLUS MINUS UP DOWN LEFT RIGHT\r\n"
    "\r\n"
    "[Keys]\r\n"
    "LMB = A\r\nRMB = R\r\nSPACE = B\r\nSHIFT = Y\r\nF = X\r\nENTER = X\r\nC = L3\r\n"
    "UP = UP\r\nDOWN = DOWN\r\nLEFT = LEFT\r\nRIGHT = RIGHT\r\n"
    "; For the hotkeys of scripts, for example:\r\n"
    ";F5 = MINUS+UP\r\n"
    "\r\n"
    "[Cheats]\r\n"
    "; A word that a script waits for you to type:\r\n"
    ";HELLO = MINUS+DOWN\r\n"
    "\r\n"
    "; The keys of one script only, in place of [Keys]. This one uses the buttons by itself (R+LEFT opens it), so it gets\r\n"
    "; no keys: LEFT would be two things at once. With PAD = REAL its R1, L1 and so on are the console's own R, L; without\r\n"
    "; it they are what the game uses them for, such as R1 = the button to aim.\r\n"
    "[RZL-Trainer.cs]\r\n"
    "PAD = REAL\r\n";

struct Keys {
    std::map<int, uint32_t> buttons;  // a key's code to its buttons, a bit for each
    bool down[256] = {}, was_down[256] = {};
    bool real_pad = false;
};
static std::map<std::string, Keys> g_keys;  // "KEYS", and the names of the scripts that have their own
static std::map<std::string, uint32_t> g_cheats;
static std::set<int> g_held;  // by 2083
static std::set<std::string> g_told;
static uint32_t g_now, g_before;

static Keys &keys_of(Cmd &c)
{
    auto own = g_keys.find(upper(c.x.file));
    return own != g_keys.end() ? own->second : g_keys["KEYS"];
}

static const char *const BUTTONS[] = {"", "A", "B", "Y", "X", "ZL", "ZR", "L", "R", "MINUS", "L3", "R3", "PLUS", "UP", "RIGHT", "DOWN", "LEFT"};
static const struct { const char *name; int code; } KEY_NAMES[] = {
    {"LMB", 1}, {"RMB", 2}, {"MMB", 4}, {"BACKSPACE", 8}, {"TAB", 9}, {"ENTER", 13}, {"SHIFT", 16}, {"CTRL", 17}, {"ALT", 18},
    {"ESC", 27}, {"SPACE", 32}, {"PGUP", 33}, {"PGDN", 34}, {"END", 35}, {"HOME", 36}, {"LEFT", 37}, {"UP", 38}, {"RIGHT", 39},
    {"DOWN", 40}, {"INSERT", 45}, {"DELETE", 46},
};

static std::string key_name(int code)
{
    char name[8];
    for (auto &key : KEY_NAMES)
        if (key.code == code)
            return key.name;
    if ((code >= '0' && code <= '9') || (code >= 'A' && code <= 'Z'))
        snprintf(name, sizeof(name), "%c", code);
    else if (code >= 0x60 && code <= 0x69)
        snprintf(name, sizeof(name), "NUM%d", code - 0x60);
    else if (code >= 0x70 && code <= 0x7b)
        snprintf(name, sizeof(name), "F%d", code - 0x6f);
    else
        snprintf(name, sizeof(name), "0x%02X", code);
    return name;
}

static int key_code(const std::string &name)
{
    for (int code = 1; code < 256; code++)
        if (same(key_name(code), name))
            return code;
    return strtol(name.c_str(), NULL, 0);
}

static uint32_t buttons(const std::string &text)
{
    uint32_t mask = 0;
    for (size_t at = 0; at <= text.size();) {
        size_t end = std::min(text.find('+', at), text.size());
        uint32_t button = 0;
        for (size_t i = 1; i < sizeof(BUTTONS) / sizeof(*BUTTONS); i++)
            if (same(trim(text.substr(at, end - at)), BUTTONS[i]))
                button = 1u << (i - 1);
        if (!button)
            return 0;
        mask |= button;
        at = end + 1;
    }
    return mask;
}

static void read_keys(const std::string &text, const std::string &file)
{
    std::string section, key, value;
    for (const std::string &line : lines_of(text)) {
        std::string name;
        if (ini_section(line, name)) {
            section = upper(name);
            if (section != "CHEATS")
                g_keys[section];
        } else if (ini_line(line, key, value) && same(key, "PAD")) {
            g_keys[section].real_pad = same(value, "REAL");
        } else if (ini_line(line, key, value)) {
            uint32_t mask = buttons(value);
            int code = key_code(key);
            if (!mask || (section != "CHEATS" && (code < 1 || code > 255)))
                asi_log("cleo: %s: can't read '%s'", file.c_str(), trim(line).c_str());
            else if (section == "CHEATS")
                g_cheats[upper(key)] = mask;
            else
                g_keys[section].buttons[code] = mask;
        }
    }
}

void input_begin()
{
    std::string folder = std::string(asi_game_root()) + "/cleo/", text;
    g_keys.clear();
    g_cheats.clear();
    g_held.clear();
    for (const std::string &name : list_folder(folder + "keys"))  // a file for each mod
        if (ends_with(name, ".ini") && read_file(folder + "keys/" + name, text))
            read_keys(text, "keys/" + name);
    if (!read_file(folder + "keys.ini", text)) {
        text = DEFAULT_KEYS;
        write_file(folder + "keys.ini", text);
    }
    read_keys(text, "keys.ini");  // the player's own comes last, so it wins
}

void input_frame()
{
    g_before = g_now;
    g_now = 0;
    for (int i = 0; i < 16; i++)
        g_now |= (ControlsManager.m_NewJoyState.rgbButtons[i] & 0x80 ? 1u : 0) << i;
    for (auto &set : g_keys) {
        Keys &keys = set.second;
        memcpy(keys.was_down, keys.down, sizeof(keys.down));
        for (int code = 0; code < 256; code++) {
            // the left and right ones are the plain one
            auto key = keys.buttons.find(code >= 0xa0 && code <= 0xa5 ? 0x10 + (code - 0xa0) / 2 : code);
            keys.down[code] = g_held.count(code) || (key != keys.buttons.end() && (g_now & key->second) == key->second);
        }
    }
}

static void tell(Cmd &c, const std::string &what, const char *section)
{
    if (g_told.insert(section + what).second)
        asi_log("cleo: %s asks for %s, which has no buttons: add it to [%s] in cleo/keys.ini", script_info(c.s).c_str(), what.c_str(), section);
}

// A key argument, or 0 for none
static int key_argument(Cmd &c, bool strict = true)
{
    int code = c.i();
    if (code >= 0 && code <= 255)
        return code;
    if (strict)
        c.suspend("%d isn't a key", code);
    return 0;
}

static bool pressed(const Keys &keys, int code, bool just) { return keys.down[code] && !(just && keys.was_down[code]); }

static void key(Cmd &c, bool just)
{
    int code = key_argument(c, just);
    if (c.failed)
        return;
    int plain = code >= 0xa0 && code <= 0xa5 ? 0x10 + (code - 0xa0) / 2 : code;
    Keys &keys = keys_of(c);
    if (code && &keys == &g_keys["KEYS"] && !keys.buttons.count(plain) && !g_held.count(code))
        tell(c, key_name(plain), "Keys");
    c.result(code && pressed(keys, code, just));
}

static void key_in_range(Cmd &c, bool just)
{
    int from = key_argument(c), to = key_argument(c);
    if (!c.failed && to < from)
        return c.suspend("the keys %d to %d are no range", from, to);
    for (int code = from; !c.failed && code <= to; code++) {
        if (pressed(keys_of(c), code, just)) {
            c.set(code);
            return c.result(true);
        }
    }
    c.skip();
    c.result(false);
}

// CarlNX gives scripts the pad by what each button does in the game: R1 is the one to aim on foot and the handbrake in a car.
// This is where a script's L1, R1, D-pad, START, SELECT, L3 and R3 are on the console, by their place in g_now. L2 and R2 stay
// the buttons to change the weapon, and the other four what they do in the game: scripts use them for that
static const signed char REAL_PAD[20] = {-1, -1, -1, -1, 6, -1, 7, -1, 12, 14, 15, 13, 11, 8, -1, -1, -1, -1, 9, 10};
enum { R1 = 6 };

static void button(Cmd &c)
{
    static int (*const in_debug_menu)() = (int (*)())asi_sym("CarlNXIsDebugMenuSuppressingPad0");
    int pad = c.i(), number = c.i();
    int real = !c.failed && !pad && number >= 0 && number < 20 && is_custom(c.s) && keys_of(c).real_pad ? REAL_PAD[number] : -1;
    if (real < 0 || (in_debug_menu && in_debug_menu()))
        return c.native();
    if (g_now >> real & 1)
        return c.result(!CPad::GetPad(0)->JustOutOfFrontEnd);
    if (number == R1)  // aiming is still R1
        return c.native();
    c.result(false);
}

COMMANDS(input) {
    {0x00E1, button},  // is_button_pressed
    {0x0AB0, [](Cmd &c) { key(c, false); }},  // is_key_pressed
    {0x0ADC, [](Cmd &c) {  // test_cheat
        std::string word = upper(c.str(sizeof(CCheat::m_CheatString)));
        if (c.failed || word.empty())
            return c.result(false);
        auto cheat = g_cheats.find(word);
        if (cheat == g_cheats.end())
            tell(c, word, "Cheats");
        else if ((g_now & cheat->second) == cheat->second && (g_before & cheat->second) != cheat->second)
            return c.result(true);
        // the game keeps the newest letter first
        size_t i = 0;
        while (i < word.size() && i < sizeof(CCheat::m_CheatString) && upper(CCheat::m_CheatString[i]) == word[word.size() - 1 - i])
            i++;
        if (i == word.size())
            CCheat::m_CheatString[0] = 0;
        c.result(i == word.size());
    }},
    {0x2080, [](Cmd &c) { key(c, true); }},  // is_key_just_pressed
    {0x2081, [](Cmd &c) { key_in_range(c, false); }},
    {0x2082, [](Cmd &c) { key_in_range(c, true); }},
    // shortcut: a key pressed by a script reaches scripts only, not the game; write to CPad if a mod needs that
    {0x2083, [](Cmd &c) { if (int code = key_argument(c)) g_held.insert(code); }},  // emulate_key_press
    {0x2084, [](Cmd &c) { g_held.erase(key_argument(c)); }},  // emulate_key_release
    {0x2085, [](Cmd &c) {  // get_controller_key <action> <which> <key>
        int action = c.i(), which = c.i();
        if (c.failed)
            return;
        if (action < 0 || action >= NUM_OF_CONTROLLER_ACTIONS || which < 0 || which > 3)
            return c.suspend("there is no key %d of the action %d", which, action);
        int button = ControlsManager.GetControllerKeyAssociatedWithAction((e_ControllerAction)action, JOY_STICK);
        for (auto &one : keys_of(c).buttons) {
            if (!which && button >= 1 && button <= 16 && one.second == 1u << (button - 1)) {
                c.set(one.first);
                return c.result(true);
            }
        }
        c.skip();
        c.result(false);
    }},
    {0x2086, [](Cmd &c) {  // get_key_name
        int code = key_argument(c);
        if (c.failed)
            return;
        if (!code) {
            c.skip();
            return c.result(false);
        }
        c.set(key_name(code));
        c.result(true);
    }},
};

/* ---- debugging ---- */

COMMANDS(debugging) {
    {0x00C3, [](Cmd &c) { c.x.debug = true; }},  // debug_on
    {0x00C4, [](Cmd &c) { c.x.debug = false; }},  // debug_off
    {0x2100, [](Cmd &c) {  // breakpoint: with no keyboard to go on with, it's only a line in the log
        if (c.x.debug)
            asi_log("cleo: breakpoint in %s", script_info(c.s).c_str());
        c.rest();
    }},
    {0x2101, [](Cmd &c) {  // trace
        if (!c.x.debug)
            return c.rest();
        std::string format = c.str(), text = c.format(format);
        if (!c.failed)
            asi_log("cleo: %s", text.c_str());
    }},
    {0x2102, [](Cmd &c) {  // log_to_file <file> <with time> <format> ...
        std::string path = c.write_path();
        bool stamp = c.b();
        std::string format = c.str(), text = c.format(format);
        FILE *file = c.failed || path.empty() ? NULL : fopen(path.c_str(), "ab");
        if (!file)
            return c.failed || path.empty() ? (void)0 : c.warn("can't write to %s", path.c_str());
        if (stamp) {
            char when[32];
            time_t now = time(NULL);
            struct tm parts;
            strftime(when, sizeof(when), "%d/%m/%Y %H:%M:%S ", localtime_r(&now, &parts));
            fputs(when, file);
        }
        fprintf(file, "%s\r\n", text.c_str());
        fclose(file);
    }},
};
