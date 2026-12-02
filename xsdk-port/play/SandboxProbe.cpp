#include "GameFrame.h"
#include "Sandbox.h"

#include <algorithm>
#include <cstring>

const char *checkSandboxCode()
{
    auto world = std::make_unique<Play::Sandbox>();
    const auto spawn = world->eye();
    if (!world->nearFarmer()) return "The farmer is out of reach at spawn";
    const auto target = world->trace(spawn, world->forward(), 6.0f);
    if (target.block != Play::PaleStone) return "The sandbox's spawn view misses the arch";

    auto frame = std::make_unique<Play::GameFrame>();
    frame->draw(*world, false);
    const auto frameEnd = frame->data() + Play::FrameWidth * Play::FrameHeight;
    const std::vector<std::uint32_t> initial(frame->data(), frameEnd);

    Play::Controls controls;
    controls.placeBlock = true;
    const auto placed = world->update(controls, 0.016f);
    if (!placed.edited || !placed.placed || world->block(placed.cell.x, placed.cell.y, placed.cell.z) != Play::Planks)
        return "The sandbox failed to place a block";
    frame->draw(*world, false);
    if (std::equal(initial.begin(), initial.end(), frame->data())) return "The sandbox image did not show the placement";

    controls = {};
    controls.breakBlock = true;
    const auto broken = world->update(controls, 0.016f);
    if (!broken.edited || broken.placed || !(broken.cell == placed.cell) ||
        world->block(broken.cell.x, broken.cell.y, broken.cell.z) != Play::Air) return "The sandbox failed to break a block";

    controls = {};
    controls.forward = 1.0f;
    for (int i = 0; i < 150; ++i) world->update(controls, 0.016f);
    if (world->eye().z <= spawn.z + 1.0f || world->eye().z >= 34.0f) return "Walking ignores the arch collision";

    controls = {};
    controls.jump = true;
    const float beforeJump = world->eye().y;
    world->update(controls, 0.016f);
    if (world->eye().y <= beforeJump) return "The player could not jump from the ground";

    Play::Trader farmer;
    const auto first = farmer.quote(0);
    for (int i = 0; i < 4; ++i) {
        if (farmer.trade(0) != Play::Trader::Traded) return "The farmer could not exchange wheat";
        if (i < 3 && (farmer.quote(0).owned != first.owned - (i + 1) * first.required ||
            farmer.quote(0).stock != first.stock - i - 1)) return "Trading did not consume items and stock";
    }
    if (farmer.rank() != 1 || farmer.experience() != 8 || std::strcmp(farmer.quote(0).input, "lce:item/potato") != 0)
        return "The next farmer tier did not unlock";

    const Play::TradePanel trade = {farmer, 0, Play::Trader::Traded};
    frame->draw(*world, false, nullptr, &trade);
    return nullptr;
}
