#ifndef TU75_RGH_NATIVE_H
#define TU75_RGH_NATIVE_H

#include "api.h"

enum {
    VillagerVtable = 0x8208DA24,
    SetSynchedInt = 0x82224498,
    IsBaby = 0x821E2778,
    ProfessionAccessor = 0x82C7EDF4,
    CareerAccessor = 0x82C7EDF8,
    TradesByProfession = 0x82C7EECC,
    GameAllocate = 0x82AE5180,
    GameFree = 0x82B8E638,
    DestroyOffers = 0x8246FB80,
    EntityLevel = 0xF8,
    EntityData = 0x1F8,
    LevelIsClient = 0x15C,
    VillageTickCountdown = 0x764,
    TradingPlayer = 0x774,
    Offers = 0x77C,
    MerchantUpdateTimer = 0x780,
    CareerLevel = 0x7A8,
    OfferUses = 0x18,
    OfferMaxUses = 0x1C,
    EditedCareerLevel = 1000,
    ProfessionCount = 6,
    Nitwit = 5,
};

typedef struct {
    void *object;
    void *control;
} __attribute__((aligned(8))) GameSharedPtr;

typedef struct {
    void **first;
    void **last;
    void **capacity;
    uint32_t reserved;
} MerchantOffers;

static inline void *pointer_at(const void *object, size_t offset)
{
    return *(void *const *)((const uint8_t *)object + offset);
}

static inline int int_at(const void *object, size_t offset)
{
    return *(const int *)((const uint8_t *)object + offset);
}

static inline void write_int(void *object, size_t offset, int value)
{
    *(int *)((uint8_t *)object + offset) = value;
}

bool tu75_matches(uintptr_t address, const uint32_t *expected, size_t count);
bool tu75_server_villager(const void *villager);
int tu75_career_levels(int profession, int career);
int tu75_villager_profession(const void *villager);
int tu75_villager_career(const void *villager);
void tu75_retain_shared(GameSharedPtr *out, const GameSharedPtr *source);
void tu75_release_shared(GameSharedPtr pointer);
bool tu75_set_career(void *villager, int raw_profession, int career);
void tu75_replace_offers(void *villager, MerchantOffers *replacement);
void tu75_destroy_offers(MerchantOffers *offers);

#endif
