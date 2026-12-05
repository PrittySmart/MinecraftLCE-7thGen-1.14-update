#ifndef TU75_RGH_VILLAGE_PROBE_H
#define TU75_RGH_VILLAGE_PROBE_H

#include "api.h"

void tu75_open_village_probe_log(void);
bool tu75_capture_village_code(HANDLE title, uint32_t image_base, uint32_t image_size);
void tu75_notify_village_probe(HANDLE title, bool captured);

#endif
