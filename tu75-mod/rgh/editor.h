#ifndef TU75_RGH_EDITOR_H
#define TU75_RGH_EDITOR_H

#include "api.h"

bool tu75_install_editor(HANDLE title);
bool tu75_try_editor(void *villager, void *player, const void *item);
bool tu75_try_editor_before_trade(void *villager, void *player);
void tu75_tick_editor(void *ui);

#endif
