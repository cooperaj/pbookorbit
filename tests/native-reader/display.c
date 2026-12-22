// Synthetic InkPad display for the isolated ARM test container only.
// Match the firmware's two buffers and row strides. The fixed IPC keys
// require an isolated IPC namespace as provided by arm.sh.
#define _GNU_SOURCE
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/shm.h>
#include <inkview.h>
#include <hwconfig.h>
static void idle(void) {}
static int zero(void) { return 0; }
static int one(void) { return 1; }
static void rotate(int n) {}
static int update(int x, int y, int w, int h, int wf, int m) {
    fprintf(stderr, "update %dx%d\n", w, h);
    return 0;
}
static void times16(uint16_t *p) { memset(p, 0, 32); }
static int copyimg(epdc_img_t *img, int x, int y, int w, int h) { return 0; }
static void convertimg(epdc_img_t *a, int x, int y, int w, int h, epdc_img_t *b, int u, int v,
                       uint32_t flags) {}
static epdc_instance_t ep = {.version = 1,
                             .alignment = 32,
                             .fd = -1,
                             .width = 1404,
                             .height = 1872,
                             .scanline = 1424,
                             .depth = 8,
                             .memsize = 2665728,
                             .rotate = rotate,
                             .busy = zero,
                             .sync = idle,
                             .lock = idle,
                             .unlock = idle,
                             .update = update,
                             .copy = copyimg,
                             .convert = convertimg,
                             .getwftimes = times16,
                             .suspend = one};
static iv_fbinfo *f;
static void *segment(int key, int size) {
    int id = shmget(key, size, IPC_CREAT | 0600);
    if (id < 0) {
        perror("shmget");
        exit(42);
    }
    void *a = shmat(id, 0, 0);
    if (a == (void *)-1) {
        perror("shmat");
        exit(42);
    }
    return a;
}
epdc_instance_t *device_epdc_init(void) {
    f = segment(251393353, 8409872);
    *f = (iv_fbinfo){.version = 1,
                     .shmkey = 251393353,
                     .shmsize = 8409872,
                     .width = 1404,
                     .height = 1872,
                     .vdepth = 24,
                     .scanline_portrait = 4224,
                     .scanline_landscape = 5632,
                     .scanline = 4224,
                     .fb_size = 7907328,
                     .ev_offset = 8000000,
                     .ev_size = 4096};
    memset(f->data, 255, f->fb_size);
    ep.framebuffer = segment(251308714, 2665728);
    return &ep;
}
int hw_task_current(void) { return getpid(); }
taskinfo *hw_task_info(int id) {
    taskinfo *t = calloc(1, sizeof(taskinfo) + 64);
    t->mainpid = t->task = getpid();
    t->flags = 0x100080;
    t->appname = (char *)(t + 1);
    strcpy(t->appname, "eink-reader.app");
    t->fbshmkey = 251393353;
    t->fbshmsize = 8409872;
    t->rsv_2 = 2665728;
    t->fbtempkey = 251308714;
    return t;
}

int hw_io_init(void) {
    int *mp = segment(10560258, 17648);
    mp[9] = getpid();
    mp[14] = 0x544d;
    return 1;
}

int hw_init_evqueue(void) { return 1; }
int hw_wait_event(void) {
    usleep(15000);
    return 1;
}
int hw_nextevent(int *e) { return 0; }
int setTaskOomPriority(TaskOomPriority value) { return 0; }

void *qt_logger(void *fn) __asm__(
    "_Z22qInstallMessageHandlerPFv9QtMsgTypeRK18QMessageLogContextRK7QStringE");
void *qt_logger(void *fn) { return NULL; }
unsigned device_display_width(void) { return 1404; }
unsigned device_display_height(void) { return 1872; }
unsigned device_display_dpi(void) { return 300; }
unsigned device_display_scanline(void) { return 4224; }
bool device_has_touchpanel(void) { return true; }
const char *device_model(void) { return "PocketBook 743K3"; }

taskinfo *GetTaskInfo(int id) { return hw_task_info(id); }
int GetCurrentTask(void) { return getpid(); }
void GetActiveTask(int *t, int *st) {
    if (t)
        *t = getpid();
    if (st)
        *st = 0;
}
