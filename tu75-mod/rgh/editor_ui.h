#ifndef TU75_RGH_EDITOR_UI_H
#define TU75_RGH_EDITOR_UI_H

#include "api.h"
#include "editor_config.h"

typedef struct {
    EditorConfig config;
    int original_rows[Tu75EditorMaxTrades];
    bool changed;
    bool offers_changed;
    bool use_preset;
} EditorDraft;

typedef enum { EditorRunning, EditorSaved, EditorDiscarded } EditorUiResult;

void tu75_begin_editor_ui(void);
EditorUiResult tu75_editor_ui_tick(void *ui, EditorDraft *draft);
bool tu75_editor_keyboard_idle(void);

#endif
