#ifndef TU75_RGH_BREEDING_H
#define TU75_RGH_BREEDING_H

#include "api.h"

bool tu75_install_food_breeding(HANDLE title);
bool tu75_try_feed_villager(void *villager, void *player, void *stack, const void *item);

#endif
