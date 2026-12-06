#include "breeding.h"
#include "native.h"
#include "workstations.h"
#ifdef TU75_COMBINED_PLUGIN
#include "editor.h"
#endif

#include <stdatomic.h>

enum {
    CreateOffspring = 0x82600550,
    GetAge = 0x821ED9E0,
    SetAge = 0x821EDA58,
    IsAlive = 0x82404678,
    CopyPosition = 0x82340108,
    ShrinkStack = 0x823C8EF0,
    ServerAddEntity = 0x82982680,
    ServerBroadcastEntityEvent = 0x8296C8C8,
    LockEntities = 0x82C0AA7C,
    UnlockEntities = 0x82C0AA6C,
    VillagerInteractionSlot = VillagerVtable + 0x6B4,
    StockInteraction = 0x8260FF20,
    GetSelectedStack = 0x823C3F78,
    BreadItem = 0x82C7BA54,
    CarrotItem = 0x82C7BC1C,
    PotatoItem = 0x82C7BC20,
};

enum {
    EntitySelf = 0x04,
    EntityId = 0x0C,
    EntityListLock = 0x08,
    EntitiesBegin = 0x24,
    EntitiesEnd = 0x28,
    BabyAge = -24000,
    ParentCooldown = 6000,
    PlayerInstantBuild = 0x70B,
    StackCount = 0x08,
    VillagerHearts = 18,
    Bread = 297,
    Carrot = 391,
    Potato = 392,
    Beetroot = 434,
    FedSlots = 24,
    LoveDuration = 300000000, // 30 seconds, in 100 ns units
    CourtshipDuration = 30000000,
    CheckInterval = 2500000,
    PairDistance = 8,
};

typedef struct {
    const void *entity;
    const void *level;
    int id;
    uint64_t fed_at, checked_at, paired_at;
    const void *partner;
    int partner_id;
} FedVillager;

static _Atomic HANDLE feeding_title;
static _Atomic HANDLE logged_food_title;
static FedVillager fed_villagers[FedSlots];
static bool breeding_ticks;

static bool is_breeding_food(const void *item)
{
    if (!item) return false;
    // Match the food singletons used by TU75's native willingness routine.
    const int id = ((int (*)(const void *))(uintptr_t)ItemId)(item);
    return item == *(const void *const *)(uintptr_t)BreadItem ||
        item == *(const void *const *)(uintptr_t)CarrotItem ||
        item == *(const void *const *)(uintptr_t)PotatoItem ||
        id == Bread || id == Carrot || id == Potato || id == Beetroot;
}

static void broadcast_hearts(void *level, GameSharedPtr *entity)
{
    typedef void (*BroadcastEvent)(void *, GameSharedPtr *, int, int);
    ((BroadcastEvent)(uintptr_t)ServerBroadcastEntityEvent)(level, entity, VillagerHearts, 0);
}

static bool spawn_baby(void *villager, void *level, const GameSharedPtr *partner)
{
    GameSharedPtr child = {0};
    GameSharedPtr factory_partner = {0};
    tu75_retain_shared(&factory_partner, partner);
    // The native factory takes ownership of its partner argument by value.
    typedef void (*MakeChild)(GameSharedPtr *, void *, GameSharedPtr *);
    ((MakeChild)(uintptr_t)CreateOffspring)(&child, villager, &factory_partner);
    if (!child.object) {
        tu75_release_shared(child);
        tu75_report("TU75 could not create the baby villager.");
        return false;
    }

    ((void (*)(void *, int))(uintptr_t)SetAge)(child.object, BabyAge);
    // The parent is already live in this callback. Let TU75 copy the exact
    // position using its own floating-point calling convention.
    GameSharedPtr parent = {villager, NULL};
    ((void (*)(void *, GameSharedPtr *))(uintptr_t)CopyPosition)(child.object, &parent);

    // Keep our reference through addEntity. The game consumes the second
    // reference by value and applies its normal entity admission rules.
    GameSharedPtr added = {0};
    tu75_retain_shared(&added, &child);
    typedef bool (*AddEntity)(void *, GameSharedPtr *);
    if (((AddEntity)(uintptr_t)ServerAddEntity)(level, &added)) {
        broadcast_hearts(level, &child);
        tu75_report("Two fed villagers produced a baby.");
        return true;
    }
    tu75_release_shared(child);
    tu75_report("TU75 rejected the baby villager when adding it to the world.");
    return false;
}

static bool ready_adult(const void *villager)
{
    return ((int (*)(const void *))(uintptr_t)GetAge)(villager) == 0 &&
        ((bool (*)(const void *))(uintptr_t)IsAlive)(villager);
}

static FedVillager *fed_villager(const void *villager, const void *level)
{
    const int id = int_at(villager, EntityId);
    for (size_t i = 0; i < FedSlots; ++i) {
        FedVillager *fed = &fed_villagers[i];
        if (fed->entity == villager && fed->level == level && fed->id == id) return fed;
    }
    return NULL;
}

static bool is_ready(const FedVillager *fed, uint64_t now)
{
    return fed->entity && now - fed->fed_at < LoveDuration;
}

static BlockPos block_position(const void *villager)
{
    const GameSharedPtr entity = {(void *)villager, NULL};
    BlockPos origin;
    ((void (*)(BlockPos *, const GameSharedPtr *))(uintptr_t)BlockPosition)(&origin, &entity);
    return origin;
}

static int distance_sqr(BlockPos a, BlockPos b)
{
    const int x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    if (x < -PairDistance || x > PairDistance || y < -PairDistance || y > PairDistance ||
        z < -PairDistance || z > PairDistance) return PairDistance * PairDistance + 1;
    return x * x + y * y + z * z;
}

static FedVillager *find_partner(void *villager, void *level, uint64_t now, GameSharedPtr *partner)
{
    bool another_fed = false;
    for (size_t i = 0; i < FedSlots; ++i) {
        const FedVillager *other = &fed_villagers[i];
        if (other->level == level && other->entity != villager && is_ready(other, now)) {
            another_fed = true;
            break;
        }
    }
    if (!another_fed) return NULL;
    const BlockPos origin = block_position(villager);

    // The stock villager birth routine uses this same lock and shared-pointer
    // list. Keep only a retained live partner after releasing the world lock.
    typedef void (*EntityListLockAction)(void *);
    void *lock = (uint8_t *)level + EntityListLock;
    ((EntityListLockAction)(uintptr_t)LockEntities)(lock);
    const GameSharedPtr *best = NULL;
    FedVillager *best_fed = NULL;
    int nearest = PairDistance * PairDistance;
    const GameSharedPtr *end = pointer_at(level, EntitiesEnd);
    for (const GameSharedPtr *entry = pointer_at(level, EntitiesBegin); entry != end; ++entry) {
        const void *other = entry->object;
        if (!other || other == villager || !tu75_server_villager(other)) continue;
        FedVillager *fed = fed_villager(other, level);
        if (!fed || !is_ready(fed, now) || !ready_adult(other)) continue;
        const int distance = distance_sqr(origin, block_position(other));
        if (distance <= nearest) {
            nearest = distance;
            best = entry;
            best_fed = fed;
        }
    }
    if (best) tu75_retain_shared(partner, best);
    ((EntityListLockAction)(uintptr_t)UnlockEntities)(lock);
    return best_fed;
}

static void try_pair(void *villager, void *level, FedVillager *fed, uint64_t now)
{
    GameSharedPtr partner = {0};
    FedVillager *other = find_partner(villager, level, now, &partner);
    if (!other || !partner.object) {
        fed->partner = NULL;
    } else {
        if (fed->partner != partner.object || fed->partner_id != other->id) {
            fed->partner = partner.object;
            fed->partner_id = other->id;
            fed->paired_at = now;
        }
        if (!breeding_ticks || now - fed->paired_at >= CourtshipDuration) {
            fed->entity = NULL;
            other->entity = NULL;
            if (spawn_baby(villager, level, &partner)) {
                typedef void (*ChangeAge)(void *, int);
                ((ChangeAge)(uintptr_t)SetAge)(villager, ParentCooldown);
                ((ChangeAge)(uintptr_t)SetAge)(partner.object, ParentCooldown);
            }
        }
    }
    tu75_release_shared(partner);
}

void tu75_tick_villager_breeding(void *villager)
{
    const HANDLE title = *XexExecutableModuleHandle;
    if (!title || atomic_load(&feeding_title) != title) return;
    void *level = pointer_at(villager, EntityLevel);
    FedVillager *fed = fed_villager(villager, level);
    if (!fed) return;
    uint64_t now;
    KeQuerySystemTime(&now);
    if (!is_ready(fed, now) || !ready_adult(villager)) {
        fed->entity = NULL;
        return;
    }
    if (now - fed->checked_at >= CheckInterval) {
        fed->checked_at = now;
        try_pair(villager, level, fed, now);
    }
}

static void feed_adult(void *villager, void *player, void *level, void *stack)
{
    if (!ready_adult(villager) || int_at(stack, StackCount) <= 0) return;
    uint64_t now;
    KeQuerySystemTime(&now);
    FedVillager *fed = fed_villager(villager, level);
    if (fed && is_ready(fed, now)) return;
    if (!fed) {
        for (size_t i = 0; i < FedSlots; ++i) {
            if (!is_ready(&fed_villagers[i], now)) {
                fed = &fed_villagers[i];
                break;
            }
        }
    }
    if (!fed) return;

    fed->entity = villager;
    fed->level = level;
    fed->id = int_at(villager, EntityId);
    fed->fed_at = now;
    fed->checked_at = 0;
    fed->partner = NULL;
    if (!((const uint8_t *)player)[PlayerInstantBuild]) {
        ((void (*)(void *, int))(uintptr_t)ShrinkStack)(stack, 1);
    }
    const GameSharedPtr weak = {pointer_at(villager, EntitySelf), pointer_at(villager, EntitySelf + 4)};
    GameSharedPtr entity = {0};
    tu75_retain_shared(&entity, &weak);
    if (entity.object) broadcast_hearts(level, &entity);
    else tu75_release_shared(entity);
    tu75_report("Fed an adult villager and marked it ready to pair.");
    if (!breeding_ticks) try_pair(villager, level, fed, now);
}

static bool handle_food(void *villager, void *player)
{
    const HANDLE title = *XexExecutableModuleHandle;
    if (!player || !title || atomic_load(&feeding_title) != title) return false;
    void *inventory = pointer_at(player, PlayerInventory);
    if (!inventory) return false;

    // The native equipment accessor reaches this selected hotbar entry.
    // Read it here so both the entity interaction and the trade gate use it.
    const GameSharedPtr *selected = ((const GameSharedPtr *(*)(void *))(uintptr_t)GetSelectedStack)(inventory);
    GameSharedPtr held = {0};
    tu75_retain_shared(&held, selected);
    const void *item = held.object ? ((void *(*)(void *))(uintptr_t)ItemStackItem)(held.object) : NULL;
    const bool food = is_breeding_food(item);
    if (food && tu75_server_villager(villager)) {
        if (atomic_exchange(&logged_food_title, title) != title) {
            tu75_report("Recognized breeding food in the selected hotbar slot and blocked trading.");
        }
        void *level = pointer_at(villager, EntityLevel);
        if (level == pointer_at(player, EntityLevel)) feed_adult(villager, player, level, held.object);
    }
    tu75_release_shared(held);
    return food;
}

static bool interact_with_villager(void *villager, const GameSharedPtr *player, const void *hand)
{
    if (player && handle_food(villager, player->object)) return true;
    typedef bool (*Interaction)(void *, const GameSharedPtr *, const void *);
    return ((Interaction)(uintptr_t)StockInteraction)(villager, player, hand);
}

static uintptr_t before_opening_trade(void *merchant, const GameSharedPtr *player, void *villager,
    SetTradingPlayer set_player)
{
    if (handle_food(villager, player->object)) return Tu75InteractionHandled;
#ifdef TU75_COMBINED_PLUGIN
    if (tu75_try_editor_before_trade(villager, player->object)) return Tu75InteractionHandled;
#endif
    set_player(merchant, player);
    return Tu75ContinueOpeningTrade;
}

bool tu75_install_feeding_trade_gate(HANDLE title)
{
    return tu75_install_villager_trade_gate(title, before_opening_trade);
}

bool tu75_install_villager_feeding(HANDLE title, bool has_villager_tick_hook)
{
    static const uint32_t offspring[] = {0x7D8802A6, 0x4858E115, 0x9421FF10, 0x7C791B78};
    static const uint32_t partner_release[] = {0x80780004, 0x2B030000, 0x419A0008, 0x4BC22D71};
    static const uint32_t get_age[] = {0x816300F8, 0x2B0B0000, 0x419A0018, 0x896B015C};
    static const uint32_t set_age[] = {0x7D8802A6, 0x9181FFF8, 0xFBC1FFE8, 0xFBE1FFF0};
    static const uint32_t is_alive[] = {0x7D8802A6, 0x9181FFF8, 0x9421FFA0, 0x89630197};
    static const uint32_t shrink[] = {0x81630008, 0x3D2082C7, 0x7D445850, 0x91430008};
    static const uint32_t instant_build[] = {0x8909070B, 0x2B080000, 0x409A0010};
    static const uint32_t entity_list[] = {0x487DB1ED, 0x839F0028, 0x83FF0024, 0x7F1FE040};
    static const uint32_t lock[] = {0x3D608009, 0x396B8FA0, 0x7D6903A6, 0x4E800420};
    static const uint32_t unlock[] = {0x3D608009, 0x396B90F8, 0x7D6903A6, 0x4E800420};
    static const uint32_t block_position[] = {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FFA0};
    static const uint32_t copy_position[] = {0x81630000, 0x7C9F2378, 0x81440000, 0x812B00FC};
    static const uint32_t add[] = {0x7D8802A6, 0x4820BFF5, 0x9421FF80, 0x7C7F1B78};
    static const uint32_t broadcast[] = {0x7D8802A6, 0x48221DA5, 0x9421FF50, 0x7C7A1B78};
    static const uint32_t item_id[] = {0x7C641B78, 0x2B030000, 0x409A0008, 0x4E800020};
    static const uint32_t selected[] = {0x8163006C, 0x2F0B0000, 0x41980010, 0x2B0B0009};
    static const uint32_t inventory[] = {0x806405F8, 0x4BF016B1};
    static const uint32_t stack_item[] = {0x89630018, 0x2B0B0000, 0x419A0010, 0x3D6082C7};
    static const uint32_t interact_slot[] = {0x82455920, StockInteraction, 0x82455930};
    static const uint32_t interact[] = {0x7D8802A6, 0x4857E751, 0x9421FF10, 0x7C9D2378};
    if (!tu75_matches(CreateOffspring, offspring, 4) ||
        !tu75_matches(CreateOffspring + 0x144, partner_release, 4) ||
        !tu75_matches(GetAge, get_age, 4) || !tu75_matches(SetAge, set_age, 4) ||
        !tu75_matches(IsAlive, is_alive, 4) || !tu75_matches(BlockPosition, block_position, 4) ||
        !tu75_matches(CopyPosition + 0x10, copy_position, 4) ||
        !tu75_matches(ShrinkStack, shrink, 4) || !tu75_matches(0x825898BC, instant_build, 3) ||
        !tu75_matches(0x8242F890, entity_list, 4) ||
        !tu75_matches(LockEntities, lock, 4) || !tu75_matches(UnlockEntities, unlock, 4) ||
        !tu75_matches(ServerAddEntity, add, 4) || !tu75_matches(ServerBroadcastEntityEvent, broadcast, 4) ||
        !tu75_matches(ItemId, item_id, 4) ||
        !tu75_matches(GetSelectedStack, selected, 4) || !tu75_matches(0x824C28C4, inventory, 2) ||
        !tu75_matches(ItemStackItem, stack_item, 4) || *XexExecutableModuleHandle != title) {
        tu75_report("Could not verify the stock inventory, entity list, or villager breeding functions.");
        return false;
    }
    for (size_t i = 0; i < FedSlots; ++i) fed_villagers[i].entity = NULL;
    breeding_ticks = has_villager_tick_hook;
    atomic_store(&feeding_title, title);

    if (!tu75_matches(VillagerInteractionSlot - 4, interact_slot, 3) ||
        !tu75_matches(StockInteraction, interact, 4) || *XexExecutableModuleHandle != title) {
        tu75_report("Could not verify the early villager interaction; using the trade gate.");
        return true;
    }

    const uint32_t replacement = (uintptr_t)interact_with_villager;
    tu75_write_instruction(VillagerInteractionSlot, replacement);
    if (!tu75_matches(VillagerInteractionSlot, &replacement, 1)) {
        tu75_report("Could not apply the early villager interaction; using the trade gate.");
    }
    return true;
}

