#include "breeding.h"
#include "native.h"
#ifdef TU75_COMBINED_PLUGIN
#include "editor.h"
#endif

#include <stdatomic.h>

enum {
    CreateOffspring = 0x82600550,
    SetAge = 0x821EDA58,
    MoveTo = 0x82330B90,
    ServerAddEntity = 0x82982680,
    ServerBroadcastEntityEvent = 0x8296C8C8,
    VillagerInteractionSlot = VillagerVtable + 0x6B4,
    StockInteraction = 0x8260FF20,
    GetSelectedStack = 0x823C3F78,
    BreadItem = 0x82C7BA54,
    CarrotItem = 0x82C7BC1C,
    PotatoItem = 0x82C7BC20,
};

enum {
    PositionX = 0x118,
    PositionY = 0x120,
    PositionZ = 0x128,
    BabyAge = -24000,
    VillagerHearts = 18,
    Bread = 297,
    Carrot = 391,
    Potato = 392,
    Beetroot = 434,
};

static _Atomic HANDLE feeding_title;
static _Atomic HANDLE logged_food_title;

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

static void spawn_baby(void *villager, void *level)
{
    GameSharedPtr child = {0};
    GameSharedPtr partner = {0};
    // TU75's villager factory uses this villager's level and only releases the
    // partner argument. An empty shared pointer is safe for a single-parent birth.
    typedef void (*MakeChild)(GameSharedPtr *, void *, GameSharedPtr *);
    ((MakeChild)(uintptr_t)CreateOffspring)(&child, villager, &partner);
    if (!child.object) {
        tu75_release_shared(child);
        tu75_report("TU75 could not create the baby villager.");
        return;
    }

    ((void (*)(void *, int))(uintptr_t)SetAge)(child.object, BabyAge);
    const uint8_t *parent = villager;
    typedef void (*MoveEntity)(void *, double, double, double, float, float);
    ((MoveEntity)(uintptr_t)MoveTo)(child.object,
        *(const double *)(parent + PositionX), *(const double *)(parent + PositionY),
        *(const double *)(parent + PositionZ), 0, 0);

    // Keep our reference through addEntity. The game consumes the second
    // reference by value and applies its normal entity admission rules.
    GameSharedPtr added = {0};
    tu75_retain_shared(&added, &child);
    typedef bool (*AddEntity)(void *, GameSharedPtr *);
    if (((AddEntity)(uintptr_t)ServerAddEntity)(level, &added)) {
        typedef void (*BroadcastEvent)(void *, GameSharedPtr *, int, int);
        ((BroadcastEvent)(uintptr_t)ServerBroadcastEntityEvent)(level, &child, VillagerHearts, 0);
        tu75_report("Spawned a baby villager from a food interaction.");
    } else {
        tu75_release_shared(child);
        tu75_report("TU75 rejected the baby villager when adding it to the world.");
    }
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
    tu75_release_shared(held);
    if (food && tu75_server_villager(villager)) {
        if (atomic_exchange(&logged_food_title, title) != title) {
            tu75_report("Recognized breeding food in the selected hotbar slot and blocked trading.");
        }
        void *level = pointer_at(villager, EntityLevel);
        if (level == pointer_at(player, EntityLevel)) spawn_baby(villager, level);
    }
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

bool tu75_install_villager_feeding(HANDLE title)
{
    static const uint32_t offspring[] = {0x7D8802A6, 0x4858E115, 0x9421FF10, 0x7C791B78};
    static const uint32_t partner_release[] = {0x80780004, 0x2B030000, 0x419A0008, 0x4BC22D71};
    static const uint32_t set_age[] = {0x7D8802A6, 0x9181FFF8, 0xFBC1FFE8, 0xFBE1FFF0};
    static const uint32_t move[] = {0x81630000, 0xD8230118, 0xD8230100, 0xD82301C0};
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
        !tu75_matches(SetAge, set_age, 4) || !tu75_matches(MoveTo, move, 4) ||
        !tu75_matches(ServerAddEntity, add, 4) || !tu75_matches(ServerBroadcastEntityEvent, broadcast, 4) ||
        !tu75_matches(ItemId, item_id, 4) ||
        !tu75_matches(GetSelectedStack, selected, 4) || !tu75_matches(0x824C28C4, inventory, 2) ||
        !tu75_matches(ItemStackItem, stack_item, 4) || *XexExecutableModuleHandle != title) {
        tu75_report("Could not verify the stock inventory or baby villager creation functions.");
        return false;
    }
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

