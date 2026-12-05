#include "village_probe.h"
#include "native.h"
#include "xsdk/plugin.h"

// Aurora mounts Usb1: at this device, which is available inside Minecraft.
#define TU75_VILLAGE_USB_ROOT "\\Device\\Mass1\\"

enum {
    PageBytes = 4096,
    WriteBytes = 65536,
    MaxRanges = 64,
    MaxCaptureSize = 31 * 1024 * 1024,
    PeFileHeaderBytes = 24,
    PeSectionBytes = 40,
    PeSectionExecute = 0x20000000,
    PeSectionRead = 0x40000000,
    PeSectionWrite = 0x80000000,
    PageAccessMask = 0xFF,
    PageGuard = 0x100,
    PageExecuteRead = 0x20,
    PageExecuteReadWrite = 0x40,
    PageExecuteWriteCopy = 0x80,
    KeGetCurrentProcessTypeOrdinal = 0x66,
    XNotifyQueueUIOrdinal = 0x290,
    TitleProcess = 1,
    ConsoleNotification = 34,
    AnyUser = 0xFF,
    SystemNotifications = 1,
};

typedef struct {
    uint32_t offset;
    uint32_t bytes;
} CaptureRange;

typedef struct {
    uint32_t count;
    CaptureRange ranges[MaxRanges];
} CaptureMap;

typedef struct {
    HANDLE file;
    uint64_t offset;
    uint32_t used;
    uint32_t checksum;
} CaptureWriter;

// Use module-owned, page-aligned memory for all USB transfers. Only the
// probe worker uses this buffer, and I/O is synchronous.
static _Alignas(PageBytes) uint8_t capture_buffer[PageBytes];
#define CaptureChecksumSeed UINT32_C(2166136261)

static uint16_t read_le16(const uint8_t *bytes)
{
    return bytes[0] | (uint16_t)bytes[1] << 8;
}

static uint32_t read_le32(const uint8_t *bytes)
{
    return read_le16(bytes) | (uint32_t)read_le16(bytes + 2) << 16;
}

static bool add_range(CaptureMap *map, uint32_t offset, uint32_t bytes, uint32_t image_size)
{
    if (offset > image_size || bytes > image_size - offset) return false;
    if (map->count) {
        CaptureRange *last = &map->ranges[map->count - 1];
        const uint32_t end = last->offset + last->bytes;
        if (end > offset) return false;
        if (end == offset) {
            last->bytes += bytes;
            return true;
        }
    }
    if (map->count == MaxRanges) return false;
    map->ranges[map->count++] = (CaptureRange){offset, bytes};
    return true;
}

static bool contains_address(const CaptureMap *map, uint32_t image_base, uint32_t address)
{
    if (address < image_base) return false;
    const uint32_t offset = address - image_base;
    for (uint32_t i = 0; i < map->count; ++i) {
        const CaptureRange *range = &map->ranges[i];
        if (offset >= range->offset && offset - range->offset < range->bytes) return true;
    }
    return false;
}

static bool has_required_ranges(const CaptureMap *map, uint32_t image_base)
{
    return contains_address(map, image_base, VillagerVtable) && contains_address(map, image_base, GameFree);
}

static bool map_pe_sections(CaptureMap *map, uint32_t image_base, uint32_t image_size)
{
    const uint8_t *const pe = (const void *)(uintptr_t)image_base;
    if (image_size < PageBytes || !MmIsAddressValid(pe) || !MmIsAddressValid(pe + PageBytes - 1) ||
        read_le16(pe) != 0x5A4D) return false;

    const uint32_t nt_offset = read_le32(pe + 0x3C);
    if (nt_offset < 0x40 || nt_offset > PageBytes - PeFileHeaderBytes) return false;
    const uint8_t *const nt = pe + nt_offset;
    if (read_le32(nt) != 0x00004550 || read_le16(nt + 4) != 0x01F2) return false;

    const uint32_t count = read_le16(nt + 6);
    const uint32_t optional_bytes = read_le16(nt + 20);
    const uint32_t optional_offset = nt_offset + PeFileHeaderBytes;
    if (optional_bytes < 60 || optional_bytes > PageBytes - optional_offset) return false;
    const uint8_t *const optional = pe + optional_offset;
    const uint32_t section_offset = optional_offset + optional_bytes;
    if (read_le16(optional) != 0x10B || read_le32(optional + 28) != image_base ||
        read_le32(optional + 56) > image_size || count > (PageBytes - section_offset) / PeSectionBytes) return false;

    uint32_t code_end = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t *const section = pe + section_offset + i * PeSectionBytes;
        const uint32_t bytes = read_le32(section + 8);
        const uint32_t offset = read_le32(section + 12);
        if (offset > image_size || bytes > image_size - offset) return false;
        if ((read_le32(section + 36) & PeSectionExecute) && offset + bytes > code_end) code_end = offset + bytes;
    }
    if (!code_end) return false;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t *const section = pe + section_offset + i * PeSectionBytes;
        const uint32_t bytes = read_le32(section + 8);
        const uint32_t offset = read_le32(section + 12);
        const uint32_t flags = read_le32(section + 36);
        const bool read_only = (flags & (PeSectionRead | PeSectionWrite)) == PeSectionRead;
        if (bytes && ((flags & PeSectionExecute) || (read_only && offset < code_end)) &&
            !add_range(map, offset, bytes, image_size)) return false;
    }
    return has_required_ranges(map, image_base);
}

static bool executable_page(uint32_t protection)
{
    return protection == PageExecuteRead || protection == PageExecuteReadWrite ||
        protection == PageExecuteWriteCopy;
}

static bool map_memory_pages(CaptureMap *map, uint32_t image_base, uint32_t image_size)
{
    if (image_size % PageBytes) return false;
    uint32_t code_end = 0;
    for (uint32_t offset = 0; offset < image_size; offset += PageBytes) {
        const uint32_t flags = MmQueryAddressProtect(image_base + offset);
        if (!(flags & PageGuard) && executable_page(flags & PageAccessMask)) code_end = offset + PageBytes;
    }
    for (uint32_t offset = 0; offset < code_end; offset += PageBytes) {
        const uint32_t flags = MmQueryAddressProtect(image_base + offset);
        const uint32_t access = flags & PageAccessMask;
        if (!(flags & PageGuard) && (access == PAGE_READONLY || executable_page(access)) &&
            !add_range(map, offset, PageBytes, image_size)) return false;
    }
    return has_required_ranges(map, image_base);
}

static bool flush_capture(CaptureWriter *writer)
{
    if (!writer->used) return true;
    IO_STATUS_BLOCK io = {0};
    const NTSTATUS status = NtWriteFile(writer->file, 0, NULL, NULL, &io, capture_buffer,
        writer->used, &writer->offset);
    if (!NT_SUCCESS(status) || io.information != writer->used) {
        xsdk_plugin_log("Village capture write failed at byte %u (%u of %u bytes, status 0x%08X).",
            (unsigned)writer->offset, (unsigned)io.information, (unsigned)writer->used, (unsigned)status);
        return false;
    }
    writer->offset += writer->used;
    writer->used = 0;
    return true;
}

static bool write_bytes(CaptureWriter *writer, const volatile void *data, uint32_t size)
{
    const volatile uint8_t *source = data;
    while (size) {
        const uint32_t available = sizeof capture_buffer - writer->used;
        const uint32_t count = size < available ? size : available;
        for (uint32_t i = 0; i < count; ++i) {
            const uint8_t byte = *source++;
            capture_buffer[writer->used++] = byte;
            writer->checksum = (writer->checksum ^ byte) * UINT32_C(16777619);
        }
        size -= count;
        if (writer->used == sizeof capture_buffer && !flush_capture(writer)) return false;
    }
    return true;
}

static bool verify_capture(const CaptureWriter *writer)
{
    IO_STATUS_BLOCK io = {0};
    const NTSTATUS flush_status = NtFlushBuffersFile(writer->file, &io);
    if (!NT_SUCCESS(flush_status)) {
        xsdk_plugin_log("Village capture flush failed (status 0x%08X).", (unsigned)flush_status);
        return false;
    }
    uint32_t checksum = CaptureChecksumSeed;
    for (uint64_t offset = 0; offset < writer->offset;) {
        const uint64_t left = writer->offset - offset;
        const uint32_t count = left < sizeof capture_buffer ? (uint32_t)left : sizeof capture_buffer;
        const NTSTATUS status = NtReadFile(writer->file, 0, NULL, NULL, &io, capture_buffer, count, &offset);
        if (!NT_SUCCESS(status) || io.information != count) {
            xsdk_plugin_log("Village capture verification read failed at byte %u (status 0x%08X).",
                (unsigned)offset, (unsigned)status);
            return false;
        }
        for (uint32_t i = 0; i < count; ++i) {
            checksum = (checksum ^ capture_buffer[i]) * UINT32_C(16777619);
        }
        offset += count;
    }
    if (checksum != writer->checksum) {
        tu75_report("Village capture verification found different bytes on Usb1.");
        return false;
    }
    tu75_report("Verified all saved village capture bytes on Usb1.");
    return true;
}

static bool capture_error(const char *reason)
{
    tu75_report(reason);
    return false;
}

static bool range_is_mapped(uintptr_t address, uint32_t bytes)
{
    const uintptr_t last = address + bytes - 1;
    if (!MmIsAddressValid((const void *)address) || !MmIsAddressValid((const void *)last)) return false;
    const uintptr_t first_page = address & ~(uintptr_t)(PageBytes - 1);
    for (uintptr_t page = first_page + PageBytes; page < last; page += PageBytes) {
        if (!MmIsAddressValid((const void *)page)) return false;
    }
    return true;
}

static bool copy_code(HANDLE title, HANDLE file, uint32_t image_base, uint32_t image_size)
{
    CaptureMap map;
    map.count = 0;
    if (map_pe_sections(&map, image_base, image_size)) {
        tu75_report("Village capture is using the loaded PE section table.");
    } else {
        map.count = 0;
        if (!map_memory_pages(&map, image_base, image_size)) {
            xsdk_plugin_log("Village capture could not map the title code and tables (page protections 0x%08X and 0x%08X).",
                (unsigned)MmQueryAddressProtect(GameFree), (unsigned)MmQueryAddressProtect(VillagerVtable));
            return false;
        }
        tu75_report("Village capture is using the mapped memory page protections.");
    }

    const uint32_t capture_header[] = {0x54553735, 0x434F4445, image_base, image_size}; // TU75CODE
    CaptureWriter writer = {.file = file, .checksum = CaptureChecksumSeed};
    const CaptureRange end = {0};
    uint64_t total_bytes = sizeof capture_header + sizeof end;
    for (uint32_t i = 0; i < map.count; ++i) {
        total_bytes += sizeof(CaptureRange) + map.ranges[i].bytes;
    }
    if (total_bytes > MaxCaptureSize) return capture_error("Village capture exceeds the file size limit.");
    if (!write_bytes(&writer, capture_header, sizeof capture_header)) return false;

    for (uint32_t i = 0; i < map.count; ++i) {
        const CaptureRange *range = &map.ranges[i];
        if (!write_bytes(&writer, range, sizeof *range)) return false;
        for (uint32_t copied = 0; copied < range->bytes;) {
            const uint32_t left = range->bytes - copied;
            const uint32_t bytes = left < WriteBytes ? left : WriteBytes;
            const uintptr_t address = image_base + range->offset + copied;
            if (*XexExecutableModuleHandle != title || !range_is_mapped(address, bytes)) {
                xsdk_plugin_log("Village capture could not read title range at 0x%08X.", (unsigned)address);
                return false;
            }
            if (!write_bytes(&writer, (const volatile void *)address, bytes)) return false;
            copied += bytes;
        }
    }
    return write_bytes(&writer, &end, sizeof end) && flush_capture(&writer) && verify_capture(&writer);
}

void tu75_open_village_probe_log(void)
{
    static const char path[] = TU75_VILLAGE_USB_ROOT "TU75VillageProbe.log";
    const ANSI_STRING name = {sizeof path - 1, sizeof path, path};
    const OBJECT_ATTRIBUTES attributes = {.name = &name};
    IO_STATUS_BLOCK io;
    HANDLE file;
    const NTSTATUS status = NtCreateFile(&file, GENERIC_WRITE | SYNCHRONIZE, &attributes, &io, NULL,
        FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OVERWRITE_IF,
        FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE);
    xsdk_plugin_log_open(path);
    if (NT_SUCCESS(status)) {
        NtClose(file);
    } else {
        xsdk_plugin_log("Could not reset TU75VillageProbe.log on Usb1 (status 0x%08X).", (unsigned)status);
    }
}

bool tu75_capture_village_code(HANDLE title, uint32_t image_base, uint32_t image_size)
{
    static const char output[] = TU75_VILLAGE_USB_ROOT "TU75VillageCode.bin";
    const ANSI_STRING output_name = {sizeof output - 1, sizeof output, output};
    const OBJECT_ATTRIBUTES output_path = {.name = &output_name};
    const uint32_t options = FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE;
    IO_STATUS_BLOCK io;
    HANDLE file;

    tu75_report("Starting village code capture to Usb1.");
    const NTSTATUS status = NtCreateFile(&file, GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE | DELETE, &output_path, &io, NULL,
        FILE_ATTRIBUTE_NORMAL, 0, FILE_OVERWRITE_IF, options);
    if (!NT_SUCCESS(status)) {
        xsdk_plugin_log("Could not create TU75VillageCode.bin on Usb1 (status 0x%08X).", (unsigned)status);
        return false;
    }

    const bool captured = copy_code(title, file, image_base, image_size);
    if (!captured) {
        const FILE_DISPOSITION_INFORMATION remove = {.delete_file = true};
        const NTSTATUS cleanup = NtSetInformationFile(file, &io, &remove, sizeof remove,
            FILE_DISPOSITION_INFORMATION_CLASS);
        if (!NT_SUCCESS(cleanup)) {
            xsdk_plugin_log("Could not remove the incomplete TU75VillageCode.bin (status 0x%08X).",
                (unsigned)cleanup);
        }
    }
    NtClose(file);
    tu75_report(captured ? "Saved TU75VillageCode.bin." : "Could not capture the TU75 executable sections.");
    return captured;
}

static uint32_t show_probe_notification(void *message)
{
    typedef uint32_t (*GetProcessType)(void);
    typedef void (*QueueNotification)(uint32_t, uint32_t, uint64_t, const uint16_t *, void *);
    const GetProcessType get_type = (GetProcessType)tu75_export("xboxkrnl.exe", KeGetCurrentProcessTypeOrdinal);
    const QueueNotification notify = (QueueNotification)tu75_export("xam.xex", XNotifyQueueUIOrdinal);
    if (!get_type || get_type() != TitleProcess || !notify) {
        tu75_report("The Xbox probe notification could not start on a title thread.");
        return 1;
    }
    notify(ConsoleNotification, AnyUser, SystemNotifications, message, NULL);
    return 0;
}

static void probe_notification_start(uint32_t (*entry)(void *), void *message)
{
    ExTerminateThread(entry(message));
}

void tu75_notify_village_probe(HANDLE title, bool captured)
{
    if (*XexExecutableModuleHandle != title) return;
    const uint16_t *message = captured ? u"TU75 village capture saved to Usb1"
        : u"TU75 village probe finished. Check the Usb1 log.";
    HANDLE thread;
    uint32_t thread_id;
    // XAM queues notifications from a title thread. The module worker is a system thread.
    const NTSTATUS status = ExCreateThread(&thread, 0, &thread_id, (void *)probe_notification_start,
        (void *)show_probe_notification, (void *)message, 0);
    if (!NT_SUCCESS(status)) {
        xsdk_plugin_log("Could not start the Xbox probe notification (status 0x%08X).", (unsigned)status);
        return;
    }
    NtWaitForSingleObjectEx(thread, 0, 0, NULL);
    NtClose(thread);
}
