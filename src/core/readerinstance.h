#pragma once

#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

// Both processes use the same rotating refresh token. Keep the owner lock
// until after the database is closed. Kernel locks disappear on process exit.
class ReaderInstance
{
public:
    ReaderInstance() = default;
    ReaderInstance(const ReaderInstance &) = delete;
    ReaderInstance &operator=(const ReaderInstance &) = delete;
    ~ReaderInstance()
    {
        if (owner >= 0)
            close(owner);
        if (window >= 0)
            close(window);
    }

    bool acquire(bool background)
    {
        if (owner < 0 || window < 0)
            return false;
        if (background)
            return !windowRequested() && take(owner);
        if (!take(window))
            return false;
        // A background refresh must finish saving the rotated token first.
        for (int i = 0; i < 350; ++i) {
            if (take(owner))
                return true;
            if (errno != EWOULDBLOCK)
                return false;
            usleep(100000);
        }
        return false;
    }

    bool windowRequested() const
    {
        if (!take(window))
            return true;
        flock(window, LOCK_UN);
        return false;
    }

private:
    static bool take(int fd) { return flock(fd, LOCK_EX | LOCK_NB) == 0; }
    static int lockFile(const char *path)
    {
        return open(path, O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
    }
    int owner = lockFile("/tmp/pbookorbit-owner.lock");
    int window = lockFile("/tmp/pbookorbit-window.lock");
};
