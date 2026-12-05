#include "breeding.h"
#include "native.h"
#include "workstations.h"

enum {
    BreedContinue = 0x8243677C,
    BreedStart = 0x8243B750,
    BreedBirth = 0x824369B8,
    StockBirth = 0x8242F7C0,
    RoomStub = 0x82C0BB40,
    BirthStub = 0x82C0BB50,
    BreedTimerReady = 0x825D0918,
    HasChunkAt = 0x8240A6C0,
    GetBlockId = 0x8240BCB0,
    GetBlockData = 0x8240BFB0,
};

enum {
    GoalVillager = 0x08,
    GoalVillage = 0x1C,
    VillageCenter = 0x20,
    VillageTick = 0x34,
    VillagePopulation = 0x38,
    BedBlock = 26,
    BedHead = 8,
    BedOccupied = 4,
    ScanRadius = 16,
    ScanHeight = 5,
    ScanInterval = 40,
    PopulationInterval = 20,
};

typedef struct {
    void *world;
    const void *village;
    BlockPos center;
    unsigned scan_tick, birth_tick;
    int beds, reserved_population;
} BedCount;

static BedCount counts[8];
static unsigned next_count;

static bool usable_bed(void *world, BlockPos foot)
{
    static const int8_t dx[] = {0, -1, 0, 1};
    static const int8_t dz[] = {1, 0, -1, 0};
    const ReadBlockId id = (ReadBlockId)(uintptr_t)GetBlockId;
    const ReadBlockId data = (ReadBlockId)(uintptr_t)GetBlockData;
    const int facing = data(world, foot.x, foot.y, foot.z);
    if ((unsigned)facing >= BedOccupied) return false;
    const BlockPos head = {foot.x + dx[facing], foot.y, foot.z + dz[facing]};
    if (!((HasBlockChunk)(uintptr_t)HasChunkAt)(world, &head) ||
        id(world, head.x, head.y, head.z) != BedBlock ||
        data(world, head.x, head.y, head.z) != (BedHead | facing)) return false;
    for (int height = 1; height <= 2; ++height) {
        if (id(world, foot.x, foot.y + height, foot.z) ||
            id(world, head.x, head.y + height, head.z)) return false;
    }
    return true;
}

static int scan_beds(void *world, BlockPos center)
{
    const int bottom = center.y < ScanHeight ? 0 : center.y - ScanHeight;
    const int top = center.y + ScanHeight < 253 ? center.y + ScanHeight : 253;
    int beds = 0;
    for (int x = center.x - ScanRadius; x <= center.x + ScanRadius; ++x) {
        for (int z = center.z - ScanRadius; z <= center.z + ScanRadius; ++z) {
            BlockPos foot = {x, bottom, z};
            if (!((HasBlockChunk)(uintptr_t)HasChunkAt)(world, &foot)) continue;
            for (; foot.y <= top; ++foot.y) {
                if (((ReadBlockId)(uintptr_t)GetBlockId)(world, x, foot.y, z) == BedBlock &&
                    usable_bed(world, foot)) ++beds;
            }
        }
    }
    return beds;
}

static bool room_for_child(void *goal, bool reserve)
{
    const void *villager = pointer_at(goal, GoalVillager);
    if (!villager || !tu75_server_villager(villager)) return false;
    void *world = pointer_at(villager, EntityLevel);
    const GameSharedPtr weak = {pointer_at(goal, GoalVillage), pointer_at(goal, GoalVillage + 4)};
    GameSharedPtr held = {0};
    tu75_retain_shared(&held, &weak);

    bool room = false;
    const void *village = held.object;
    if (village && ((bool (*)(const void *))(uintptr_t)BreedTimerReady)(village)) {
        const BlockPos center = *(const BlockPos *)((const uint8_t *)village + VillageCenter);
        const unsigned tick = (unsigned)int_at(village, VillageTick);
        BedCount *count = NULL;
        for (size_t i = 0; i < sizeof counts / sizeof counts[0]; ++i) {
            if (counts[i].village == village && counts[i].world == world &&
                counts[i].center.x == center.x && counts[i].center.y == center.y &&
                counts[i].center.z == center.z) {
                count = &counts[i];
                break;
            }
        }
        if (!count) {
            count = &counts[next_count++ % (sizeof counts / sizeof counts[0])];
            *count = (BedCount){world, village, center, tick - ScanInterval, 0, 0, 0};
        }
        // Check again at birth so a bed removed during courtship never counts.
        if (reserve || tick - count->scan_tick >= ScanInterval) {
            count->beds = scan_beds(world, center);
            count->scan_tick = tick;
        }
        int population = int_at(village, VillagePopulation);
        // The native population census can lag a birth by twenty ticks.
        if (tick - count->birth_tick >= PopulationInterval) count->reserved_population = 0;
        if (population < count->reserved_population) population = count->reserved_population;
        room = population < count->beds;
        if (room && reserve) {
            count->birth_tick = tick;
            count->reserved_population = population + 1;
        }
    }
    tu75_release_shared(held);
    return room;
}

static bool check_beds(void *goal)
{
    return room_for_child(goal, false);
}

static void breed_with_bed(void *goal)
{
    if (room_for_child(goal, true)) ((void (*)(void *))(uintptr_t)StockBirth)(goal);
}

static bool write_stub(HANDLE title, uintptr_t address, uint32_t hook)
{
    const uint32_t code[] = {
        0x3D800000 | (hook >> 16), 0x618C0000 | (hook & 0xFFFF),
        0x7D8903A6, 0x4E800420,
    };
    return tu75_write_trampoline(title, address, code, sizeof code / sizeof code[0]);
}

bool tu75_install_bed_breeding(HANDLE title)
{
    static const uint32_t has_chunk[] = {0x81640004, 0x556A002E, 0x2B0A0000, 0x419A000C};
    static const uint32_t block_id[] = {0x7D8802A6, 0x487829C9, 0x9421FF90, 0x54AB002E};
    static const uint32_t block_data[] = {0x7D8802A6, 0x487826C9, 0x9421FF90, 0x54AB002E};
    static const uint32_t timer[] = {0x8163003C, 0x2F0B0000, 0x419A0018, 0x81430034};
    static const uint32_t stock_birth[] = {0x7D8802A6, 0x4875EE9D, 0x9421FF30, 0x3BA00000};
    static const struct {
        uintptr_t call, stub;
        uint32_t original[3];
    } patches[] = {
        {BreedContinue, RoomStub, {0x7FE3FB78, 0x4BFF8F4D, 0x546B063E}},
        {BreedStart, RoomStub, {0x7FC3F378, 0x4BFF3F79, 0x546B063E}},
        {BreedBirth, BirthStub, {0x7FA3EB78, 0x4BFF8E09, 0x807D0008}},
    };
    if (!tu75_matches(HasChunkAt, has_chunk, 4) || !tu75_matches(GetBlockId, block_id, 4) ||
        !tu75_matches(GetBlockData, block_data, 4) || !tu75_matches(BreedTimerReady, timer, 4) ||
        !tu75_matches(StockBirth, stock_birth, 4)) return false;
    const size_t count = sizeof patches / sizeof patches[0];
    for (size_t i = 0; i < count; ++i) {
        if (*XexExecutableModuleHandle != title ||
            !tu75_matches(patches[i].call - 4, patches[i].original, 3)) return false;
    }
    if (!write_stub(title, RoomStub, (uintptr_t)check_beds) ||
        !write_stub(title, BirthStub, (uintptr_t)breed_with_bed)) return false;
    for (size_t i = 0; i < count; ++i) {
        if (*XexExecutableModuleHandle != title) return false;
        const uintptr_t call = patches[i].call;
        const uint32_t branch = tu75_branch(call, patches[i].stub, true);
        if (tu75_matches(call, &patches[i].original[1], 1)) {
            tu75_write_instruction(call, branch);
            if (tu75_matches(call, &branch, 1)) continue;
        }
        while (i && *XexExecutableModuleHandle == title) {
            --i;
            const uint32_t applied = tu75_branch(patches[i].call, patches[i].stub, true);
            if (tu75_matches(patches[i].call, &applied, 1)) {
                tu75_write_instruction(patches[i].call, patches[i].original[1]);
            }
        }
        return false;
    }
    return true;
}
