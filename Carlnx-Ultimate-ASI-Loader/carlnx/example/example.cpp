// A sample plugin: hooks one of the game's functions and calls others, by their names in the game's headers.
#include "carlnx_asi.h"

// normally #include "Game.h", with CarlNX's src/ on the include path; declared here so that the sample stands alone
class CGame
{
public:
    static void Process();
};

static void (*g_process)();
static int g_frames;

static void Process()
{
    if (g_frames++ == 0)
        asi_log("example: the first frame of play");
    g_process();
}

extern "C" void InitializeASI()
{
    asi_log("example: hello from an .asi, the game is in %s", asi_game_root());
    asi_hook((void *)&CGame::Process, (void *)Process, (void **)&g_process);
}
