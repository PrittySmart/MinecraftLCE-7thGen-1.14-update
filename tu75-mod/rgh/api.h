#ifndef TU75_RGH_API_H
#define TU75_RGH_API_H

#include "xsdk/kernel.h"

#include <stdbool.h>
#include <stddef.h>

enum { Tu75PathBytes = 256, Tu75UnloadTitle = 0x58565476 };
#define TU75_PLUGIN_FILENAME "tu75_villagers_rgh.xex"
#define TU75_EDITOR_FILENAME "tu75_villager_editor.xex"
#define TU75_COMBINED_FILENAME "tu75_villagers_combined.xex"
#define TU75_LOG_FILENAME "TU75Villagers.log"

void tu75_write_instruction(uintptr_t address, uint32_t value);
void tu75_report(const char *message);

static inline void *tu75_export(const char *name, uint32_t ordinal)
{
    HANDLE module = 0;
    void *address = NULL;
    if (XexGetModuleHandle(name, &module) != 0 || module == 0 ||
        !NT_SUCCESS(XexGetProcedureAddress(module, ordinal, &address))) {
        return NULL;
    }
    return address;
}

// DashLaunch loads the DLL on its system thread, so pass the absolute device
// path from the loader instead of a drive alias in the homebrew title.
static inline bool tu75_sibling_path(char path[Tu75PathBytes], const char *filename)
{
    const char *image = ExLoadedImageName;
    if (!image || image[0] != '\\') return false;
    size_t length = 0;
    size_t directory = 0;
    for (; length < Tu75PathBytes && image[length] != '\0'; ++length) {
        path[length] = image[length];
        if (image[length] == '\\') directory = length + 1;
    }
    if (length == Tu75PathBytes || directory <= 1) return false;

    for (; directory < Tu75PathBytes; ++directory) {
        path[directory] = *filename++;
        if (path[directory] == '\0') return true;
    }
    return false;
}

#endif
