#include "workstations.h"

#include <stddef.h>

// Stock TU75 block IDs and their legacy profession/career pairs.
static const Workstation workstations[] = {
    [170] = {170, 0, 1}, // Hay bale, farmer
    [ 54] = { 54, 0, 2}, // Chest, fisherman
    [ 25] = { 25, 0, 3}, // Note block, shepherd
    [131] = {131, 0, 4}, // Tripwire hook, fletcher
    [ 47] = { 47, 1, 1}, // Bookshelf, librarian
    [ 58] = { 58, 1, 2}, // Crafting table, cartographer
    [117] = {117, 2, 1}, // Brewing stand, cleric
    [ 61] = { 61, 3, 1}, // Furnace, armorer
    [ 62] = { 62, 3, 1}, // Lit furnace, armorer
    [145] = {145, 3, 2}, // Anvil, weaponsmith
    [ 42] = { 42, 3, 3}, // Iron block, toolsmith
    [173] = {173, 4, 1}, // Coal block, butcher
    [118] = {118, 4, 2}, // Cauldron, leatherworker
};

const Workstation *tu75_find_workstation(void *world, BlockPos origin, HasBlockChunk has_chunk, ReadBlockId read)
{
    enum { Radius = 4, Height = 2 };
    if (origin.y < 0 || origin.y >= 256) return NULL;
    const Workstation *nearest = NULL;
    int best = Radius * Radius + 1;

    for (int dx = -Radius; dx <= Radius; ++dx) {
        for (int dz = -Radius; dz <= Radius; ++dz) {
            const int horizontal = dx * dx + dz * dz;
            if (horizontal >= best) continue;

            BlockPos pos = {origin.x + dx, origin.y, origin.z + dz};
            if (!has_chunk(world, &pos)) continue;
            for (int dy = -Height; dy <= Height; ++dy) {
                const int distance = horizontal + dy * dy;
                pos.y = origin.y + dy;
                if (distance >= best || pos.y < 0 || pos.y >= 256) continue;

                const int id = read(world, pos.x, pos.y, pos.z);
                if ((unsigned)id >= sizeof workstations / sizeof workstations[0] || !workstations[id].career) continue;
                nearest = &workstations[id];
                best = distance;
            }
        }
    }
    return nearest;
}
