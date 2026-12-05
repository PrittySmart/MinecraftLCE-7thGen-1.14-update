#ifndef TU75_RGH_EDITOR_UI_H
#define TU75_RGH_EDITOR_UI_H

#include "api.h"
#include "editor_config.h"

enum { EditorInventorySlots = 36, EditorItemNameChars = 28, EditorTradeSlots = 3 };

typedef struct {
    EditorStack stack;
    unsigned limit;
    uint16_t name[EditorItemNameChars];
} EditorInventoryItem;

typedef struct {
    int original;
    // Zero keeps the original stack. An inventory slot is stored as slot + 1.
    uint8_t slots[EditorTradeSlots];
    bool changed;
    bool free;
} EditorTradeSource;

typedef struct {
    EditorConfig config;
    EditorInventoryItem inventory[EditorInventorySlots];
    EditorTradeSource sources[Tu75EditorMaxTrades];
    uint16_t original_names[Tu75EditorMaxTrades][EditorTradeSlots][EditorItemNameChars];
    bool changed;
    bool offers_changed;
    bool use_preset;
    bool can_make_free;
} EditorDraft;

typedef enum { EditorRunning, EditorSaved, EditorDiscarded } EditorUiResult;

void tu75_begin_editor_ui(void);
EditorUiResult tu75_editor_ui_tick(void *ui, EditorDraft *draft);

#endif
