#include "compat/Presenter.h"
#include "play/GameFrame.h"
#include "play/Sandbox.h"
#include "world_probe.h"

#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/thread.h"
#include "xsdk/xam.h"

#include <array>
#include <cstdint>
#include <exception>
#include <memory>
#include <time.h>

namespace {
enum class Panel { Closed, Checks, Trade };

std::int64_t milliseconds()
{
    timespec now = {};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return static_cast<std::int64_t>(now.tv_sec) * 1000 + now.tv_nsec / 1000000;
}

float stick(std::int16_t value)
{
    constexpr int deadZone = 7300;
    if (value > deadZone) return static_cast<float>(value - deadZone) / (32767 - deadZone);
    if (value < -deadZone) return static_cast<float>(value + deadZone) / (32768 - deadZone);
    return 0.0f;
}

Play::Controls controls(const INPUT_GAMEPAD &pad, const INPUT_GAMEPAD &last, std::uint16_t pressed)
{
    Play::Controls result;
    result.strafe = stick(pad.thumb_lx);
    result.forward = stick(pad.thumb_ly);
    result.turn = stick(pad.thumb_rx);
    result.look = stick(pad.thumb_ry);
    result.jump = (pressed & INPUT_GAMEPAD_A) != 0;
    result.respawn = (pressed & INPUT_GAMEPAD_B) != 0;
    result.breakBlock = pad.right_trigger > 70 && last.right_trigger <= 70;
    result.placeBlock = pad.left_trigger > 70 && last.left_trigger <= 70;
    if (pressed & (INPUT_GAMEPAD_DPAD_LEFT | INPUT_GAMEPAD_LEFT_SHOULDER)) result.select = -1;
    if (pressed & (INPUT_GAMEPAD_DPAD_RIGHT | INPUT_GAMEPAD_RIGHT_SHOULDER)) result.select = 1;
    return result;
}

Play::Diagnostics diagnostics()
{
    const Play::Diagnostics result = {{checkWorldCode(), checkPlatformCode(), checkTerrainCode(), checkChunkStorageCode()}};
    const char *const names[] = {"world and trades", "clock/files/NBT", "terrain", "chunk storage"};
    for (unsigned int i = 0; i < result.size(); ++i) {
        xsdk_log_write("checks: %s: %s", names[i], result[i] ? result[i] : "PASS");
    }
    return result;
}

void showError(const char *detail)
{
    xsdk_log_write("play: %s", detail);
    static const std::uint16_t title[] = {'L', 'C', 'E', ' ', 'S', 'a', 'n', 'd', 'b', 'o', 'x', 0};
    static const std::uint16_t ok[] = {'O', 'K', 0};
    std::array<std::uint16_t, 160> body = {};
    for (unsigned int i = 0; i + 1 < body.size() && detail[i] != '\0'; ++i)
        body[i] = static_cast<unsigned char>(detail[i]);
    const std::uint16_t *const buttons[] = {ok};
    XAM_OVERLAPPED overlapped = {};
    std::uint32_t pressed = 0;
    std::uint32_t result = xsdk_xam_message_box(0, title, body.data(), buttons, 1, &pressed, &overlapped);
    while (result == ERROR_IO_PENDING || result == ERROR_IO_INCOMPLETE)
        result = xsdk_xam_wait(&overlapped, 1000, nullptr);
}

const char *play()
{
    XsdkCompat::Presenter presenter;
    if (!presenter.open()) return "Could not open the Xbox display. See default.log.";
    auto world = std::make_unique<Play::Sandbox>();
    auto frame = std::make_unique<Play::GameFrame>();
    Play::Diagnostics report = {};
    Play::Trader farmer;
    int offer = 0;
    auto tradeResult = Play::Trader::Ready;
    Panel panel = Panel::Closed;
    bool showControls = true, dirty = true;
    bool shownFrame = false, movementLogged = false;
    INPUT_GAMEPAD last = {};
    auto previous = milliseconds();
    const auto controlsUntil = previous + 14000;
    std::int64_t nextFrame = previous;

    for (;;) {
        const auto now = milliseconds();
        const auto elapsed = now - previous;
        previous = now;
        INPUT_STATE state = {};
        XamInputGetState(0, 0, &state);
        const auto &pad = state.gamepad;
        const std::uint16_t pressed = pad.buttons & ~last.buttons;
        if (pressed & INPUT_GAMEPAD_BACK) {
            xsdk_log_write("play: quit");
            return nullptr;
        }
        const Panel previousPanel = panel;
        if (pressed & INPUT_GAMEPAD_START) {
            panel = panel == Panel::Checks ? Panel::Closed : Panel::Checks;
            if (panel == Panel::Checks) report = diagnostics();
        } else if (panel == Panel::Trade && (pressed & (INPUT_GAMEPAD_B | INPUT_GAMEPAD_X))) {
            panel = Panel::Closed;
        } else if (panel == Panel::Closed && (pressed & INPUT_GAMEPAD_X) && world->nearFarmer()) {
            panel = Panel::Trade;
            tradeResult = Play::Trader::Ready;
            xsdk_log_write("play: opened farmer trading");
        }
        if (panel != previousPanel) {
            dirty = true;
        }

        const auto input = controls(pad, last, pressed);
        last = pad;
        if (panel == Panel::Trade && previousPanel == panel) {
            if (input.select != 0) {
                offer ^= 1;
                tradeResult = Play::Trader::Ready;
                dirty = true;
            }
            if (pressed & INPUT_GAMEPAD_A) {
                tradeResult = farmer.trade(offer);
                if (tradeResult == Play::Trader::Traded)
                    xsdk_log_write("play: farmer trade XP %d rank %d", farmer.experience(), farmer.rank());
                dirty = true;
            }
        }
        if (panel == Panel::Closed && previousPanel == panel) {
            const auto changed = world->update(input, static_cast<float>(elapsed) / 1000.0f);
            if (!movementLogged && changed.moved && (input.strafe != 0.0f || input.forward != 0.0f)) {
                xsdk_log_write("play: controller movement");
                movementLogged = true;
            }
            if (changed.edited) xsdk_log_write("play: %s at %d,%d,%d", changed.placed ? "placed" : "broke",
                changed.cell.x, changed.cell.y, changed.cell.z);
            dirty = dirty || changed.dirty();
        }
        if (showControls && now >= controlsUntil) {
            showControls = false;
            dirty = true;
        }
        if (dirty && now >= nextFrame) {
            const Play::TradePanel trade = {farmer, offer, tradeResult};
            frame->draw(*world, showControls, panel == Panel::Checks ? &report : nullptr,
                panel == Panel::Trade ? &trade : nullptr);
            if (!presenter.show(frame->data())) return "Could not display the next frame. See default.log.";
            if (!shownFrame) {
                xsdk_log_write("play: first sandbox frame");
                shownFrame = true;
            }
            dirty = false;
            nextFrame = now + 33;
        }
        xsdk_thread_sleep(4);
    }
}
}

int main()
{
    xsdk_log_write("play: loading the chunk sandbox");
    const char *failure;
    try {
        failure = play();
    } catch (const std::exception &error) {
        xsdk_log_write("play: sandbox startup exception: %s", error.what());
        failure = "The sandbox could not start. See default.log.";
    } catch (...) {
        failure = "The sandbox stopped with an unexpected error. See default.log.";
    }
    if (failure == nullptr) return 0;
    showError(failure);
    return 1;
}
