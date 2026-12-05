#include "editor_ui.h"
#include "editor_menu.h"

enum {
    XamGetOverlappedResultOrdinal = 0x1FB,
    XamUserGetSigninStateOrdinal = 0x210,
    XamShowKeyboardOrdinal = 0x2C1,
    XamIsUIActiveOrdinal = 0x2EC,
    AnyUser = 0xFE,
    SpawnerId = 52,
    KeyboardChars = 120,
};

static struct {
    XAM_OVERLAPPED request;
    uint16_t initial[KeyboardChars];
    uint16_t input[KeyboardChars];
    __typeof__(&XamGetOverlappedResult) result;
    uint32_t status;
} keyboard;

enum { Rows, NumberEntry, Finish };
static size_t selected;
static int page;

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

static bool keyboard_ready(void)
{
    if (!keyboard.request.event || keyboard.status != ERROR_IO_PENDING) return true;
    const int64_t now = 0;
    return NtWaitForSingleObjectEx(keyboard.request.event, 1, 0, &now) == 0;
}

bool tu75_editor_keyboard_idle(void)
{
    if (!keyboard_ready()) return false;
    if (keyboard.request.event) {
        NtClose(keyboard.request.event);
        keyboard.request.event = 0;
    }
    return true;
}

static bool start_keyboard(const uint16_t *title, const uint16_t *description, const uint16_t *initial)
{
    const __typeof__(&XamShowKeyboardUI) show =
        (__typeof__(&XamShowKeyboardUI))tu75_export("xam.xex", XamShowKeyboardOrdinal);
    const __typeof__(&XamIsUIActive) active =
        (__typeof__(&XamIsUIActive))tu75_export("xam.xex", XamIsUIActiveOrdinal);
    const __typeof__(&XamUserGetSigninState) signin =
        (__typeof__(&XamUserGetSigninState))tu75_export("xam.xex", XamUserGetSigninStateOrdinal);
    keyboard.result = (__typeof__(&XamGetOverlappedResult))tu75_export("xam.xex", XamGetOverlappedResultOrdinal);
    if (!show || !keyboard.result || !tu75_editor_keyboard_idle() || (active && active())) {
        tu75_report("Xbox keyboard entry is unavailable.");
        return false;
    }

    uint32_t pad = AnyUser;
    for (uint32_t user = 0; signin && user < 4; ++user) {
        if (signin(user)) {
            pad = user;
            break;
        }
    }
    size_t length = 0;
    for (; length + 1 < KeyboardChars && initial[length]; ++length) keyboard.initial[length] = initial[length];
    keyboard.initial[length] = 0;
    for (size_t i = 0; i < KeyboardChars; ++i) keyboard.input[i] = 0;
    keyboard.request = (XAM_OVERLAPPED){0};
    if (!NT_SUCCESS(NtCreateEvent(&keyboard.request.event, NULL, 0, 0))) return false;
    keyboard.status = show(
        pad, 0, keyboard.initial, title, description, keyboard.input, KeyboardChars, &keyboard.request);
    if (keyboard.status == ERROR_SUCCESS || keyboard.status == ERROR_IO_PENDING) return true;
    tu75_editor_keyboard_idle();
    tu75_report("Xbox could not open the editor keyboard.");
    return false;
}

static bool read_keyboard(char output[KeyboardChars])
{
    uint32_t status = keyboard.status;
    if (status == ERROR_IO_PENDING) {
        uint32_t length = 0;
        status = keyboard.result(&keyboard.request, &length, 0);
    }
    keyboard.status = status;
    tu75_editor_keyboard_idle();
    if (status != ERROR_SUCCESS) return false;
    for (size_t i = 0; i < KeyboardChars; ++i) {
        if (keyboard.input[i] > 127) return false;
        output[i] = (char)keyboard.input[i];
        if (!output[i]) return true;
    }
    return false;
}

static void append_stack(WideText *text, const EditorStack *item)
{
    if (item->id == SpawnerId) {
        append_text(text, u"Mob Spawner");
    } else {
        append_text(text, u"Item ");
        append_number(text, (unsigned)item->id);
    }
    append_text(text, u" x");
    append_number(text, (unsigned)item->count);
}

static void describe_row(WideText *text, const EditorDraft *draft, size_t index)
{
    static const uint16_t *const groups[] = {
        u"Farmer group", u"Librarian group", u"Cleric", u"Smith group", u"Butcher group", u"Nitwit",
    };
    if (!index) {
        append_text(text, u"Profession  ");
        append_text(text, groups[draft->config.profession]);
        append_text(text, u" / ");
        append_number(text, (unsigned)draft->config.career);
    } else if (index > draft->config.trade_count) {
        append_text(text, u"Mob Spawner x1 -> Mob Spawner x1");
    } else {
        const EditorTrade *row = &draft->config.trades[index - 1];
        append_number(text, (unsigned)index);
        append_text(text, u". ");
        append_stack(text, &row->buy);
        if (row->extra.id) {
            append_text(text, u" + ");
            append_stack(text, &row->extra);
        }
        append_text(text, u" -> ");
        append_stack(text, &row->sell);
    }
    append_char(text, '\n');
}

static bool parse_row(const char *prefix, const char *input, EditorConfig *parsed)
{
    char command[KeyboardChars + 12];
    size_t count = 0;
    for (; *prefix; ++prefix) command[count++] = *prefix;
    for (; *input; ++input) command[count++] = *input;
    command[count] = 0;
    return tu75_read_editor_config(command, parsed);
}

static bool begin_profession_edit(const EditorDraft *draft)
{
    uint16_t initial[12] = {0};
    WideText text = {initial, sizeof initial / sizeof initial[0]};
    append_number(&text, (unsigned)draft->config.profession);
    append_char(&text, ' ');
    append_number(&text, (unsigned)draft->config.career);
    return start_keyboard(u"Profession and career",
        u"Enter two numbers. Groups are 0 farmer, 1 librarian, 2 cleric, 3 smith, 4 butcher, 5 nitwit. Nitwit uses career 0.",
        initial);
}

static void change_profession(EditorDraft *draft, const char *input)
{
    int profession, career;
    if (!tu75_read_career_spec(input, &profession, &career)) return;
    if (draft->config.profession == profession && draft->config.career == career) return;
    draft->config.profession = profession;
    draft->config.career = career;
    draft->changed = true;
    if (profession == 5) {
        draft->config.trade_count = 0;
        draft->offers_changed = true;
    }
}

static void append_spec(WideText *text, const EditorStack *item)
{
    append_number(text, (unsigned)item->id);
    append_char(text, ' ');
    append_number(text, (unsigned)item->count);
    append_char(text, ' ');
    append_number(text, (unsigned)item->data);
    append_char(text, ' ');
}

static bool is_remove(const char *text)
{
    return text[0] == '-' && text[1] == 0;
}

static bool same_trade(const EditorTrade *left, const EditorTrade *right)
{
    return left->buy.id == right->buy.id && left->buy.count == right->buy.count && left->buy.data == right->buy.data &&
        left->extra.id == right->extra.id && left->extra.count == right->extra.count && left->extra.data == right->extra.data &&
        left->sell.id == right->sell.id && left->sell.count == right->sell.count && left->sell.data == right->sell.data &&
        left->uses == right->uses;
}

static const EditorTrade placeholder = {{SpawnerId, 1, 0}, {0, 0, 0}, {SpawnerId, 1, 0}, 16};

static bool begin_trade_edit(const EditorDraft *draft, size_t row)
{
    const bool append = row == draft->config.trade_count;
    const EditorTrade *previous = append ? &placeholder : &draft->config.trades[row];
    uint16_t initial[KeyboardChars];
    initial[0] = 0;
    WideText text = {initial, sizeof initial / sizeof initial[0]};
    append_spec(&text, &previous->buy);
    append_spec(&text, &previous->extra);
    append_spec(&text, &previous->sell);
    append_number(&text, (unsigned)previous->uses);
    return start_keyboard(append ? u"Add trade" : u"Edit trade",
        u"Enter cost, second cost and result as item ID, count, data. End with max uses. Second cost 0 0 0 is empty. Type - to remove.",
        initial);
}

static void edit_trade(EditorDraft *draft, size_t row, const char *input)
{
    const bool append = row == draft->config.trade_count;
    const EditorTrade *previous = append ? &placeholder : &draft->config.trades[row];
    if (is_remove(input)) {
        if (append) return;
        --draft->config.trade_count;
        for (size_t i = row; i < draft->config.trade_count; ++i) {
            draft->config.trades[i] = draft->config.trades[i + 1];
            draft->original_rows[i] = draft->original_rows[i + 1];
        }
    } else {
        EditorConfig parsed;
        if (!parse_row("trade ", input, &parsed) || parsed.trade_count != 1 || same_trade(previous, &parsed.trades[0])) return;
        draft->config.trades[row] = parsed.trades[0];
        draft->original_rows[row] = -1;
        if (append) ++draft->config.trade_count;
        if (draft->config.profession == 5) {
            draft->config.profession = 0;
            draft->config.career = 1;
        }
    }
    draft->changed = true;
    draft->offers_changed = true;
}

void tu75_begin_editor_ui(void)
{
    tu75_reset_editor_menu();
    selected = 0;
    page = Rows;
}

EditorUiResult tu75_editor_ui_tick(void *ui, EditorDraft *draft)
{
    if (page == NumberEntry) {
        if (!keyboard_ready()) return EditorRunning;
        char input[KeyboardChars];
        if (read_keyboard(input)) {
            if (!selected) change_profession(draft, input);
            else edit_trade(draft, selected - 1, input);
        }
        page = Rows;
    }

    uint32_t choice;
    if (page == Finish) {
        static const uint16_t *const buttons[] = {u"Save draft", u"Use preset", u"Discard"};
        const EditorMenuResult result = tu75_editor_menu(ui, u"Save villager edit",
            u"Save the draft or select the preset file. Repeat the editor interaction on the same villager to apply it.",
            buttons, 3, 0, &choice);
        if (result == MenuWaiting) return EditorRunning;
        if (result == MenuCancelled) return EditorDiscarded;
        draft->use_preset = choice == 1;
        return draft->use_preset || (choice == 0 && draft->changed) ? EditorSaved : EditorDiscarded;
    }

    const size_t end = draft->config.trade_count + (draft->config.trade_count < Tu75EditorMaxTrades);
    if (selected > end) selected = end;
    uint16_t screen[Tu75MenuTextChars];
    screen[0] = 0;
    WideText text = {screen, sizeof screen / sizeof screen[0]};
    const size_t first = selected ? selected - 1 : 0;
    for (size_t row = first; row <= end && row < first + 3; ++row) {
        append_text(&text, row == selected ? u"> " : u"  ");
        describe_row(&text, draft, row);
    }
    const uint16_t *edit = u"Edit trade";
    if (!selected) edit = u"Edit profession";
    else if (selected > draft->config.trade_count) edit = u"Add trade";
    const uint16_t *const buttons[] = {u"Previous", u"Next", edit, u"Finish"};
    const EditorMenuResult result = tu75_editor_menu(ui, u"Villager trade editor", screen, buttons, 4, 2, &choice);
    if (result == MenuCancelled) return EditorDiscarded;
    if (result == MenuWaiting) return EditorRunning;
    if (choice == 0 && selected) --selected;
    if (choice == 1 && selected < end) ++selected;
    if (choice == 2 && (selected ? begin_trade_edit(draft, selected - 1) : begin_profession_edit(draft))) page = NumberEntry;
    if (choice == 3) page = Finish;
    return EditorRunning;
}
