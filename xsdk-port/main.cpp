#include <stdint.h>

#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/splash.h"

#include "Facing.h"
#include "Direction.h"

namespace {
constexpr uint32_t kSplashMs = 1200;
constexpr uint32_t kBuffers = 2;
constexpr uint32_t kSwapInterval = 1;
constexpr uint32_t kBeginTimeoutMs = 5000;

// Green means the real Minecraft.World probe passed.
// Red means one of the imported game-logic tables failed its sanity checks.
constexpr uint32_t kPassColor = 0xFF285C34;
constexpr uint32_t kFailColor = 0xFF702828;

bool probe_world_code()
{
    bool ok = true;

    ok = ok && Facing::OPPOSITE_FACING[Facing::NORTH] == Facing::SOUTH;
    ok = ok && Facing::OPPOSITE_FACING[Facing::EAST] == Facing::WEST;
    ok = ok && Facing::STEP_X[Facing::EAST] == 1;
    ok = ok && Facing::STEP_Z[Facing::NORTH] == -1;

    ok = ok && Direction::DIRECTION_FACING[Direction::NORTH] == Facing::NORTH;
    ok = ok && Direction::DIRECTION_OPPOSITE[Direction::SOUTH] == Direction::NORTH;
    ok = ok && Direction::DIRECTION_CLOCKWISE[Direction::NORTH] == Direction::EAST;

    xsdk_log_write("minecraft360_port: Minecraft.World Facing/Direction probe: %s",
                   ok ? "PASS" : "FAIL");
    return ok;
}

void run(uint32_t width, uint32_t height, uint32_t clear_color)
{
    for (;;) {
        INPUT_STATE input = {};
        if (XamInputGetState(0, 0, &input) == ERROR_SUCCESS &&
            (input.gamepad.buttons & INPUT_GAMEPAD_BACK)) {
            return;
        }

        uint32_t address = 0;
        NTSTATUS status = xsdk_present_begin(&address, kBeginTimeoutMs);
        if (!NT_SUCCESS(status)) {
            xsdk_log_write("minecraft360_port: xsdk_present_begin failed: 0x%08X",
                           static_cast<unsigned>(status));
            return;
        }

        xsdk_gpu_resolve(address, width, height, clear_color);
        xsdk_present_end();
    }
}
}

int main()
{
    xsdk_log_write("minecraft360_port: starting real-source port probe");

    const bool world_ok = probe_world_code();

    NTSTATUS status = xsdk_splash_show(kSplashMs);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("minecraft360_port: splash failed: 0x%08X",
                       static_cast<unsigned>(status));
    }

    status = xsdk_gpu_open();
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("minecraft360_port: GPU open failed: 0x%08X",
                       static_cast<unsigned>(status));
        return 1;
    }

    uint32_t width = 0;
    uint32_t height = 0;
    status = xsdk_present_open(XSDK_DISPLAY_720P, kBuffers, kSwapInterval, &width, &height);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("minecraft360_port: display open failed: 0x%08X",
                       static_cast<unsigned>(status));
        xsdk_gpu_close();
        return 1;
    }

    xsdk_log_write("minecraft360_port: display %ux%u; world probe %s",
                   static_cast<unsigned>(width),
                   static_cast<unsigned>(height),
                   world_ok ? "PASS" : "FAIL");

    run(width, height, world_ok ? kPassColor : kFailColor);

    xsdk_present_close();
    xsdk_gpu_close();
    xsdk_log_write("minecraft360_port: done");
    return world_ok ? 0 : 2;
}
