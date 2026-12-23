// A test run with no hands: a new game starts by itself, cutscenes are skipped, and user/autoplay.txt's commands run
// from the first frame of play, one each 30 frames. asi_loader.log has what each gave.
//   wait <times>   car <model>   model <model>   text <key>   at <x> <y> <z>   save <slot>   load <slot>   menu   quit
//   freeze <seconds>   crash   mission <0|1>: the flag that says one is on
//   press <buttons>: a bit for each of the pad's, until the next one
#include "Game/Animation/CutsceneMgr.h"
#include "Game/Control/cheat.h"
#include "Game/Control/script.h"
#include "Game/Core/Game.h"
#include "Game/Core/controllerconfig.h"
#include "Game/Core/Pad.h"
#include "Game/Core/player.h"
#include "Game/FrontEnd/Frontend.h"
#include "Game/ModelInfo/ModelInfo.h"
#include "Game/ModelInfo/VehicleModelInfo.h"
#include "Game/Renderer/Streaming.h"
#include "Game/Peds/PlayerPed.h"
#include "Game/SaveLoad/GenericGameStorage.h"
#include "Game/SaveLoad/pcsave.h"
#include "Game/Text/text.h"
#include "Game/Vehicles/handlingMgr.h"
#include "carlnx_asi.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#undef fopen

static void (*g_process)(), (*g_pads)();
static char g_commands[4096];
static char *g_next = g_commands;
static int g_wait, g_pressed;

// what loader/menu.cpp counts on
typedef char menu_layout[offsetof(RsGlobalType, screenWidth) == 8 && offsetof(RsGlobalType, screenHeight) == 12 ? 1 : -1];

static bool SkipCutscene() { return true; }

static void Run(const char *command)
{
    char word[16] = "", text[64] = "";
    float x = 0, y = 0, z = 0;
    sscanf(command, "%15s %63s", word, text);
    int number = atoi(text);
    if (!strcmp(word, "wait")) {
        g_wait = number;
    } else if (!strcmp(word, "car")) {
        CVehicleModelInfo *info = (CVehicleModelInfo *)CModelInfo::GetModelInfo(number);
        bool made = CCheat::VehicleCheat(number) != NULL;
        asi_log("autoplay: car %d: %s, %u sectors, mass %.0f", number, made ? "made" : "not made",
                CStreaming::ms_aInfoForModel[number].GetCdSize(),
                mod_HandlingManager.GetPointer(info->GetHandlingId())->fMass);
    } else if (!strcmp(word, "model")) {
        asi_log("autoplay: model %d: %s, %u sectors, %s", number, CModelInfo::GetModelInfo(number) ? "known" : "not known",
                CStreaming::ms_aInfoForModel[number].GetCdSize(),
                CStreaming::HasModelLoaded(number) ? "loaded" : "not loaded");
    } else if (!strcmp(word, "text")) {
        asi_log("autoplay: text %s: %s", text, TheText.Get(text));
    } else if (!strcmp(word, "at") && sscanf(command, "%*s %f %f %f", &x, &y, &z) == 3) {
        FindPlayerPed()->Teleport(CVector(x, y, z), false);
    } else if (!strcmp(word, "save")) {
        asi_log("autoplay: save: %d", PcSaveHelper.SaveSlot(number));
        PcSaveHelper.PopulateSlotInfo();
    } else if (!strcmp(word, "load")) {
        PcSaveHelper.PopulateSlotInfo();
        bool valid = CGenericGameStorage::CheckSlotDataValid(number);
        asi_log("autoplay: load: %s", valid ? "a good save" : "not a good save");
        if (valid)
            FrontEndMenuManager.WantsToLoad = FrontEndMenuManager.m_WantsToRestartGame = true;
    } else if (!strcmp(word, "press")) {
        g_pressed = number;
        memset(ControlsManager.m_NewJoyState.rgbButtons, 0, sizeof(ControlsManager.m_NewJoyState.rgbButtons));
    } else if (!strcmp(word, "menu")) {
        FrontEndMenuManager.m_field33 = true; // as when the game loses the focus
    } else if (!strcmp(word, "freeze")) {
        usleep(number * 1000000);
    } else if (!strcmp(word, "crash")) {
        // CarlNX writes its crash report from here too. Citron stops at a bad address before the game is told
        if (void *stop = asi_sym("__wrap_abort"))
            ((void (*)())stop)();
        *(volatile int *)8 = 1;
    } else if (!strcmp(word, "mission")) {
        *(Int32 *)&CTheScripts::ScriptSpace[CTheScripts::OnAMissionFlag] = number;
    } else if (!strcmp(word, "quit")) {
        RsGlobal.quit = TRUE;
    }
    CVector at = FindPlayerCoors();
    asi_log("autoplay: %s (the player is at %.1f %.1f %.1f)", command, at.x, at.y, at.z);
}

// the game has just read the real pad
static void UpdatePads()
{
    g_pads();
    for (int i = 0; i < 16; i++)
        if (g_pressed >> i & 1)
            ControlsManager.m_NewJoyState.rgbButtons[i] = 0x80;
}

static void Process()
{
    static int frames;
    g_process();
    if (!FindPlayerPed() || ++frames % 30)
        return;
    if (g_wait > 0) {
        g_wait--;
    } else if (*g_next) {
        char *command = g_next;
        g_next += strcspn(g_next, "\n");
        if (*g_next)
            *g_next++ = 0;
        Run(command);
    }
}

extern "C" void InitializeASI()
{
    setenv("GTASA_PORT_PLAY", "1", 1);
    char path[300];
    snprintf(path, sizeof(path), "%s/user/autoplay.txt", asi_game_root());
    if (FILE *file = fopen(path, "r")) {
        g_commands[fread(g_commands, 1, sizeof(g_commands) - 1, file)] = 0;
        fclose(file);
    }
    asi_hook((void *)&CCutsceneMgr::IsCutsceneSkipButtonBeingPressed, (void *)SkipCutscene, NULL);
    asi_hook((void *)&CPad::UpdatePads, (void *)UpdatePads, (void **)&g_pads);
    asi_hook((void *)&CGame::Process, (void *)Process, (void **)&g_process);
}
