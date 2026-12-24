// The PC game (1.0 US) as scripts know it: its variables, the fields of people and vehicles, its functions and its code,
// by the addresses they have there. Each is CarlNX's own by name, so a new CarlNX needs no new addresses. What isn't in
// these tables stops the script, with the address in the log.
#include "cleo.h"
#include "Game/Animation/AnimManager.h"
#include "Game/Control/carctrl.h"
#include "Game/Control/cheat.h"
#include "Game/Control/gamelogic.h"
#include "Game/Control/gangwars.h"
#include "Game/Control/tag.h"
#include "Game/Core/Camera.h"
#include "Game/Core/Clock.h"
#include "Game/Core/Pools.h"
#include "Game/Core/Stats.h"
#include "Game/Core/Timer.h"
#include "Game/Core/World.h"
#include "Game/Core/player.h"
#include "Game/Core/zones.h"
#include "Game/Effects/fx.h"
#include "Game/FrontEnd/Frontend.h"
#include "Game/FrontEnd/hud.h"
#include "Game/FrontEnd/hud_colour.h"
#include "Game/ModelInfo/ModelInfo.h"
#include "Game/ModelInfo/VehicleModelInfo.h"
#include "Game/Objects/Object.h"
#include "Game/Peds/PlayerPed.h"
#include "Game/Peds/population.h"
#include "Game/Renderer/CustomCarPlateMgr.h"
#include "Game/Renderer/PostEffects.h"
#include "Game/Renderer/weather.h"
#include "Game/Vehicles/Automobile.h"
#include "Game/Vehicles/WaterLevel.h"
#include "Game/Weapons/ProjectileInfo.h"
#include "Game/Weapons/WeaponInfo.h"

#include <sys/stat.h>
#include <time.h>
#undef min
#undef max
#undef fopen

/* ---- its variables ---- */

static uint32_t g_clock;  // milliseconds that a changed game speed doesn't change
static float g_gravity = PHYSICAL_GRAVITY;  // CarlNX has it as a constant: on_gravity does the difference

static void add_variables()
{
    CPlayerInfo &player = CWorld::Players[0];
    CMenuManager &menu = FrontEndMenuManager;
    const struct { uint32_t at; void *data; uint32_t size; } VARIABLES[] = {
        {0x863984, &g_gravity, 4},
        {0x8a5b20, &CCarCtrl::CarDensityMultiplier, 4},
        {0x8a5e48, &CGameLogic::bPenaltyForDeathApplies, 1},
        {0x8a5e49, &CGameLogic::bPenaltyForArrestApplies, 1},
        {0x8d2530, &CPopulation::PedDensityMultiplier, 4},
        {0x8d44f8, asi_sym("_ZL12TrainConfigs"), 1024},  // what each train is made of
        {0x8d5104, &CPostEffects::m_SpeedFXAlpha, 4},
        {0x969110, CCheat::m_CheatString, sizeof(CCheat::m_CheatString)},
        {0x969130, CCheat::m_aCheatsActive, sizeof(CCheat::m_aCheatsActive)},
        {0x96ab90, &CGangWars::bGangWarsActive, 1},
        {0xa444a0, &CTheScripts::bDisplayHud, 1},
        {0xa9ad74, &CTagManager::ms_numTagged, 4},
        {0xa9ae54, &g_fx.m_fxQuality, 4},
        {0xb610e0, &g_clock, 4},
        {0xb6ec1c, &CCamera::m_fMouseAccelHorzntl, 4},
        {0xb6ec2e, &CCamera::m_bUseMouse3rdPerson, 1},
        {0xb6f0f0, &TheCamera.m_nPedZoom, 4},
        {0xb6f250, &TheCamera.Cams[0].FOV, 4},
        {0xb6fd15, &TheCamera.m_bPersistFOV, 1},
        {0xb7014e, &CClock::CurrentDay, 1},
        {0xb72958, &gbLARiots, 1},
        {0xb79000, CStats::StatTypesInt, sizeof(CStats::StatTypesInt)},
        {0xb79380, CStats::StatTypesFloat, sizeof(CStats::StatTypesFloat)},
        {0xb7cb64, &CTimer::ms_fTimeScale, 4},
        {0xb7cb84, &CTimer::m_snTimeInMilliseconds, 4},
        {0xb7cee4, &player.DoesNotGetTired, 1},
        {0xb7cee5, &player.FastReload, 1},
        {0xb7cee6, &player.FireProof, 1},
        {0xb7cee7, &player.MaxHealth, 1},
        {0xb7cee8, &player.MaxArmour, 1},
        {0xba372c, &CTheZones::ZonesRevealed, 4},
        {0xba6769, &menu.m_PrefsDisplayHud, 1},
        {0xba676c, &menu.m_field24, 4},  // the radar's mode
        {0xba678c, &menu.m_PrefsShowSubtitles, 1},
        {0xba6793, &menu.m_PrefsUseWideScreen, 1},
        {0xba6794, &menu.m_PrefsFrameLimiter, 1},
        {0xba680c, &menu.m_PrefsMipMap, 1},
        {0xba6818, &menu.m_ControlMethod, 1},
        {0xba6830, &menu.m_PrefsSavePhotosToGallery, 1},
        {0xbaa3fb, &CHud::bScriptDontDisplayRadar, 1},
        {0xbab22c, HudColour.value, sizeof(HudColour.value)},
        {0xc1704c, &RsGlobal.maxFPS, 4},
        {0xc81318, &CWeather::ForcedWeatherType, 2},
        {0xc81320, &CWeather::OldWeatherType, 2},
        {0xc8aab8, aWeaponInfo, sizeof(aWeaponInfo)},
    };
    static_assert(sizeof(CWeaponInfo) == 112 && sizeof(aWeaponInfo) == 80 * 112 && sizeof(CRGBA) == 4, "PC's size");
    for (auto &variable : VARIABLES)
        if (variable.data)
            g_memory.add_at(variable.at, variable.data, variable.size);
}

/* ---- its code: scripts change its bytes to switch something off. Here they are only bytes, unless patched() is asked ---- */

struct Code {
    uint32_t at, size;
    uint8_t was[8];
    const char *what;  // for the log, when changing it does nothing here
    uint8_t now[8];
    bool told;
};
enum { WATER = 0x872158, WALK_STYLE = 0x609a4e, CEILING = 0x6d261d, WEATHER = 0x72c1b7, GRAIN = 0x705078 };
static Code g_code[] = {
    {0x400088, 1, {0xca}, NULL},  // which PC version it is
    {0x407106, 4, {0x20, 0x4e}, NULL},  // how many models there are: 20000
    {0x4384d0, 8, {0x83, 0xf8, 6, 0x0f, 0x82, 0xcc}, NULL},  // typed cheats: there is no keyboard
    {0x460500, 1, {0xa0}, NULL},  // replays, and RZL-Trainer does this at each start
    {0x47edb9, 1, {}, "more special characters"},
    {0x47edd2, 4, {}, "more special characters"},
    {0x527862, 2, {0x84, 0xc0}, "looking left in a car"},
    {0x527894, 2, {0x84, 0xc0}, "looking right in a car"},
    {0x53e94c, 1, {14}, "the PC's wait between frames"},
    {0x570e7f, 6, {0xd9, 0x99, 0xc0, 4}, "overturned cars not burning"},
    {0x6a776b, 6, {0xd9, 0x9e, 0xc0, 4}, "overturned cars not burning"},
    {WALK_STYLE, 6, {0x89, 0x86, 0xd4, 4}, NULL},
    {0x619626, 1, {30}, "the frame limit (CarlNX has its own in the menu)"},
    {0x67f265, 4, {0xf6, 0xc4, 5, 0x7a}, "the jetpack's highest place"},
    {0x6abcb3, 7, {}, "a vehicle's moving parts"},
    {CEILING, 1, {0x7b}, NULL},
    {0x6d65c9, 7, {}, "how vehicles are drawn"},
    {0x6f8c2a, 5, {0x8a, 0x46, 0x36, 0xa8, 0xf8}, "trains not derailing"},
    {0x6f8c41, 2, {0x0f, 0x85}, "trains not derailing"},
    {GRAIN, 5, {0xe8, 0x43, 0xe7, 0xff, 0xff}, NULL},
    {WEATHER, 1, {0x7c}, NULL},
};
static const char WATER_FILE[16] = "DATA\\water1.dat";
static char g_water[16];

static bool patched(uint32_t at)
{
    for (Code &code : g_code)
        if (code.at == at)
            return memcmp(code.now, code.was, code.size);
    return false;
}

void pc_wrote(Cmd &c, uint32_t address)
{
    for (Code &code : g_code)
        if (code.what && !code.told && address >= code.at && address < code.at + code.size && memcmp(code.now, code.was, code.size)) {
            code.told = true;
            asi_log("cleo: %s changes the PC game's code at 0x%X (%s): that does nothing here", script_info(c.s).c_str(), code.at, code.what);
        }
}

static float (*g_ceiling)(CVehicle *car, float height, eFlightModel type);
static void (*g_anim_groups)(CPlayerPed *ped), (*g_weather)(), (*g_grain)(int32 strength, bool update);

static void (*g_apply_gravity)(CPhysical *entity);

static void on_gravity(CPhysical *entity)
{
    float before = entity->m_vecMoveSpeed.z;
    g_apply_gravity(entity);
    if (g_gravity != PHYSICAL_GRAVITY)
        entity->m_vecMoveSpeed.z = before + (entity->m_vecMoveSpeed.z - before) * (g_gravity / PHYSICAL_GRAVITY);
}

static float on_ceiling(CVehicle *car, float height, eFlightModel type)
{
    return patched(CEILING) ? -1 : g_ceiling(car, height, type);
}

static void on_anim_groups(CPlayerPed *ped)
{
    AssocGroupId group = ped->m_motionAnimGroup;
    g_anim_groups(ped);
    if (patched(WALK_STYLE) && ped->m_motionAnimGroup != group) {
        ped->m_motionAnimGroup = group;
        ped->ReApplyMoveAnims();
    }
}

static void on_weather()
{
    g_weather();
    if (patched(WEATHER))
        CWeather::NewWeatherType = CWeather::OldWeatherType;
}

static void on_grain(int32 strength, bool update)
{
    if (!patched(GRAIN))
        g_grain(strength, update);
}

// The script writes another file's name over the PC game's own, for the water
static int water_file(const char *path, char *out, size_t size)
{
    struct stat info;
    if (strcmp(path, "data/water1.dat") || !g_water[0] || !memcmp(g_water, WATER_FILE, sizeof(g_water)))
        return 0;
    std::string file = normal_path(std::string(asi_game_root()) + "/" + std::string(g_water, strnlen(g_water, sizeof(g_water))));
    if (stat(file.c_str(), &info) || file.size() >= size)
        return 0;  // the game tries again for ever when there is no file
    strcpy(out, file.c_str());
    return 1;
}

/* ---- people, vehicles, objects and models ---- */

// Their addresses are made up: which one it is, and the PC's offset of the field. They are away from Memory's
enum {
    PED = 0x51000000, VEHICLE = 0x52000000, OBJECT = 0x53000000, MODEL = 0x54000000, TEXTURE = 0x55000000,
    LIBRARY = 0x56000000, VERSION = 0x56000010,
    KIND = 0xff000000, ENTITY = 0x2000, MATRIX = 0x1000, MODEL_INFO = 32,
};
static std::vector<RwTexture *> g_textures;  // number plates: a script can only give them back

template <class Pool, class Entity> static uint32_t address_in(Pool *pool, Entity *entity, uint32_t kind)
{
    return entity ? kind + pool->GetJustIndex(entity) * ENTITY : 0;
}

template <class Pool> static auto entity_in(Pool *pool, uint32_t address, uint32_t kind) -> decltype(pool->GetSlot(0))
{
    uint32_t index = (address - kind) / ENTITY;
    return (address & KIND) == kind && index < (uint32_t)pool->GetSize() ? pool->GetSlot(index) : NULL;
}

static CPed *ped_at(uint32_t address) { return entity_in(CPools::ms_pPedPool, address, PED); }
static CVehicle *vehicle_at(uint32_t address) { return entity_in(CPools::ms_pVehiclePool, address, VEHICLE); }
static CObject *object_at(uint32_t address) { return entity_in(CPools::ms_pObjectPool, address, OBJECT); }

static CPhysical *entity_at(uint32_t address)
{
    if (CPed *ped = ped_at(address))
        return ped;
    if (CVehicle *car = vehicle_at(address))
        return car;
    return object_at(address);
}

template <class Pool> static void entity_address(Cmd &c, Pool *pool, uint32_t kind)
{
    uint32_t handle = c.u();
    c.set(handle >> 8 < (uint32_t)pool->GetSize() ? address_in(pool, pool->GetAt(handle), kind) : 0);
}

template <class Pool> static void entity_handle(Cmd &c, Pool *pool, uint32_t kind)
{
    uint32_t address = c.u();
    auto *entity = address % ENTITY ? NULL : entity_in(pool, address, kind);
    c.set(entity ? pool->GetIndex(entity) : -1);
}

static uint8_t *field(uint32_t at, uint32_t size, uint32_t first, void *data, uint32_t length)
{
    return at >= first && at - first < length && size <= length - (at - first) ? (uint8_t *)data + (at - first) : NULL;
}

uint8_t *pc_at(uint32_t address, uint32_t size)
{
    CPhysical *entity = entity_at(address);
    if (!entity)
        return NULL;
    uint32_t at = address % ENTITY;
    uint8_t *found = field(at, size, 0x40, &entity->m_nPhysicalFlags, 4);
    if (!found && at >= MATRIX)
        found = field(at, size, MATRIX, &entity->GetMatrix(), 64);
    if (CPed *ped = found ? NULL : ped_at(address)) {
        static_assert(sizeof(ped->m_nPedFlags) == 16, "PC's size");
        found = field(at, size, 0x46c, &ped->m_nPedFlags, 16);
        if (!found)
            found = field(at, size, 0x754, &ped->m_nLimbRemoveIndex, 1);
    }
    if (CVehicle *car = found ? NULL : vehicle_at(address)) {
        static uint8_t none[4];  // on PC a motorbike has other things there
        memset(none, 0, sizeof(none));
        bool automobile = car->GetBaseVehicleType() == VEHICLE_TYPE_CAR;
        const struct { uint32_t at; void *data; uint32_t size; } FIELDS[] = {
            {0x280, &car->m_VehicleAudioEntity.m_ACPlayPositionThisFrame, 4},
            {0x428, &car->m_nVehicleFlags, 8},
            {0x434, &car->m_colour1, 6},  // four colours, two extras
            {0x484, &car->m_nNumPassengers, 8},  // to the nitro and the special collision
            {0x8a4, automobile ? (void *)&((CAutomobile *)car)->m_fTyreTemp : none, 4},
        };
        for (auto &one : FIELDS)
            if (!found)
                found = field(at, size, one.at, one.data, one.size);
    }
    return found;
}

static uint32_t texture_address(RwTexture *texture)
{
    if (!texture)
        return 0;
    size_t i = std::find(g_textures.begin(), g_textures.end(), texture) - g_textures.begin();
    if (i == g_textures.size()) {
        i = std::find(g_textures.begin(), g_textures.end(), (RwTexture *)NULL) - g_textures.begin();
        if (i == g_textures.size())
            g_textures.push_back(NULL);
        g_textures[i] = texture;
    }
    return TEXTURE + 16 + i * 16;
}

static RwTexture **texture_at(uint32_t address)
{
    uint32_t i = (address - TEXTURE) / 16 - 1;
    return (address & KIND) == TEXTURE && address % 16 == 0 && i < g_textures.size() ? &g_textures[i] : NULL;
}

bool pc_read(uint32_t address, int size, int &value)
{
    // a script that searches the whole mission's script reads a little past its end
    const uint32_t end = 0xa49960 + SIZE_SCRIPT_SPACE;
    if (address < end && address + size > end && end - address < 4) {
        value = 0;
        memcpy(&value, g_memory.at(address, end - address), end - address);
        return true;
    }
    if (size != 4)
        return false;
    if ((address & KIND) == MODEL) {  // the pointer to its functions, and those: call() finds the model in it
        value = address;
        return true;
    }
    uint32_t at = address % ENTITY;
    if (at == 0x14 && entity_at(address)) {
        value = address - at + MATRIX;
        return true;
    }
    CVehicle *car = vehicle_at(address);
    if (!car)
        return false;
    if (at >= 0x460 && at < 0x484 && at % 4 == 0) {
        CPed *ped = at == 0x460 ? car->pDriver : car->pPassengers[(at - 0x464) / 4];
        value = address_in(CPools::ms_pPedPool, ped, PED);
        return true;
    }
    if (at != 0x588)
        return false;
    value = texture_address(car->pCustomPlateTexture);
    return true;
}

bool pc_write(uint32_t address, int size, int value)
{
    CVehicle *car = size == 4 && address % ENTITY == 0x588 ? vehicle_at(address) : NULL;
    RwTexture **texture = texture_at(value);
    if (!car || (value && !texture))
        return false;
    car->pCustomPlateTexture = texture ? *texture : NULL;
    return true;
}

/* ---- its functions ---- */

static const struct { uint32_t at; void (*run)(); } CHEATS[] = {
    {0x4385b0, CCheat::WeaponCheat1}, {0x438890, CCheat::WeaponCheat2}, {0x438b30, CCheat::WeaponCheat3},
    {0x4390d0, CCheat::PinkCarsCheat}, {0x4390f0, CCheat::BlackCarsCheat}, {0x4391d0, CCheat::ElvisLivesCheat},
    {0x439230, CCheat::BeachPartyCheat}, {0x439360, CCheat::GangsCheat}, {0x4393d0, CCheat::GangLandCheat},
    {0x4394b0, CCheat::AllCarsAreShitCheat}, {0x4394e0, CCheat::AllCarsAreGreatCheat}, {0x439720, CCheat::FunhouseCheat},
    {0x439b20, CCheat::MayhemCheat}, {0x439d80, CCheat::BlowUpCarsCheat}, {0x439dd0, CCheat::VillagePeopleCheat},
    {0x439e50, CCheat::NinjaCheat}, {0x439f60, CCheat::CountrysideInvasionCheat},
};

static float as_float(int bits)
{
    float value;
    memcpy(&value, &bits, 4);
    return value;
}

// `a`: the arguments as PC's function has them. The script gives them last first
static int call(Cmd &c, uint32_t function, const std::vector<int> &a)
{
    for (auto &cheat : CHEATS)
        if (cheat.at == function) {
            cheat.run();
            return 0;
        }
    if (function == VERSION)
        return 0x05010000;  // the CLEO this follows: 5.1.0
    if ((function & KIND) == MODEL) {  // the fifth of a model's functions: what kind it is
        CBaseModelInfo *model = CModelInfo::GetModelInfo((int32)((function - MODEL) / MODEL_INFO));
        return model ? model->GetModelType() : 0;
    }
    if (function == 0x403da0 && a.size() == 1)
        return a[0] >= 0 && a[0] < NUM_MODEL_INFOS && CModelInfo::GetModelInfo((int32)a[0]) ? MODEL + a[0] * MODEL_INFO : 0;
    if (function == 0x4c5940 && a.size() == 2) {
        std::string name = c.text_at(a[0]);
        int32 *index = (int32 *)g_memory.at(a[1], 4), id = -1;
        bool found = !c.failed && CModelInfo::GetModelInfo(name.c_str(), &id);
        if (found && index)
            *index = id;
        return found ? MODEL + id * MODEL_INFO : 0;
    }
    if (function == 0x6edda0 && a.size() == 1 && (a[0] == 0 || a[0] == 1)) {
        // its own ChangeWaterConfiguration, which CarlNX's build leaves out as nothing there uses it
        if (CWaterLevel::m_nWaterConfiguration != a[0]) {
            CWaterLevel::m_nWaterConfiguration = a[0];
            CWaterLevel::WaterLevelInitialise();
        }
        return 0;
    }
    if (function == 0x6fdea0 && a.size() == 2) {
        std::string text = c.text_at(a[0], 8);
        text.resize(9);  // the game reads all 8
        return c.failed ? 0 : texture_address(CCustomCarPlateMgr::CreatePlateTexture(&text[0], a[1]));
    }
    if (function == 0x7f3820 && a.size() == 1) {
        RwTexture **texture = texture_at(a[0]);
        if (texture && *texture)
            RwTextureDestroy(*texture);
        if (texture)
            *texture = NULL;
        return 1;
    }
    if (function == 0x737c80 && a.size() == 8) {
        CPhysical *owner = entity_at(a[0]);
        CVector from(as_float(a[2]), as_float(a[3]), as_float(a[4]));
        if (!owner || a[6] || a[7])
            c.suspend("a projectile with no owner, or one with a direction or a target");
        return !c.failed && CProjectileInfo::AddProjectile(owner, (eWeaponType)a[1], from, as_float(a[5]), NULL, NULL);
    }
    if (function == 0x743c60 && a.size() == 2 && a[0] >= 0 && a[0] < WEAPONTYPE_LAST_WEAPONTYPE && a[1] >= 0 && a[1] < 4) {
        bool skilled = a[0] >= WEAPONTYPE_PISTOL && a[0] < WEAPONTYPE_PISTOL + NUM_WEAPON_TYPES_WITH_SKILL;
        return g_memory.address_of(CWeaponInfo::GetWeaponInfo((eWeaponType)a[0], skilled ? a[1] : (int)WEAPONSKILL_STD));
    }
    if (function == 0x743d10 && a.size() == 1) {
        std::string name = c.text_at(a[0]);
        return c.failed ? 0 : CWeaponInfo::FindWeaponType(name.c_str());
    }
    c.suspend("it calls the PC game's code at 0x%X, which this port doesn't know", function);
    return 0;
}

static int call_function(Cmd &c)
{
    uint32_t function = c.u();
    int count = c.i();
    c.i();  // how much of them the caller takes off the stack
    if (count < 0 || count > 32)
        c.suspend("%d arguments", count);
    std::vector<int> arguments;
    for (int i = 0; i < count && !c.failed; i++)
        arguments.insert(arguments.begin(), c.i());
    return c.failed ? 0 : call(c, function, arguments);
}

static void method(Cmd &c) { c.suspend("it calls a function of the PC game's objects, which this port doesn't know"); }

COMMANDS(pc) {
    {0x0A96, [](Cmd &c) { entity_address(c, CPools::ms_pPedPool, PED); }},
    {0x0A97, [](Cmd &c) { entity_address(c, CPools::ms_pVehiclePool, VEHICLE); }},
    {0x0A98, [](Cmd &c) { entity_address(c, CPools::ms_pObjectPool, OBJECT); }},
    {0x0AEA, [](Cmd &c) { entity_handle(c, CPools::ms_pPedPool, PED); }},
    {0x0AEB, [](Cmd &c) { entity_handle(c, CPools::ms_pVehiclePool, VEHICLE); }},
    {0x0AEC, [](Cmd &c) { entity_handle(c, CPools::ms_pObjectPool, OBJECT); }},
    // No Windows library can be there, except that scripts ask CLEO's own for its version
    {0x0AA2, [](Cmd &c) {  // load_dynamic_library
        std::string name = upper(c.str());
        bool ours = name == "CLEO.ASI";
        if (!ours)
            c.warn("there are no Windows libraries here, so %s isn't found", name.c_str());
        c.set(ours ? LIBRARY : 0);
        c.result(ours);
    }},
    {0x0AA3, [](Cmd &c) { c.u(); }},  // free_dynamic_library
    {0x0AA4, [](Cmd &c) {  // get_dynamic_library_procedure
        std::string name = c.str();
        bool ours = c.u() == LIBRARY && name == "_CLEO_GetVersion@0";
        c.set(ours ? VERSION : 0);
        c.result(ours);
    }},
    {0x0AA5, [](Cmd &c) { call_function(c); c.rest(); }},
    {0x0AA7, [](Cmd &c) { c.set(call_function(c)); c.rest(); }},
    {0x0AA6, method}, {0x0AA8, method}, {0x0AE9, method},
};

/* ---- sound streams ---- */

// shortcut: no stream plays, they are as with a file CLEO can't open; use the game's MP3 decoder when a mod needs the sound
static void no_stream(Cmd &c)
{
    c.skip();
    c.set(0);
    c.result(false);
}

template <int ARGUMENTS> static void ignore(Cmd &c) { c.skip(ARGUMENTS); }

COMMANDS(sound) {
    {0x0AAC, no_stream}, {0x0AC1, no_stream},
    {0x0AAD, ignore<2>}, {0x0AAE, ignore<1>}, {0x0ABC, ignore<2>}, {0x0AC0, ignore<2>}, {0x0AC2, ignore<4>},
    {0x0AC3, ignore<2>}, {0x0AC4, ignore<2>}, {0x0AC5, ignore<2>}, {0x250A, ignore<2>},
    {0x0AAF, [](Cmd &c) { c.skip(); c.set(-1); }},  // its length
    {0x0AB9, [](Cmd &c) { c.skip(); c.set(-1); }},  // its state: stopped
    {0x0ABB, [](Cmd &c) { c.skip(); c.setf(0); }},  // its volume
};

/* ---- */

void pc_frame()
{
    timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    g_clock = (uint32_t)(now.tv_sec * 1000 + now.tv_nsec / 1000000) & 0x3fffffff;  // scripts have signed numbers
}

void pc_begin()
{
    g_gravity = PHYSICAL_GRAVITY;
    g_textures.clear();
    pc_frame();
    add_variables();
    for (Code &code : g_code) {
        memcpy(code.now, code.was, sizeof(code.now));
        g_memory.add_at(code.at, code.now, code.size);
    }
    memcpy(g_water, WATER_FILE, sizeof(g_water));
    g_memory.add_at(WATER, g_water, sizeof(g_water));
}

static void (*g_hop)(CAnimBlendAssociation *anim, void *bike);

// The game goes on with a BMX's hop when a script has deleted the bike in the middle of it
static void on_hop(CAnimBlendAssociation *anim, void *bike)
{
    if (vehicle_at(address_in(CPools::ms_pVehiclePool, (CVehicle *)bike, VEHICLE)) == bike)
        g_hop(anim, bike);
}

void pc_hooks()
{
    asi_hook(asi_sym("_ZN4CBmx16LaunchBunnyHopCBEP21CAnimBlendAssociationPv"), (void *)on_hop, (void **)&g_hop);
    asi_hook(asi_sym("_ZN8CVehicle18HeightAboveCeilingEf12eFlightModel"), (void *)on_ceiling, (void **)&g_ceiling);
    asi_hook(asi_sym("_ZN10CPlayerPed17ProcessAnimGroupsEv"), (void *)on_anim_groups, (void **)&g_anim_groups);
    asi_hook(asi_sym("_ZN8CWeather6UpdateEv"), (void *)on_weather, (void **)&g_weather);
    asi_hook(asi_sym("_ZN12CPostEffects5GrainEib"), (void *)on_grain, (void **)&g_grain);
    asi_hook(asi_sym("_ZN9CPhysical12ApplyGravityEv"), (void *)on_gravity, (void **)&g_apply_gravity);
    asi_override_files(200, water_file);
}
