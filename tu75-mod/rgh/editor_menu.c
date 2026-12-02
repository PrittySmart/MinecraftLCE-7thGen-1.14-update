#include "editor_menu.h"
#include "native.h"

#include <stdatomic.h>

enum {
    // Exact TU75 XBLA image. The frame calls ConsoleUIController::tick directly.
    FrameTickCall = 0x828322E8,
    StockTick = 0x82754618,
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
    CaptionChars = 32,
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

enum MenuState { MenuIdle, MenuQueued, MenuOpening, MenuVisible, MenuDone };
static const uint32_t MenuOpenFailed = UINT32_MAX - 1;

static _Atomic int menu_state;
static struct {
    void *scene;
    uint32_t count;
    uint32_t focus;
    uint32_t choice;
    uint16_t heading[CaptionChars];
    uint16_t text[Tu75MenuTextChars];
    uint16_t buttons[MaxButtons][CaptionChars];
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

static void complete_menu(uint32_t choice)
{
    menu.choice = choice;
    atomic_store(&menu_state, MenuDone);
}

static int select_menu_button(void *context, int pad, int result)
{
    (void)pad;
    if (context == &menu && atomic_load(&menu_state) == MenuVisible) {
        complete_menu((uint32_t)result - MessageBoxFirstResult);
    }
    return 0;
}

static void set_scene_labels(void *scene)
{
    typedef UiString *(*MakeString)(UiString *, const uint16_t *);
    typedef void (*SetLabel)(void *, UiString *);
    typedef void (*SetButton)(void *, UiString *, uint32_t);
    const MakeString make = (MakeString)(uintptr_t)MakeUiString;
    const SetLabel label = (SetLabel)(uintptr_t)InitLabel;
    const SetButton button = (SetButton)(uintptr_t)InitButton;
    uint8_t *const controls = scene;
    UiString text = {0};
    label(controls + TitleLabel, make(&text, menu.heading));
    label(controls + BodyLabel, make(&text, menu.text));
    for (uint32_t i = 0; i < menu.count; ++i) {
        // A three-option stock dialog uses the last three button controls.
        const uint32_t slot = MaxButtons - menu.count + i;
        button(controls + FirstButton + slot * ButtonBytes, make(&text, menu.buttons[i]), i);
    }
    const void *movie = pointer_at(pointer_at(scene, SceneMovie), MovieImplementation);
    ((void (*)(void *))(uintptr_t)ResizeMessageBox)(pointer_at(movie, MovieUi));
}

static void editor_menu_tick(void *ui)
{
    ((void (*)(void *))(uintptr_t)StockTick)(ui);
    const int phase = atomic_load(&menu_state);
    if (phase != MenuQueued && phase != MenuVisible) return;
    SceneStack *const stack = alert_stack(ui);
    if (phase == MenuVisible) {
        if (top_scene(stack) != menu.scene) complete_menu(UINT32_MAX);
        return;
    }
    // Wait for existing alerts to close. Let Minecraft maintain the menu stack.
    if (!stack || top_scene(stack)) return;
    int queued = MenuQueued;
    if (!atomic_compare_exchange_strong(&menu_state, &queued, MenuOpening)) return;

    // -1 is the stock empty string ID. Update the controls before the next render.
    static const uint32_t empty_ids[MaxButtons] = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX};
    MessageBoxInfo info = {
        .title_id = UINT32_MAX,
        .text_id = UINT32_MAX,
        .button_ids = empty_ids,
        .count = menu.count,
        .pad = AnyPad,
        .callback = select_menu_button,
        .context = &menu,
        .focus = menu.focus,
        .allow_cancel = true,
    };
    typedef bool (*Navigate)(void *, int, int, MessageBoxInfo *, int, int);
    const bool opened = ((Navigate)(uintptr_t)NavigateToScene)(
        ui, info.pad, MessageBoxScene, &info, AlertLayer, FullscreenGroup);
    void *const scene = top_scene(stack);
    if (!opened || !scene || *(const uintptr_t *)scene != MessageBoxVtable) {
        complete_menu(MenuOpenFailed);
        return;
    }
    menu.scene = scene;
    set_scene_labels(scene);
    atomic_store(&menu_state, MenuVisible);
}

static void copy_text(uint16_t *to, size_t capacity, const uint16_t *from)
{
    size_t i = 0;
    for (; i + 1 < capacity && from[i]; ++i) to[i] = from[i];
    to[i] = 0;
}

bool tu75_editor_menu(HANDLE title, const uint16_t *heading, const uint16_t *text,
    const uint16_t *const *buttons, uint32_t count, uint32_t focus, uint32_t *choice)
{
    if (!count || count > MaxButtons || focus >= count || atomic_load(&menu_state) != MenuIdle) return false;
    menu.count = count;
    menu.focus = focus;
    copy_text(menu.heading, CaptionChars, heading);
    copy_text(menu.text, Tu75MenuTextChars, text);
    for (uint32_t i = 0; i < count; ++i) copy_text(menu.buttons[i], CaptionChars, buttons[i]);
    atomic_store(&menu_state, MenuQueued);

    const int64_t interval = -500000;
    unsigned waited = 0;
    int phase;
    for (;;) {
        phase = atomic_load(&menu_state);
        if (phase == MenuDone || *XexExecutableModuleHandle != title) break;
        if (phase == MenuQueued && ++waited >= 100) {
            int queued = MenuQueued;
            if (atomic_compare_exchange_strong(&menu_state, &queued, MenuIdle)) {
                tu75_report("The Minecraft menu did not become ready for the editor.");
                return false;
            }
        }
        KeDelayExecutionThread(0, 0, &interval);
    }
    const bool completed = phase == MenuDone && *XexExecutableModuleHandle == title;
    if (completed && menu.choice == MenuOpenFailed) tu75_report("Minecraft could not open the editor menu.");
    const bool current = completed && menu.choice < count;
    if (current) *choice = menu.choice;
    atomic_store(&menu_state, MenuIdle);
    return current;
}

bool tu75_install_editor_menu(HANDLE title)
{
    static const uint32_t tick_call[] = {0x7E038378, 0x4BF22331, 0x7E038378, 0x4BF08449};
    static const uint32_t scene_case[] = {0x827D2268};
    static const uint32_t scene_init[] = {0x7D8802A6, 0x48383CED, 0x9421FB20, 0x7CBF2B78};
    static const uint32_t navigate[] = {0x7D8802A6, 0x48442471, 0x9421FF30};
    if (!tu75_matches(FrameTickCall - 4, tick_call, 4) ||
        !tu75_matches(0x827D1994, scene_case, 1) || !tu75_matches(0x8280A970, scene_init, 4) ||
        !tu75_matches(NavigateToScene, navigate, 3) || *XexExecutableModuleHandle != title) return false;

    const uint32_t hook = (uintptr_t)editor_menu_tick;
    const uint32_t stub[] = {
        0x3D800000 | (hook >> 16),    // lis r12, high half
        0x618C0000 | (hook & 0xFFFF), // ori r12, r12, low half
        0x7D8903A6,                 // mtctr r12
        0x4E800420,                 // bctr, preserving the frame's return address
    };
    const uint32_t branch = tu75_branch(FrameTickCall, TickBranchStub, true);
    if (!tu75_write_trampoline(title, TickBranchStub, stub, sizeof stub / sizeof stub[0])) return false;
    tu75_write_instruction(FrameTickCall, branch);
    return tu75_matches(FrameTickCall, &branch, 1);
}
