#include "api.h"
#include "xsdk/xam.h"

static bool modules_loaded(void)
{
    static const char *const names[] = {
        TU75_PLUGIN_FILENAME, TU75_EDITOR_FILENAME, TU75_COMBINED_FILENAME,
    };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) {
        HANDLE handle = 0;
        if (XexGetModuleHandle(names[i], &handle) == 0 && handle) return true;
    }
    return false;
}

int main(void)
{
    const int64_t interval = -2500000;
    for (unsigned attempt = 0; attempt < 40 && modules_loaded(); ++attempt) {
        KeDelayExecutionThread(0, 0, &interval);
    }
    const uint16_t *text = modules_loaded()
        ? u"A villager module is still loaded. Check that both modules are current. Reboot to clear any remaining module."
        : u"The TU75 villager modules are unloaded.";
    const uint16_t *buttons[] = {u"OK"};
    uint32_t button = 0;
    XAM_OVERLAPPED wait;
    uint32_t status = xsdk_xam_message_box(XSDK_XAM_USER_NONE, u"Unload TU75 Villagers", text, buttons, 1, &button, &wait);
    while (status == ERROR_IO_PENDING || status == ERROR_IO_INCOMPLETE) {
        status = xsdk_xam_wait(&wait, 250, NULL);
    }
    return 0;
}
