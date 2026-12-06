#include "villager.h"
#include "breeding.h"
#include "native.h"
#include "workstations.h"
#ifdef TU75_COMBINED_PLUGIN
#include "editor.h"
#endif

enum {
    MobStepSlot = VillagerVtable + 0x670,
    ServerAddEntitySlot = 0x820DAF4C,
    DerivedServerAddEntitySlot = 0x820C8634,
    StockMobStep = 0x8261A340,
    StockServerAddEntity = 0x82982680,
    EggAddReturn = 0x82586F9C,
    EggBabyAddReturn = 0x82216264,
    DispenserAddReturn = 0x828B2148,
    IdleOffersCall = 0x8261A53C,
    RerollCareerBranch = 0x825FF3BC,
    CheckActiveTrade = 0x82610048,
    NitwitTradeStub = 0x82C0BB60,
#ifdef TU75_COMBINED_PLUGIN
    ContinueTrading = 0x82610058,
    SkipTrading = 0x82610224,
    HandledInteraction = 0x8260FFD8,
#endif
    BlockPosition = 0x8223FC90,
    HasChunkAt = 0x8240A6C0,
    GetBlockId = 0x8240BCB0,
};

typedef void (*ReadPosition)(BlockPos *out, const GameSharedPtr *entity);
typedef bool (*ServerAddEntity)(void *level, GameSharedPtr *entity);

static void mark_egg_nitwit(void *villager)
{
    if (!tu75_server_villager(villager)) return;
    const int profession = tu75_villager_profession(villager);
    if (profession >= 0 && tu75_set_career(villager, profession - profession % ProfessionCount + Nitwit, 0)) {
        tu75_replace_offers(villager, NULL);
        write_int(villager, VillageTickCountdown, 20);
    }
}

static bool add_egg_villager(void *level, GameSharedPtr *entity)
{
    const ServerAddEntity add = (ServerAddEntity)(uintptr_t)StockServerAddEntity;
    const uintptr_t caller = (uintptr_t)__builtin_return_address(0);
    // The other callers of the common spawn helper use fixed non-villager types.
    if ((caller != EggAddReturn && caller != EggBabyAddReturn && caller != DispenserAddReturn) ||
        !entity->object || !tu75_server_villager(entity->object)) {
        return add(level, entity);
    }

    // addEntity takes its shared pointer by value. Hold the villager through
    // that call and change its profession only once the world accepts it.
    GameSharedPtr villager = {0};
    tu75_retain_shared(&villager, entity);
    const bool added = add(level, entity);
    if (added && villager.object) mark_egg_nitwit(villager.object);
    tu75_release_shared(villager);
    return added;
}

static bool career_locked(void *villager)
{
    if (int_at(villager, CareerLevel) > 1 || tu75_villager_is_trading(villager)) return true;
    const MerchantOffers *offers = pointer_at(villager, Offers);
    if (!offers) return false;
    for (void **offer = offers->first; offer != offers->last; ++offer) {
        if (*offer && int_at(*offer, OfferUses) > 0) return true;
    }
    return false;
}

static bool skip_stock_trade(void *villager)
{
    return tu75_villager_is_nitwit(villager) || tu75_villager_is_trading(villager);
}

#ifdef TU75_COMBINED_PLUGIN
static uintptr_t choose_interaction(void *villager, void *player, void *stack)
{
    const void *item = stack ? ((void *(*)(void *))(uintptr_t)ItemStackItem)(stack) : NULL;
    if (tu75_try_editor(villager, player, item)) return HandledInteraction;
    return skip_stock_trade(villager) ? SkipTrading : ContinueTrading;
}
#endif

static void choose_workstation(void *villager)
{
    if (career_locked(villager) || ((bool (*)(void *))(uintptr_t)IsBaby)(villager)) return;

    const int raw_profession = tu75_villager_profession(villager);
    if (raw_profession < 0) return;

    void *world = pointer_at(villager, EntityLevel);
    const GameSharedPtr entity = {villager, NULL};
    BlockPos origin;
    ((ReadPosition)(uintptr_t)BlockPosition)(&origin, &entity);
    const Workstation *job = tu75_find_workstation(world, origin,
        (HasBlockChunk)(uintptr_t)HasChunkAt, (ReadBlockId)(uintptr_t)GetBlockId);
    if (job && !tu75_career_levels(job->profession, job->career)) job = NULL;

    const int profession = raw_profession - raw_profession % ProfessionCount + (job ? job->profession : Nitwit);
    const int career = job ? job->career : 0;
    if (profession == raw_profession && tu75_villager_career(villager) == career) return;
    if (tu75_set_career(villager, profession, career)) {
        tu75_replace_offers(villager, NULL);
    }
}

static void workstation_mob_step(void *villager)
{
    if (int_at(villager, VillageTickCountdown) <= 1 && tu75_server_villager(villager)) choose_workstation(villager);
    ((void (*)(void *))(uintptr_t)StockMobStep)(villager);
    tu75_tick_villager_breeding(villager);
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
    static const uint32_t add_entity[] = {0x7D8802A6, 0x4820BFF5, 0x9421FF80, 0x7C7F1B78};
    static const uint32_t add_slot[] = {0x8298C910, StockServerAddEntity, 0x82996FF0};
    static const uint32_t from_egg[] = {0x814B00E8, 0x7D4903A6, 0x4E800421};
    static const uint32_t trade_check[] = {0x7FE3FB78, 0x4BFDCDD1, 0x546B063E, 0x2B0B0000, 0x409A01D0};
    static const uint32_t is_trading[] = {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FF90};
    if (!tu75_matches(MobStepSlot - 8, mob_steps, 5) ||
        !tu75_matches(ServerAddEntitySlot - 4, add_slot, 3) ||
        !tu75_matches(DerivedServerAddEntitySlot - 4, add_slot, 3) ||
        !tu75_matches(StockServerAddEntity, add_entity, 4) ||
        !tu75_matches(IdleOffersCall - 8, idle, 4) ||
        !tu75_matches(BlockPosition, position, 4) || !tu75_matches(IsBaby, baby, 4) ||
        !tu75_matches(RerollCareerBranch - 12, reroll, 5) || !tu75_matches(GetBlockId, block_id, 4) ||
        !tu75_matches(HasChunkAt, has_chunk, 4) || !tu75_matches(SetSynchedInt, set_data, 4) ||
        !tu75_matches(EggAddReturn - 12, from_egg, 3) ||
        !tu75_matches(EggBabyAddReturn - 12, from_egg, 3) ||
        !tu75_matches(DispenserAddReturn - 12, from_egg, 3) ||
        !tu75_matches(CheckActiveTrade - 4, trade_check, sizeof trade_check / sizeof trade_check[0]) ||
        !tu75_matches(IsTrading, is_trading, sizeof is_trading / sizeof is_trading[0]) ||
        *XexExecutableModuleHandle != title) return false;

    // Reuse the existing no-trade path before the game sets a trading player.
#ifdef TU75_COMBINED_PLUGIN
    static const uint32_t handled[] = {0x80610054, 0x2B030000, 0x419A0008, 0x4BC1342D, 0x38600001};
    static const uint32_t stack_lookup[] = {0x89630018, 0x2B0B0000, 0x419A0010, 0x3D6082C7};
    if (!tu75_matches(HandledInteraction, handled, sizeof handled / sizeof handled[0]) ||
        !tu75_matches(ItemStackItem, stack_lookup, 4)) return false;
    const uint32_t hook = (uintptr_t)choose_interaction;
    const uint32_t stub[] = {
        0x809D0000,                  // lwz r4, 0(r29), the player
        0x80A10050,                  // lwz r5, 80(r1), the interaction stack
        0x3D800000 | (hook >> 16),    // lis r12, high half
        0x618C0000 | (hook & 0xFFFF), // ori r12, r12, low half
        0x7D8903A6,                  // mtctr r12
        0x4E800421,                  // bctrl
        0x7C6903A6,                  // mtctr r3
        0x4E800420,                  // bctr to the selected stock path
    };
    const bool link = false;
#else
    const uint32_t hook = (uintptr_t)skip_stock_trade;
    const uint32_t stub[] = {
        0x3D800000 | (hook >> 16),    // lis r12, high half
        0x618C0000 | (hook & 0xFFFF), // ori r12, r12, low half
        0x7D8903A6,                  // mtctr r12
        0x4E800420,                  // bctr, retaining the stock return address
    };
    const bool link = true;
#endif
    if (!tu75_write_trampoline(title, NitwitTradeStub, stub, sizeof stub / sizeof stub[0])) return false;

    typedef struct {
        uintptr_t address;
        uint32_t original;
        uint32_t patched;
    } Patch;
    const uint32_t nop = 0x60000000;
    const Patch patches[] = {
        {CheckActiveTrade, trade_check[1], tu75_branch(CheckActiveTrade, NitwitTradeStub, link)},
        {RerollCareerBranch, reroll[3], nop},
        {IdleOffersCall, idle[2], nop},
        {ServerAddEntitySlot, StockServerAddEntity, (uintptr_t)add_egg_villager},
        {DerivedServerAddEntitySlot, StockServerAddEntity, (uintptr_t)add_egg_villager},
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
