// Reuse the mock task manager and page comparison.
#include "focus.c"

void Dialog(int icon, const char *title, const char *text, const char *button,
            const char *other, iv_dialoghandler answer)
{
    requireReaderPage();
    if (!IsTaskActive() || icon != ICON_INFORMATION || !strstr(text, "BookOrbit")
            || !button || !button[0] || other)
        _exit(88);
    if (mode == 1) {
        answer(1);
    } else if (mode == 2) {
        FILE *out = fopen(getenv("CHECKED"), "w");
        if (!out)
            _exit(89);
        fclose(out);
    } else {
        _exit(90);
    }
}
