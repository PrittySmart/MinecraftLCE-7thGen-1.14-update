#include "editor_ui.h"
#include "editor_menu.h"

enum { Rows, TradeFields, Inventory, Amount, TradeOptions, Uses, RemoveTrade, Profession, Finish };
enum { FirstCost, SecondCost, Result };
enum { DefaultUses = 16, MaxUses = 32767, NitwitProfession = 5 };

static const uint16_t *const field_names[] = {u"First cost", u"Second cost", u"Result"};

static const struct {
    int profession;
    int career;
    const uint16_t *name;
} careers[] = {
    {0, 1, u"Farmer"}, {0, 2, u"Fisherman"}, {0, 3, u"Shepherd"}, {0, 4, u"Fletcher"},
    {1, 1, u"Librarian"}, {1, 2, u"Cartographer"}, {2, 1, u"Cleric"},
    {3, 1, u"Armorer"}, {3, 2, u"Weaponsmith"}, {3, 3, u"Toolsmith"},
    {4, 1, u"Butcher"}, {4, 2, u"Leatherworker"}, {NitwitProfession, 0, u"Nitwit"},
};

enum { CareerCount = sizeof careers / sizeof careers[0] };

static struct {
    int page;
    size_t selected;
    unsigned field;
    unsigned cursor;
    int amount;
    EditorTrade trade;
    EditorTradeSource source;
} edit;

typedef struct {
    uint16_t *cursor;
    size_t remaining;
} WideText;

static void append_char(WideText *text, uint16_t ch)
{
    if (text->remaining > 1) {
        *text->cursor++ = ch;
        *text->cursor = 0;
        --text->remaining;
    }
}

static void append_text(WideText *text, const uint16_t *value)
{
    for (; *value; ++value) append_char(text, *value);
}

static void append_number(WideText *text, unsigned number)
{
    uint16_t digits[10];
    size_t count = 0;
    do {
        digits[count++] = (uint16_t)('0' + number % 10);
        number /= 10;
    } while (number);
    while (count) append_char(text, digits[--count]);
}

static void append_stack(WideText *text, const EditorStack *item, const uint16_t *name)
{
    if (!item->id) {
        append_text(text, u"Empty");
        return;
    }
    if (name && *name) append_text(text, name);
    else {
        append_text(text, u"Item ");
        append_number(text, (unsigned)item->id);
    }
    append_text(text, u" x");
    append_number(text, (unsigned)item->count);
}

static const uint16_t *stack_name(const EditorDraft *draft, const EditorTradeSource *source, unsigned field)
{
    if (source->slots[field]) return draft->inventory[source->slots[field] - 1].name;
    return source->original >= 0 ? draft->original_names[source->original][field] : NULL;
}

static unsigned career_index(const EditorConfig *config)
{
    const int career = config->career == 0 && config->profession != NitwitProfession ? 1 : config->career;
    for (unsigned i = 0; i < CareerCount; ++i) {
        if (careers[i].profession == config->profession && careers[i].career == career) return i;
    }
    return 0;
}

static void describe_row(WideText *text, const EditorDraft *draft, size_t index)
{
    if (!index) {
        append_text(text, u"Profession: ");
        if (draft->config.career || draft->config.profession == NitwitProfession) {
            append_text(text, careers[career_index(&draft->config)].name);
        } else {
            static const uint16_t *const groups[] = {
                u"Farmer group", u"Librarian group", u"Cleric", u"Smith group", u"Butcher group",
            };
            append_text(text, groups[draft->config.profession]);
        }
    } else if (index > draft->config.trade_count) {
        append_text(text, u"Mob Spawner x1 -> Mob Spawner x1");
    } else {
        const EditorTrade *row = &draft->config.trades[index - 1];
        const EditorTradeSource *source = &draft->sources[index - 1];
        append_number(text, (unsigned)index);
        append_text(text, u". ");
        if (source->free) append_text(text, u"Free");
        else {
            append_stack(text, &row->buy, stack_name(draft, source, FirstCost));
            if (row->extra.id) {
                append_text(text, u" + ");
                append_stack(text, &row->extra, stack_name(draft, source, SecondCost));
            }
        }
        append_text(text, u" -> ");
        append_stack(text, &row->sell, stack_name(draft, source, Result));
    }
    append_char(text, '\n');
}

static EditorStack *edited_stack(void)
{
    switch (edit.field) {
    case FirstCost: return &edit.trade.buy;
    case SecondCost: return &edit.trade.extra;
    default: return &edit.trade.sell;
    }
}

static void begin_trade(const EditorDraft *draft)
{
    const size_t row = edit.selected - 1;
    const bool existing = row < draft->config.trade_count;
    edit.trade = existing ? draft->config.trades[row] : (EditorTrade){.uses = DefaultUses};
    edit.source = existing ? draft->sources[row] : (EditorTradeSource){.original = -1};
    edit.page = TradeFields;
}

static void save_trade(EditorDraft *draft)
{
    const size_t row = edit.selected - 1;
    if (row == draft->config.trade_count) {
        ++draft->config.trade_count;
        if (draft->config.profession == NitwitProfession) {
            draft->config.profession = 0;
            draft->config.career = 1;
        }
    }
    draft->config.trades[row] = edit.trade;
    draft->sources[row] = edit.source;
    draft->changed = true;
    draft->offers_changed = true;
}

static void remove_trade(EditorDraft *draft)
{
    --draft->config.trade_count;
    for (size_t i = edit.selected - 1; i < draft->config.trade_count; ++i) {
        draft->config.trades[i] = draft->config.trades[i + 1];
        draft->sources[i] = draft->sources[i + 1];
    }
    draft->changed = true;
    draft->offers_changed = true;
}

static void pick_trade_stack(const EditorDraft *draft, int amount)
{
    EditorStack stack = {0};
    if (edit.cursor) {
        stack = draft->inventory[edit.cursor - 1].stack;
        stack.count = amount;
        if (edit.field != Result) edit.source.free = false;
    }
    EditorStack *current = edited_stack();
    if (edit.source.slots[edit.field] != edit.cursor || current->count != stack.count || current->id != stack.id) {
        *current = stack;
        edit.source.slots[edit.field] = (uint8_t)edit.cursor;
        edit.source.changed = true;
    }
    edit.page = TradeFields;
}

static void make_trade_free(void)
{
    edit.source.changed |= !edit.source.free;
    edit.source.free = true;
    edit.trade.buy = (EditorStack){0};
    edit.trade.extra = (EditorStack){0};
    edit.source.slots[FirstCost] = 0;
    edit.source.slots[SecondCost] = 0;
    edit.page = TradeFields;
}

static unsigned next_inventory_slot(const EditorDraft *draft, unsigned from, int step)
{
    const unsigned size = EditorInventorySlots + 1;
    for (unsigned i = 0; i < size; ++i) {
        from = (unsigned)((int)from + (int)size + step) % size;
        if (from ? draft->inventory[from - 1].stack.id != 0 : edit.field == SecondCost) return from;
    }
    return 0;
}

static void begin_inventory(const EditorDraft *draft, unsigned field)
{
    edit.field = field;
    edit.cursor = edit.source.slots[field];
    if (!edit.cursor && field != SecondCost) edit.cursor = next_inventory_slot(draft, 0, 1);
    edit.page = Inventory;
}

static void inventory_menu(void *ui, const EditorDraft *draft)
{
    const bool can_make_free = edit.field == FirstCost && draft->can_make_free;
    const uint16_t *const empty_buttons[] = {can_make_free ? u"Make free" : u"Back", u"Back"};
    const uint16_t *const buttons[] = {
        u"Previous", u"Next", edit.cursor ? u"Use item" : u"Clear cost", can_make_free ? u"Make free" : u"Back",
    };
    const bool empty = !edit.cursor && edit.field != SecondCost;
    uint16_t screen[Tu75MenuTextChars];
    screen[0] = 0;
    WideText text = {screen, Tu75MenuTextChars};
    if (edit.cursor) {
        const bool hotbar = edit.cursor <= 9;
        append_text(&text, hotbar ? u"Hotbar slot " : u"Inventory slot ");
        append_number(&text, hotbar ? edit.cursor : edit.cursor - 9);
        append_text(&text, u"\n");
        const EditorInventoryItem *item = &draft->inventory[edit.cursor - 1];
        append_stack(&text, &item->stack, item->name);
    } else {
        append_text(&text, empty ? u"Your inventory has no items to choose." : u"No second cost");
    }

    uint32_t choice;
    const EditorMenuResult result = tu75_editor_menu(ui, field_names[edit.field], screen,
        empty ? empty_buttons : buttons, empty ? 1 + can_make_free : 4, empty ? 0 : 2, &choice);
    if (result == MenuWaiting) return;
    if (result == MenuCancelled) edit.page = TradeFields;
    else if (can_make_free && choice == (empty ? 0 : 3)) make_trade_free();
    else if (empty || choice == 3) edit.page = TradeFields;
    else if (choice < 2) edit.cursor = next_inventory_slot(draft, edit.cursor, choice == 0 ? -1 : 1);
    else if (!edit.cursor || draft->inventory[edit.cursor - 1].limit == 1) pick_trade_stack(draft, 1);
    else {
        edit.amount = edit.source.slots[edit.field] == edit.cursor ? edited_stack()->count : 1;
        edit.page = Amount;
    }
}

static void number_menu(void *ui, const EditorDraft *draft)
{
    const bool amount = edit.page == Amount;
    const EditorInventoryItem *item = amount ? &draft->inventory[edit.cursor - 1] : NULL;
    const int limit = amount ? (int)item->limit : MaxUses;
    const uint16_t *const buttons[] = {u"-1", u"+1", amount ? u"Use stack size" : u"Set to max", u"Done"};
    uint16_t screen[Tu75MenuTextChars];
    screen[0] = 0;
    WideText text = {screen, Tu75MenuTextChars};
    if (amount) {
        append_text(&text, item->name);
        append_text(&text, u"\nTrade quantity: ");
    } else {
        append_text(&text, u"Trades before sold out: ");
    }
    append_number(&text, (unsigned)edit.amount);
    uint32_t choice;
    const EditorMenuResult result = tu75_editor_menu(ui, amount ? field_names[edit.field] : u"Maximum uses",
        screen, buttons, 4, 3, &choice);
    if (result == MenuWaiting) return;
    if (result == MenuCancelled) edit.page = amount ? Inventory : TradeOptions;
    else if (choice == 3) {
        if (amount) pick_trade_stack(draft, edit.amount);
        else {
            edit.source.changed |= edit.trade.uses != edit.amount;
            edit.trade.uses = edit.amount;
            edit.page = TradeOptions;
        }
    } else {
        if (choice == 0) --edit.amount;
        if (choice == 1) ++edit.amount;
        if (choice == 2) edit.amount = amount ? item->stack.count : limit;
        if (edit.amount < 1) edit.amount = 1;
        if (edit.amount > limit) edit.amount = limit;
    }
}

static void trade_fields_menu(void *ui, const EditorDraft *draft)
{
    static const uint16_t *const buttons[] = {u"First cost", u"Second cost", u"Result", u"Trade options"};
    const EditorStack *const stacks[] = {&edit.trade.buy, &edit.trade.extra, &edit.trade.sell};
    uint16_t screen[Tu75MenuTextChars];
    screen[0] = 0;
    WideText text = {screen, Tu75MenuTextChars};
    for (unsigned field = 0; field < EditorTradeSlots; ++field) {
        append_text(&text, field_names[field]);
        append_text(&text, u": ");
        if (field == FirstCost && edit.source.free) append_text(&text, u"Free");
        else append_stack(&text, stacks[field], stack_name(draft, &edit.source, field));
        append_char(&text, '\n');
    }
    const bool has_price = edit.trade.buy.id || edit.source.free;
    const unsigned focus = !has_price ? FirstCost : !edit.trade.sell.id ? Result : 3;
    const bool adding = edit.selected > draft->config.trade_count;
    uint32_t choice;
    const EditorMenuResult result = tu75_editor_menu(ui, adding ? u"Add trade" : u"Edit trade",
        screen, buttons, 4, focus, &choice);
    if (result == MenuCancelled) edit.page = Rows;
    else if (result == MenuSelected) {
        if (choice == 3) edit.page = TradeOptions;
        else begin_inventory(draft, choice);
    }
}

static void trade_options_menu(void *ui, EditorDraft *draft)
{
    const bool adding = edit.selected > draft->config.trade_count;
    const bool has_price = edit.trade.buy.id || edit.source.free;
    const bool complete = has_price && edit.trade.sell.id;
    const uint16_t *const buttons[] = {
        complete ? u"Keep trade" : has_price ? u"Set result" : u"Set cost and result",
        u"Max uses", adding ? u"Back" : u"Remove trade", u"Back",
    };
    uint16_t screen[Tu75MenuTextChars];
    screen[0] = 0;
    WideText text = {screen, Tu75MenuTextChars};
    append_text(&text, u"Maximum uses: ");
    append_number(&text, (unsigned)edit.trade.uses);
    uint32_t choice;
    const EditorMenuResult result = tu75_editor_menu(ui, u"Trade options", screen, buttons, adding ? 3 : 4, 0, &choice);
    if (result == MenuWaiting) return;
    if (result == MenuCancelled || choice == 3 || (adding && choice == 2)) edit.page = TradeFields;
    else if (choice == 0) {
        if (complete && edit.source.changed) save_trade(draft);
        edit.page = complete ? Rows : TradeFields;
    } else if (choice == 1) {
        edit.amount = edit.trade.uses;
        edit.page = Uses;
    } else edit.page = RemoveTrade;
}

static void remove_menu(void *ui, EditorDraft *draft)
{
    static const uint16_t *const buttons[] = {u"Remove", u"Back"};
    uint32_t choice;
    const EditorMenuResult result = tu75_editor_menu(ui, u"Remove trade", u"Remove this offer from the draft?",
        buttons, 2, 1, &choice);
    if (result == MenuWaiting) return;
    if (result == MenuSelected && choice == 0) {
        remove_trade(draft);
        edit.page = Rows;
    } else edit.page = TradeOptions;
}

static void profession_menu(void *ui, EditorDraft *draft)
{
    static const uint16_t *const buttons[] = {u"Previous", u"Next", u"Set profession", u"Back"};
    const bool nitwit = careers[edit.cursor].profession == NitwitProfession;
    uint16_t screen[Tu75MenuTextChars];
    screen[0] = 0;
    WideText text = {screen, Tu75MenuTextChars};
    append_text(&text, careers[edit.cursor].name);
    if (nitwit) append_text(&text, u"\nSelecting Nitwit clears the draft's offers.");
    uint32_t choice;
    const EditorMenuResult result = tu75_editor_menu(ui, u"Choose profession", screen, buttons, 4, 2, &choice);
    if (result == MenuWaiting) return;
    if (result == MenuCancelled || choice == 3) edit.page = Rows;
    else if (choice < 2) edit.cursor = (edit.cursor + CareerCount + (choice == 0 ? -1 : 1)) % CareerCount;
    else {
        const int profession = careers[edit.cursor].profession;
        const int career = careers[edit.cursor].career;
        if (profession != draft->config.profession || career != draft->config.career) {
            draft->config.profession = profession;
            draft->config.career = career;
            draft->changed = true;
            if (nitwit) {
                draft->config.trade_count = 0;
                draft->offers_changed = true;
            }
        }
        edit.page = Rows;
    }
}

static EditorUiResult rows_menu(void *ui, EditorDraft *draft)
{
    const size_t end = draft->config.trade_count + (draft->config.trade_count < Tu75EditorMaxTrades);
    if (edit.selected > end) edit.selected = end;
    uint16_t screen[Tu75MenuTextChars];
    screen[0] = 0;
    WideText text = {screen, Tu75MenuTextChars};
    const size_t first = edit.selected ? edit.selected - 1 : 0;
    for (size_t row = first; row <= end && row < first + 3; ++row) {
        append_text(&text, row == edit.selected ? u"> " : u"  ");
        describe_row(&text, draft, row);
    }
    const uint16_t *action = u"Edit trade";
    if (!edit.selected) action = u"Edit profession";
    else if (edit.selected > draft->config.trade_count) action = u"Add trade";
    const uint16_t *const buttons[] = {u"Previous", u"Next", action, u"Finish"};
    uint32_t choice;
    const EditorMenuResult result = tu75_editor_menu(ui, u"Villager trade editor", screen, buttons, 4, 2, &choice);
    if (result == MenuCancelled) return EditorDiscarded;
    if (result == MenuWaiting) return EditorRunning;
    if (choice == 0 && edit.selected) --edit.selected;
    if (choice == 1 && edit.selected < end) ++edit.selected;
    if (choice == 2) {
        if (edit.selected) begin_trade(draft);
        else {
            edit.cursor = career_index(&draft->config);
            edit.page = Profession;
        }
    }
    if (choice == 3) edit.page = Finish;
    return EditorRunning;
}

void tu75_begin_editor_ui(void)
{
    tu75_reset_editor_menu();
    edit.selected = 0;
    edit.page = Rows;
}

EditorUiResult tu75_editor_ui_tick(void *ui, EditorDraft *draft)
{
    switch (edit.page) {
    case Rows: return rows_menu(ui, draft);
    case TradeFields: trade_fields_menu(ui, draft); break;
    case Inventory: inventory_menu(ui, draft); break;
    case Amount:
    case Uses: number_menu(ui, draft); break;
    case TradeOptions: trade_options_menu(ui, draft); break;
    case RemoveTrade: remove_menu(ui, draft); break;
    case Profession: profession_menu(ui, draft); break;
    case Finish: {
        static const uint16_t *const buttons[] = {u"Save draft", u"Use preset", u"Discard"};
        uint32_t choice;
        const EditorMenuResult result = tu75_editor_menu(ui, u"Save villager edit",
            u"Repeat the editor interaction on the same villager to apply the draft.",
            buttons, 3, 0, &choice);
        if (result == MenuWaiting) break;
        if (result == MenuCancelled) {
            edit.page = Rows;
            break;
        }
        draft->use_preset = choice == 1;
        return draft->use_preset || (choice == 0 && draft->changed) ? EditorSaved : EditorDiscarded;
    }
    }
    return EditorRunning;
}
