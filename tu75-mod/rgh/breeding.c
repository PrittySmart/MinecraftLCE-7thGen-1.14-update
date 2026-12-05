#include "breeding.h"
#include "native.h"

#include <stdatomic.h>

enum {
    BreedContinue = 0x8243677C,
    BreedStart = 0x8243B750,
    RequireVillage = 0x8243B748,
    BreedRandom = 0x8243B5F0,
    StockCapacity = 0x8242F6C8,
    RandomNextInt = 0x824FDE98,
    RoomStub = 0x82C0BB40,
    RandomStub = 0x82C0BBA8,
    GetAge = 0x821ED9E0,
    IsWilling = 0x825ECE80,
    SetWilling = 0x825D37B0,
    ShrinkStack = 0x823C8EF0,
};

enum {
    GoalVillager = 0x08,
    EntitySelf = 0x04,
    BroadcastEntityEventSlot = 0x15C,
    PlayerInstantBuild = 0x70B,
    StackCount = 0x08,
    VillagerHearts = 18,
    Bread = 297,
    Carrot = 391,
    Potato = 392,
    Beetroot = 434,
    DefaultAttemptBound = 500,
    FedAttemptBound = 20,
};

static _Atomic HANDLE breeding_title;

static bool is_willing(void *villager)
{
    // false checks willingness without eating food from the villager's inventory.
    return ((bool (*)(void *, bool))(uintptr_t)IsWilling)(villager, false);
}

static bool breeding_room(void *goal)
{
    void *villager = pointer_at(goal, GoalVillager);
    // A willing villager can use normal courtship anywhere. Preserve natural
    // village breeding through the original capacity check for other attempts.
    return is_willing(villager) || ((bool (*)(void *))(uintptr_t)StockCapacity)(goal);
}

static int breeding_roll(void *random, int bound, void *villager)
{
    if (bound == DefaultAttemptBound && is_willing(villager)) bound = FedAttemptBound;
    return ((int (*)(void *, int))(uintptr_t)RandomNextInt)(random, bound);
}

static int food_cost(const void *item)
{
    const int id = ((int (*)(const void *))(uintptr_t)ItemId)(item);
    switch (id) {
    case Bread: return 3;
    case Carrot:
    case Potato:
    case Beetroot: return 12;
    default: return 0;
    }
}

static void show_hearts(void *villager, void *level)
{
    const GameSharedPtr weak = {pointer_at(villager, EntitySelf), pointer_at(villager, EntitySelf + 4)};
    GameSharedPtr entity = {0};
    tu75_retain_shared(&entity, &weak);
    if (entity.object) {
        const uintptr_t *vtable = *(const uintptr_t *const *)level;
        typedef void (*BroadcastEvent)(void *, GameSharedPtr *, int, int);
        const BroadcastEvent broadcast = (BroadcastEvent)vtable[BroadcastEntityEventSlot / sizeof(*vtable)];
        // This call takes ownership of the retained shared pointer by value.
        broadcast(level, &entity, VillagerHearts, 0);
    }
}

bool tu75_try_feed_villager(void *villager, void *player, void *stack, const void *item)
{
    const HANDLE title = *XexExecutableModuleHandle;
    if (!title || atomic_load(&breeding_title) != title || !player || !stack || !item) return false;
    const int cost = food_cost(item);
    if (!cost) return false;

    // The actual use happens once on the server. The matching client
    // interaction also takes the handled path to avoid opening the trade UI.
    if (!tu75_server_villager(villager)) return true;
    void *level = pointer_at(villager, EntityLevel);
    if (pointer_at(player, EntityLevel) != level || tu75_villager_is_trading(villager) ||
        ((int (*)(const void *))(uintptr_t)GetAge)(villager) != 0 || is_willing(villager)) return true;

    if (!((const uint8_t *)player)[PlayerInstantBuild]) {
        if (int_at(stack, StackCount) < cost) return true;
        ((void (*)(void *, int))(uintptr_t)ShrinkStack)(stack, cost);
    }
    ((void (*)(void *, bool))(uintptr_t)SetWilling)(villager, true);
    show_hearts(villager, level);
    return true;
}

bool tu75_install_food_breeding(HANDLE title)
{
    static const uint32_t get_age[] = {0x816300F8, 0x2B0B0000, 0x419A0018, 0x896B015C};
    static const uint32_t willing[] = {0x7D8802A6, 0x485A17E9, 0x9421FF50, 0x89630785};
    static const uint32_t set_willing[] = {0x98830785, 0x4E800020};
    static const uint32_t capacity[] = {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FF90};
    static const uint32_t random[] = {0x7D4400D0, 0x7C6B1B78, 0x7D492038, 0x7F092000};
    static const uint32_t item_id[] = {0x7C641B78, 0x2B030000, 0x409A0008, 0x4E800020};
    static const uint32_t shrink[] = {0x81630008, 0x3D2082C7, 0x7D445850, 0x91430008};
    static const uint32_t instant_build[] = {0x8909070B, 0x2B080000, 0x409A0010};
    static const uint32_t heart_event[] = {0x807F00F8, 0x38C00000, 0x38A00012, 0x38810058, 0x81630000, 0x814B015C};
    static const struct {
        uintptr_t address, stub;
        uint32_t stock[3];
    } patches[] = {
        {BreedRandom, RandomStub, {0x388001F4, 0x480C28A9, 0x2F030000}},
        {BreedContinue, RoomStub, {0x7FE3FB78, 0x4BFF8F4D, 0x546B063E}},
        {BreedStart, RoomStub, {0x7FC3F378, 0x4BFF3F79, 0x546B063E}},
        // The room check below this branch now handles a missing village.
        {RequireVillage, 0, {0x2B0B0000, 0x409A00A8, 0x7FC3F378}},
    };
    if (!tu75_matches(GetAge, get_age, 4) || !tu75_matches(IsWilling, willing, 4) ||
        !tu75_matches(SetWilling, set_willing, 2) || !tu75_matches(StockCapacity, capacity, 4) ||
        !tu75_matches(RandomNextInt, random, 4) || !tu75_matches(ItemId, item_id, 4) ||
        !tu75_matches(ShrinkStack, shrink, 4) || !tu75_matches(0x825898BC, instant_build, 3) ||
        !tu75_matches(0x825ED090, heart_event, sizeof heart_event / sizeof heart_event[0])) return false;
    const size_t count = sizeof patches / sizeof patches[0];
    for (size_t i = 0; i < count; ++i) {
        if (*XexExecutableModuleHandle != title ||
            !tu75_matches(patches[i].address - 4, patches[i].stock, 3)) return false;
    }
    const uint32_t room = (uintptr_t)breeding_room;
    const uint32_t roll = (uintptr_t)breeding_roll;
    const uint32_t room_words[] = {
        0x3D800000 | (room >> 16), 0x618C0000 | (room & 0xFFFF),
        0x7D8903A6, 0x4E800420,
    };
    const uint32_t roll_words[] = {
        0x80BE0008, // lwz r5, 8(r30), the goal's villager
        0x3D800000 | (roll >> 16), 0x618C0000 | (roll & 0xFFFF),
        0x7D8903A6, 0x4E800420,
    };
    if (!tu75_write_trampoline(title, RoomStub, room_words, 4) ||
        !tu75_write_trampoline(title, RandomStub, roll_words, 5)) return false;

    const uint32_t nop = 0x60000000;
    for (size_t i = 0; i < count; ++i) {
        if (*XexExecutableModuleHandle != title) return false;
        const uintptr_t address = patches[i].address;
        const uint32_t replacement = patches[i].stub ? tu75_branch(address, patches[i].stub, true) : nop;
        if (tu75_matches(address, &patches[i].stock[1], 1)) {
            tu75_write_instruction(address, replacement);
            if (tu75_matches(address, &replacement, 1)) continue;
        }
        while (i && *XexExecutableModuleHandle == title) {
            --i;
            const uintptr_t applied = patches[i].address;
            const uint32_t branch = patches[i].stub ? tu75_branch(applied, patches[i].stub, true) : nop;
            if (tu75_matches(applied, &branch, 1)) tu75_write_instruction(applied, patches[i].stock[1]);
        }
        return false;
    }
    atomic_store(&breeding_title, title);
    return true;
}
