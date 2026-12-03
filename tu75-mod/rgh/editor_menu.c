#include "editor_menu.h"
#include "editor.h"
#include "native.h"

enum {
    // ConsoleUIController::tick calls the common UI tick in TU75 XBLA.
    CommonTickCall = 0x82754628,
    CommonTick = 0x82752430,
    // The end of .text is 0x82C0BB2C. XEX code pages include the alignment padding.
    TickBranchStub = 0x82C0BB40,
    NavigateToScene = 0x8274C1F0,
    MakeUiString = 0x82803348,
    InitButton = 0x82741468,
    InitLabel = 0x827932E0,
    ResizeMessageBox = 0x82665B30,
    MessageBoxVtable = 0x820C0FE4,
    ControllerGroups = 0x380,
    FullscreenGroup = 0,
    AlertLayer = 3,
    MessageBoxScene = 74,
    SceneMovie = 0x20,
    MovieImplementation = 0xE0,
    MovieUi = 0xE0,
    FirstButton = 0x100,
    ButtonBytes = 0x268,
    TitleLabel = 0xAA0,
    BodyLabel = 0xD08,
    AnyPad = 255,
    MessageBoxFirstResult = 4,
    MaxButtons = 4,
};

typedef int (*SceneCallback)(void *context, int pad, int result);

typedef struct {
    uint32_t title_id;
    uint32_t text_id;
    const uint32_t *button_ids;
    uint32_t count;
    int pad;
    SceneCallback callback;
    void *context;
    const uint16_t *format;
    uint32_t focus;
    uint8_t allow_cancel;
} MessageBoxInfo;

_Static_assert(offsetof(MessageBoxInfo, callback) == 0x14 &&
    offsetof(MessageBoxInfo, focus) == 0x20 && offsetof(MessageBoxInfo, allow_cancel) == 0x24,
    "TU75 MessageBoxInfo layout");

typedef struct {
    const void *object;
    void *control;
} UiString;

typedef struct {
    void **first;
    void **end;
} SceneStack;

static struct {
    void *scene;
    uint32_t choice;
    bool answered;
} menu;

static SceneStack *alert_stack(void *ui)
{
    // UIController::NavigateToScene resolves the group at +0x380. UILayer's
    // first field is the vector of scenes. The alert layer is fullscreen.
    const void *group = pointer_at(ui, ControllerGroups + FullscreenGroup * sizeof(void *));
    return group ? pointer_at(group, AlertLayer * sizeof(void *)) : NULL;
}

static void *top_scene(const SceneStack *stack)
{
    return stack && stack->first != stack->end ? stack->end[-1] : NULL;
}

void tu75_reset_editor_menu(void)
{
    menu.scene = NULL;
    menu.answered = false;
}

static int select_menu_button(void *context, int pad, int result)
{
    (void)pad;
    if (context == &menu && menu.scene) {
        menu.choice = (uint32_t)result - MessageBoxFirstResult;
        menu.answered = true;
    }
    return 0;
}

static void set_scene_labels(void *scene, const uint16_t *heading, const uint16_t *body,
    const uint16_t *const *buttons, uint32_t count)
{
    typedef UiString *(*MakeString)(UiString *, const uint16_t *);
    typedef void (*SetLabel)(void *, UiString *);
    typedef void (*SetButton)(void *, UiString *, uint32_t);
    const MakeString make = (MakeString)(uintptr_t)MakeUiString;
    const SetLabel label = (SetLabel)(uintptr_t)InitLabel;
    const SetButton button = (SetButton)(uintptr_t)InitButton;
    uint8_t *const controls = scene;
    UiString text = {0};
    label(controls + TitleLabel, make(&text, heading));
    label(controls + BodyLabel, make(&text, body));
    for (uint32_t i = 0; i < count; ++i) {
        // A three-option stock dialog uses the last three button controls.
        const uint32_t slot = MaxButtons - count + i;
        button(controls + FirstButton + slot * ButtonBytes, make(&text, buttons[i]), i);
    }
    const void *movie = pointer_at(pointer_at(scene, SceneMovie), MovieImplementation);
    ((void (*)(void *))(uintptr_t)ResizeMessageBox)(pointer_at(movie, MovieUi));
}

EditorMenuResult tu75_editor_menu(void *ui, const uint16_t *heading, const uint16_t *text,
    const uint16_t *const *buttons, uint32_t count, uint32_t focus, uint32_t *choice)
{
    if (menu.answered) {
        const uint32_t result = menu.choice;
        tu75_reset_editor_menu();
        if (result >= count) return MenuCancelled;
        *choice = result;
        return MenuSelected;
    }
    SceneStack *const stack = alert_stack(ui);
    if (menu.scene) {
        if (stack) {
            for (void **scene = stack->first; scene != stack->end; ++scene) {
                if (*scene == menu.scene) return MenuWaiting;
            }
        }
        tu75_reset_editor_menu();
        return MenuCancelled;
    }
    // Wait for existing alerts to close. Let Minecraft maintain the menu stack.
    if (!stack || top_scene(stack)) return MenuWaiting;

    // -1 is the stock empty string ID. Update the controls before the next render.
    static const uint32_t empty_ids[MaxButtons] = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX};
    MessageBoxInfo info = {
        .title_id = UINT32_MAX,
        .text_id = UINT32_MAX,
        .button_ids = empty_ids,
        .count = count,
        .pad = AnyPad,
        .callback = select_menu_button,
        .context = &menu,
        .focus = focus,
        .allow_cancel = true,
    };
    typedef bool (*Navigate)(void *, int, int, MessageBoxInfo *, int, int);
    const bool opened = ((Navigate)(uintptr_t)NavigateToScene)(
        ui, info.pad, MessageBoxScene, &info, AlertLayer, FullscreenGroup);
    void *const scene = top_scene(stack);
    if (!opened || !scene || *(const uintptr_t *)scene != MessageBoxVtable) {
        tu75_report("Minecraft could not open the editor menu.");
        return MenuCancelled;
    }
    menu.scene = scene;
    set_scene_labels(scene, heading, text, buttons, count);
    tu75_report("Opened the Minecraft villager editor menu.");
    return MenuWaiting;
}

static void editor_menu_tick(void *ui)
{
    ((void (*)(void *))(uintptr_t)CommonTick)(ui);
    tu75_tick_editor(ui);
}

bool tu75_install_editor_menu(HANDLE title)
{
    static const uint32_t tick_call[] = {0x7C7E1B78, 0x4BFFDE09, 0x3D6082C8, 0x3B400000};
    static const uint32_t scene_case[] = {0x827D2268};
    static const uint32_t scene_init[] = {0x7D8802A6, 0x48383CED, 0x9421FB20, 0x7CBF2B78};
    static const uint32_t navigate[] = {0x7D8802A6, 0x48442471, 0x9421FF30};
    if (!tu75_matches(CommonTickCall - 4, tick_call, 4) ||
        !tu75_matches(0x827D1994, scene_case, 1) || !tu75_matches(0x8280A970, scene_init, 4) ||
        !tu75_matches(NavigateToScene, navigate, 3) || *XexExecutableModuleHandle != title) return false;

    const uint32_t hook = (uintptr_t)editor_menu_tick;
    const uint32_t stub[] = {
        0x3D800000 | (hook >> 16),    // lis r12, high half
        0x618C0000 | (hook & 0xFFFF), // ori r12, r12, low half
        0x7D8903A6,                 // mtctr r12
        0x4E800420,                 // bctr, preserving the frame's return address
    };
    const uint32_t branch = tu75_branch(CommonTickCall, TickBranchStub, true);
    if (!tu75_write_trampoline(title, TickBranchStub, stub, sizeof stub / sizeof stub[0])) return false;
    tu75_write_instruction(CommonTickCall, branch);
    return tu75_matches(CommonTickCall, &branch, 1);
}
