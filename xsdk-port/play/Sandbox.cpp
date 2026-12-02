#include "stdafx.h"
#include "ArrayWithLength.h"
#include "CompressedTileStorage.h"
#include "PerlinNoise.h"
#include "Random.h"
#include "Sandbox.h"

#include <cmath>
#include <limits>

namespace Play {
namespace {
constexpr int ChunkHeight = 128;
constexpr float BodyRadius = 0.28f;
constexpr float BodyHeight = 1.75f;
constexpr float EyeHeight = 1.55f;
constexpr float Pi = 3.141592654f;
constexpr float Reach = 6.0f;

int index(int x, int y, int z) { return (y * Width + z) * Width + x; }

bool inside(const Cell &cell)
{
    return static_cast<unsigned int>(cell.x) < Width && static_cast<unsigned int>(cell.y) < Height &&
        static_cast<unsigned int>(cell.z) < Width;
}

int floorCell(float position) { return static_cast<int>(floorf(position)); }

struct RayStep {
    int cell, direction;
    float next, stride;
};

RayStep rayStep(float origin, float direction)
{
    const int cell = floorCell(origin);
    if (fabsf(direction) < 0.000001f) {
        const float infinity = std::numeric_limits<float>::infinity();
        return {cell, 0, infinity, infinity};
    }
    const int sign = direction > 0.0f ? 1 : -1;
    const float boundary = static_cast<float>(cell + (sign > 0));
    return {cell, sign, (boundary - origin) / direction, fabsf(1.0f / direction)};
}
}

Sandbox::Sandbox() : tiles(Width * Width * Height, Air)
{
    generate();
    resetPlayer();
}

Sandbox::~Sandbox() = default;

void Sandbox::generate()
{
    Random seed(8675309);
    PerlinNoise terrain(&seed, 4);
    std::array<int, Width * Width> surface = {};
    for (int z = 0; z < Width; ++z) {
        for (int x = 0; x < Width; ++x) {
            const double broad = terrain.getValue(x * 0.057, z * 0.057);
            const double fine = terrain.getValue(x * 0.19 + 41.0, z * 0.19 - 14.0);
            int top = static_cast<int>(9.0 + broad * 1.35 + fine * 0.38);
            top = std::max(5, std::min(16, top));
            if (x >= 27 && x <= 37 && z >= 24 && z <= 38) top = 8;
            surface[z * Width + x] = top;

            tiles[index(x, 0, z)] = Bedrock;
            for (int y = 1; y <= top; ++y) {
                tiles[index(x, y, z)] = y == top ? (top < 7 ? Sand : Grass) : (y >= top - 2 ? Soil : Stone);
            }
        }
    }

    for (int z = 5; z < Width - 6; z += 7) {
        for (int x = 5; x < Width - 6; x += 7) {
            const int tx = x + seed.nextInt(4), tz = z + seed.nextInt(4);
            if ((tx >= 25 && tx <= 39 && tz >= 23 && tz <= 40) || seed.nextInt(3) == 0) continue;
            const int top = surface[tz * Width + tx];
            if (top < 7) continue;
            const int crown = top + 4 + seed.nextInt(2);
            for (int cy = crown - 2; cy <= crown + 1; ++cy) {
                const int radius = cy == crown + 1 ? 1 : 2;
                for (int dz = -radius; dz <= radius; ++dz) {
                    for (int dx = -radius; dx <= radius; ++dx) {
                        if (abs(dx) + abs(dz) <= radius + 1) tiles[index(tx + dx, cy, tz + dz)] = Leaves;
                    }
                }
            }
            for (int y = top + 1; y <= crown; ++y) tiles[index(tx, y, tz)] = Log;
        }
    }

    // A small arch gives the player a landmark and a target within reach at spawn.
    for (int x : {31, 35}) {
        for (int y = 9; y <= 12; ++y) tiles[index(x, y, 34)] = PaleStone;
    }
    for (int x = 31; x <= 35; ++x) tiles[index(x, 13, 34)] = Bricks;
    for (int z = 29; z <= 38; ++z) {
        tiles[index(32, 8, z)] = Sand;
        tiles[index(33, 8, z)] = Sand;
        tiles[index(34, 8, z)] = Sand;
    }

    std::vector<byte> raw(ChunkWidth * ChunkWidth * ChunkHeight, Air);
    for (int cz = 0; cz < ChunkCount; ++cz) {
        for (int cx = 0; cx < ChunkCount; ++cx) {
            for (int x = 0; x < ChunkWidth; ++x) {
                for (int z = 0; z < ChunkWidth; ++z) {
                    for (int y = 0; y < Height; ++y) {
                        raw[(x * ChunkWidth + z) * ChunkHeight + y] = block(cx * ChunkWidth + x, y, cz * ChunkWidth + z);
                    }
                }
            }
            auto chunk = std::make_unique<CompressedTileStorage>(true);
            chunk->setData(byteArray(raw.data(), raw.size()), 0);
            chunks[cz * ChunkCount + cx] = std::move(chunk);
        }
    }
}

void Sandbox::resetPlayer()
{
    player = {31.5f, 9.01f, 29.5f};
    verticalSpeed = yawAngle = 0.0f;
    pitchAngle = -0.085f;
}

Vec Sandbox::eye() const { return {player.x, player.y + EyeHeight, player.z}; }

bool Sandbox::nearFarmer() const
{
    const float x = player.x - FarmerPosition.x, z = player.z - FarmerPosition.z;
    return x * x + z * z < 16.0f && fabsf(player.y - FarmerPosition.y) < 2.5f;
}

Vec Sandbox::forward() const
{
    const float horizontal = cosf(pitchAngle);
    return {sinf(yawAngle) * horizontal, sinf(pitchAngle), cosf(yawAngle) * horizontal};
}

bool Sandbox::collides(const Vec &feet) const
{
    if (feet.x - BodyRadius < 0 || feet.x + BodyRadius >= Width || feet.z - BodyRadius < 0 ||
        feet.z + BodyRadius >= Width || feet.y < 0) return true;
    const int maxY = floorCell(feet.y + BodyHeight);
    const int maxX = floorCell(feet.x + BodyRadius);
    const int maxZ = floorCell(feet.z + BodyRadius);
    for (int y = floorCell(feet.y); y <= maxY; ++y) {
        for (int z = floorCell(feet.z - BodyRadius); z <= maxZ; ++z) {
            for (int x = floorCell(feet.x - BodyRadius); x <= maxX; ++x) {
                if (block(x, y, z) != Air) return true;
            }
        }
    }
    return false;
}

bool Sandbox::intersectsPlayer(const Cell &cell) const
{
    return player.x + BodyRadius > cell.x && player.x - BodyRadius < cell.x + 1 &&
        player.y + BodyHeight > cell.y && player.y < cell.y + 1 &&
        player.z + BodyRadius > cell.z && player.z - BodyRadius < cell.z + 1;
}

void Sandbox::writeBlock(const Cell &cell, Block value)
{
    const int chunk = (cell.z / ChunkWidth) * ChunkCount + cell.x / ChunkWidth;
    chunks[chunk]->set(cell.x % ChunkWidth, cell.y, cell.z % ChunkWidth, value);
    tiles[index(cell.x, cell.y, cell.z)] = static_cast<std::uint8_t>(chunks[chunk]->get(cell.x % ChunkWidth, cell.y, cell.z % ChunkWidth));
}

Hit Sandbox::trace(const Vec &start, const Vec &direction, float reach) const
{
    RayStep axes[] = {rayStep(start.x, direction.x), rayStep(start.y, direction.y), rayStep(start.z, direction.z)};
    float distance = 0.0f;
    int face = -1;
    while (distance <= reach) {
        const Cell cell = {axes[0].cell, axes[1].cell, axes[2].cell};
        if (static_cast<unsigned int>(cell.x) >= Width || static_cast<unsigned int>(cell.z) >= Width ||
            cell.y < 0 || (cell.y >= Height && direction.y >= 0.0f)) break;
        const Block value = block(cell.x, cell.y, cell.z);
        if (value != Air) {
            const Cell normal = {face == 0 ? -axes[0].direction : 0,
                face == 1 ? -axes[1].direction : 0, face == 2 ? -axes[2].direction : 0};
            return {cell, normal, distance, value};
        }
        face = axes[0].next <= axes[1].next ? 0 : 1;
        if (axes[2].next < axes[face].next) face = 2;
        RayStep &axis = axes[face];
        distance = axis.next;
        axis.cell += axis.direction;
        axis.next += axis.stride;
    }
    return {};
}

Changes Sandbox::update(const Controls &input, float seconds)
{
    Changes changes;
    if (input.respawn) {
        resetPlayer();
        changes.moved = changes.looked = true;
    }
    if (input.select) {
        selectedSlot = (selectedSlot + BuildBlocks.size() + input.select) % BuildBlocks.size();
        changes.selected = true;
    }

    seconds = std::max(0.0f, std::min(0.05f, seconds));
    if (input.turn != 0.0f || input.look != 0.0f) {
        yawAngle = remainderf(yawAngle + input.turn * 2.25f * seconds, 2.0f * Pi);
        pitchAngle = std::max(-1.45f, std::min(1.45f, pitchAngle + input.look * 1.75f * seconds));
        changes.looked = true;
    }

    const float speed = 4.3f * seconds;
    const float magnitude = sqrtf(input.strafe * input.strafe + input.forward * input.forward);
    const float scale = speed / std::max(1.0f, magnitude);
    const float sine = sinf(yawAngle), cosine = cosf(yawAngle);
    const Vec previous = player;
    Vec next = player;
    next.x += (input.strafe * cosine + input.forward * sine) * scale;
    if (!collides(next)) player.x = next.x;
    next = player;
    next.z += (input.forward * cosine - input.strafe * sine) * scale;
    if (!collides(next)) player.z = next.z;

    const Vec below = {player.x, player.y - 0.05f, player.z};
    if (input.jump && collides(below)) verticalSpeed = 6.5f;
    verticalSpeed = std::max(-13.0f, verticalSpeed - 18.0f * seconds);
    next = player;
    next.y += verticalSpeed * seconds;
    if (collides(next)) verticalSpeed = 0.0f;
    else player.y = next.y;
    changes.moved = changes.moved || player.x != previous.x || player.y != previous.y || player.z != previous.z;

    if (!input.breakBlock && !input.placeBlock) return changes;
    const Hit hit = trace(eye(), forward(), Reach);
    if (hit.block == Air) return changes;
    if (input.breakBlock && hit.block != Bedrock) {
        writeBlock(hit.cell, Air);
        changes.edited = true;
        changes.cell = hit.cell;
    } else if (input.placeBlock) {
        const Cell location = {hit.cell.x + hit.normal.x, hit.cell.y + hit.normal.y, hit.cell.z + hit.normal.z};
        if (inside(location) && block(location.x, location.y, location.z) == Air && !intersectsPlayer(location)) {
            writeBlock(location, BuildBlocks[selectedSlot]);
            changes.edited = changes.placed = true;
            changes.cell = location;
        }
    }
    return changes;
}
}
