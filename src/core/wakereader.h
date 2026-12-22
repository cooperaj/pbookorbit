#pragma once

#include <inkview.h>
#include <string>
#include <unistd.h>

// Used only by the sync owner, never by the foreground dialog. Keep the
// identity from before the dialog and check again after server validation.
class WakeReader
{
public:
    WakeReader(int task, int sub, int pid, const std::string &path)
        : task(task), sub(sub), pid(pid), book(path) {}

    bool focused() const
    {
        int active = -1, child = -1;
        GetActiveTask(&active, &child);
        return task > 0 && sub >= 0 && task != GetCurrentTask() && active == task && child == sub;
    }

    // Empty result means wait for the next timer tick. Terminal results
    // are returned to ProgressSync for its normal, account-scoped log.
    template<typename Check>
    std::string step(const std::string &cfi, Check current)
    {
        if (finished)
            return "finished";
        if (opening) {
            // The EPUB handler can start asynchronously even with rc=0.
            // Only the foreground task for this file confirms the open.
            int id = -1, child = -1, active = -1, activeSub = -1;
            const int found = FindTaskByBook(book.c_str(), &id, &child);
            GetActiveTask(&active, &activeSub);
            if (found == 1 && id > 0 && id != GetCurrentTask() && child >= 0
                    && active == id && activeSub == child)
                return end("rc=" + std::to_string(openRc), true) + " open=foreground";
            return --openTicks > 0 ? std::string()
                : end("open-timeout", true) + " rc=" + std::to_string(openRc);
        }
        if (!closing) {
            if (!focused())
                return end("lost");
            if (!current())
                return end("stale");
            int prev = -1, prevSub = -1;
            GetPreviousTaskInStack(&prev, &prevSub);
            if (prev > 0 && prev != task)
                previous = describe(prev, prevSub);
            // Reading the file and firmware position can take time. Recheck
            // the task identity after that work, just before requesting close.
            if (pid <= 0 || inspect() != Open || lookup != "present" || entry != "book")
                return end("changed");
            if (!focused())
                return end("lost");
            // U743k3 taskmgr.app closes the selected (task, sub) with
            // force=1. Never use ALLSUBTASKS or close an ambiguous reader.
            if (CloseTask(task, sub, 1) <= 0)
                return end("close-refused");
            closing = true;
            return {};
        }

        const auto state = inspect();
        if (state == Changed)
            return end("changed");
        // A switch to Home may still be in progress when the book
        // disappears. Wait at least 3 more 150 ms ticks after confirmation.
        if (confirmed && state != Closed)
            return end("changed", true);
        absent = state == Closed ? absent + 1 : 0;
        if (absent < 2)
            return --remaining > 0 ? std::string() : end("close-timeout");
        const auto next = activeTask();
        if (!confirmed) {
            confirmed = true;
            initial = next;
        }
        stable = next.same(front) ? stable + 1 : 1;
        front = next;
        const bool safe = allowed(front);
        if (++samples <= 3 || !safe || stable < 2)
            return samples < 11 ? std::string() : end("lost", true);
        if (!current())
            return end("stale", true);
        if (inspect() != Closed)
            return end("changed", true);
        const auto last = activeTask();
        const bool unchanged = front.same(last);
        front = last;
        if (!allowed(front) || !unchanged)
            return end("lost", true);

        const std::string position = "pbr:/webkit?##" + cfi;
        const char *args[] = {"-force_read_position", position.c_str(), nullptr};
        openRc = OpenBook2(book.c_str(), 2, args, OB_ADDTOLAST | OB_WITHRETURN);
        if (openRc != 0 && openRc != 1)
            return end("rc=" + std::to_string(openRc), true);
        opening = true;
        return {};
    }

private:
    enum State { Open, Closed, Changed };
    const int task, sub, pid;
    const std::string book;
    int remaining = 32, absent = 0, openTicks = 60, openRc = -1;
    bool closing = false, opening = false, finished = false;
    std::string lookup = "unknown", taskState = "unknown", entry = "unknown";

    struct Front {
        int id = -1, child = -1, process = -1;
        std::string name;
        bool noBook = false;

        bool same(const Front &other) const
        {
            return id == other.id && child == other.child && process == other.process
                && name == other.name && noBook == other.noBook;
        }
    };
    Front previous, initial, front;
    bool confirmed = false;
    int samples = 0, stable = 0;
    std::string foreground = "unknown";

    static Front describe(int id, int child)
    {
        Front result;
        result.id = id;
        result.child = child;
        const auto *info = id > 0 ? GetTaskInfo(id) : nullptr;
        if (!info || info->task != id)
            return result;
        result.process = info->mainpid;
        if (info->appname)
            result.name = info->appname;
        result.noBook = info->nsubtasks == 0 || (info->nsubtasks == 1 && info->subtasks
            && (!info->subtasks[0].book || !*info->subtasks[0].book));
        return result;
    }

    static Front activeTask()
    {
        int active = -1, child = -1;
        GetActiveTask(&active, &child);
        return describe(active, child);
    }

    static bool homeProcess(int process)
    {
        if (process <= 0)
            return false;
        const auto link = "/proc/" + std::to_string(process) + "/exe";
        char path[128];
        const auto length = readlink(link.c_str(), path, sizeof(path));
        if (length <= 0 || length >= int(sizeof(path)))
            return false;
        const std::string exe(path, length);
        return exe == "/ebrmain/cramfs/bin/explorer-3" || exe == "/ebrmain/bin/explorer-3"
            || exe == "/ebrmain/bin/explorer.app";
    }

    bool allowed(const Front &f)
    {
        if (f.id == task) {
            foreground = "reader";
            return f.child == sub || (entry == "none" && f.child < 0);
        }
        if (f.id <= 0 || f.id == GetCurrentTask()) {
            foreground = f.id <= 0 ? "none" : "owner";
            return true;
        }
        foreground = f.name.empty() ? "unknown" : "other";
        if (!f.noBook)
            return false;
        const auto &name = f.name;
        if (name == "explorer" || name == "explorer.app" || name == "/ebrmain/bin/explorer.app"
                || name == "explorer-3" || name == "launcher" || name == "launcher.app"
                || name == "/ebrmain/bin/launcher.app" || homeProcess(f.process)) {
            foreground = "home";
            return true;
        }
        if (f.process > 0 && f.same(previous)) {
            foreground = "previous";
            return true;
        }
        return false;
    }

    // Only the firmware appname, never a document path, title or command line.
    static std::string logName(const Front &f)
    {
        if (f.name.empty())
            return "<none>";
        const auto name = f.name.substr(f.name.find_last_of('/') + 1, 96);
        std::string out;
        const char hex[] = "0123456789ABCDEF";
        for (unsigned char c : name) {
            if (c <= 32 || c == 127 || c == '=' || c == '%') {
                out += '%';
                out += hex[c >> 4];
                out += hex[c & 15];
            } else {
                out += char(c);
            }
        }
        return out;
    }

    std::string end(const std::string &result, bool closed = false)
    {
        finished = true;
        return result + (closed ? " close=confirmed" : closing ? " close=requested" : " close=no")
            + " lookup=" + lookup + " task=" + taskState + " entry=" + entry + " foreground=" + foreground
            + " firstApp=" + logName(initial) + " app=" + logName(front)
            + " activeTask=" + std::to_string(front.id) + " samples=" + std::to_string(samples);
    }

    State inspect()
    {
        int id = -1, child = -1;
        const int found = FindTaskByBook(book.c_str(), &id, &child);
        const bool original = found == 1 && id == task && child == sub;
        lookup = found == 0 ? "absent" : original ? "present" : "unexpected";
        const auto *info = GetTaskInfo(task);
        taskState = info ? "running" : "gone";
        entry = "none";
        if (info) {
            if (info->task != task || info->mainpid != pid) {
                taskState = "replaced";
                entry = "unknown";
                return Changed;
            }
            if (info->nsubtasks == 1 && info->subtasks) {
                const auto &doc = info->subtasks[0];
                if (doc.id != sub || (doc.book && *doc.book && book != doc.book)) {
                    entry = "other";
                    return Changed;
                }
                entry = doc.book && *doc.book ? "book" : "empty";
            } else if (info->nsubtasks != 0) {
                entry = "ambiguous";
                return Changed;
            }
        }
        if (found != 0 && !original)
            return Changed;
        return original || entry == "book" ? Open : Closed;
    }
};
