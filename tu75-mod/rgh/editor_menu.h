#ifndef TU75_RGH_EDITOR_MENU_H
#define TU75_RGH_EDITOR_MENU_H

#include "api.h"

enum { Tu75MenuTextChars = 256 };

bool tu75_install_editor_menu(HANDLE title);
bool tu75_editor_menu(HANDLE title, const uint16_t *heading, const uint16_t *text,
    const uint16_t *const *buttons, uint32_t count, uint32_t focus, uint32_t *choice);

#endif
