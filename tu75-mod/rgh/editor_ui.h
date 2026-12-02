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

// Runs on the editor's own thread using a snapshot of the villager.
bool tu75_show_editor(HANDLE title, EditorDraft *draft);

#endif
