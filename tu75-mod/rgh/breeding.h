#ifndef TU75_RGH_BREEDING_H
#define TU75_RGH_BREEDING_H

#include "api.h"

bool tu75_install_villager_feeding(HANDLE title, bool has_villager_tick_hook);
bool tu75_install_feeding_trade_gate(HANDLE title);
void tu75_tick_villager_breeding(void *villager);

#endif
