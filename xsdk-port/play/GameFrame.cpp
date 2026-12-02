#include "GameFrame.h"
#include "Sandbox.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace Play {
namespace {
struct Color { int r, g, b; };

constexpr std::uint32_t pixel(Color c)
{
    // The Xbox scanout surface stores little-endian ARGB words.
    return (static_cast<std::uint32_t>(c.b) << 24) | (static_cast<std::uint32_t>(c.g) << 16) |
        (static_cast<std::uint32_t>(c.r) << 8) | 0xff;
}

constexpr auto Ink = pixel({26, 40, 42});
constexpr auto White = pixel({237, 238, 216});
constexpr auto Accent = pixel({239, 210, 142});
constexpr auto Success = pixel({159, 211, 149});
constexpr auto Warning = pixel({255, 161, 132});
constexpr float PixelScale = 0.96f / FrameHeight;

float dot(const Vec &a, const Vec &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

struct Sprite {
    float depth = 0.0f, center = 0.0f, top = 0.0f, width = 0.0f, height = 0.0f;
};

Sprite farmerSprite(const Vec &eye, const Vec &look, const Vec &right, const Vec &up)
{
    const Vec relative = {FarmerPosition.x - eye.x, FarmerPosition.y - eye.y, FarmerPosition.z - eye.z};
    const float depth = dot(relative, look);
    if (depth <= 0.25f) return {};
    const float scale = 1.0f / (depth * PixelScale);
    const float feet = FrameHeight * 0.5f - dot(relative, up) * scale;
    return {depth, FrameWidth * 0.5f + dot(relative, right) * scale, feet - 1.82f * scale,
        0.82f * scale, 1.82f * scale};
}

std::uint32_t farmerPixel(const Sprite &sprite, int x, int y, const Hit &terrain)
{
    if (sprite.depth <= 0.0f || (terrain.block != Air && terrain.distance < sprite.depth) ||
        y < sprite.top || y >= sprite.top + sprite.height || fabsf(x - sprite.center) >= sprite.width * 0.5f) return 0;
    const float row = (y - sprite.top) / sprite.height;
    const float horizontal = fabsf(x - sprite.center) / sprite.width;
    if (row < 0.06f) return horizontal < 0.34f ? pixel({205, 164, 92}) : 0;
    if (row < 0.12f) return pixel({167, 119, 63});
    if (row < 0.35f) {
        if (horizontal > 0.31f) return 0;
        if (row > 0.18f && row < 0.22f && horizontal > 0.12f && horizontal < 0.20f) return Ink;
        return pixel({186, 122, 95});
    }
    if (row < 0.78f) {
        if (horizontal > (row < 0.55f ? 0.45f : 0.35f)) return 0;
        if (row > 0.62f && row < 0.69f) return pixel({67, 69, 53});
        return horizontal < 0.12f ? pixel({208, 176, 106}) : pixel({111, 95, 118});
    }
    return horizontal > 0.07f && horizontal < 0.26f ? pixel({72, 68, 61}) : 0;
}

std::string itemName(const char *key)
{
    const char *slash = std::strrchr(key, '/');
    std::string name = slash ? slash + 1 : key;
    std::replace(name.begin(), name.end(), '_', ' ');
    return name;
}

Color blend(Color a, Color b, float amount)
{
    return {a.r + static_cast<int>((b.r - a.r) * amount), a.g + static_cast<int>((b.g - a.g) * amount),
        a.b + static_cast<int>((b.b - a.b) * amount)};
}

Color material(Block block, bool top)
{
    switch (block) {
        case Grass: return top ? Color{110, 161, 81} : Color{147, 110, 73};
        case Soil: return {151, 116, 83};
        case Stone: return {137, 150, 154};
        case Bricks: return {122, 104, 122};
        case Planks: return {194, 149, 91};
        case Bedrock: return {67, 72, 84};
        case Sand: return {210, 186, 130};
        case Log: return top ? Color{166, 127, 79} : Color{112, 82, 58};
        case Leaves: return {79, 132, 89};
        case PaleStone: return {192, 193, 169};
        default: return {155, 167, 171};
    }
}

std::uint32_t hash(std::uint32_t n)
{
    n ^= n >> 16;
    n *= 0x7feb352dU;
    return n ^ (n >> 15);
}

float fractional(float value) { return value - floorf(value); }

Color shade(const Hit &hit, const Vec &eye, const Vec &ray, const Hit &aim)
{
    const float x = fractional(eye.x + ray.x * hit.distance);
    const float y = fractional(eye.y + ray.y * hit.distance);
    const float z = fractional(eye.z + ray.z * hit.distance);
    const float u = hit.normal.x ? z : x;
    const float v = hit.normal.y ? z : y;
    const bool top = hit.normal.y > 0;
    Color base = material(hit.block, top);
    if (hit.block == Grass && !top && y > 0.78f) base = material(Grass, true);

    const unsigned int grain = hash(static_cast<unsigned int>(hit.cell.x) * 613U +
        static_cast<unsigned int>(hit.cell.z) * 239U + static_cast<unsigned int>(hit.cell.y) * 719U +
        static_cast<unsigned int>(u * 12) + static_cast<unsigned int>(v * 12) * 37U) & 31U;
    int speckle = static_cast<int>(grain) - 15;
    if (hit.block == Planks || hit.block == Bricks) {
        const bool seam = (static_cast<int>(v * 20) % 5 == 0) ||
            (hit.block == Bricks && static_cast<int>(u * 12 + ((static_cast<int>(v * 4) & 1) ? 3 : 0)) % 6 == 0);
        if (seam) speckle -= 25;
    }
    const float light = top ? 1.0f : hit.normal.y < 0 ? 0.56f : hit.normal.x ? 0.79f : 0.69f;
    const Color painted = {std::max(0, static_cast<int>((base.r + speckle) * light)),
        std::max(0, static_cast<int>((base.g + speckle) * light)),
        std::max(0, static_cast<int>((base.b + speckle) * light))};
    const bool outline = aim.block != Air && aim.cell == hit.cell && (u < 0.035f || v < 0.035f || u > 0.965f || v > 0.965f);
    const Color fog = {171, 197, 180};
    const Color toned = outline ? blend(painted, {241, 225, 176}, 0.6f) : painted;
    return blend(toned, fog, std::min(0.86f, hit.distance * hit.distance * 0.00036f));
}

Color sky(const Vec &ray)
{
    const float height = std::max(0.0f, std::min(1.0f, ray.y * 1.7f));
    Color color = blend({183, 211, 193}, {69, 133, 157}, height);
    if (ray.y > 0.072f) {
        const float u = ray.x / ray.y * 8.0f + 40.0f;
        const float v = ray.z / ray.y * 4.0f + 38.0f;
        const int cx = static_cast<int>(floorf(u)), cy = static_cast<int>(floorf(v));
        if ((hash(static_cast<std::uint32_t>(cx) * 47U + static_cast<std::uint32_t>(cy) * 157U) & 15U) < 3U)
            color = blend(color, {219, 230, 209}, 0.33f);
    }
    return color;
}

// A compact bitmap for the in-game controls and diagnostic report.
const std::uint8_t Letters[36][7] = {
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14},
    {30,17,17,17,17,17,30}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
    {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14},
    {7,2,2,2,18,18,12}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14},
    {17,17,17,17,17,10,4}, {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
    {6,8,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},
    {14,17,17,15,1,2,12},
};

int rowBits(char c, int row)
{
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    if (c >= 'A' && c <= 'Z') return Letters[c - 'A'][row];
    if (c >= '0' && c <= '9') return Letters[c - '0' + 26][row];
    if (c == '.') return row == 6 ? 4 : 0;
    if (c == '-') return row == 3 ? 14 : 0;
    if (c == '/') return 1 << (row * 4 / 6);
    if (c == ':') return row == 2 || row == 5 ? 4 : 0;
    if (c == '(') return row == 0 || row == 6 ? 2 : 4;
    if (c == ')') return row == 0 || row == 6 ? 8 : 4;
    return 0;
}
}

void GameFrame::rectangle(int x, int y, int width, int height, std::uint32_t color)
{
    for (int row = y; row < y + height; ++row) {
        std::fill_n(pixels.data() + row * FrameWidth + x, width, color);
    }
}

int GameFrame::text(int x, int y, const char *label, std::uint32_t color, int wrapWidth)
{
    int pen = x;
    for (const char *letter = label; *letter != '\0'; ++letter) {
        if (*letter == '\n' || (wrapWidth > 0 && pen + 5 > x + wrapWidth)) {
            y += 9;
            pen = x;
            if (*letter == '\n' || *letter == ' ') continue;
        }
        if (pen + 5 > FrameWidth || y + 7 > FrameHeight) break;
        for (int row = 0; row < 7; ++row) {
            const int bits = rowBits(*letter, row);
            for (int column = 0; column < 5; ++column) {
                if (bits & (16 >> column)) pixels[(y + row) * FrameWidth + pen + column] = color;
            }
        }
        pen += 6;
    }
    return y + 9;
}

void GameFrame::drawTrade(const TradePanel &trade)
{
    rectangle(8, 10, 240, 119, Ink);
    const char *const ranks[] = {"NOVICE", "APPRENTICE", "JOURNEYMAN", "EXPERT", "MASTER"};
    char line[64];
    std::snprintf(line, sizeof(line), "FARMER / %s", ranks[trade.trader.rank()]);
    text(16, 17, line, Accent);
    std::snprintf(line, sizeof(line), "XP %d", trade.trader.experience());
    text(190, 17, line, White);
    rectangle(16, 29, 224, 4, pixel({54, 72, 69}));
    rectangle(16, 29, 224 * trade.trader.rankPercent() / 100, 4, Success);
    text(24, 39, "GIVE", Accent);
    text(143, 39, "GET", Accent);
    for (int slot = 0; slot < 2; ++slot) {
        const Quote offer = trade.trader.quote(slot);
        const int y = 51 + slot * 15;
        if (slot == trade.selected) rectangle(14, y - 2, 228, 12, pixel({52, 73, 69}));
        std::snprintf(line, sizeof(line), "%d %s", offer.required, itemName(offer.input).c_str());
        text(24, y, line, White);
        std::snprintf(line, sizeof(line), "%d %s", offer.supplied, itemName(offer.output).c_str());
        text(143, y, line, White);
    }
    const Quote selected = trade.trader.quote(trade.selected);
    std::snprintf(line, sizeof(line), "YOU HAVE %d   STOCK %d", selected.owned, selected.stock);
    text(16, 83, line, White);
    if (trade.result == Trader::Traded) text(16, 95, "TRADE COMPLETE", Success);
    if (trade.result == Trader::SoldOut) text(16, 95, "OFFER SOLD OUT", Warning);
    if (trade.result == Trader::NeedItems) text(16, 95, "NEED MORE ITEMS", Warning);
    text(16, 113, "A TRADE   LB/RB SELECT   B CLOSE", Accent);
}

void GameFrame::draw(const Sandbox &world, bool showControls, const Diagnostics *diagnostics, const TradePanel *trade)
{
    const Vec eye = world.eye();
    const Vec look = world.forward();
    const Vec right = {cosf(world.yaw()), 0.0f, -sinf(world.yaw())};
    const Vec up = {-sinf(world.yaw()) * sinf(world.pitch()), cosf(world.pitch()),
        -cosf(world.yaw()) * sinf(world.pitch())};
    const Hit aim = world.trace(eye, look, 6.0f);
    const Sprite farmer = farmerSprite(eye, look, right, up);

    for (int y = 0; y < FrameHeight; ++y) {
        const float vertical = (FrameHeight * 0.5f - y - 0.5f) * PixelScale;
        const Vec row = {look.x + up.x * vertical, look.y + up.y * vertical, look.z + up.z * vertical};
        for (int x = 0; x < FrameWidth; ++x) {
            const float horizontal = (x + 0.5f - FrameWidth * 0.5f) * PixelScale;
            const Vec ray = {row.x + right.x * horizontal, row.y, row.z + right.z * horizontal};
            const Hit hit = world.trace(eye, ray, 47.0f);
            const auto portrait = farmerPixel(farmer, x, y, hit);
            pixels[y * FrameWidth + x] = portrait != 0 ? portrait : pixel(hit.block == Air ? sky(ray) : shade(hit, eye, ray, aim));
        }
    }

    constexpr auto ink = pixel({26, 40, 42});
    constexpr auto white = pixel({237, 238, 216});
    constexpr auto accent = pixel({239, 210, 142});
    constexpr auto ok = pixel({159, 211, 149});
    constexpr auto fail = pixel({255, 161, 132});
    rectangle(FrameWidth / 2 - 4, FrameHeight / 2, 9, 1, ink);
    rectangle(FrameWidth / 2, FrameHeight / 2 - 4, 1, 9, ink);
    rectangle(FrameWidth / 2 - 3, FrameHeight / 2, 7, 1, white);
    rectangle(FrameWidth / 2, FrameHeight / 2 - 3, 1, 7, white);

    constexpr int SlotSize = 16;
    constexpr int SlotY = FrameHeight - 22;
    const int barX = FrameWidth / 2 - SlotSize * BuildBlocks.size() / 2;
    for (unsigned int slot = 0; slot < BuildBlocks.size(); ++slot) {
        const int x = barX + slot * SlotSize;
        const Color color = material(BuildBlocks[slot], true);
        rectangle(x, SlotY, 15, 15, slot == world.selection() ? accent : ink);
        rectangle(x + 2, SlotY + 2, 11, 11, ink);
        rectangle(x + 4, SlotY + 4, 7, 7, pixel(color));
        rectangle(x + 4, SlotY + 4, 7, 2, pixel(blend(color, {255, 255, 255}, 0.35f)));
    }

    if (diagnostics != nullptr) {
        rectangle(8, 5, 240, 138, ink);
        text(16, 11, "PORT CHECKS", accent);
        const char *const names[] = {"WORLD AND TRADES", "CLOCK AND FILES / NBT", "TERRAIN", "CHUNK STORAGE"};
        int y = 23;
        for (unsigned int i = 0; i < diagnostics->size(); ++i) {
            text(16, y, names[i], white);
            text(190, y, (*diagnostics)[i] ? "FAIL" : "PASS", (*diagnostics)[i] ? fail : ok);
            y += 9;
            if ((*diagnostics)[i]) y = text(16, y, (*diagnostics)[i], fail, 222);
        }
        text(16, 133, "START  RETURN TO PLAY", accent);
    } else if (trade != nullptr) {
        drawTrade(*trade);
    } else if (showControls) {
        rectangle(8, 8, 217, 28, ink);
        text(12, 11, "STICKS MOVE / LOOK    A JUMP", white);
        text(12, 21, "RT BREAK   LT PLACE   START CHECKS", accent);
    }
    if (diagnostics == nullptr && trade == nullptr && world.nearFarmer()) {
        rectangle(197, 103, 47, 13, Ink);
        text(199, 106, "X TRADE", Accent);
    }
}
}
