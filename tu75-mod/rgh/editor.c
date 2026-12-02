#include "editor.h"
#include "editor_config.h"
#include "native.h"

enum {
    InteractSlot = VillagerVtable + 0x6B4,
    StockInteract = 0x8260FF20,
    ItemById = 0x823BFAE0,
    ItemStackItem = 0x823BA200,
    MakeStack = 0x823D2D90,
    DestroyStack = 0x823C8AE8,
    TakeStack = 0x82229340,
    CopyShared = 0x824F2308,
    ReleaseShared = 0x82223410,
    EmptyStack = 0x82C6BEB4,
    MakeRecipe = 0x8246F8E8,
    GenerateOffers = 0x825FF318,
    MerchantUpdateTimer = 0x780,
    PlayerGetItemInHand = 0x520,
    ItemMaxStackSlot = 0x24,
    GoldenHoe = 294,
    StackBytes = 68,
    RecipeBytes = 36,
    ConfigBytes = 2048,
};

typedef bool (*Interact)(void *villager, GameSharedPtr *player, const void *hand);
typedef void (*GetItemInHand)(GameSharedPtr *out, void *player, const void *hand);
typedef void *(*GetItem)(int id);
typedef void *(*Allocate)(size_t length);
typedef void (*Destroy)(void *object);

static bool load_config(EditorConfig *config)
{
    static const char path[] = "\\Device\\Harddisk0\\Partition1\\TU75VillagerEditor.txt";
    const ANSI_STRING name = {sizeof path - 1, sizeof path, path};
    const OBJECT_ATTRIBUTES attributes = {.name = &name};
    HANDLE file;
    IO_STATUS_BLOCK io;
    NTSTATUS status = NtCreateFile(&file, GENERIC_READ | SYNCHRONIZE, &attributes, &io, NULL,
        FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN, FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE);
    if (!NT_SUCCESS(status)) return false;

    // Read one extra byte so an oversized file can never apply a partial set of trades.
    char text[ConfigBytes + 1];
    const uint64_t offset = 0;
    status = NtReadFile(file, 0, NULL, NULL, &io, text, sizeof text, &offset);
    NtClose(file);
    if (!NT_SUCCESS(status) || io.information == 0 || io.information > ConfigBytes) return false;
    for (uint32_t i = 0; i < io.information; ++i) {
        if (!text[i]) return false;
    }
    text[io.information] = '\0';
    if (tu75_read_editor_config(text, config)) return true;
    tu75_report("TU75VillagerEditor.txt contains an invalid preset.");
    return false;
}

static void release_shared(GameSharedPtr stack)
{
    if (stack.control) ((Destroy)(uintptr_t)ReleaseShared)(stack.control);
}

static bool build_stack(const EditorStack *spec, GameSharedPtr *out)
{
    if (spec->id == 0) {
        const GameSharedPtr *empty = (const GameSharedPtr *)(uintptr_t)EmptyStack;
        ((void (*)(GameSharedPtr *, void *, void *, bool))(uintptr_t)CopyShared)(out, empty->object, empty->control, false);
        return out->object != NULL;
    }

    const GetItem by_id = (GetItem)(uintptr_t)ItemById;
    void *item = by_id(spec->id);
    if (!item || item == by_id(0)) return false;
    const uintptr_t *vtable = *(const uintptr_t *const *)item;
    const int max_stack = ((int (*)(void *))vtable[ItemMaxStackSlot / sizeof(*vtable)])(item);
    if (spec->count > max_stack) return false;

    void *stack = ((Allocate)(uintptr_t)GameAllocate)(StackBytes);
    if (!stack) return false;
    ((void (*)(void *, void *, int, int))(uintptr_t)MakeStack)(stack, item, spec->count, spec->data);
    ((void (*)(GameSharedPtr *, void *))(uintptr_t)TakeStack)(out, stack);
    if (out->control) return true;

    ((Destroy)(uintptr_t)DestroyStack)(stack);
    ((Destroy)(uintptr_t)GameFree)(stack);
    out->object = NULL;
    return false;
}

static void *build_recipe(const EditorTrade *trade)
{
    GameSharedPtr buy = {0};
    GameSharedPtr extra = {0};
    GameSharedPtr sell = {0};
    if (build_stack(&trade->buy, &buy) && build_stack(&trade->extra, &extra) && build_stack(&trade->sell, &sell)) {
        void *recipe = ((Allocate)(uintptr_t)GameAllocate)(RecipeBytes);
        if (recipe) {
            // The stock constructor takes these three shared pointers by value.
            ((void (*)(void *, GameSharedPtr *, GameSharedPtr *, GameSharedPtr *, int, int))(uintptr_t)MakeRecipe)(
                recipe, &buy, &extra, &sell, 0, trade->uses);
            return recipe;
        }
    }
    release_shared(buy);
    release_shared(extra);
    release_shared(sell);
    return NULL;
}

static MerchantOffers *build_offers(const EditorConfig *config)
{
    const Allocate allocate = (Allocate)(uintptr_t)GameAllocate;
    MerchantOffers *offers = allocate(sizeof(*offers));
    if (!offers) return NULL;
    offers->first = allocate(config->trade_count * sizeof(*offers->first));
    offers->last = offers->first;
    offers->capacity = offers->first;
    offers->reserved = 0;
    if (!offers->first) {
        tu75_destroy_offers(offers);
        return NULL;
    }
    offers->capacity += config->trade_count;
    for (size_t i = 0; i < config->trade_count; ++i) {
        void *recipe = build_recipe(&config->trades[i]);
        if (!recipe) {
            tu75_destroy_offers(offers);
            return NULL;
        }
        *offers->last++ = recipe;
    }
    return offers;
}

static bool apply_edit(void *villager, const EditorConfig *config)
{
    const int old = tu75_villager_profession(villager);
    if (old < 0) return false;
    const int old_group = old % ProfessionCount;
    const bool keep = config->profession == Tu75EditorKeepProfession;
    const int profession = keep ? old_group : config->profession;
    const int raw = old - old_group + profession;
    if (config->trade_count == 0) {
        if (profession != Nitwit && !tu75_career_levels(profession, 1)) return false;
        if (!tu75_set_career(villager, raw, 0)) return false;
        tu75_replace_offers(villager, NULL);
        write_int(villager, MerchantUpdateTimer, 0);
        if (profession != Nitwit) ((Destroy)(uintptr_t)GenerateOffers)(villager);
        return true;
    }

    if (profession == Nitwit) return false;
    int career = keep ? tu75_villager_career(villager) : config->career;
    if (career < 1) career = 1;
    const int levels = tu75_career_levels(profession, career);
    if (!levels) return false;
    MerchantOffers *offers = build_offers(config);
    if (!offers) return false;
    if (!tu75_set_career(villager, raw, career)) {
        tu75_destroy_offers(offers);
        return false;
    }
    tu75_replace_offers(villager, offers);
    write_int(villager, CareerLevel, levels);
    write_int(villager, MerchantUpdateTimer, 0);
    return true;
}

static bool holds_editor_tool(void *player, const void *hand)
{
    const uintptr_t *vtable = *(const uintptr_t *const *)player;
    GameSharedPtr stack = {0};
    ((GetItemInHand)vtable[PlayerGetItemInHand / sizeof(*vtable)])(&stack, player, hand);
    const void *item = stack.object ? ((void *(*)(void *))(uintptr_t)ItemStackItem)(stack.object) : NULL;
    release_shared(stack);
    return item && item == ((GetItem)(uintptr_t)ItemById)(GoldenHoe);
}

static bool editor_interact(void *villager, GameSharedPtr *player, const void *hand)
{
    EditorConfig config;
    if (tu75_server_villager(villager) && player->object && !pointer_at(villager, TradingPlayer) &&
        !((bool (*)(void *))(uintptr_t)IsBaby)(villager) && holds_editor_tool(player->object, hand) &&
        load_config(&config)) {
        if (apply_edit(villager, &config)) {
            if (player->control) ((Destroy)(uintptr_t)ReleaseShared)(player->control);
            tu75_report("Applied villager edit. Use an empty hand to inspect the offers.");
            return true;
        }
        tu75_report("The villager edit could not be applied. Check the career and registered item IDs.");
    }
    return ((Interact)(uintptr_t)StockInteract)(villager, player, hand);
}

bool tu75_install_editor(HANDLE title)
{
    static const uint32_t slot[] = {StockInteract};
    static const uint32_t interact[] = {0x7D8802A6, 0x4857E751, 0x9421FF10, 0x7C9D2378};
    static const uint32_t item_lookup[] = {0x3D6082C7, 0x7C641B78, 0x396BBDA8, 0x386B004C};
    static const uint32_t recipe[] = {0x7D8802A6, 0x4871ED81, 0x9421FF50, 0x7C7E1B78};
    static const uint32_t destroy_offers[] = {0x7D8802A6, 0x4871EAF9, 0x9421FF90, 0x83C30000};
    static const uint32_t sync[] = {0x7D8802A6, 0x4896A1DD, 0x9421FF80, 0x81640000};
    if (!tu75_matches(InteractSlot, slot, 1) || !tu75_matches(StockInteract, interact, 4) ||
        !tu75_matches(ItemById, item_lookup, 4) || !tu75_matches(MakeRecipe, recipe, 4) ||
        !tu75_matches(DestroyOffers, destroy_offers, 4) || !tu75_matches(SetSynchedInt, sync, 4) ||
        *XexExecutableModuleHandle != title) return false;

    const uint32_t replacement = (uintptr_t)editor_interact;
    tu75_write_instruction(InteractSlot, replacement);
    return tu75_matches(InteractSlot, &replacement, 1);
}
