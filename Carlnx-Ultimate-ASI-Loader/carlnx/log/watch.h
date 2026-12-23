// What log.cpp decides with, apart from the game so that tests/log_test.cpp can try it. C++98, as the game's headers.
#ifndef LOG_WATCH_H
#define LOG_WATCH_H

// At most `most` lines in a period, so that a bad stretch can't fill the log
struct LineLimiter {
    int most, said, held;
    bool Allow() { return said < most ? (said++, true) : (held++, false); }
    int NewPeriod() { int count = held; said = held = 0; return count; }
};

// Told every step by a thread of its own how often the main thread has beaten. It counts steps and not time: the thread
// sleeps with the console, so that sleep mode isn't a freeze
struct FreezeWatch {
    enum { NOTHING, FROZEN, WENT_ON };
    int stepsAllowed;
    unsigned lastBeats;
    int still;
    int Step(unsigned beats, bool mayWait)
    {
        if (beats != lastBeats || mayWait) {
            bool was = still >= stepsAllowed;
            lastBeats = beats;
            still = 0;
            return was ? WENT_ON : NOTHING;
        }
        return ++still == stepsAllowed ? FROZEN : NOTHING;
    }
};

// Whether a mission that ended was passed. Its script may count it as passed some frames after it says it has ended
struct MissionWatch {
    enum { NOTHING, STARTED, PASSED, NOT_PASSED };
    enum { FRAMES_TO_WAIT = 60 };
    bool on;
    int waiting;
    float passedBefore;
    int Step(bool onMission, float passed)
    {
        if (waiting) {
            if (passed > passedBefore) {
                waiting = 0;
                return PASSED;
            }
            if (--waiting == 0 || onMission) {
                waiting = 0;
                return NOT_PASSED;
            }
        } else if (onMission && !on) {
            on = true;
            passedBefore = passed;
            return STARTED;
        } else if (!onMission && on) {
            on = false;
            waiting = FRAMES_TO_WAIT;
        }
        return NOTHING;
    }
};

#endif
