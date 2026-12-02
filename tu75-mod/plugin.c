#include "xsdk/kernel.h"

#include <stddef.h>

enum {
    MinecraftTitleId = 0x584111F7,
    XblaMediaId = 0x7CD33B56,
    Tu75Version = 0x00005001,
    XamGetExecutionIdOrdinal = 0x280,
};

// The first four words of the XEX execution ID returned by Xam.
typedef struct {
    uint32_t media_id;
    uint32_t version;
    uint32_t base_version;
    uint32_t title_id;
} ExecutionId;

typedef uint32_t (*GetExecutionId)(const ExecutionId **execution_id);

static void check_running_title(void)
{
    HANDLE title = 0;
    HANDLE xam = 0;
    void *entry = NULL;
    if (XexGetModuleHandle(NULL, &title) != 0 || title == 0 ||
        XexGetModuleHandle("xam.xex", &xam) != 0 ||
        !NT_SUCCESS(XexGetProcedureAddress(xam, XamGetExecutionIdOrdinal, &entry)) || entry == NULL) {
        DbgPrint("tu75-villagers: could not identify the running title\n");
        return;
    }

    const ExecutionId *execution_id = NULL;
    const GetExecutionId get_execution_id = (GetExecutionId)entry;
    if (get_execution_id(&execution_id) != 0 || execution_id == NULL) {
        DbgPrint("tu75-villagers: could not read the running title's execution ID\n");
        return;
    }

    const uint32_t title_id = execution_id->title_id;
    const uint32_t media_id = execution_id->media_id;
    const uint32_t version = execution_id->version;
    if (title_id != MinecraftTitleId || media_id != XblaMediaId || version != Tu75Version) {
        DbgPrint("tu75-villagers: skipped title %08X media %08X version %08X\n", title_id, media_id, version);
        return;
    }

    DbgPrint("tu75-villagers: attached to title %08X media %08X version %08X\n", title_id, media_id, version);
}

// Xenia calls the DLL entry after applying the title update. This one-shot
// check can finish during attachment, with no additional thread or I/O.
uint32_t xsdk_plugin_entry(HANDLE module, uint32_t reason, void *reserved)
{
    (void)module;
    (void)reserved;
    if (reason == 1) {
        check_running_title();
    }
    return 1;
}
