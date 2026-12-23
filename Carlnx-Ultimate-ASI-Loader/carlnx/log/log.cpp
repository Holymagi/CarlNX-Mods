// log.asi: a more detailed carlnx.log. Optional: delete the file and the log is CarlNX's own again.
//   [Play]    each 10 s: frame rate, memory for models, how full the game's pools are
//   [Slow]    each frame of 100 ms or longer: where the player was, and what the render queue and the SD card did
//   [Event]   missions, interiors, vehicles, wanted level, deaths, arrests, saves
//   [Freeze]  5 s without a sign of the main thread, and when it goes on
// A crash report gets the player's last states among its breadcrumbs.
#include "Game/Buildings/Building.h"
#include "Game/Control/script.h"
#include "Game/Core/Game.h"
#include "Game/Core/player.h"
#include "Game/Core/Pools.h"
#include "Game/Core/Stats.h"
#include "Game/Core/Timer.h"
#include "Game/Core/World.h"
#include "Game/FrontEnd/Frontend.h"
#include "Game/ModelInfo/ModelInfo.h"
#include "Game/ModelInfo/VehicleModelInfo.h"
#include "Game/Objects/CutsceneObject.h"
#include "Game/Peds/copped.h"
#include "Game/Peds/PlayerPed.h"
#include "Game/Renderer/Streaming.h"
#include "Game/SaveLoad/GenericGameStorage.h"
#include "Game/Vehicles/Automobile.h"
#include "carlnx_asi.h"
#include "watch.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#define SLOW_FRAME_MS 100
#define PLAY_LINE_MS 10000
#define CRUMB_MS 1000
#define SUSPENDED_MS 10000 // CarlNX's own limit: a longer frame is sleep mode or the HOME menu
#define WATCH_STEP_MS 250
#define FREEZE_MS 5000

enum { INFO, WARN, ERROR_ }; // platform.h's PortSwitchLogLevel. An error goes to the SD card at once

void PortHangBeat();

namespace {
// only in the Switch build: NULL in the headless one
void (*g_log)(int level, const char *format, ...);
void (*g_crumb)(const char *what, int a, int b);
unsigned long long *g_rq_ns; // the render queue's thread: shaders, textures, draws, swaps, idle
unsigned *g_rq_count;
unsigned *g_cd_reads;

void (*g_process)(), (*g_beat)(), (*g_restart)();
bool (*g_save)(int);
int (*g_keyboard)(char *, int);

// the crash report has CarlNX's last 32 breadcrumbs and keeps only their address, so as many texts must live
char g_states[32][160];
unsigned g_state;
char *volatile g_last_state = g_states[0];

volatile unsigned g_beats;
volatile bool g_waits_for_user, g_stop;
pthread_t g_watcher;

unsigned long long g_last_frame;
bool g_first = true; // of play, or since a load: nothing to compare with

void Say(int level, const char *format, ...)
{
    char line[512];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (g_log)
        g_log(level, "%s", line);
    else
        asi_log("%s", line);
}

unsigned long long Now()
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec * 1000000000ull + now.tv_nsec;
}

unsigned Ms(unsigned long long ns) { return (unsigned)(ns / 1000000); }

const char *MissionScript()
{
    static char name[SCRIPT_TEXT_LABEL_LENGTH + 1];
    for (CRunningScript *script = CTheScripts::pActiveScripts; script; script = script->pNext)
        if (script->ThisMustBeTheOnlyMissionRunning) {
            memcpy(name, script->ScriptName, SCRIPT_TEXT_LABEL_LENGTH);
            return name;
        }
    return "?";
}

const char *VehicleName(int model)
{
    CVehicleModelInfo *info = model >= 0 ? (CVehicleModelInfo *)CModelInfo::GetModelInfo(model) : NULL;
    return info ? info->GetGameName() : "?";
}

// where the player is and what they do, as one text
const char *State(CPlayerPed *player)
{
    char *text = g_states[++g_state % 32];
    CVector at = FindPlayerCoors();
    CVehicle *vehicle = FindPlayerVehicle();
    char riding[48] = "on foot", mission[24] = "";
    if (vehicle)
        snprintf(riding, sizeof(riding), "in %.8s (%d) at %.0f km/h", VehicleName(vehicle->GetModelIndex()),
                 (int)vehicle->GetModelIndex(), FindPlayerSpeed().Magnitude() * 180.0f);
    if (CTheScripts::IsPlayerOnAMission())
        snprintf(mission, sizeof(mission), ", mission %s", MissionScript());
    snprintf(text, sizeof(g_states[0]), "%.1f %.1f %.1f, area %d, %s%s, health %.0f, wanted %d", at.x, at.y, at.z,
             (int)CGame::currArea, riding, mission, player->GetHealth(), (int)player->GetWantedLevel());
    __atomic_store_n(&g_last_state, text, __ATOMIC_RELEASE);
    if (g_crumb)
        g_crumb(text, (int)CTimer::m_FrameCounter, (int)CGame::currArea);
    return text;
}

void Event(CPlayerPed *player, const char *format, ...)
{
    char what[96];
    va_list args;
    va_start(args, format);
    vsnprintf(what, sizeof(what), format, args);
    va_end(args);
    Say(INFO, "[Event] %s | %s", what, State(player));
}

void Events(CPlayerPed *player)
{
    static int area, model, wanted, playing;
    static MissionWatch mission;
    static char name[SCRIPT_TEXT_LABEL_LENGTH + 1];

    CVehicle *vehicle = FindPlayerVehicle();
    int now_model = vehicle ? (int)vehicle->GetModelIndex() : -1;
    int now_area = CGame::currArea, now_wanted = player->GetWantedLevel();
    int now_playing = CWorld::Players[CWorld::PlayerInFocus].PlayerState;
    if (g_first) {
        area = now_area, model = now_model, wanted = now_wanted, playing = now_playing;
        memset(&mission, 0, sizeof(mission));
        Event(player, "play begins");
    }
    if (now_area != area)
        Event(player, now_area ? "went into interior %d" : "went outside from interior %d", now_area ? now_area : area);
    if (now_model != model) {
        if (now_model >= 0)
            Event(player, "got into %.8s (%d)", VehicleName(now_model), now_model);
        else
            Event(player, "got out of %.8s (%d)", VehicleName(model), model);
    }
    if (now_wanted != wanted)
        Event(player, "wanted level %d -> %d", wanted, now_wanted);
    if (now_playing != playing && now_playing == CPlayerInfo::PLAYERSTATE_HASDIED)
        Event(player, "died");
    if (now_playing != playing && now_playing == CPlayerInfo::PLAYERSTATE_HASBEENARRESTED)
        Event(player, "was arrested");
    area = now_area, model = now_model, wanted = now_wanted, playing = now_playing;

    switch (mission.Step(CTheScripts::IsPlayerOnAMission(), CStats::GetStatValue(MISSIONS_PASSED))) {
    case MissionWatch::STARTED:
        snprintf(name, sizeof(name), "%s", MissionScript());
        Event(player, "mission %s started", name);
        break;
    case MissionWatch::PASSED:
        Event(player, "mission %s passed (%.8s)", name, CStats::LastMissionPassedName);
        break;
    case MissionWatch::NOT_PASSED: // failed, given up, or one that isn't counted, as a taxi's
        Event(player, "mission %s ended, not counted as passed", name);
        break;
    }
}

template <class P> void AddPool(char *text, size_t size, const char *name, P *pool)
{
    size_t length = strlen(text);
    if (pool)
        snprintf(text + length, size - length, " %s %d/%d", name, (int)pool->GetNoOfUsedSpaces(), (int)pool->GetSize());
}

void PlayLine(CPlayerPed *player, unsigned frames, unsigned ms, unsigned worst, int held)
{
    char pools[256] = "", more[48] = "";
    AddPool(pools, sizeof(pools), "peds", CPools::ms_pPedPool);
    AddPool(pools, sizeof(pools), "vehicles", CPools::ms_pVehiclePool);
    AddPool(pools, sizeof(pools), "objects", CPools::ms_pObjectPool);
    AddPool(pools, sizeof(pools), "buildings", CPools::ms_pBuildingPool);
    AddPool(pools, sizeof(pools), "tasks", CPools::ms_pTaskPool);
    AddPool(pools, sizeof(pools), "nodes", CPools::ms_pPtrNodeSingleLinkPool);
    if (held)
        snprintf(more, sizeof(more), ", %d more slow frames", held);
    Say(INFO, "[Play] %.1f fps, worst frame %u ms%s | models %u of %u MB, %d waiting | pools:%s | %s",
        frames * 1000.0 / ms, worst, more, (unsigned)CStreaming::ms_memoryUsed >> 20,
        (unsigned)CStreaming::ms_memoryAvailable >> 20, (int)CStreaming::ms_numModelsRequested, pools, State(player));
}

void Frame(CPlayerPed *player)
{
    static LineLimiter slow = {8, 0, 0};
    static unsigned long long rq_ns[2], crumb_at;
    static unsigned rq_count[2], cd_reads, frames, play_ms, worst;

    unsigned long long now = Now();
    unsigned ms = g_last_frame ? Ms(now - g_last_frame) : 0;
    g_last_frame = now;
    char work[160] = "";
    if (g_rq_ns && g_rq_count && g_cd_reads) {
        snprintf(work, sizeof(work), " | shaders %u ms/%u, textures %u ms/%u, %u reads", Ms(g_rq_ns[0] - rq_ns[0]),
                 g_rq_count[0] - rq_count[0], Ms(g_rq_ns[1] - rq_ns[1]), g_rq_count[1] - rq_count[1],
                 *g_cd_reads - cd_reads);
        for (int i = 0; i < 2; i++)
            rq_ns[i] = g_rq_ns[i], rq_count[i] = g_rq_count[i];
        cd_reads = *g_cd_reads;
    }
    if (ms && ms < SUSPENDED_MS) {
        frames++;
        play_ms += ms;
        worst = ms > worst ? ms : worst;
        if (ms >= SLOW_FRAME_MS && slow.Allow())
            Say(WARN, "[Slow] %u ms%s, %d models waiting | %s", ms, work, (int)CStreaming::ms_numModelsRequested,
                State(player));
    }
    if (now - crumb_at >= CRUMB_MS * 1000000ull) {
        crumb_at = now;
        State(player);
    }
    if (play_ms >= PLAY_LINE_MS) {
        PlayLine(player, frames, play_ms, worst, slow.NewPeriod());
        frames = play_ms = worst = 0;
    }
}

void Process()
{
    CPlayerPed *player = FindPlayerPed();
    if (!player || FrontEndMenuManager.m_field5c || CTimer::m_UserPause) {
        g_last_frame = 0; // a menu isn't play
        g_process();
        return;
    }
    Frame(player); // at the start: the time since the last start, so the drawing too
    g_process();
    if ((player = FindPlayerPed())) {
        Events(player);
        g_first = false;
    }
}

void Restart()
{
    unsigned long long start = Now();
    g_restart();
    Say(INFO, "[Event] a new game or a save was set up in %u ms", Ms(Now() - start));
    g_last_frame = 0;
    g_first = true;
}

bool Save(int slot)
{
    unsigned long long start = Now();
    bool good = g_save(slot);
    if (CPlayerPed *player = FindPlayerPed())
        Event(player, "save %s in %u ms", good ? "written" : "NOT written", Ms(Now() - start));
    return good;
}

// CarlNX times its stalls only with the frame rate shown or its debug menu open
int TelemetryOn() { return 1; }

int Keyboard(char *text, int size)
{
    g_waits_for_user = true;
    int result = g_keyboard(text, size);
    g_waits_for_user = false;
    return result;
}

// the main loop's every turn, and each picture of a loading screen
void Beat()
{
    __atomic_add_fetch(&g_beats, 1, __ATOMIC_RELAXED);
    g_beat();
}

void *Watch(void *)
{
    FreezeWatch watch = {FREEZE_MS / WATCH_STEP_MS, 0, 0};
    unsigned long long frozen_at = 0;
    unsigned draws = 0, reads = 0;
    while (!g_stop) {
        usleep(WATCH_STEP_MS * 1000);
        int seen = watch.Step(__atomic_load_n(&g_beats, __ATOMIC_RELAXED), g_waits_for_user);
        if (watch.still == 1) {
            draws = g_rq_count ? g_rq_count[2] : 0;
            reads = g_cd_reads ? *g_cd_reads : 0;
        }
        if (seen == FreezeWatch::FROZEN) {
            frozen_at = Now();
            Say(ERROR_, "[Freeze] the main thread has stood still for %d s. Since then: %u draws, %u reads. Last: %s",
                FREEZE_MS / 1000, g_rq_count ? g_rq_count[2] - draws : 0, g_cd_reads ? *g_cd_reads - reads : 0,
                __atomic_load_n(&g_last_state, __ATOMIC_ACQUIRE));
        } else if (seen == FreezeWatch::WENT_ON) {
            Say(WARN, "[Freeze] it goes on, after about %u ms: a long stall", Ms(Now() - frozen_at) + FREEZE_MS);
        }
    }
    return NULL;
}

// the thread must be gone before the loader takes the game's memory back
void StopWatching()
{
    g_stop = true;
    pthread_join(g_watcher, NULL);
}

template <class F> void Hook(void *target, F detour, F *original)
{
    if (target)
        asi_hook(target, (void *)detour, (void **)original);
}
} // namespace

extern "C" void InitializeASI()
{
    *(void **)&g_log = asi_sym("PortSwitchLogLevelV");
    *(void **)&g_crumb = asi_sym("PortSwitchBreadcrumb");
    g_rq_ns = (unsigned long long *)asi_sym("portRqTimedNs");
    g_rq_count = (unsigned *)asi_sym("portRqTimedCount");
    g_cd_reads = (unsigned *)asi_sym("portRateCdReads");

    Hook((void *)&CGame::Process, Process, &g_process);
    Hook((void *)&CGame::InitialiseWhenRestarting, Restart, &g_restart);
    Hook((void *)&CGenericGameStorage::GenericSave, Save, &g_save);
    Hook((void *)&PortHangBeat, Beat, &g_beat);
    Hook(asi_sym("CarlNXTelemetryEnabled"), TelemetryOn, (int (**)())NULL);
    Hook(asi_sym("PortSwitchShowCheatKeyboard"), Keyboard, &g_keyboard);
    int (*at_exit)(void (*)());
    *(void **)&at_exit = asi_sym("atexit"); // Linux's isn't in the game, and there the thread ends with the process
    if (pthread_create(&g_watcher, NULL, Watch, NULL) == 0) {
        if (at_exit)
            at_exit(StopWatching);
    } else
        asi_log("log: no thread, so freezes aren't noticed");
    asi_log("log: details go to user/%s", g_log ? "carlnx.log" : "asi_loader.log");
}
