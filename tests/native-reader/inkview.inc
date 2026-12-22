// Alternate test with real InkView InitInkview and GetCanvas from the
// local ARM image. The task manager, reader and dialog are simulated.
#include <string.h>
static unsigned char pixels[1872 * 4224];
static icanvas page = {.width=1404, .height=1872, .scanline=4224, .depth=24,
    .clipx2=1403, .clipy2=1871, .addr=pixels};
static int released;
static unsigned char sample(int x, int y, int channel)
{
    return (unsigned char)(x + 7*y + (mode == 9 ? 37*channel : 0));
}

icanvas *GetTaskFramebuffer(int task)
{
    if (task != 42) _exit(71);
    if (mode == 2) {
        page.scanline = 1424;
        page.depth = 8;
    }
    const int channels = page.depth / 8;
    for (int y = 0; y < page.height; ++y)
        for (int x = 0; x < page.width; ++x)
            for (int ch = 0; ch < channels; ++ch)
                pixels[y*page.scanline + channels*x + ch] = sample(x, y, ch);
    return &page;
}
void ReleaseTaskFramebuffer(icanvas *fb)
{
    if (fb != &page || ++released != 1) _exit(75);
}
void CopyActiveFb(void)
{
    if (foreground != 42) _exit(76);
}
static void requireReaderPage(void)
{
    if (!IsTaskActive()) return; // still preparing to request focus
    const icanvas *c = GetCanvas();
    if (!c || !c->addr) _exit(72);
    if (c->width != 1404 || c->height != 1872 || c->depth != 24) _exit(73);
    for (int y = 0; y < c->height; ++y)
        for (int x = 0; x < c->width; ++x)
            for (int ch = 0; ch < 3; ++ch)
                if (c->addr[y*c->scanline + 3*x + ch] != sample(x, y, ch))
                    _exit(74);
    if (released != 1) _exit(75);
    fprintf(stderr, "PAGE %d -> %d bits: %d x %d pixels matched\n",
            page.depth, c->depth, c->width, c->height);
}
