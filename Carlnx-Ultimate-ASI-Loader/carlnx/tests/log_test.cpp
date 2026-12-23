#include "../log/watch.h"

#include <assert.h>
#include <stdio.h>

int main()
{
    LineLimiter lines = {2, 0, 0};
    assert(lines.Allow() && lines.Allow() && !lines.Allow() && !lines.Allow());
    assert(lines.NewPeriod() == 2 && lines.Allow() && lines.NewPeriod() == 0);

    FreezeWatch freeze = {3, 0, 0};
    assert(freeze.Step(1, false) == FreezeWatch::NOTHING);
    assert(freeze.Step(1, false) == FreezeWatch::NOTHING && freeze.Step(1, false) == FreezeWatch::NOTHING);
    assert(freeze.Step(1, false) == FreezeWatch::FROZEN && freeze.Step(1, false) == FreezeWatch::NOTHING); // said once
    assert(freeze.Step(2, false) == FreezeWatch::WENT_ON && freeze.Step(3, false) == FreezeWatch::NOTHING);
    for (int i = 0; i < 9; i++)
        assert(freeze.Step(3, true) == FreezeWatch::NOTHING); // the console's keyboard is open

    MissionWatch mission = {false, 0, 0};
    assert(mission.Step(false, 4) == MissionWatch::NOTHING && mission.Step(true, 4) == MissionWatch::STARTED);
    assert(mission.Step(true, 4) == MissionWatch::NOTHING);
    assert(mission.Step(false, 5) == MissionWatch::NOTHING && mission.Step(false, 5) == MissionWatch::PASSED);
    assert(mission.Step(true, 5) == MissionWatch::STARTED && mission.Step(false, 5) == MissionWatch::NOTHING);
    for (int i = 1; i < MissionWatch::FRAMES_TO_WAIT; i++)
        assert(mission.Step(false, 5) == MissionWatch::NOTHING);
    assert(mission.Step(false, 5) == MissionWatch::NOT_PASSED && mission.Step(false, 6) == MissionWatch::NOTHING);
    // the next one begins before the first is counted: both are said
    assert(mission.Step(true, 6) == MissionWatch::STARTED && mission.Step(false, 6) == MissionWatch::NOTHING);
    assert(mission.Step(true, 6) == MissionWatch::NOT_PASSED && mission.Step(true, 6) == MissionWatch::STARTED);
    puts("log: ok");
}
