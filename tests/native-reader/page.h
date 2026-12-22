// QEMU fixture shared by the foreground and handoff tests. The page and
// the previous app window differ at every row, including the bottom edge.
#include <string.h>

static unsigned char page[1872], surface[1872];
static int initialized, copies;

void InitInkview(int flags)
{
    if (getpgrp() != getpid() || initialized
            || flags != (TASK_BACKGROUND | TASK_COPYLASTFB | TASK_FB_RGB24))
        _exit(90);
    initialized = 1;
    for (unsigned y = 0; y < sizeof(page); ++y) {
        page[y] = (unsigned char)(y % 251);
        surface[y] = 255;
    }
}

void CopyActiveFb(void)
{
    if (!initialized || foreground != 42 || ++copies != 1)
        _exit(91);
    memcpy(surface, page, sizeof(page));
}

void CopyTaskFb(int task)
{
    if (!initialized || task != 42 || foreground != 81 || mode != 9 || ++copies != 1)
        _exit(92);
    memcpy(surface, page, sizeof(page));
}

// Simulate devices which only support the native framebuffer copy.
icanvas *GetCanvas(void) { return NULL; }
void ClearScreen(void) { _exit(93); }
void FullUpdate(void) { _exit(94); }

static void requireReaderPage(void)
{
    if (!initialized || copies != 1 || memcmp(page, surface, sizeof(page)))
        _exit(95);
}
