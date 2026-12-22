#include "core/wakereader.h"
#include <cassert>
#include <cstring>
#include <cstdio>

static int tick, foreground, closes, opens, probes;
static const char file[] = "/mnt/ext1/Books/Test.epub";
static const char cfi[] = "epubcfi(/6/24!/4/2/4/4/152/1:0)";
enum Scenario {
    Normal, Delayed, Refused, StillOpen, EmptyTask, EmptyPath, OldEntry, OldIndex,
    Reused, OtherFile, Ambiguous, LostBefore, LostAfter, InvalidBefore, InvalidAfter,
    IndexReturns, FinalError, Launcher, Window, OpenError, OtherSub, WrongBook, BadPid,
    NullPath, NoInfo, LastChange, ActiveDialog, NoForeground, SwitchBeforeClose,
    Explorer, HomeTransition, OpenTimeout, OpenInactive, OpenZero, OtherExplorer,
    Previous, OldPid, WithBook, LateHome, Switched, SystemHome, NameLog, Unstable,
    LastFocus, BackDuringWait, LateMissing, OpenZeroDelayed, OpenZeroTimeout, OpenZeroInactive
};
static Scenario scenario;

int GetCurrentTask() { return 81; }
void GetPreviousTaskInStack(int *id, int *sub)
{
    *id = scenario == Previous || scenario == OldPid || scenario == WithBook ? 15 : -1;
    *sub = 0;
}

extern "C" ssize_t __wrap_readlink(const char *path, char *out, size_t size)
{
    if (scenario != SystemHome || strcmp(path, "/proc/915/exe")) return -1;
    const char target[] = "/ebrmain/cramfs/bin/explorer-3";
    assert(size > sizeof(target));
    memcpy(out, target, sizeof(target) - 1);
    return sizeof(target) - 1;
}
void GetActiveTask(int *id, int *sub) { *id = foreground; *sub = 0; }

taskinfo *GetTaskInfo(int id)
{
    static taskinfo info;
    static subtaskinfo doc;
    static char launcher[] = "launcher.app", other[] = "browser.app";
    static char explorer[] = "explorer", unrelated[] = "explorer-other";
    static char alternate[] = "PBDesktop", special[] = "/test/private/Desk top\nuser=x%";
    static char empty[] = "", book[] = "/mnt/ext1/Books/Test.epub", different[] = "other.epub";
    info = {};
    doc = {};
    info.task = id;
    if (id != 42) {
        info.appname = id == 12 ? launcher : id == 13 ? explorer : id == 14 ? unrelated : other;
        if (id == 15) {
            info.mainpid = scenario == OldPid && tick ? 916 : 915;
            info.appname = scenario == NameLog ? special : alternate;
            if (scenario == WithBook) {
                info.nsubtasks = 1;
                info.subtasks = &doc;
                doc.book = different;
            }
        }
        if (scenario == LateMissing && tick < 5) return nullptr;
        return &info;
    }
    info.mainpid = 420;
    info.nsubtasks = 1;
    info.subtasks = &doc;
    doc.book = book;
    if (scenario == BadPid) info.mainpid++;
    if (scenario == WrongBook) doc.book = different;
    if (!tick) return &info;
    switch (scenario) {
        case EmptyTask: case OldIndex: info.nsubtasks = 0; break;
        case NullPath: doc.book = nullptr; break;
        case EmptyPath: doc.book = empty; break;
        case OtherSub: doc.id = 1; break;
        case Reused: info.mainpid++; break;
        case OtherFile: doc.book = different; break;
        case Ambiguous: info.nsubtasks = 2; break;
        case NoInfo: info.subtasks = nullptr; break;
        case OldEntry: case StillOpen: break;
        case Delayed: if (tick >= 4) return nullptr; break;
        default: return nullptr;
    }
    return &info;
}

int FindTaskByBook(const char *path, int *id, int *sub)
{
    assert(!strcmp(path, file));
    if (opens) {
        if (scenario == OpenTimeout || scenario == OpenZeroTimeout
                || (scenario == OpenZeroDelayed && tick < 25)) return 0;
        *id = 57;
        *sub = 0;
        return 1;
    }
    *id = 42;
    *sub = 0;
    if (tick == 5 && ++probes == 2) {
        if (scenario == FinalError) return -1;
        if (scenario == LastChange) return 1;
    }
    return !tick || (scenario == BackDuringWait && tick == 4) || scenario == StillOpen || scenario == OldIndex
        || (scenario == IndexReturns && tick == 2);
}

int CloseTask(int id, int sub, int force)
{
    assert(foreground == 42 && id == 42 && !sub && force == 1 && !tick && ++closes == 1);
    return scenario == Refused ? 0 : 1;
}

int OpenBook2(const char *path, int argc, const char *const *argv, int flags)
{
    assert(closes == 1 && ++opens == 1);
    assert(tick == (scenario == Delayed ? 8 : scenario == IndexReturns ? 7 :
                    scenario == LateHome || scenario == LateMissing ? 6 : 5));
    assert(!strcmp(path, file) && argc == 2 && !strcmp(argv[0], "-force_read_position"));
    assert(argv[1] == std::string("pbr:/webkit?##") + cfi);
    assert(flags == (OB_ADDTOLAST | OB_WITHRETURN));
    if (scenario != OpenInactive && scenario != OpenZeroInactive && scenario != OpenZeroDelayed)
        foreground = 57;
    if (scenario == OpenZero || scenario == OpenZeroDelayed || scenario == OpenZeroTimeout
            || scenario == OpenZeroInactive) return 0;
    return scenario == OpenError ? -1 : 1;
}

static void test(Scenario mode, const char *expected, int closeCount = 1, int openCount = 0)
{
    scenario = mode;
    closes = opens = probes = tick = 0;
    foreground = mode == LostBefore ? 93 : mode == ActiveDialog ? 81 : 42;
    WakeReader reader(42, 0, 420, file);
    const auto current = [] {
        if (scenario == SwitchBeforeClose || (tick && scenario == LastFocus)) foreground = 93;
        return scenario != InvalidBefore && !(tick && scenario == InvalidAfter);
    };
    auto result = reader.step(cfi, current);
    while (result.empty() && ++tick <= 110) {
        if (opens) {
            if (mode == OpenZeroDelayed && tick == 33) foreground = 57;
            result = reader.step(cfi, current);
            continue;
        }
        if (mode == Previous || mode == OldPid || mode == WithBook || mode == SystemHome
                || mode == NameLog) foreground = 15;
        if (mode == Switched) foreground = tick < 4 ? 13 : 93;
        if (mode == LateHome) foreground = tick < 5 ? 93 : 13;
        if (mode == Unstable) foreground = tick % 2 ? 13 : 12;
        if (mode == Explorer || mode == LateMissing || mode == LastFocus) foreground = 13;
        if (mode == OtherExplorer) foreground = 14;
        if (mode == HomeTransition) foreground = tick == 1 ? 93 : 13;
        if (mode == LostAfter) foreground = 93;
        if (mode == Launcher) foreground = 12;
        if (mode == Window) foreground = 81;
        if (mode == NoForeground) foreground = -1;
        result = reader.step(cfi, current);
    }
    printf("%d %s\n", mode, result.c_str());
    assert(result.find(expected) == 0 && closes == closeCount && opens == openCount);
    if (mode == Normal || mode == OpenZero || mode == OpenZeroDelayed)
        assert(result.find(" open=foreground") != std::string::npos);
    if (mode == OpenZero) assert(tick == 6);
    if (mode == OpenZeroDelayed) assert(tick == 33);
    if (mode == OpenZeroTimeout || mode == OpenZeroInactive)
        assert(tick == 65 && result.find(" rc=0") != std::string::npos);
    if (mode == OpenTimeout || mode == OpenInactive)
        assert(tick == 65 && result.find(" rc=1") != std::string::npos);
    assert(reader.step(cfi, current) == "finished");
    if (mode == Previous) assert(result.find("foreground=previous firstApp=PBDesktop app=PBDesktop") != std::string::npos);
    if (mode == SystemHome) assert(result.find("foreground=home firstApp=PBDesktop") != std::string::npos);
    if (mode == NameLog) {
        assert(result.find("app=Desk%20top%0Auser%3Dx%25") != std::string::npos);
        assert(result.find("private") == std::string::npos);
    }
    if (mode == LateHome) assert(result.find("firstApp=browser.app app=explorer") != std::string::npos);
    if (mode == StillOpen) assert(result.find("lookup=present task=running entry=book") != std::string::npos);
}

int main()
{
    for (auto mode : {Normal, Delayed, EmptyTask, EmptyPath, NullPath, IndexReturns,
                      Launcher, Window, NoForeground, Explorer, HomeTransition, Previous, SystemHome,
                      LateHome, LateMissing})
        test(mode, "rc=1 close=confirmed", 1, 1);
    test(OpenError, "rc=-1", 1, 1);
    test(OpenZero, "rc=0 close=confirmed", 1, 1);
    test(OpenZeroDelayed, "rc=0 close=confirmed", 1, 1);
    test(OpenZeroTimeout, "open-timeout", 1, 1);
    test(OpenZeroInactive, "open-timeout", 1, 1);
    test(OpenTimeout, "open-timeout", 1, 1);
    test(OpenInactive, "open-timeout", 1, 1);
    for (auto mode : {OtherExplorer, OldPid, WithBook, Switched, NameLog, Unstable, LastFocus})
        test(mode, "lost");
    test(BackDuringWait, "changed");
    for (auto mode : {StillOpen, OldEntry, OldIndex}) test(mode, "close-timeout");
    for (auto mode : {Reused, OtherFile, Ambiguous, FinalError, OtherSub,
                      NoInfo, LastChange}) test(mode, "changed");
    for (auto mode : {WrongBook, BadPid}) test(mode, "changed", 0);
    for (auto mode : {LostBefore, ActiveDialog}) test(mode, "lost", 0);
    test(SwitchBeforeClose, "lost", 0);
    test(InvalidBefore, "stale", 0);
    test(InvalidAfter, "stale");
    test(LostAfter, "lost");
    test(Refused, "close-refused");
}
