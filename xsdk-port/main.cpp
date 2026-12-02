#include <stdint.h>
#include <array>

#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/splash.h"
#include "xsdk/xam.h"

#include "world_probe.h"

namespace {
constexpr uint32_t kSplashMs = 1200;
constexpr uint32_t kBuffers = 2;
constexpr uint32_t kSwapInterval = 1;
constexpr uint32_t kBeginTimeoutMs = 5000;

// Green indicates that all port checks passed. Red indicates a failed check.
constexpr uint32_t kPassColor = 0xFF285C34;
constexpr uint32_t kFailColor = 0xFF702828;

template <std::size_t N>
constexpr std::array<uint16_t, N> widenAscii(const char (&text)[N])
{
    std::array<uint16_t, N> wide = {};
    for (std::size_t i = 0; i < N; ++i) wide[i] = static_cast<unsigned char>(text[i]);
    return wide;
}

bool showSystemResult(bool passed)
{
    static constexpr auto title = widenAscii("Minecraft xsdk Port Test");
    static constexpr auto pass = widenAscii("PASS: Terrain, chunk storage, villager trades and NBT");
    static constexpr auto fail = widenAscii("FAIL: See the title log for the failed check");
    static constexpr auto dismiss = widenAscii("OK");
    const uint16_t *const buttons[] = { dismiss.data() };
    XAM_OVERLAPPED overlapped = {};
    uint32_t pressed = 0;
    uint32_t result = xsdk_xam_message_box(0, title.data(), passed ? pass.data() : fail.data(),
        buttons, 1, &pressed, &overlapped);
    while (result == ERROR_IO_PENDING || result == ERROR_IO_INCOMPLETE) {
        result = xsdk_xam_wait(&overlapped, 1000, nullptr);
    }
    xsdk_log_write("minecraft360_port: system result dialog returned %u", static_cast<unsigned>(result));
    return result == ERROR_SUCCESS;
}

bool run(uint32_t width, uint32_t height, uint32_t clear_color)
{
    for (;;) {
        INPUT_STATE input = {};
        if (XamInputGetState(0, 0, &input) == ERROR_SUCCESS &&
            (input.gamepad.buttons & INPUT_GAMEPAD_BACK)) {
            return true;
        }

        uint32_t address = 0;
        NTSTATUS status = xsdk_present_begin(&address, kBeginTimeoutMs);
        if (!NT_SUCCESS(status)) {
            xsdk_log_write("minecraft360_port: xsdk_present_begin failed: 0x%08X",
                           static_cast<unsigned>(status));
            return false;
        }

        xsdk_gpu_resolve(address, width, height, clear_color);
        xsdk_present_end();
    }
}
bool showRenderedResult(bool passed)
{
    NTSTATUS status = xsdk_splash_show(kSplashMs);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("minecraft360_port: splash failed: 0x%08X",
                       static_cast<unsigned>(status));
    }

    status = xsdk_gpu_open();
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("minecraft360_port: GPU open failed: 0x%08X",
                       static_cast<unsigned>(status));
        return false;
    }

    uint32_t width = 0;
    uint32_t height = 0;
    status = xsdk_present_open(XSDK_DISPLAY_720P, kBuffers, kSwapInterval, &width, &height);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("minecraft360_port: display open failed: 0x%08X",
                       static_cast<unsigned>(status));
        xsdk_gpu_close();
        return false;
    }

    xsdk_log_write("minecraft360_port: display %ux%u; port checks %s",
                   static_cast<unsigned>(width),
                   static_cast<unsigned>(height),
                   passed ? "PASS" : "FAIL");

    const bool display_ok = run(width, height, passed ? kPassColor : kFailColor);

    xsdk_present_close();
    xsdk_gpu_close();
    return display_ok;
}
}

int main()
{
    xsdk_log_write("minecraft360_port: starting real-source port probe");

    const char *failure = checkWorldCode();
    xsdk_log_write("minecraft360_port: world and villager trade checks: %s", failure ? failure : "PASS");
    const char *platformFailure = checkPlatformCode();
    xsdk_log_write("minecraft360_port: game clock, file streams and NBT: %s", platformFailure ? platformFailure : "PASS");
    const char *terrainFailure = checkTerrainCode();
    xsdk_log_write("minecraft360_port: seeded terrain and superflat chunk: %s", terrainFailure ? terrainFailure : "PASS");
    const char *chunkFailure = checkChunkStorageCode();
    xsdk_log_write("minecraft360_port: compressed chunk storage: %s", chunkFailure ? chunkFailure : "PASS");
    const bool allPassed = failure == nullptr && platformFailure == nullptr && terrainFailure == nullptr && chunkFailure == nullptr;

    if (!showRenderedResult(allPassed) && !showSystemResult(allPassed)) return 1;
    xsdk_log_write("minecraft360_port: done");
    return allPassed ? 0 : 2;
}
