#pragma once

#include <array>
#include <cstdint>

#include "Trader.h"

namespace Play {
class Sandbox;
constexpr int FrameWidth = 256;
constexpr int FrameHeight = 144;
using Diagnostics = std::array<const char *, 4>;

struct TradePanel {
    const Trader &trader;
    int selected;
    Trader::Result result;
};

class GameFrame {
public:
    void draw(const Sandbox &world, bool showControls, const Diagnostics *diagnostics = nullptr,
        const TradePanel *trade = nullptr);
    const std::uint32_t *data() const { return pixels.data(); }

private:
    void rectangle(int x, int y, int width, int height, std::uint32_t color);
    int text(int x, int y, const char *label, std::uint32_t color, int wrapWidth = 0);
    void drawTrade(const TradePanel &trade);

    std::array<std::uint32_t, FrameWidth * FrameHeight> pixels;
};
}
