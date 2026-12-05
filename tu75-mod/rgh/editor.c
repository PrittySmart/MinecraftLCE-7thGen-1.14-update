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
    ItemStackCount = 0x08,
    ItemStackData = 0x1C,
    MakeStack = 0x823D2D90,
    DestroyStack = 0x823C8AE8,
    TakeStack = 0x82229340,
    EmptyStack = 0x82C6BEB4,
    MakeRecipe = 0x8246F8E8,
    GenerateOffers = 0x825FF318,
    ItemMaxStackSlot = 0x24,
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
    HANDLE title;
    const void *level;
    int entity_id;
    size_t uuid_length;
    uint16_t uuid[MaxUuidChars];
    int profession;
    int career;
    const MerchantOffers *offers;
    size_t offer_count;
    const void *recipes[Tu75EditorMaxTrades];
    EditorDraft draft;
} EditorSession;

enum { Idle, Capturing, Ready, Editing, Pending, Applying };
static _Atomic int editor_state;
static _Atomic HANDLE editor_title;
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

static bool build_stack(const EditorStack *spec, GameSharedPtr *out)
{
    if (spec->id == 0) {
        const GameSharedPtr *empty = (const GameSharedPtr *)(uintptr_t)EmptyStack;
        tu75_retain_shared(out, empty);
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
    tu75_release_shared(buy);
    tu75_release_shared(extra);
    tu75_release_shared(sell);
    return NULL;
}

static void *copy_recipe(const void *source)
{
    void *recipe = ((Allocate)(uintptr_t)GameAllocate)(RecipeBytes);
    if (!recipe) return NULL;
    const GameSharedPtr *original = source;
    GameSharedPtr stacks[3] = {0};
    for (size_t i = 0; i < 3; ++i) tu75_retain_shared(&stacks[i], &original[i]);
    ((void (*)(void *, GameSharedPtr *, GameSharedPtr *, GameSharedPtr *, int, int))(uintptr_t)MakeRecipe)(
        recipe, &stacks[0], &stacks[1], &stacks[2], int_at(source, OfferUses), int_at(source, OfferMaxUses));
    ((uint8_t *)recipe)[OfferRewardsXp] = ((const uint8_t *)source)[OfferRewardsXp];
    return recipe;
}

static MerchantOffers *build_offers(const EditorConfig *config, const EditorSession *source)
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
        int original = source ? source->draft.original_rows[i] : -1;
        void *recipe = original >= 0 ? copy_recipe(source->recipes[original]) : build_recipe(&config->trades[i]);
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
    MerchantOffers *offers = build_offers(config, NULL);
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

static EditorStack describe_stack(const GameSharedPtr *stack)
{
    if (!stack->object) return (EditorStack){0, 0, 0};
    const void *item = ((void *(*)(void *))(uintptr_t)ItemStackItem)(stack->object);
    const int id = ((int (*)(const void *))(uintptr_t)ItemId)(item);
    if (id <= 0) return (EditorStack){0, 0, 0};
    return (EditorStack){id, int_at(stack->object, ItemStackCount), int_at(stack->object, ItemStackData)};
}

static bool capture_session(void *villager)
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
    session.uuid_length = uuid ? length : 0;
    for (size_t i = 0; i < session.uuid_length; ++i) session.uuid[i] = uuid[i];
    session.profession = profession;
    session.career = career;
    session.offers = offers;
    session.offer_count = count;
    session.draft.changed = false;
    session.draft.offers_changed = false;
    session.draft.use_preset = false;
    EditorConfig *config = &session.draft.config;
    config->profession = profession % ProfessionCount;
    config->career = config->profession == Nitwit ? 0 : career;
    config->trade_count = count;
    for (size_t i = 0; i < count; ++i) {
        const GameSharedPtr *recipe = offers->first[i];
        if (!recipe) return false;
        session.recipes[i] = recipe;
        session.draft.original_rows[i] = (int)i;
        config->trades[i].buy = describe_stack(&recipe[0]);
        config->trades[i].extra = describe_stack(&recipe[1]);
        config->trades[i].sell = describe_stack(&recipe[2]);
        config->trades[i].uses = int_at(recipe, OfferMaxUses);
    }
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

static bool apply_draft(void *villager)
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
        replacement = build_offers(config, &session);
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
    if (result != EditorRunning) atomic_store(&editor_state, result == EditorSaved ? Pending : Idle);
}

static void use_editor(void *villager)
{
    int phase = Idle;
    if (atomic_compare_exchange_strong(&editor_state, &phase, Capturing)) {
        bool captured = capture_session(villager);
        tu75_report(captured ? "Selected a villager for editing." : "Couldn't read this villager's trades.");
        atomic_store(&editor_state, captured ? Ready : Idle);
    } else if (phase == Pending && atomic_compare_exchange_strong(&editor_state, &phase, Applying)) {
        if (same_villager(villager)) {
            tu75_report(apply_draft(villager) ? "Applied villager edit." : "Couldn't apply the villager edit. Check the preset or reopen the editor.");
            atomic_store(&editor_state, Idle);
        } else {
            // Starting work on another villager replaces the previous draft.
            atomic_store(&editor_state, capture_session(villager) ? Ready : Idle);
        }
    }
}

bool tu75_try_editor(void *villager, void *player, const void *item)
{
    const HANDLE title = *XexExecutableModuleHandle;
    if (!player || !title || atomic_load(&editor_title) != title) return false;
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
        if (tu75_villager_is_nitwit(villager) || !tu75_villager_is_trading(villager)) use_editor(villager);
        else tu75_report("Close this villager's active trade before editing.");
    }
    return true;
}

static uintptr_t before_opening_trade(void *merchant, const GameSharedPtr *player, void *villager,
    SetTradingPlayer set_player)
{
    if (tu75_try_editor(villager, player->object, NULL)) return HandledInteraction;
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
    if (!tu75_matches(HandledInteraction, handled, sizeof handled / sizeof handled[0]) ||
        !tu75_matches(SetTradingPlayerCall - 12, trade_call, sizeof trade_call / sizeof trade_call[0]) ||
        !tu75_matches(IsCrouching + 0x24, crouching, sizeof crouching / sizeof crouching[0]) ||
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
    atomic_store(&editor_title, title);
    return true;
}
