#include "stdafx.h"
#include "File.h"
#include "System.h"
#include "FileInputStream.h"
#include "FileOutputStream.h"
#include "Timer.h"
#include "world_probe.h"

#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>

const char *checkNbtCode(const File &file);

namespace {
const char *checkTimer()
{
    constexpr __int64 UnixEpochInWindowsMillis = 11644473600000LL;
    const __int64 earliest = time(nullptr);
    const __int64 wallTime = System::currentRealTimeMillis();
    const __int64 latest = time(nullptr);
    const __int64 unixSeconds = (wallTime - UnixEpochInWindowsMillis) / 1000;
    if (earliest < 0 || unixSeconds < earliest || unixSeconds > latest) {
        return "System wall clock uses the wrong epoch";
    }

    Timer timer(20.0f);
    timer.advanceTime();
    const __int64 start = System::nanoTime();
    struct timespec delay = {0, 80000000L};
    while (nanosleep(&delay, &delay) != 0) {
        if (errno != EINTR) return "Could not wait for a game tick";
    }
    if (System::nanoTime() - start < 50000000LL) return "System monotonic clock did not advance";
    timer.advanceTime();
    if (timer.ticks < 1 || timer.ticks > 10 || timer.a < 0.0f || timer.a >= 1.0f) {
        return "Game tick timer did not advance";
    }

    Timer fastTimer(20.0f);
    fastTimer.advanceTimeQuickly();
    if (fastTimer.ticks != 10 || fastTimer.a != 0.0f) return "Fast game tick count is incorrect";
    return nullptr;
}

const char *checkFileStreams()
{
#ifdef __XSDK__
    const std::string roots[] = {"game:/", "cache:/"};
#else
    const char *tmp = getenv("TMPDIR");
    const std::string roots[] = {std::string(tmp && *tmp ? tmp : "/tmp") + '/'};
#endif
    const std::string name = "lce-probe-" + std::to_string(System::nanoTime()) + ".bin";
    std::string path;
    int reserved = -1;
    for (const auto &root : roots) {
        path = root + name;
        reserved = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (reserved >= 0) break;
    }
    if (reserved < 0) {
        static char error[80];
        std::snprintf(error, sizeof(error), "Could not create scratch file (errno %d)", errno);
        return error;
    }

    struct ScratchFile {
        const std::string &path;
        ~ScratchFile() { unlink(path.c_str()); }
    } cleanup{path};
    if (::close(reserved) != 0) return "Could not close scratch file";

    const File file(std::wstring(path.begin(), path.end()));
    ::byte payload[] = {0xAA, 0xFE, 0x55, 0xCE};
    {
        FileOutputStream output(file);
        output.write(byteArray(payload, 4));
        output.flush();
        output.close();
        if (output.error() != 0) return "Scratch file bulk write or flush failed";
    }
    {
        FileOutputStream output(file);
        output.write(0xFB);
        output.close();
        if (output.error() != 0) return "Scratch file overwrite failed";
    }

    FileInputStream input(file);
    if (input.read() != 0xFB || input.skip(1) != 1) return "Scratch file read or seek failed";
    ::byte buffer[] = {0xFF, 0, 0, 0xFF};
    byteArray slice(buffer, 4);
    if (input.read(slice, 1, 2) != 2 || buffer[0] != 0xFF || buffer[1] != 0x55 ||
        buffer[2] != 0xCE || buffer[3] != 0xFF) {
        return "Scratch file tail or offset read is incorrect";
    }
    if (input.read() != -1 || input.read(byteArray()) != 0 || input.error() != 0) {
        return "File input misreported EOF or an empty read";
    }
    input.close();
    input.close();
    if (input.read() != -1 || input.error() != EBADF) return "Closed stream did not report an error";

    FileInputStream fromStart(file);
    if (fromStart.skip(4096) != 4 || fromStart.skip(1) != 0 || fromStart.error() != 0) {
        return "File input skipped past EOF";
    }
    if (fromStart.read(slice, 5, 1) != -1 || fromStart.error() != EINVAL) {
        return "File input accepted an out-of-bounds read";
    }
    fromStart.close();
    return checkNbtCode(file);
}
}

const char *checkPlatformCode()
{
    if (const char *failure = checkTimer()) return failure;
    return checkFileStreams();
}
