#include "api.h"
#include "xsdk/log.h"
#include "xsdk/xam.h"

#include <errno.h>
#include <stdio.h>

enum { StartSystemModuleOrdinal = 2 };
typedef NTSTATUS (*StartSystemModule)(char *absolute_path);

static const uint16_t *arm_patch(void)
{
    const StartSystemModule start = (StartSystemModule)tu75_export("launch.xex", StartSystemModuleOrdinal);
    if (!start) {
        xsdk_log_write("tu75: DashLaunch system module loader unavailable");
        return u"DashLaunch must already be running on your RGH console.";
    }
    HANDLE existing = 0;
    if (XexGetModuleHandle(TU75_PLUGIN_FILENAME, &existing) == 0 && existing != 0) {
        xsdk_log_write("tu75: patch module is already waiting for Minecraft");
        return u"Already armed. Launch Minecraft from Aurora with TU75 enabled.";
    }

    FILE *plugin = fopen(TU75_PLUGIN_FILENAME, "rb");
    if (!plugin) {
        xsdk_log_write("tu75: missing sibling %s (errno %d)", TU75_PLUGIN_FILENAME, errno);
        return u"Keep tu75_villagers_rgh.xex in the same folder as this loader.";
    }
    fclose(plugin);

    char path[Tu75PathBytes];
    if (!tu75_sibling_path(path, TU75_PLUGIN_FILENAME)) {
        xsdk_log_write("tu75: couldn't resolve the module's device path");
        return u"Copy the extracted folder to console storage and launch it from Aurora File Manager.";
    }

    const NTSTATUS status = start(path);
    xsdk_log_write("tu75: DashLaunch returned 0x%08X", (unsigned)status);
    if (!NT_SUCCESS(status)) {
        return u"DashLaunch could not load the patch. See EnableTU75Villagers.log in this folder.";
    }
    return u"Armed. Launch Minecraft from Aurora with TU75 enabled. Check TU75Villagers.log after launch.";
}

int main(void)
{
    xsdk_log_set_dbgprint(true);
    const uint16_t *text = arm_patch();
    const uint16_t *buttons[] = {u"OK"};
    uint32_t button = 0;
    XAM_OVERLAPPED wait;
    uint32_t status = xsdk_xam_message_box(XSDK_XAM_USER_NONE, u"TU75 Villager Mod", text, buttons, 1, &button, &wait);
    while (status == ERROR_IO_PENDING || status == ERROR_IO_INCOMPLETE) {
        status = xsdk_xam_wait(&wait, 250, NULL);
    }
    return 0;
}
