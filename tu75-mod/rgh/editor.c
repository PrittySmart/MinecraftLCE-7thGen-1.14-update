#include "editor.h"
#include "editor_config.h"
#include "editor_menu.h"
#include "editor_ui.h"
#include "native.h"

#include <stdatomic.h>

enum {
#ifndef TU75_COMBINED_PLUGIN
    SelectInteraction = 0x8260FF68,
    SpecialInteraction = 0x8260FF6C,
    OrdinaryInteraction = 0x8260FFF4,
    EditorInteractionStub = 0x82C0BB80,
#endif
    HandledInteraction = 0x8260FFD8,
    SetTradingPlayerCall = 0x826100B8,
    ContinueOpeningTrade = 0x826100BC,
    EditorTradeStub = 0x82C0BBC0,
    ItemById = 0x823BFAE0,
    ItemId = 0x823BFAB0,
    GetMainHand = 0x8241B550,
    IsCrouching = 0x8233FA78,
    PlayerInventory = 0x5F8,
    PlayerInstantBuild = 0x70B,
    InventoryVtable = 0x82043B64,
    InventoryItems = 0x08,
    InventorySize = 0x0C,
    ItemStackCount = 0x08,
    ItemStackTag = 0x14,
    ItemStackData = 0x1C,
    StackHoverName = 0x823D9248,
    DestroyWideString = 0x82226D38,
    MakeStack = 0x823D2D90,
    DestroyStack = 0x823C8AE8,
    TakeStack = 0x82229340,
    EmptyStack = 0x82C6BEB4,
    MakeRecipe = 0x8246F8E8,
    GenerateOffers = 0x825FF318,
    ItemMaxStackSlot = 0x24,
    TagCopySlot = 0x1C,
    GoldenHoe = 294,
    StackBytes = 68,
    RecipeBytes = 36,
    OfferRewardsXp = 0x20,
    EntityRuntimeId = 0x0C,
    EntityUuidString = 0x258,
    MaxUuidChars = 64,
    ConfigBytes = 2048,
};

typedef void *(*GetItem)(int id);
typedef void *(*Allocate)(size_t length);
typedef void (*Destroy)(void *object);
typedef void (*SetTradingPlayer)(void *merchant, const GameSharedPtr *player);

typedef struct {
    union {
        uint16_t small[8];
        const uint16_t *heap;
    } text;
    unsigned length;
    unsigned capacity;
} GameWideString;

_Static_assert(sizeof(GameWideString) == 24, "TU75 wide string layout");

typedef struct {
    GameSharedPtr item;
    const void *tag;
} InventoryIdentity;

typedef struct {
    HANDLE title;
    const void *level;
    int entity_id;
    int player_id;
    size_t uuid_length;
    uint16_t uuid[MaxUuidChars];
    int profession;
    int career;
    const MerchantOffers *offers;
    size_t offer_count;
    const void *recipes[Tu75EditorMaxTrades];
    // The server rechecks these identities using live inventory pointers when applying a draft.
    InventoryIdentity inventory[EditorInventorySlots];
    EditorDraft draft;
} EditorSession;

enum { Idle, Capturing, Ready, Editing, Pending, Applying };
static _Atomic int editor_state;
static _Atomic HANDLE editor_title;
static _Atomic HANDLE free_trade_title;
static _Atomic HANDLE observed_title;
static EditorSession session;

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

static void *stack_item(const void *stack)
{
    return ((void *(*)(const void *))(uintptr_t)ItemStackItem)(stack);
}

static int item_stack_limit(void *item)
{
    const uintptr_t *vtable = *(const uintptr_t *const *)item;
    return ((int (*)(void *))vtable[ItemMaxStackSlot / sizeof(*vtable)])(item);
}

static const GameSharedPtr *inventory_items(const void *player)
{
    const void *inventory = pointer_at(player, PlayerInventory);
    if (!inventory || (uintptr_t)pointer_at(inventory, 0) != InventoryVtable ||
        int_at(inventory, InventorySize) != EditorInventorySlots) return NULL;
    return pointer_at(inventory, InventoryItems);
}

static EditorStack describe_stack(const GameSharedPtr *stack)
{
    if (!stack->object) return (EditorStack){0};
    const void *item = stack_item(stack->object);
    const int id = ((int (*)(const void *))(uintptr_t)ItemId)(item);
    if (id <= 0 || int_at(stack->object, ItemStackCount) <= 0) return (EditorStack){0};
    return (EditorStack){id, int_at(stack->object, ItemStackCount), int_at(stack->object, ItemStackData)};
}

static void describe_name(const void *stack, uint16_t label[EditorItemNameChars])
{
    GameWideString name;
    ((void (*)(GameWideString *, const void *))(uintptr_t)StackHoverName)(&name, stack);
    const uint16_t *text = name.capacity < 8 ? name.text.small : name.text.heap;
    unsigned length = name.length < EditorItemNameChars ? name.length : EditorItemNameChars - 1;
    if (length && text[length - 1] >= 0xD800 && text[length - 1] <= 0xDBFF) --length;
    for (unsigned i = 0; i < length; ++i) label[i] = text[i] < 32 ? ' ' : text[i];
    label[length] = 0;
    ((void (*)(GameWideString *))(uintptr_t)DestroyWideString)(&name);
}

static bool build_stack(const EditorStack *spec, GameSharedPtr *out, const void *sample)
{
    if (spec->id == 0) {
        const GameSharedPtr *empty = (const GameSharedPtr *)(uintptr_t)EmptyStack;
        tu75_retain_shared(out, empty);
        return out->object != NULL;
    }

    const GetItem by_id = (GetItem)(uintptr_t)ItemById;
    void *item = sample ? stack_item(sample) : by_id(spec->id);
    if (!item || item == by_id(0)) return false;
    if (spec->count < 1 || spec->count > item_stack_limit(item)) return false;

    void *stack = ((Allocate)(uintptr_t)GameAllocate)(StackBytes);
    if (!stack) return false;
    ((void (*)(void *, void *, int, int))(uintptr_t)MakeStack)(stack, item, spec->count, spec->data);
    const void *tag = sample ? pointer_at(sample, ItemStackTag) : NULL;
    if (tag) {
        const uintptr_t *vtable = *(const uintptr_t *const *)tag;
        void *copy = ((void *(*)(const void *))vtable[TagCopySlot / sizeof(*vtable)])(tag);
        *(void **)((uint8_t *)stack + ItemStackTag) = copy;
        if (!copy) goto failed;
    }
    ((void (*)(GameSharedPtr *, void *))(uintptr_t)TakeStack)(out, stack);
    if (out->control) return true;

failed:
    ((Destroy)(uintptr_t)DestroyStack)(stack);
    ((Destroy)(uintptr_t)GameFree)(stack);
    out->object = NULL;
    return false;
}

static bool build_trade_stack(const EditorStack *spec, GameSharedPtr *out, const GameSharedPtr *original,
    unsigned slot, const GameSharedPtr *inventory)
{
    if (slot) {
        if (!inventory || slot > EditorInventorySlots) return false;
        const GameSharedPtr *current = &inventory[slot - 1];
        const InventoryIdentity *expected = &session.inventory[slot - 1];
        if (!current->object || current->object != expected->item.object || current->control != expected->item.control ||
            pointer_at(current->object, ItemStackTag) != expected->tag) return false;
        const EditorStack actual = describe_stack(current);
        return actual.id == spec->id && actual.data == spec->data && build_stack(spec, out, current->object);
    }
    if (original && spec->id) {
        tu75_retain_shared(out, original);
        return out->object != NULL;
    }
    return build_stack(spec, out, NULL);
}

static void *build_recipe(const EditorTrade *trade, const EditorTradeSource *source, const GameSharedPtr *inventory)
{
    const GameSharedPtr *original = source && source->original >= 0 ? session.recipes[source->original] : NULL;
    const EditorStack *const specs[] = {&trade->buy, &trade->extra, &trade->sell};
    GameSharedPtr stacks[EditorTradeSlots] = {0};
    for (size_t i = 0; i < EditorTradeSlots; ++i) {
        if (!build_trade_stack(specs[i], &stacks[i], original ? &original[i] : NULL,
                source ? source->slots[i] : 0, inventory)) goto failed;
    }
    void *recipe = ((Allocate)(uintptr_t)GameAllocate)(RecipeBytes);
    if (recipe) {
        // The stock constructor takes these three shared pointers by value.
        const bool unchanged = original && !source->changed;
        const int used = unchanged ? int_at(original, OfferUses) : 0;
        const int limit = unchanged ? int_at(original, OfferMaxUses) : trade->uses;
        ((void (*)(void *, GameSharedPtr *, GameSharedPtr *, GameSharedPtr *, int, int))(uintptr_t)MakeRecipe)(
            recipe, &stacks[0], &stacks[1], &stacks[2], used, limit);
        if (original) ((uint8_t *)recipe)[OfferRewardsXp] = ((const uint8_t *)original)[OfferRewardsXp];
        return recipe;
    }
failed:
    for (size_t i = 0; i < EditorTradeSlots; ++i) tu75_release_shared(stacks[i]);
    return NULL;
}

static MerchantOffers *build_offers(const EditorConfig *config, const EditorTradeSource *sources,
    const GameSharedPtr *inventory)
{
    const Allocate allocate = (Allocate)(uintptr_t)GameAllocate;
    MerchantOffers *offers = allocate(sizeof(*offers));
    if (!offers) return NULL;
    offers->first = config->trade_count ? allocate(config->trade_count * sizeof(*offers->first)) : NULL;
    offers->last = offers->first;
    offers->capacity = offers->first;
    offers->reserved = 0;
    if (!config->trade_count) return offers;
    if (!offers->first) {
        tu75_destroy_offers(offers);
        return NULL;
    }
    offers->capacity += config->trade_count;
    for (size_t i = 0; i < config->trade_count; ++i) {
        void *recipe = build_recipe(&config->trades[i], sources ? &sources[i] : NULL, inventory);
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
        if (profession != Nitwit) {
            ((Destroy)(uintptr_t)GenerateOffers)(villager);
            write_int(villager, CareerLevel, EditedCareerLevel);
        }
        return true;
    }

    if (profession == Nitwit) return false;
    int career = keep ? tu75_villager_career(villager) : config->career;
    if (career < 1) career = 1;
    const int levels = tu75_career_levels(profession, career);
    if (!levels) return false;
    MerchantOffers *offers = build_offers(config, NULL, NULL);
    if (!offers) return false;
    if (!tu75_set_career(villager, raw, career)) {
        tu75_destroy_offers(offers);
        return false;
    }
    tu75_replace_offers(villager, offers);
    write_int(villager, CareerLevel, EditedCareerLevel);
    return true;
}

static const uint16_t *entity_uuid(const void *villager, size_t *length)
{
    // TU75 generates "ent" followed by 32 hexadecimal characters. Compare
    // the stored string as-is so IDs read from older worlds work too.
    const void *name = (const uint8_t *)villager + EntityUuidString;
    const unsigned chars = (unsigned)int_at(name, 16);
    const unsigned capacity = (unsigned)int_at(name, 20);
    if (!chars || chars > MaxUuidChars || chars > capacity) return NULL;
    *length = chars;
    return capacity < 8 ? name : pointer_at(name, 0);
}

static size_t count_offers(const MerchantOffers *offers)
{
    return offers && offers->first ? (size_t)(offers->last - offers->first) : 0;
}

static void capture_inventory(const void *player)
{
    const GameSharedPtr *items = inventory_items(player);
    for (size_t i = 0; i < EditorInventorySlots; ++i) {
        EditorInventoryItem *entry = &session.draft.inventory[i];
        entry->stack = items ? describe_stack(&items[i]) : (EditorStack){0};
        entry->name[0] = 0;
        entry->limit = 0;
        if (!entry->stack.id) continue;
        const int limit = item_stack_limit(stack_item(items[i].object));
        if (limit < 1) {
            entry->stack.id = 0;
            continue;
        }
        entry->limit = limit <= 64 ? (unsigned)limit : 64;
        session.inventory[i] = (InventoryIdentity){items[i], pointer_at(items[i].object, ItemStackTag)};
        describe_name(items[i].object, entry->name);
    }
}

static bool capture_session(void *villager, const void *player)
{
    size_t length = 0;
    const uint16_t *uuid = entity_uuid(villager, &length);
    const int profession = tu75_villager_profession(villager);
    const int career = tu75_villager_career(villager);
    const MerchantOffers *offers = pointer_at(villager, Offers);
    const size_t count = count_offers(offers);
    if (profession < 0 || career < 0 || count > Tu75EditorMaxTrades) return false;

    session.title = *XexExecutableModuleHandle;
    session.level = pointer_at(villager, EntityLevel);
    session.entity_id = int_at(villager, EntityRuntimeId);
    session.player_id = int_at(player, EntityRuntimeId);
    session.uuid_length = uuid ? length : 0;
    for (size_t i = 0; i < session.uuid_length; ++i) session.uuid[i] = uuid[i];
    session.profession = profession;
    session.career = career;
    session.offers = offers;
    session.offer_count = count;
    session.draft.changed = false;
    session.draft.offers_changed = false;
    session.draft.use_preset = false;
    session.draft.can_make_free = atomic_load(&free_trade_title) == session.title;
    EditorConfig *config = &session.draft.config;
    config->profession = profession % ProfessionCount;
    config->career = config->profession == Nitwit ? 0 : career;
    config->trade_count = count;
    for (size_t i = 0; i < count; ++i) {
        const GameSharedPtr *recipe = offers->first[i];
        if (!recipe) return false;
        session.recipes[i] = recipe;
        session.draft.sources[i] = (EditorTradeSource){.original = (int)i};
        EditorTrade *trade = &config->trades[i];
        EditorStack *const stacks[] = {&trade->buy, &trade->extra, &trade->sell};
        trade->uses = int_at(recipe, OfferMaxUses);
        for (size_t slot = 0; slot < EditorTradeSlots; ++slot) {
            uint16_t *name = session.draft.original_names[i][slot];
            name[0] = 0;
            *stacks[slot] = describe_stack(&recipe[slot]);
            if (stacks[slot]->id) describe_name(recipe[slot].object, name);
        }
        session.draft.sources[i].free = !trade->buy.id && !trade->extra.id && trade->sell.id;
    }
    capture_inventory(player);
    return true;
}

static bool same_villager(const void *villager)
{
    if (session.title != *XexExecutableModuleHandle || session.level != pointer_at(villager, EntityLevel) ||
        session.entity_id != int_at(villager, EntityRuntimeId)) return false;
    if (!session.uuid_length) return true;
    size_t length;
    const uint16_t *uuid = entity_uuid(villager, &length);
    if (!uuid || length != session.uuid_length) return false;
    for (size_t i = 0; i < length; ++i) {
        if (uuid[i] != session.uuid[i]) return false;
    }
    return true;
}

static bool apply_draft(void *villager, const void *player)
{
    if (session.draft.use_preset) {
        EditorConfig config;
        return load_config(&config) && apply_edit(villager, &config);
    }

    const MerchantOffers *offers = pointer_at(villager, Offers);
    if (offers != session.offers || count_offers(offers) != session.offer_count ||
        tu75_villager_profession(villager) != session.profession || tu75_villager_career(villager) != session.career) return false;
    for (size_t i = 0; i < session.offer_count; ++i) {
        if (offers->first[i] != session.recipes[i]) return false;
    }

    const EditorConfig *config = &session.draft.config;
    const int raw = session.profession - session.profession % ProfessionCount + config->profession;
    const int career = config->career == 0 && config->trade_count ? 1 : config->career;
    if (config->profession != Nitwit && !tu75_career_levels(config->profession, career ? career : 1)) return false;

    if (!session.draft.offers_changed && !config->trade_count && career == 0) return apply_edit(villager, config);
    MerchantOffers *replacement = NULL;
    if (session.draft.offers_changed && config->profession != Nitwit) {
        replacement = build_offers(config, session.draft.sources, inventory_items(player));
        if (!replacement) return false;
    }
    if (!tu75_set_career(villager, raw, career)) {
        tu75_destroy_offers(replacement);
        return false;
    }
    if (session.draft.offers_changed) tu75_replace_offers(villager, replacement);
    if (config->profession != Nitwit) write_int(villager, CareerLevel, EditedCareerLevel);
    return true;
}

void tu75_tick_editor(void *ui)
{
    static HANDLE ui_title;
    const HANDLE title = *XexExecutableModuleHandle;
    if (title != ui_title) {
        int old = Editing;
        atomic_compare_exchange_strong(&editor_state, &old, Idle);
        old = Pending;
        atomic_compare_exchange_strong(&editor_state, &old, Idle);
        ui_title = title;
    }

    int phase = Ready;
    if (atomic_compare_exchange_strong(&editor_state, &phase, Editing)) {
        if (!title || title != session.title) {
            atomic_store(&editor_state, Idle);
            return;
        }
        tu75_begin_editor_ui();
    } else if (phase != Editing) {
        return;
    }
    const EditorUiResult result = tu75_editor_ui_tick(ui, &session.draft);
    if (result == EditorSaved) tu75_report("Queued villager draft.");
    if (result != EditorRunning) atomic_store(&editor_state, result == EditorSaved ? Pending : Idle);
}

static void use_editor(void *villager, const void *player)
{
    int phase = Idle;
    if (atomic_compare_exchange_strong(&editor_state, &phase, Capturing)) {
        bool captured = capture_session(villager, player);
        tu75_report(captured ? "Selected a villager for editing." : "Couldn't read this villager's trades.");
        atomic_store(&editor_state, captured ? Ready : Idle);
    } else if (phase == Pending && session.player_id == int_at(player, EntityRuntimeId) &&
            atomic_compare_exchange_strong(&editor_state, &phase, Applying)) {
        if (same_villager(villager)) {
            tu75_report(apply_draft(villager, player) ? "Applied villager edit."
                : "Couldn't apply the villager edit. Check the preset or reopen the editor with the items still in their slots.");
            atomic_store(&editor_state, Idle);
        } else {
            // Starting work on another villager replaces the previous draft.
            atomic_store(&editor_state, capture_session(villager, player) ? Ready : Idle);
        }
    }
}

bool tu75_try_editor(void *villager, void *player, const void *item)
{
    const HANDLE title = *XexExecutableModuleHandle;
    if (!player || !title || atomic_load(&editor_title) != title) return false;
    // This ability follows the interacting player's game mode, including in mixed-mode worlds.
    if (!((const uint8_t *)player)[PlayerInstantBuild]) return false;
    const bool server = tu75_server_villager(villager);
    bool edit_requested = ((bool (*)(void *))(uintptr_t)IsCrouching)(player);
    if (!edit_requested) {
        const void *hoe = ((GetItem)(uintptr_t)ItemById)(GoldenHoe);
        if (!hoe) return false;
        edit_requested = item == hoe;
        if (!edit_requested) {
            GameSharedPtr held = {0};
            ((void (*)(GameSharedPtr *, void *))(uintptr_t)GetMainHand)(&held, player);
            const void *main_item = held.object ? ((void *(*)(void *))(uintptr_t)ItemStackItem)(held.object) : NULL;
            tu75_release_shared(held);
            edit_requested = main_item == hoe;
        }
    }
    if (server && atomic_exchange(&observed_title, title) != title) {
        tu75_report(edit_requested ? "Villager interaction requested the editor."
            : "Villager interaction reached the editor with no golden hoe or crouch.");
    }
    if (!edit_requested || ((bool (*)(void *))(uintptr_t)IsBaby)(villager)) return false;

    if (server) {
        if (tu75_villager_is_nitwit(villager) || !tu75_villager_is_trading(villager)) use_editor(villager, player);
        else tu75_report("Close this villager's active trade before editing.");
    }
    return true;
}

static uintptr_t before_opening_trade(void *merchant, const GameSharedPtr *player, void *villager,
    SetTradingPlayer set_player)
{
    if (tu75_try_editor(villager, player->object, NULL)) return HandledInteraction;
    if (int_at(villager, CareerLevel) == EditedCareerLevel && tu75_server_villager(villager)) {
        const size_t count = count_offers(pointer_at(villager, Offers));
        char message[] = "?? edited offers handed to TU75 trading.";
        if (count < 100) {
            message[0] = '0' + count / 10;
            message[1] = '0' + count % 10;
        }
        tu75_report(message);
    }
    set_player(merchant, player);
    return ContinueOpeningTrade;
}

#ifndef TU75_COMBINED_PLUGIN
static uintptr_t editor_interaction(const void *item, void *villager, const void *special_item, void *player)
{
    if (item == special_item) return SpecialInteraction;
    return tu75_try_editor(villager, player, item) ? HandledInteraction : OrdinaryInteraction;
}
#endif

static bool install_free_trades(HANDLE title)
{
    enum { BranchWord = 3 };
    static const struct {
        uintptr_t branch;
        uint32_t stock[5];
        uint32_t patched;
    } checks[] = {
        // The server and client each reject an empty first cost before checking the counts.
        {0x82963AE0, {0x4BA60605, 0x5469063E, 0x2B090000, 0x409A01EC, 0x80610060}, 0x60000000},
        {0x82822654, {0x4BBA1A91, 0x5469063E, 0x2B090000, 0x409A01DC, 0x80610058}, 0x60000000},
        // Draw the trade prompt when the first cost and number of matches are both zero.
        {0x828201E8, {0x4BBA6D3D, 0x7C7F1B78, 0x2F030000, 0x4099004C, 0x806100C8}, 0x4198004C},
    };
    const size_t count = sizeof checks / sizeof checks[0];
    for (size_t i = 0; i < count; ++i) {
        if (!tu75_matches(checks[i].branch - BranchWord * sizeof(uint32_t), checks[i].stock, 5)) return false;
    }
    for (size_t i = 0; i < count; ++i) {
        if (*XexExecutableModuleHandle != title) return false;
        tu75_write_instruction(checks[i].branch, checks[i].patched);
        if (tu75_matches(checks[i].branch, &checks[i].patched, 1)) continue;
        for (size_t done = i; done > 0 && *XexExecutableModuleHandle == title; --done) {
            const size_t previous = done - 1;
            if (tu75_matches(checks[previous].branch, &checks[previous].patched, 1)) {
                tu75_write_instruction(checks[previous].branch, checks[previous].stock[BranchWord]);
            }
        }
        return false;
    }
    return true;
}

bool tu75_install_editor(HANDLE title)
{
#ifndef TU75_COMBINED_PLUGIN
    static const uint32_t select[] = {0x4BDAA2A9, 0x3D2082C7, 0x8169BC7C, 0x7F035840, 0x409A008C, 0x93C10058};
    if (!tu75_matches(SelectInteraction - 16, select, sizeof select / sizeof select[0])) {
        tu75_report("The standalone editor interaction instructions differ from stock TU75.");
        return false;
    }
#endif
    static const uint32_t handled[] = {0x80610054, 0x2B030000, 0x419A0008, 0x4BC1342D, 0x38600001};
    static const uint32_t trade_call[] = {0x7FA4EB78, 0x814B0004, 0x7D4903A6, 0x4E800421, 0x813F077C};
    static const uint32_t item_lookup[] = {0x3D6082C7, 0x7C641B78, 0x396BBDA8, 0x386B004C};
    static const uint32_t item_id[] = {0x7C641B78, 0x2B030000, 0x409A0008, 0x4E800020};
    static const uint32_t uuid_read[] = {0x38840258, 0x7C7F1B78, 0x4BEDB90D};
    static const uint32_t recipe[] = {0x7D8802A6, 0x4871ED81, 0x9421FF50, 0x7C7E1B78};
    static const uint32_t destroy_offers[] = {0x7D8802A6, 0x4871EAF9, 0x9421FF90, 0x83C30000};
    static const uint32_t sync[] = {0x7D8802A6, 0x4896A1DD, 0x9421FF80, 0x81640000};
    static const uint32_t is_trading[] = {0x7D8802A6, 0x9181FFF8, 0xFBE1FFF0, 0x9421FF90};
    static const uint32_t main_hand[] = {0x81640000, 0x3D4082C7, 0x7C7F1B78, 0x812B052C, 0x80AAB240};
    static const uint32_t crouching[] = {0x80C7000C, 0x54C3FFFE, 0x4E800020, 0x38600000};
    // The stock spawn egg checks the same ability before consuming an item.
    static const uint32_t instant_build[] = {0x89090000 | PlayerInstantBuild, 0x2B080000, 0x409A0010};
    static const uint32_t inventory[] = {0x806405F8, 0x4BF016B1};
    static const uint32_t inventory_items_read[] = {0x81790008, 0x3BC00000, 0x3B800000, 0x7D7B5A14};
    static const uint32_t stack_name[] = {0x7D8802A6, 0x487B5421, 0x9421FF00};
    static const uint32_t destroy_name[] = {0x81630014, 0x7C7F1B78, 0x2B0B0008};
    static const uint32_t copy_tag[] = {0x81630000, 0x814B001C, 0x7D4903A6, 0x4E800421};
    if (!tu75_matches(0x824C28C4, inventory, 2) || !tu75_matches(0x823CD3D4, inventory_items_read, 4) ||
        !tu75_matches(StackHoverName, stack_name, 3) || !tu75_matches(DestroyWideString + 0x10, destroy_name, 3) ||
        !tu75_matches(0x823D2E50, copy_tag, 4)) {
        tu75_report("The editor's inventory or item name functions differ from stock TU75.");
        return false;
    }
    if (!tu75_matches(HandledInteraction, handled, sizeof handled / sizeof handled[0]) ||
        !tu75_matches(SetTradingPlayerCall - 12, trade_call, sizeof trade_call / sizeof trade_call[0]) ||
        !tu75_matches(IsCrouching + 0x24, crouching, sizeof crouching / sizeof crouching[0]) ||
        !tu75_matches(0x825898BC, instant_build, sizeof instant_build / sizeof instant_build[0]) ||
        !tu75_matches(ItemById, item_lookup, 4) || !tu75_matches(MakeRecipe, recipe, 4) ||
        !tu75_matches(ItemId, item_id, 4) || !tu75_matches(0x8234CA64, uuid_read, 3) ||
        !tu75_matches(DestroyOffers, destroy_offers, 4) || !tu75_matches(SetSynchedInt, sync, 4) ||
        !tu75_matches(IsTrading, is_trading, sizeof is_trading / sizeof is_trading[0]) ||
        !tu75_matches(GetMainHand + 0x10, main_hand, sizeof main_hand / sizeof main_hand[0]) ||
        *XexExecutableModuleHandle != title) {
        tu75_report("The editor's item or villager functions differ from stock TU75.");
        return false;
    }

#ifndef TU75_COMBINED_PLUGIN
    // r3 holds the selected item, r31 the villager, and r11 the special item
    // tested by the displaced branch. r29 points to the player's shared pointer.
    const uint32_t hook = (uintptr_t)editor_interaction;
    const uint32_t stub[] = {
        0x7FE4FB78,                  // mr r4, r31
        0x7D655B78,                  // mr r5, r11
        0x80DD0000,                  // lwz r6, 0(r29)
        0x3D800000 | (hook >> 16),    // lis r12, high half
        0x618C0000 | (hook & 0xFFFF), // ori r12, r12, low half
        0x7D8903A6,                  // mtctr r12
        0x4E800421,                  // bctrl
        0x7C6903A6,                  // mtctr r3
        0x4E800420,                  // bctr to the selected stock path
    };
    if (!tu75_write_trampoline(title, EditorInteractionStub, stub, sizeof stub / sizeof stub[0])) return false;
#endif

    // The merchant and player reference are already in r3 and r4. Forward
    // the villager and the stock setter before Minecraft creates the menu.
    const uint32_t open_hook = (uintptr_t)before_opening_trade;
    const uint32_t open_stub[] = {
        0x7FE5FB78,                  // mr r5, r31
        0x7D465378,                  // mr r6, r10
        0x3D800000 | (open_hook >> 16),
        0x618C0000 | (open_hook & 0xFFFF),
        0x7D8903A6,                  // mtctr r12
        0x4E800421,                  // bctrl
        0x7C6903A6,                  // mtctr r3
        0x4E800420,                  // bctr to the selected stock path
    };
    if (!tu75_write_trampoline(title, EditorTradeStub, open_stub, sizeof open_stub / sizeof open_stub[0])) return false;
    if (!tu75_install_editor_menu(title)) {
        tu75_report("Couldn't verify the native Minecraft menu hook.");
        return false;
    }
    const uint32_t trade_branch = tu75_branch(SetTradingPlayerCall, EditorTradeStub, false);
    tu75_write_instruction(SetTradingPlayerCall, trade_branch);
    if (!tu75_matches(SetTradingPlayerCall, &trade_branch, 1)) return false;
#ifndef TU75_COMBINED_PLUGIN
    const uint32_t branch = tu75_branch(SelectInteraction, EditorInteractionStub, false);
    tu75_write_instruction(SelectInteraction, branch);
    if (!tu75_matches(SelectInteraction, &branch, 1)) return false;
#endif
    const bool free_trades = install_free_trades(title);
    atomic_store(&free_trade_title, free_trades ? title : 0);
    tu75_report(free_trades ? "Enabled free villager trades."
        : "Free trades are unavailable because the stock trade checks differ from TU75.");
    atomic_store(&editor_title, title);
    return true;
}
