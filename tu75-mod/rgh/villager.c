#include "villager.h"
#include "workstations.h"

enum {
    VillagerVtable = 0x8208DA24,
    MobStepSlot = 0x8208E094,
    StockMobStep = 0x8261A340,
    IdleOffersCall = 0x8261A53C,
    RerollCareerBranch = 0x825FF3BC,
    BlockPosition = 0x8223FC90,
    HasChunkAt = 0x8240A6C0,
    GetBlockId = 0x8240BCB0,
    IsBaby = 0x821E2778,
    SetSynchedInt = 0x82224498,
    ProfessionAccessor = 0x82C7EDF4,
    CareerAccessor = 0x82C7EDF8,
    TradesByProfession = 0x82C7EECC,

    EntityLevel = 0xF8,
    EntityData = 0x1F8,
    LevelIsClient = 0x15C,
    VillageTickCountdown = 0x764,
    TradingPlayer = 0x774,
    Offers = 0x77C,
    CareerLevel = 0x7A8,
    CareerVectorStride = 16,
    ProfessionCount = 6,
    Nitwit = 5,
};

typedef void (*ReadPosition)(BlockPos *out, void *const *entity);
typedef void (*SetEntityInt)(void *data, const int *accessor, int value, bool dirty);

static void *pointer_at(const void *object, size_t offset)
{
    return *(void *const *)((const uint8_t *)object + offset);
}

static int int_at(const void *object, size_t offset)
{
    return *(const int *)((const uint8_t *)object + offset);
}

static int synched_int(const void *data, const int *accessor)
{
    const void *entry = pointer_at(data, (size_t)(*accessor + 1) * sizeof(void *));
    return entry ? int_at(entry, 12) : -1;
}

static bool has_career(const Workstation *job)
{
    const uint32_t *table = *(const uint32_t *const *)(uintptr_t)TradesByProfession;
    if (!table) return false;
    const uint32_t *group = table + job->profession * (CareerVectorStride / sizeof(*table));
    return group[1] >= group[0] && (group[1] - group[0]) / CareerVectorStride >= job->career;
}

static void choose_workstation(void *villager)
{
    if (int_at(villager, VillageTickCountdown) > 1 || pointer_at(villager, Offers) ||
        pointer_at(villager, TradingPlayer) || ((bool (*)(void *))(uintptr_t)IsBaby)(villager)) return;

    void *world = pointer_at(villager, EntityLevel);
    void *data = pointer_at(villager, EntityData);
    const int *profession = *(const int *const *)(uintptr_t)ProfessionAccessor;
    const int *career = *(const int *const *)(uintptr_t)CareerAccessor;
    if (!world || !data || !profession || !career || ((const uint8_t *)world)[LevelIsClient]) return;

    const int raw_profession = synched_int(data, profession);
    if (raw_profession < 0 || raw_profession % ProfessionCount == Nitwit) return;

    // The game's BlockPos helper reads the object member of the shared pointer.
    void *const entity[] = {villager, NULL};
    BlockPos origin;
    ((ReadPosition)(uintptr_t)BlockPosition)(&origin, entity);
    const Workstation *job = tu75_find_workstation(world, origin,
        (HasBlockChunk)(uintptr_t)HasChunkAt, (ReadBlockId)(uintptr_t)GetBlockId);
    if (!job || !has_career(job)) return;

    const int new_profession = raw_profession - raw_profession % ProfessionCount + job->profession;
    if (new_profession == raw_profession && synched_int(data, career) == job->career) return;
    const SetEntityInt set_int = (SetEntityInt)(uintptr_t)SetSynchedInt;
    set_int(data, profession, new_profession, true);
    set_int(data, career, job->career, true);
    *(int *)((uint8_t *)villager + CareerLevel) = 0;
}

static void workstation_mob_step(void *villager)
{
    if (*(const uintptr_t *)villager == VillagerVtable) choose_workstation(villager);
    ((void (*)(void *))(uintptr_t)StockMobStep)(villager);
}

static bool matches(uintptr_t address, const uint32_t *expected, size_t count)
{
    const volatile uint32_t *words = (const volatile uint32_t *)address;
    if (!MmIsAddressValid((const void *)words) || !MmIsAddressValid((const void *)&words[count - 1])) return false;
    for (size_t i = 0; i < count; ++i) {
        if (words[i] != expected[i]) return false;
    }
    return true;
}

bool tu75_install_workstations(HANDLE title)
{
    static const uint32_t mob_steps[] = {0x825D3758, 0x82472E98, StockMobStep, 0x82455640, 0x82455648};
    static const uint32_t idle[] = {0x409A000C, 0x7FE3FB78, 0x4BFE4DDD, 0x93810058};
    static const uint32_t reroll[] = {0x419A0018, 0x817F07A8, 0x2F0B0000, 0x419A000C, 0x396B0001};
    static const uint32_t position[] = {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FFA0};
    static const uint32_t baby[] = {0x7D8802A6, 0x9181FFF8, 0x9421FFA0, 0x81630000};
    static const uint32_t block_id[] = {0x7D8802A6, 0x487829C9, 0x9421FF90, 0x54AB002E};
    static const uint32_t has_chunk[] = {0x81640004, 0x556A002E, 0x2B0A0000, 0x419A000C};
    static const uint32_t set_data[] = {0x7D8802A6, 0x4896A1DD, 0x9421FF80, 0x81640000};
    if (!matches(MobStepSlot - 8, mob_steps, 5) || !matches(IdleOffersCall - 8, idle, 4) ||
        !matches(BlockPosition, position, 4) || !matches(IsBaby, baby, 4) ||
        !matches(RerollCareerBranch - 12, reroll, 5) || !matches(GetBlockId, block_id, 4) ||
        !matches(HasChunkAt, has_chunk, 4) || !matches(SetSynchedInt, set_data, 4) ||
        *XexExecutableModuleHandle != title) return false;

    // Let the stock offer generator use the chosen career at level zero. The
    // initial offer list is generated when the player opens the trade screen.
    const uint32_t nop = 0x60000000;
    tu75_write_instruction(RerollCareerBranch, nop);
    tu75_write_instruction(IdleOffersCall, nop);
    if (*XexExecutableModuleHandle != title) return false;

    volatile uintptr_t *slot = (volatile uintptr_t *)(uintptr_t)MobStepSlot;
    if (matches(RerollCareerBranch, &nop, 1) && matches(IdleOffersCall, &nop, 1) && *slot == StockMobStep) {
        *slot = (uintptr_t)workstation_mob_step;
    }
    __asm__ volatile("dcbst 0,%0; sync" : : "r"((uintptr_t)MobStepSlot) : "memory");
    if (*slot == (uintptr_t)workstation_mob_step) return true;

    // Restore the stock offer paths if the tick hook did not install.
    if (matches(RerollCareerBranch, &nop, 1)) tu75_write_instruction(RerollCareerBranch, reroll[3]);
    if (matches(IdleOffersCall, &nop, 1)) tu75_write_instruction(IdleOffersCall, idle[2]);
    return false;
}
