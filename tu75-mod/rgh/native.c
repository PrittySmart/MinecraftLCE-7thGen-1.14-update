#include "native.h"

typedef void (*SetEntityInt)(void *data, const int *accessor, int value, bool dirty);

void tu75_retain_shared(GameSharedPtr *out, const GameSharedPtr *source)
{
    const uintptr_t copy_shared = 0x824F2308;
    ((void (*)(GameSharedPtr *, void *, void *, bool))copy_shared)(
        out, source->object, source->control, false);
}

void tu75_release_shared(GameSharedPtr pointer)
{
    const uintptr_t release_shared = 0x82223410;
    if (pointer.control) ((void (*)(void *))release_shared)(pointer.control);
}

bool tu75_matches(uintptr_t address, const uint32_t *expected, size_t count)
{
    const volatile uint32_t *words = (const volatile uint32_t *)address;
    if (!MmIsAddressValid((const void *)words) || !MmIsAddressValid((const void *)&words[count - 1])) return false;
    for (size_t i = 0; i < count; ++i) {
        if (words[i] != expected[i]) return false;
    }
    return true;
}

bool tu75_write_trampoline(HANDLE title, uintptr_t address, const uint32_t *words, size_t count)
{
    const uint32_t zero = 0;
    for (size_t i = 0; i < count; ++i) {
        if (!tu75_matches(address + i * sizeof(*words), &zero, 1)) return false;
    }
    for (size_t i = 0; i < count; ++i) {
        if (*XexExecutableModuleHandle != title) return false;
        tu75_write_instruction(address + i * sizeof(*words), words[i]);
    }
    return tu75_matches(address, words, count) && *XexExecutableModuleHandle == title;
}

bool tu75_install_villager_trade_gate(HANDLE title, VillagerTradeGate gate)
{
    enum { OpenTradeCall = 0x826100B8, TradeGateStub = 0x82C0BBC0 };
    static const uint32_t handled[] = {0x80610054, 0x2B030000, 0x419A0008, 0x4BC1342D, 0x38600001};
    static const uint32_t stock[] = {0x7FA4EB78, 0x814B0004, 0x7D4903A6, 0x4E800421, 0x813F077C};
    // The trade path already puts the merchant in r3 and the player reference in r4.
    const uint32_t hook = (uintptr_t)gate;
    const uint32_t stub[] = {
        0x7FE5FB78,                  // mr r5, r31, the villager
        0x7D465378,                  // mr r6, r10, the original trading-player setter
        0x3D800000 | (hook >> 16), 0x618C0000 | (hook & 0xFFFF),
        0x7D8903A6, 0x4E800421, 0x7C6903A6, 0x4E800420,
    };
    if (!tu75_matches(Tu75InteractionHandled, handled, 5) ||
        !tu75_matches(OpenTradeCall - 12, stock, 5) ||
        !tu75_write_trampoline(title, TradeGateStub, stub, sizeof stub / sizeof stub[0])) return false;

    const uint32_t branch = tu75_branch(OpenTradeCall, TradeGateStub, false);
    tu75_write_instruction(OpenTradeCall, branch);
    return tu75_matches(OpenTradeCall, &branch, 1);
}

bool tu75_server_villager(const void *villager)
{
    return *(const uintptr_t *)villager == VillagerVtable &&
        pointer_at(villager, EntityLevel) &&
        !((const uint8_t *)pointer_at(villager, EntityLevel))[LevelIsClient];
}

bool tu75_villager_is_trading(void *villager)
{
    return ((bool (*)(void *))(uintptr_t)IsTrading)(villager);
}

static const int *accessor_at(uintptr_t address)
{
    return *(const int *const *)address;
}

static const void *synched_entry(const void *data, const int *accessor)
{
    if (!data || !accessor || (unsigned)*accessor >= 255) return NULL;
    return pointer_at(data, (size_t)(*accessor + 1) * sizeof(void *));
}

static int synched_int(const void *villager, uintptr_t address)
{
    const void *entry = synched_entry(pointer_at(villager, EntityData), accessor_at(address));
    return entry ? int_at(entry, 12) : -1;
}

int tu75_villager_profession(const void *villager)
{
    return synched_int(villager, ProfessionAccessor);
}

bool tu75_villager_is_nitwit(const void *villager)
{
    return tu75_villager_profession(villager) % ProfessionCount == Nitwit;
}

int tu75_villager_career(const void *villager)
{
    return synched_int(villager, CareerAccessor);
}

int tu75_career_levels(int profession, int career)
{
    enum { CareerVectorStride = 16, TierVectorStride = 8 };
    const uint32_t *table = *(const uint32_t *const *)(uintptr_t)TradesByProfession;
    if (!table || (unsigned)profession >= ProfessionCount || career < 1) return 0;
    const uint32_t *group = table + profession * (CareerVectorStride / sizeof(*table));
    if (!group[0] || group[1] < group[0] || (group[1] - group[0]) / CareerVectorStride < (unsigned)career) return 0;
    const uint32_t *tiers = (const uint32_t *)(uintptr_t)(group[0] + (career - 1) * CareerVectorStride);
    return tiers[1] >= tiers[0] ? (int)((tiers[1] - tiers[0]) / TierVectorStride) : 0;
}

bool tu75_set_career(void *villager, int raw_profession, int career)
{
    void *data = pointer_at(villager, EntityData);
    const int *profession_field = accessor_at(ProfessionAccessor);
    const int *career_field = accessor_at(CareerAccessor);
    if (!synched_entry(data, profession_field) || !synched_entry(data, career_field)) return false;

    const SetEntityInt set = (SetEntityInt)(uintptr_t)SetSynchedInt;
    set(data, profession_field, raw_profession, true);
    set(data, career_field, career, true);
    write_int(villager, CareerLevel, 0);
    return true;
}

void tu75_destroy_offers(MerchantOffers *offers)
{
    if (!offers) return;
    ((void (*)(MerchantOffers *))(uintptr_t)DestroyOffers)(offers);
    ((void (*)(void *))(uintptr_t)GameFree)(offers);
}

void tu75_replace_offers(void *villager, MerchantOffers *replacement)
{
    MerchantOffers **field = (MerchantOffers **)((uint8_t *)villager + Offers);
    MerchantOffers *previous = *field;
    *field = replacement;
    write_int(villager, MerchantUpdateTimer, 0);
    tu75_destroy_offers(previous);
}
