#include "api.h"
#ifdef TU75_USB_VILLAGE_PROBE
#include "village_probe.h"
#endif
#ifdef TU75_EDITOR_PLUGIN
#include "editor.h"
#endif
#if !defined(TU75_EDITOR_PLUGIN) || defined(TU75_COMBINED_PLUGIN)
#include "breeding.h"
#include "villager.h"
#include "village_generation.h"
#define TU75_REPORT_PREFIX "tu75-villagers: "
#define TU75_MODULE_LOG "TU75Villagers-v0.9.5.log"
#else
#define TU75_REPORT_PREFIX "tu75-villager-editor: "
#define TU75_MODULE_LOG "TU75VillagerEditor.log"
#endif
#include "xsdk/plugin.h"

enum {
    MinecraftTitleId = 0x584111F7,
    XblaMediaId = 0x7CD33B56,
    Tu75Version = 0x00005001,
    Tu75ImageBase = 0x82000000,
    Tu75ImageSize = 0x02720000,
    XamGetExecutionIdOrdinal = 0x280,
    KeSweepIcacheRangeOrdinal = 0xAB,
    RecipeLimitInstruction = 0x8246F89C,
    InstructionIndex = 1,
    PatchedLimit = 16,
    PageExecuteRead = 0x20,
    PageExecuteReadWrite = 0x40,
};

typedef struct {
    uint32_t media_id;
    uint32_t version;
    uint32_t base_version;
    uint32_t title_id;
} ExecutionId;

typedef uint32_t (*GetExecutionId)(const ExecutionId **execution_id);
typedef void (*SweepIcacheRange)(void *address, uint32_t count);

#if !defined(TU75_EDITOR_PLUGIN) || defined(TU75_COMBINED_PLUGIN)
static const uint32_t stock_recipe[] = {
    0x4BDB3B79, 0x39600007, 0x93DF0018, 0x39400001, 0x917F001C, 0x995F0020,
};
#endif

void tu75_report(const char *message)
{
    DbgPrint(TU75_REPORT_PREFIX "%s\n", message);
#ifndef TU75_TEST_ATTACH
    xsdk_plugin_log("%s", message);
#endif
}

static void flush_instruction(uintptr_t address)
{
    __asm__ volatile("dcbst 0,%0; sync; icbi 0,%0; sync; isync" : : "r"(address) : "memory");
    const SweepIcacheRange sweep_icache = (SweepIcacheRange)tu75_export("xboxkrnl.exe", KeSweepIcacheRangeOrdinal);
    if (sweep_icache) sweep_icache((void *)address, sizeof(uint32_t));
}

void tu75_write_instruction(uintptr_t address, uint32_t value)
{
    *(volatile uint32_t *)address = value;
    flush_instruction(address);
}

#if !defined(TU75_EDITOR_PLUGIN) || defined(TU75_COMBINED_PLUGIN)
static void apply_trade_limit(HANDLE title)
{
    const uintptr_t instruction = RecipeLimitInstruction;
    const volatile uint32_t *recipe = (const volatile uint32_t *)(instruction - sizeof(uint32_t));
    const size_t count = sizeof stock_recipe / sizeof stock_recipe[0];
    if (*XexExecutableModuleHandle != title || !MmIsAddressValid((const void *)recipe) ||
        !MmIsAddressValid((const void *)&recipe[count - 1])) {
        tu75_report("Could not read the TU75 trade initializer.");
        return;
    }
    const uint32_t patched = (stock_recipe[InstructionIndex] & ~UINT32_C(0xff)) | PatchedLimit;
    for (size_t i = 0; i < count; ++i) {
        const uint32_t word = recipe[i];
        if (word != stock_recipe[i] && (i != InstructionIndex || word != patched)) {
            tu75_report("Skipped the trade patch because the original game instructions differed.");
            return;
        }
    }
    if (recipe[InstructionIndex] == patched) {
        tu75_report("TU75 default offer limit was already 16.");
        return;
    }

    const uint32_t protection = MmQueryAddressProtect(instruction);
    if (protection != PageExecuteRead && protection != PageExecuteReadWrite && protection != PAGE_READWRITE) {
        tu75_report("Skipped the trade patch because TU75 code had unexpected page protection.");
        return;
    }
    if (*XexExecutableModuleHandle != title || recipe[InstructionIndex] != stock_recipe[InstructionIndex]) {
        tu75_report("Skipped the trade patch because the running game changed.");
        return;
    }

    // Retail RGH kernels allow writes to title code even when Mm reports
    // execute/read. PowerPC is big endian, so update only the immediate byte.
    *(volatile uint8_t *)(instruction + 3) = PatchedLimit;
    flush_instruction(instruction);
    if (*XexExecutableModuleHandle != title || recipe[InstructionIndex] != patched) {
        tu75_report("Could not verify the TU75 trade limit after writing it.");
        return;
    }
    tu75_report("Applied TU75 trade patch. New default offers have 16 uses.");
}
#endif

static const ExecutionId *current_execution_id(HANDLE title)
{
    const GetExecutionId read_id = (GetExecutionId)tu75_export("xam.xex", XamGetExecutionIdOrdinal);
    const ExecutionId *id = NULL;
    if (!read_id || read_id(&id) != 0 || !id || *XexExecutableModuleHandle != title ||
        !MmIsAddressValid(id)) return NULL;
    return id;
}

#if !defined(TU75_EDITOR_PLUGIN) && !defined(TU75_TEST_ATTACH)
static const ExecutionId *probe_execution_id(HANDLE title)
{
    enum { LoaderXexHeader = 0x58, Xex2Magic = 0x58455832, ExecutionInfo = 0x00040006 };
    const LDR_DATA_TABLE_ENTRY *image = (const void *)(uintptr_t)title;
    if (!MmIsAddressValid(image) || image->image_base != Tu75ImageBase ||
        image->image_size != Tu75ImageSize) return NULL;

    const uint32_t *const header_slot = (const void *)((uintptr_t)title + LoaderXexHeader);
    if (!MmIsAddressValid(header_slot)) return NULL;
    const uint32_t *const header = (const void *)(uintptr_t)*header_slot;
    if (!header || !MmIsAddressValid(header) || *header != Xex2Magic) return NULL;

    // XBGuard can attach while the game is already running. Identify that
    // executable through its own header before asking XAM.
    typedef const ExecutionId *(*ReadXexField)(const void *, uint32_t);
    const ReadXexField read_field = (ReadXexField)tu75_export("xboxkrnl.exe", 0x12B);
    const ExecutionId *id = read_field ? read_field(header, ExecutionInfo) : NULL;
    if (*XexExecutableModuleHandle != title || !id || !MmIsAddressValid(id) ||
        !MmIsAddressValid((const uint8_t *)id + sizeof(*id) - 1)) return NULL;
    if (id->title_id == MinecraftTitleId && id->media_id == XblaMediaId && id->version == Tu75Version) return id;
    return NULL;
}

static bool probe_code_ready(HANDLE title)
{
    const volatile uint32_t *recipe = (const void *)(uintptr_t)(RecipeLimitInstruction - sizeof(uint32_t));
    return *XexExecutableModuleHandle == title && MmIsAddressValid((const void *)recipe) &&
        recipe[0] == stock_recipe[0] &&
        (recipe[1] == stock_recipe[1] || recipe[1] == ((stock_recipe[1] & ~UINT32_C(0xFF)) | PatchedLimit));
}
#endif

static bool on_minecraft_launch(HANDLE title, const ExecutionId *id)
{
    if (!id || id->title_id != MinecraftTitleId) return false;
    if (id->media_id != XblaMediaId || id->version != Tu75Version) {
        tu75_report("Skipped Minecraft because it is not the matched XBLA release with TU75 active.");
        return true;
    }

    const LDR_DATA_TABLE_ENTRY *image = (const void *)(uintptr_t)title;
    if (!MmIsAddressValid(image) || image->image_base != Tu75ImageBase || image->image_size != Tu75ImageSize) {
        tu75_report("Skipped Minecraft because the loaded image layout differs from TU75 XBLA.");
        return true;
    }

#if !defined(TU75_EDITOR_PLUGIN) && !defined(TU75_TEST_ATTACH)
    if (!probe_code_ready(title)) return false;
    tu75_report("Confirmed the loaded TU75 executable and its trade initializer.");
#endif
#ifdef TU75_USB_VILLAGE_PROBE
    const bool captured = tu75_capture_village_code(title, image->image_base, image->image_size);
#endif
#if !defined(TU75_EDITOR_PLUGIN) || defined(TU75_COMBINED_PLUGIN)
    apply_trade_limit(title);
    const bool workstations = tu75_install_workstations(title);
    if (workstations) {
        tu75_report("Installed TU75 villager workstation and spawn egg hooks.");
    } else {
        tu75_report("Skipped TU75 villager workstations because the hooks could not be verified.");
    }
    tu75_report(tu75_install_village_generation(title)
        ? "Installed expanded TU75 village generation."
        : "Skipped TU75 village generation because the hooks could not be verified.");
    const bool feeding = tu75_install_villager_feeding(title);
    tu75_report(feeding ? "Verified TU75 villager feeding and hotbar access."
        : "Skipped TU75 villager feeding because the interaction could not be verified.");
    tu75_report(tu75_install_feeding_trade_gate(title)
        ? "Installed TU75 food check before the trading menu."
        : "Could not install the food check before the trading menu.");
    if (feeding) {
        tu75_report(tu75_install_food_breeding(title) ? "Installed TU75 bed-free villager breeding."
            : "Skipped TU75 bed-free breeding. Food interactions are handled without spending food.");
    }
#endif
#ifdef TU75_EDITOR_PLUGIN
    if (tu75_install_editor(title)) {
        tu75_report("Installed TU75 villager editor hook.");
    } else {
        tu75_report("Skipped TU75 villager editor because the hook could not be verified.");
    }
#endif
#ifdef TU75_USB_VILLAGE_PROBE
    tu75_notify_village_probe(title, captured);
#endif
    return true;
}

#ifdef TU75_TEST_ATTACH
uint32_t xsdk_plugin_entry(HANDLE module, uint32_t reason, void *reserved)
{
    (void)module;
    (void)reserved;
    if (reason == 1 && *XexExecutableModuleHandle) {
        const HANDLE title = *XexExecutableModuleHandle;
        on_minecraft_launch(title, current_execution_id(title));
    }
    return 1;
}
#else
void plugin_main(HANDLE module)
{
    (void)module;
#if defined(TU75_EDITOR_PLUGIN) && !defined(TU75_COMBINED_PLUGIN)
    xsdk_plugin_log_open("\\Device\\Harddisk0\\Partition1\\" TU75_MODULE_LOG);
    tu75_report("Armed for the next Minecraft launch.");
#elif defined(TU75_USB_VILLAGE_PROBE)
    tu75_open_village_probe_log();
    tu75_report("v0.8.9 USB village probe is checking the running title.");
#else
    xsdk_plugin_log_open("\\Device\\Mass1\\" TU75_MODULE_LOG);
    tu75_report("v0.9.5 TU75 villager module is checking the running title.");
#endif

    const int64_t interval = -2500000; // 250 ms in NT's 100 ns units
    HANDLE previous = 0;
    bool handled = false;
#ifndef TU75_EDITOR_PLUGIN
    uint32_t last_reported_id = UINT32_MAX;
#endif
    for (;;) {
        const HANDLE title = *XexExecutableModuleHandle;
        if (title != previous) {
            previous = title;
            handled = false;
#ifndef TU75_EDITOR_PLUGIN
            last_reported_id = UINT32_MAX;
#endif
        } else if (title && !handled) {
#ifndef TU75_EDITOR_PLUGIN
            const ExecutionId *id = probe_execution_id(title);
            if (!id) id = current_execution_id(title);
            const uint32_t detected = id ? id->title_id : 0;
            if (detected != last_reported_id) {
                if (id && detected == MinecraftTitleId) {
                    xsdk_plugin_log("Detected Minecraft media 0x%08X version 0x%08X.", id->media_id, id->version);
                } else if (id) {
                    xsdk_plugin_log("Waiting for Minecraft. Current title ID is 0x%08X.", detected);
                } else {
                    tu75_report("Waiting for a readable title execution ID.");
                }
                last_reported_id = detected;
            }
#else
            const ExecutionId *id = current_execution_id(title);
#endif
            // The unload utility runs as a separate title after Minecraft exits.
            // At that point the old game code and its scene callbacks are gone.
            if (id && id->title_id == Tu75UnloadTitle) {
                tu75_report("Safe unload requested after leaving Minecraft.");
                return;
            } else {
                handled = on_minecraft_launch(title, id);
            }
        }
        KeDelayExecutionThread(0, 0, &interval);
    }
}
#endif
