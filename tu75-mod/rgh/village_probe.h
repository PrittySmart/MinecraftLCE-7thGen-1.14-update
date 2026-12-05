#ifndef TU75_RGH_VILLAGE_PROBE_H
#define TU75_RGH_VILLAGE_PROBE_H

#include "api.h"

// Aurora mounts Usb1: at this device. The device path also works inside Minecraft.
#define TU75_VILLAGE_USB_ROOT "\\Device\\Mass1\\"

void tu75_capture_village_code(HANDLE title, uint32_t image_base, uint32_t image_size);

#endif
