#include "editor_ui.h"

enum {
    XamGetOverlappedResultOrdinal = 0x1FB,
    XamUserGetSigninStateOrdinal = 0x210,
    XamShowKeyboardOrdinal = 0x2C1,
    XamShowMessageBoxOrdinal = 0x2CA,
    XamIsUIActiveOrdinal = 0x2EC,
    AnyUser = 0xFE,
    SpawnerId = 52,
    RowTextChars = 256,
    KeyboardChars = 120,
};

typedef struct {
    HANDLE title;
    uint32_t user;
    __typeof__(&XamGetOverlappedResult) result;
    __typeof__(&XamIsUIActive) active;
    __typeof__(&XamShowMessageBoxUI) message;
    __typeof__(&XamShowKeyboardUI) keyboard;
} EditorDialogs;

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

static bool wait_for_ui(const EditorDialogs *dialogs)
{
    const int64_t interval = -500000;
    for (int i = 0; i < 40 && *XexExecutableModuleHandle == dialogs->title; ++i) {
        if (!dialogs->active()) return true;
        KeDelayExecutionThread(0, 0, &interval);
    }
    return false;
}

static bool finish(const EditorDialogs *dialogs, XAM_OVERLAPPED *request, uint32_t status)
{
    if (status == ERROR_IO_PENDING) {
        uint32_t length = 0;
        const NTSTATUS waited = NtWaitForSingleObjectEx(request->event, 1, 0, NULL);
        status = NT_SUCCESS(waited) ? dialogs->result(request, &length, 0) : (uint32_t)waited;
    }
    NtClose(request->event);
    return status == ERROR_SUCCESS && *XexExecutableModuleHandle == dialogs->title;
}

static bool message_box(const EditorDialogs *dialogs, const uint16_t *title, const uint16_t *text,
    const uint16_t *const *buttons, uint32_t count, uint32_t focus, uint32_t *choice)
{
    XAM_OVERLAPPED request = {0};
    if (!wait_for_ui(dialogs) || !NT_SUCCESS(NtCreateEvent(&request.event, NULL, 0, 0))) return false;
    const uint32_t status = dialogs->message(dialogs->user, title, text, count, buttons, focus, 0, choice, &request);
    return finish(dialogs, &request, status);
}

static bool keyboard(const EditorDialogs *dialogs, const uint16_t *title, const uint16_t *description,
    const uint16_t *initial, char output[KeyboardChars])
{
    XAM_OVERLAPPED request = {0};
    if (!wait_for_ui(dialogs) || !NT_SUCCESS(NtCreateEvent(&request.event, NULL, 0, 0))) return false;
    uint16_t input[KeyboardChars];
    for (size_t i = 0; i < KeyboardChars; ++i) input[i] = 0;
    const uint32_t status = dialogs->keyboard(dialogs->user, 0, initial, title, description, input, KeyboardChars, &request);
    if (!finish(dialogs, &request, status)) return false;
    for (size_t i = 0; i < KeyboardChars; ++i) {
        if (input[i] > 127) return false;
        output[i] = (char)input[i];
        if (!input[i]) return true;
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
        append_text(text, u"Add  Mob Spawner x1 -> Mob Spawner x1");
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

static void change_profession(const EditorDialogs *dialogs, EditorDraft *draft)
{
    uint16_t initial[12] = {0};
    WideText text = {initial, sizeof initial / sizeof initial[0]};
    append_number(&text, (unsigned)draft->config.profession);
    append_char(&text, ' ');
    append_number(&text, (unsigned)draft->config.career);
    char input[KeyboardChars];
    if (!keyboard(dialogs, u"Profession and career",
        u"Enter two numbers. Groups are 0 farmer, 1 librarian, 2 cleric, 3 smith, 4 butcher, 5 nitwit. Nitwit uses career 0.",
        initial, input)) return;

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

static void edit_trade(const EditorDialogs *dialogs, EditorDraft *draft, size_t row)
{
    const bool append = row == draft->config.trade_count;
    const EditorTrade placeholder = {{SpawnerId, 1, 0}, {0, 0, 0}, {SpawnerId, 1, 0}, 16};
    const EditorTrade *previous = append ? &placeholder : &draft->config.trades[row];
    uint16_t initial[KeyboardChars];
    initial[0] = 0;
    WideText text = {initial, sizeof initial / sizeof initial[0]};
    append_spec(&text, &previous->buy);
    append_spec(&text, &previous->extra);
    append_spec(&text, &previous->sell);
    append_number(&text, (unsigned)previous->uses);

    char input[KeyboardChars];
    if (!keyboard(dialogs, append ? u"Add trade" : u"Edit trade",
        u"Enter cost, second cost and result as item ID, count, data. End with max uses. Second cost 0 0 0 is empty. Type - to remove.",
        initial, input)) return;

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

bool tu75_show_editor(HANDLE title, EditorDraft *draft)
{
    EditorDialogs dialogs = {
        .title = title,
        .user = AnyUser,
        .result = (__typeof__(&XamGetOverlappedResult))tu75_export("xam.xex", XamGetOverlappedResultOrdinal),
        .active = (__typeof__(&XamIsUIActive))tu75_export("xam.xex", XamIsUIActiveOrdinal),
        .message = (__typeof__(&XamShowMessageBoxUI))tu75_export("xam.xex", XamShowMessageBoxOrdinal),
        .keyboard = (__typeof__(&XamShowKeyboardUI))tu75_export("xam.xex", XamShowKeyboardOrdinal),
    };
    const __typeof__(&XamUserGetSigninState) signin =
        (__typeof__(&XamUserGetSigninState))tu75_export("xam.xex", XamUserGetSigninStateOrdinal);
    if (!dialogs.result || !dialogs.active || !dialogs.message || !dialogs.keyboard) return false;
    if (signin) {
        for (uint32_t user = 0; user < 4; ++user) {
            if (signin(user)) {
                dialogs.user = user;
                break;
            }
        }
    }

    static const uint16_t *const buttons[] = {u"Previous", u"Next", u"Edit", u"Finish"};
    size_t selected = 0;
    for (;;) {
        const size_t end = draft->config.trade_count + (draft->config.trade_count < Tu75EditorMaxTrades);
        if (selected > end) selected = end;
        uint16_t screen[RowTextChars];
        screen[0] = 0;
        WideText text = {screen, sizeof screen / sizeof screen[0]};
        size_t first = selected ? selected - 1 : 0;
        for (size_t row = first; row <= end && row < first + 3; ++row) {
            append_text(&text, row == selected ? u"> " : u"  ");
            describe_row(&text, draft, row);
        }
        uint32_t choice;
        if (!message_box(&dialogs, u"Villager trade editor", screen, buttons, 4, 2, &choice)) return false;
        if (choice > 3) return false;
        if (choice == 0 && selected) --selected;
        if (choice == 1 && selected < end) ++selected;
        if (choice == 2) {
            if (selected == 0) change_profession(&dialogs, draft);
            else edit_trade(&dialogs, draft, selected - 1);
        }
        if (choice == 3) {
            static const uint16_t *const finish_buttons[] = {u"Save draft", u"Use preset", u"Discard"};
            if (!message_box(&dialogs, u"Save villager edit",
                u"Save the draft or select the preset file. Use the golden hoe on the same villager to apply it.",
                finish_buttons, 3, 0, &choice)) return false;
            draft->use_preset = choice == 1;
            return draft->use_preset || (choice == 0 && draft->changed);
        }
    }
}
