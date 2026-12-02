#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

class CompressedTileStorage;

namespace Play {
constexpr int ChunkWidth = 16;
constexpr int ChunkCount = 4;
constexpr int Width = ChunkWidth * ChunkCount;
constexpr int Height = 32;

enum Block : std::uint8_t {
    Air = 0, Stone = 1, Grass = 2, Soil = 3, Bricks = 4, Planks = 5, Bedrock = 7,
    Sand = 12, Log = 17, Leaves = 18, PaleStone = 24,
};
constexpr std::array<Block, 4> BuildBlocks = {{Planks, Bricks, PaleStone, Grass}};

struct Vec {
    float x, y, z;
};
constexpr Vec FarmerPosition = {33.0f, 9.0f, 32.4f};

struct Cell {
    int x, y, z;
};

inline bool operator==(const Cell &a, const Cell &b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

struct Hit {
    Cell cell = {};
    Cell normal = {};
    float distance = 0.0f;
    Block block = Air;
};

struct Controls {
    float strafe = 0.0f, forward = 0.0f, turn = 0.0f, look = 0.0f;
    bool jump = false, breakBlock = false, placeBlock = false, respawn = false;
    int select = 0;
};

struct Changes {
    bool moved = false, looked = false, selected = false;
    bool edited = false, placed = false;
    Cell cell = {};

    bool dirty() const { return moved || looked || selected || edited; }
};

class Sandbox {
public:
    Sandbox();
    ~Sandbox();

    Changes update(const Controls &controls, float seconds);
    Hit trace(const Vec &start, const Vec &direction, float reach) const;
    Vec eye() const;
    Vec forward() const;
    bool nearFarmer() const;
    float yaw() const { return yawAngle; }
    float pitch() const { return pitchAngle; }
    unsigned int selection() const { return selectedSlot; }

    Block block(int x, int y, int z) const
    {
        if (static_cast<unsigned int>(x) >= Width || static_cast<unsigned int>(y) >= Height ||
            static_cast<unsigned int>(z) >= Width) return Air;
        return static_cast<Block>(tiles[(y * Width + z) * Width + x]);
    }

private:
    void generate();
    void resetPlayer();
    bool collides(const Vec &feet) const;
    bool intersectsPlayer(const Cell &cell) const;
    void writeBlock(const Cell &cell, Block block);

    // This dense snapshot lets the renderer sample tiles without taking a chunk lock per ray step.
    std::vector<std::uint8_t> tiles;
    std::array<std::unique_ptr<CompressedTileStorage>, ChunkCount * ChunkCount> chunks;
    Vec player = {};
    float verticalSpeed = 0.0f;
    float yawAngle = 0.0f;
    float pitchAngle = 0.0f;
    unsigned int selectedSlot = 0;
};
}
