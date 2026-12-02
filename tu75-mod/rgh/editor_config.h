#ifndef TU75_EDITOR_CONFIG_H
#define TU75_EDITOR_CONFIG_H

#include <stdbool.h>
#include <stddef.h>

enum { Tu75EditorMaxTrades = 12, Tu75EditorKeepProfession = -1 };

typedef struct {
    int id;
    int count;
    int data;
} EditorStack;

typedef struct {
    EditorStack buy;
    EditorStack extra;
    EditorStack sell;
    int uses;
} EditorTrade;

typedef struct {
    int profession;
    int career;
    size_t trade_count;
    EditorTrade trades[Tu75EditorMaxTrades];
} EditorConfig;

bool tu75_read_editor_config(const char *text, EditorConfig *config);
bool tu75_read_career_spec(const char *text, int *profession, int *career);

#endif
