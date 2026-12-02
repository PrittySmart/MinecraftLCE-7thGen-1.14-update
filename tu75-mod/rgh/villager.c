#include "villager.h"
#include "native.h"
#include "workstations.h"

enum {
    MobStepSlot = VillagerVtable + 0x670,
    FinalizeSpawnSlot = VillagerVtable + 0x698,
    BreedOffspringSlot = VillagerVtable + 0x6F4,
    StockMobStep = 0x8261A340,
    StockFinalizeSpawn = 0x82610558,
    StockBreedOffspring = 0x82600550,
    SpawnOffersCall = 0x8260053C,
    IdleOffersCall = 0x8261A53C,
    RerollCareerBranch = 0x825FF3BC,
    BlockPosition = 0x8223FC90,
    HasChunkAt = 0x8240A6C0,
    GetBlockId = 0x8240BCB0,
};

typedef void (*ReadPosition)(BlockPos *out, const GameSharedPtr *entity);
typedef void *(*FinalizeSpawn)(void *villager, void *difficulty, void *group, void *tag);

extern void *tu75_finalize_spawn(void *villager, void *difficulty, void *group, void *tag);

static void mark_egg_nitwit(void *villager)
{
    if (!tu75_server_villager(villager)) return;
    const int profession = tu75_villager_profession(villager);
    if (profession >= 0 && tu75_set_career(villager, profession - profession % ProfessionCount + Nitwit, 0)) {
        tu75_replace_offers(villager, NULL);
        write_int(villager, VillageTickCountdown, 20);
    }
}

void *tu75_finish_spawn(void *villager, void *difficulty, void *group, void *tag,
    uintptr_t origin, uintptr_t wrapper_origin)
{
    void *result = ((FinalizeSpawn)(uintptr_t)StockFinalizeSpawn)(villager, difficulty, group, tag);

    // Direct egg use, dispenser use, or the egg item's two calls through its
    // common spawn wrapper. The wrapper also serves non-egg spawns.
    const bool spawned_by_egg = origin == 0x82589970 || origin == 0x828B2014 ||
        (origin == 0x82586F08 && (wrapper_origin == 0x82589AC8 || wrapper_origin == 0x8258A07C));
    if (spawned_by_egg) mark_egg_nitwit(villager);
    return result;
}

// TU75 saves the caller's link register at old SP - 8. Only walk the two
// stock spawn frames we have identified by their return addresses.
__asm__(
    ".text\n"
    ".globl tu75_finalize_spawn\n"
    "tu75_finalize_spawn:\n"
    "li 7,0\n"
    "li 8,0\n"
    "mflr 9\n"
    "lis 10,0x8258\n"
    "ori 10,10,0x0fe4\n"
    "cmpw 9,10\n"
    "bne 1f\n"
    "lwz 11,0(1)\n"
    "lwz 7,-8(11)\n"
    "lis 10,0x8258\n"
    "ori 10,10,0x6f08\n"
    "cmpw 7,10\n"
    "bne 1f\n"
    "lwz 11,0(11)\n"
    "lwz 8,-8(11)\n"
    "1: b tu75_finish_spawn\n"
);

static GameSharedPtr *egg_offspring(GameSharedPtr *out, void *parent, GameSharedPtr *partner)
{
    const uintptr_t caller = (uintptr_t)__builtin_return_address(0);
    typedef GameSharedPtr *(*BreedOffspring)(GameSharedPtr *, void *, GameSharedPtr *);
    GameSharedPtr *result = ((BreedOffspring)(uintptr_t)StockBreedOffspring)(out, parent, partner);
    // Using an egg on an adult calls the breeding factory before setting the baby's age.
    if (caller == 0x822161C0 && out->object) mark_egg_nitwit(out->object);
    return result;
}

static void choose_workstation(void *villager)
{
    if (pointer_at(villager, TradingPlayer) || ((bool (*)(void *))(uintptr_t)IsBaby)(villager)) return;

    const int raw_profession = tu75_villager_profession(villager);
    if (raw_profession < 0) return;
    const MerchantOffers *offers = pointer_at(villager, Offers);
    if (offers && (raw_profession % ProfessionCount != Nitwit || offers->first != offers->last)) return;

    void *world = pointer_at(villager, EntityLevel);
    const GameSharedPtr entity = {villager, NULL};
    BlockPos origin;
    ((ReadPosition)(uintptr_t)BlockPosition)(&origin, &entity);
    const Workstation *job = tu75_find_workstation(world, origin,
        (HasBlockChunk)(uintptr_t)HasChunkAt, (ReadBlockId)(uintptr_t)GetBlockId);
    if (!job || !tu75_career_levels(job->profession, job->career)) return;

    const int new_profession = raw_profession - raw_profession % ProfessionCount + job->profession;
    if (new_profession == raw_profession && tu75_villager_career(villager) == job->career) return;
    if (tu75_set_career(villager, new_profession, job->career) && offers) {
        tu75_replace_offers(villager, NULL);
    }
}

static void workstation_mob_step(void *villager)
{
    if (int_at(villager, VillageTickCountdown) <= 1 && tu75_server_villager(villager)) choose_workstation(villager);
    ((void (*)(void *))(uintptr_t)StockMobStep)(villager);
}

bool tu75_install_workstations(HANDLE title)
{
    static const uint32_t mob_steps[] = {0x825D3758, 0x82472E98, StockMobStep, 0x82455640, 0x82455648};
    static const uint32_t spawn[] = {0x7FE3FB78, 0x4BFFEDDD, 0x7F63DB78};
    static const uint32_t idle[] = {0x409A000C, 0x7FE3FB78, 0x4BFE4DDD, 0x93810058};
    static const uint32_t reroll[] = {0x419A0018, 0x817F07A8, 0x2F0B0000, 0x419A000C, 0x396B0001};
    static const uint32_t position[] = {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FFA0};
    static const uint32_t baby[] = {0x7D8802A6, 0x9181FFF8, 0x9421FFA0, 0x81630000};
    static const uint32_t block_id[] = {0x7D8802A6, 0x487829C9, 0x9421FF90, 0x54AB002E};
    static const uint32_t has_chunk[] = {0x81640004, 0x556A002E, 0x2B0A0000, 0x419A000C};
    static const uint32_t set_data[] = {0x7D8802A6, 0x4896A1DD, 0x9421FF80, 0x81640000};
    static const uint32_t spawn_frame[] = {0x7D8802A6, 0x4860D981, 0xDBA1FF98, 0xDBC1FFA0, 0xDBE1FFA8, 0x9421FEF0};
    static const uint32_t wrapper_frame[] = {0x7D8802A6, 0x48607785, 0x9421FF70};
    static const uint32_t spawn_dispatch[] = {0x817D0698, 0x7C641B78, 0x7FE3FB78, 0x38A00000, 0x7EE6BB78, 0x7D6903A6, 0x4E800421};
    static const uint32_t offspring_dispatch[] = {0x817D06F4, 0x7C651B78, 0x7FE4FB78, 0x38610060, 0x7D6903A6, 0x4E800421};
    static const uint32_t finalize_slot[] = {StockFinalizeSpawn};
    static const uint32_t offspring_slot[] = {StockBreedOffspring};
    if (!tu75_matches(MobStepSlot - 8, mob_steps, 5) ||
        !tu75_matches(FinalizeSpawnSlot, finalize_slot, 1) ||
        !tu75_matches(BreedOffspringSlot, offspring_slot, 1) ||
        !tu75_matches(SpawnOffersCall - 4, spawn, 3) ||
        !tu75_matches(IdleOffersCall - 8, idle, 4) ||
        !tu75_matches(BlockPosition, position, 4) || !tu75_matches(IsBaby, baby, 4) ||
        !tu75_matches(RerollCareerBranch - 12, reroll, 5) || !tu75_matches(GetBlockId, block_id, 4) ||
        !tu75_matches(HasChunkAt, has_chunk, 4) || !tu75_matches(SetSynchedInt, set_data, 4) ||
        !tu75_matches(0x82580CE0, spawn_frame, 6) || !tu75_matches(0x82586EF0, wrapper_frame, 3) ||
        !tu75_matches(0x82580FC8, spawn_dispatch, 7) ||
        !tu75_matches(0x822161A8, offspring_dispatch, 6) ||
        *XexExecutableModuleHandle != title) return false;

    typedef struct {
        uintptr_t address;
        uint32_t original;
        uint32_t patched;
    } Patch;
    const uint32_t nop = 0x60000000;
    const Patch patches[] = {
        {RerollCareerBranch, reroll[3], nop},
        {IdleOffersCall, idle[2], nop},
        {SpawnOffersCall, spawn[1], nop},
        {FinalizeSpawnSlot, StockFinalizeSpawn, (uintptr_t)tu75_finalize_spawn},
        {BreedOffspringSlot, StockBreedOffspring, (uintptr_t)egg_offspring},
        {MobStepSlot, StockMobStep, (uintptr_t)workstation_mob_step},
    };

    for (size_t i = 0; i < sizeof patches / sizeof patches[0]; ++i) {
        const Patch *patch = &patches[i];
        if (*XexExecutableModuleHandle != title) return false;
        if (tu75_matches(patch->address, &patch->original, 1)) {
            tu75_write_instruction(patch->address, patch->patched);
            if (tu75_matches(patch->address, &patch->patched, 1)) continue;
        }
        for (size_t done = i; done > 0 && *XexExecutableModuleHandle == title; --done) {
            const Patch *applied = &patches[done - 1];
            if (tu75_matches(applied->address, &applied->patched, 1)) {
                tu75_write_instruction(applied->address, applied->original);
            }
        }
        return false;
    }
    return true;
}
