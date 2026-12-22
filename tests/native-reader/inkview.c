// Keep the mock task manager and the real ARM canvas. The firmware's
// Dialog calls Dialog3, so avoid interposing either dialog here.
#define PBO_TEST_REAL_CANVAS
#define Dialog3 SimulatedDialog3
#define SetHardTimer SimulatedTimer
#include "focus.c"
#undef SetHardTimer
#undef Dialog3

void SetHardTimer(const char *name, iv_timerproc f, int ms)
{
    if (strncmp(name, "pbo-", 4))
        return;
    if (!strcmp(name, "pbo-check-result")) {
        FILE *out = fopen(getenv("CHECKED"), "w");
        if (!out)
            _exit(89);
        fclose(out);
    }
    SimulatedTimer(name, f, ms);
}
