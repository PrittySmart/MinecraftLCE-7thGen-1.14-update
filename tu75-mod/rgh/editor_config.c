#include "editor_config.h"

static bool horizontal_space(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r';
}

static const char *skip_space(const char *text)
{
    while (horizontal_space(*text)) ++text;
    return text;
}

static bool keyword(const char **text, const char *word)
{
    const char *cursor = *text;
    while (*word && *cursor == *word) {
        ++cursor;
        ++word;
    }
    if (*word || !horizontal_space(*cursor)) return false;
    *text = cursor;
    return true;
}

static bool read_number(const char **text, int *value)
{
    const char *cursor = skip_space(*text);
    if (*cursor < '0' || *cursor > '9') return false;
    int number = 0;
    do {
        number = number * 10 + (*cursor++ - '0');
        if (number > 32767) return false;
    } while (*cursor >= '0' && *cursor <= '9');
    if (*cursor && *cursor != '\n' && *cursor != '#' && !horizontal_space(*cursor)) return false;
    *value = number;
    *text = cursor;
    return true;
}

static bool read_stack(const char **text, EditorStack *stack, bool optional)
{
    if (!read_number(text, &stack->id) || !read_number(text, &stack->count) ||
        !read_number(text, &stack->data)) return false;
    if (stack->id == 0) return optional && stack->count == 0 && stack->data == 0;
    return stack->count >= 1 && stack->count <= 64;
}

bool tu75_read_career_spec(const char *text, int *profession, int *career)
{
    static const int careers[] = {4, 2, 1, 3, 2, 0};
    return read_number(&text, profession) && read_number(&text, career) &&
        *profession <= 5 && *career <= careers[*profession] && !*skip_space(text);
}

bool tu75_read_editor_config(const char *text, EditorConfig *config)
{
    config->profession = Tu75EditorKeepProfession;
    config->career = 0;
    config->trade_count = 0;
    while (*text) {
        text = skip_space(text);
        if (keyword(&text, "profession")) {
            if (config->profession != Tu75EditorKeepProfession || !read_number(&text, &config->profession) ||
                !read_number(&text, &config->career) || config->profession > 5 || config->career > 4) return false;
        } else if (keyword(&text, "trade")) {
            if (config->trade_count == Tu75EditorMaxTrades) return false;
            EditorTrade *trade = &config->trades[config->trade_count++];
            if (!read_stack(&text, &trade->buy, false) || !read_stack(&text, &trade->extra, true) ||
                !read_stack(&text, &trade->sell, false) || !read_number(&text, &trade->uses) || trade->uses == 0) return false;
        }
        text = skip_space(text);
        if (*text == '#') {
            while (*text && *text != '\n') ++text;
        }
        if (*text && *text++ != '\n') return false;
    }

    if (config->profession == 5) return config->career == 0 && config->trade_count == 0;
    if (config->trade_count == 0) return config->profession >= 0 && config->career == 0;
    return true;
}
