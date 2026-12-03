#ifndef TU75_RGH_EDITOR_MENU_H
#define TU75_RGH_EDITOR_MENU_H

#include "api.h"

enum { Tu75MenuTextChars = 256 };

typedef enum { MenuWaiting, MenuSelected, MenuCancelled } EditorMenuResult;

bool tu75_install_editor_menu(HANDLE title);
void tu75_reset_editor_menu(void);
EditorMenuResult tu75_editor_menu(void *ui, const uint16_t *heading, const uint16_t *text,
    const uint16_t *const *buttons, uint32_t count, uint32_t focus, uint32_t *choice);

#endif
