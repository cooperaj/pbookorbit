#include <inkview.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int mode, foreground;
static iv_handler handler;
int GetCurrentTask(void) { return 81; }
int IsTaskActive(void) { return foreground == 81; }
int GetDialogShow(void) { return mode == 7; }
void GetActiveTask(int *task, int *sub) { *task = foreground; *sub = 0; }
#ifdef PBO_TEST_REAL_CANVAS
#include "inkview.inc"
#else
#include "page.h"
#endif

taskinfo *GetTaskInfo(int id)
{
    static taskinfo info = {.task=42, .mainpid=420};
    return id == 42 ? &info : NULL;
}

int SetActiveTask(int task, int sub)
{
    if (task == 42 && sub == 0 && foreground == 81) {
        foreground = 42;
        return 1;
    }
    if (task != 81 || sub != CURRENTSUBTASK || foreground != 42)
        _exit(81);
    requireReaderPage();
    if (mode == 5)
        return 0;
    foreground = task;
    if (mode != 8)
        handler(EVT_FOREGROUND, 0, 0);
    return 1;
}

void InkViewMain(iv_handler h)
{
    handler = h;
    mode = atoi(getenv("BUTTON"));
    foreground = mode == 4 ? 93 : mode == 9 ? 81 : 42;
    h(EVT_INIT, 0, 0);
    h(EVT_SHOW, 0, 0);
}

void CloseApp(void)
{
    _exit(foreground == ((mode == 4 || mode == 6) ? 93 : 42) ? 0 : 82);
}

void SetHardTimer(const char *name, iv_timerproc f, int ms)
{
    if (ms == 15000 && mode != 0)
        return;
    if (ms == 300 && mode == 6) {
        foreground = 93;
        handler(EVT_BACKGROUND, 0, 0);
    }
    f();
}

void Dialog3(int icon, const char *title, const char *text, const char *first,
             const char *second, const char *later, iv_dialoghandler cb)
{
    requireReaderPage();
    if (!IsTaskActive() || mode == 7)
        _exit(83);
    cb(mode < 4 ? mode : 2);
}
