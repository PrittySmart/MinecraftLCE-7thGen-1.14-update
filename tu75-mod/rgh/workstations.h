#ifndef TU75_WORKSTATIONS_H
#define TU75_WORKSTATIONS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int x, y, z;
} BlockPos;

typedef struct {
    uint8_t block;
    uint8_t profession;
    uint8_t career;
} Workstation;

typedef bool (*HasBlockChunk)(void *world, const BlockPos *pos);
typedef int (*ReadBlockId)(void *world, int x, int y, int z);

const Workstation *tu75_find_workstation(void *world, BlockPos origin, HasBlockChunk has_chunk, ReadBlockId read);

#endif
