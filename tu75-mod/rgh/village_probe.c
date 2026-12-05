#include "village_probe.h"
#include "xsdk/plugin.h"

// Aurora mounts Usb1: at this device, which is available inside Minecraft.
#define TU75_VILLAGE_USB_ROOT "\\Device\\Mass1\\"

enum {
    LoaderXexHeader = 0x58,
    Xex2Magic = 0x58455832,
    HeaderSize = 0x08,
    SecurityOffset = 0x10,
    SecurityImageSize = 0x04,
    SecurityImageFlags = 0x10C,
    SecurityImageBase = 0x110,
    DescriptorCount = 0x180,
    Descriptors = 0x184,
    DescriptorSize = 0x18,
    CodeSection = 1,
    ReadOnlySection = 3,
    UsesSmallPages = 0x10000000,
    SmallPageSize = 4096,
    LargePageSize = 65536,
    MaxHeaderSize = LargePageSize,
    MaxCaptureSize = 31 * 1024 * 1024,
};

static bool read_word(uintptr_t address, uint32_t *word)
{
    if (!address || address % sizeof(*word) || !MmIsAddressValid((const void *)address)) return false;
    *word = *(const uint32_t *)address;
    return true;
}

static bool write_bytes(HANDLE file, const void *bytes, uint32_t size, uint64_t *offset)
{
    IO_STATUS_BLOCK io = {0};
    const NTSTATUS status = NtWriteFile(file, 0, NULL, NULL, &io, bytes, size, offset);
    if (!NT_SUCCESS(status) || io.information != size) {
        xsdk_plugin_log("Village capture write failed at byte %u (%u of %u bytes, status 0x%08X).",
            (unsigned)*offset, (unsigned)io.information, (unsigned)size, (unsigned)status);
        return false;
    }
    *offset += size;
    return true;
}

static bool capture_error(const char *reason)
{
    tu75_report(reason);
    return false;
}

static bool copy_code(HANDLE title, HANDLE file, uint32_t image_base, uint32_t image_size)
{
    uint32_t header, magic, header_size, security_offset;
    if (!read_word((uintptr_t)title + LoaderXexHeader, &header) ||
        !read_word(header, &magic) || magic != Xex2Magic) {
        return capture_error("Village capture could not read the loaded XEX2 header.");
    }
    if (!read_word(header + HeaderSize, &header_size) || header_size > MaxHeaderSize ||
        !read_word(header + SecurityOffset, &security_offset) || security_offset < 0x18 ||
        security_offset > header_size || header_size - security_offset < Descriptors) {
        return capture_error("Village capture found an invalid XEX security header.");
    }

    const uintptr_t security = header + security_offset;
    uint32_t base, size, flags, count;
    if (!read_word(security + SecurityImageBase, &base) || base != image_base ||
        !read_word(security + SecurityImageSize, &size) || size != image_size ||
        !read_word(security + SecurityImageFlags, &flags) ||
        !read_word(security + DescriptorCount, &count) ||
        count > (header_size - security_offset - Descriptors) / DescriptorSize) {
        return capture_error("Village capture found image or section metadata that differs from the loaded title.");
    }

    const uint32_t page_size = flags & UsesSmallPages ? SmallPageSize : LargePageSize;
    const uint32_t capture_header[] = {0x54553735, 0x434F4445, image_base, image_size}; // TU75CODE
    uint64_t file_offset = 0;
    if (!write_bytes(file, capture_header, sizeof capture_header, &file_offset)) return false;

    bool saw_code = false;
    uint32_t image_offset = 0;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t descriptor;
        if (*XexExecutableModuleHandle != title ||
            !read_word(security + Descriptors + i * DescriptorSize, &descriptor)) {
            return capture_error("Village capture could not read a title section descriptor.");
        }
        const uint32_t pages = descriptor >> 4;
        const uint32_t type = descriptor & 0xF;
        if (pages > (image_size - image_offset) / page_size) {
            return capture_error("Village capture found a section outside the loaded image.");
        }
        const uint32_t bytes = pages * page_size;
        // The tables ahead of the executable pages include the virtual methods.
        // Later read-only sections include resources unrelated to generation.
        if (bytes && (type == CodeSection || (type == ReadOnlySection && !saw_code))) {
            const uint32_t range[] = {image_offset, bytes};
            if (file_offset + sizeof range + bytes > MaxCaptureSize) {
                return capture_error("Village capture exceeds the file size limit.");
            }
            if (!write_bytes(file, range, sizeof range, &file_offset)) return false;
            for (uint32_t page = 0; page < bytes; page += page_size) {
                const uintptr_t address = image_base + image_offset + page;
                if (*XexExecutableModuleHandle != title ||
                    !MmIsAddressValid((const void *)address) ||
                    !MmIsAddressValid((const void *)(address + page_size - 1))) {
                    xsdk_plugin_log("Village capture could not read title page 0x%08X.", (unsigned)address);
                    return false;
                }
                if (!write_bytes(file, (const void *)address, page_size, &file_offset)) return false;
            }
            if (type == CodeSection) saw_code = true;
        }
        image_offset += bytes;
    }
    const uint32_t end[] = {0, 0};
    if (!saw_code || image_offset != image_size) {
        return capture_error("Village capture found an incomplete executable section map.");
    }
    return write_bytes(file, end, sizeof end, &file_offset);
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

void tu75_capture_village_code(HANDLE title, uint32_t image_base, uint32_t image_size)
{
    static const char output[] = TU75_VILLAGE_USB_ROOT "TU75VillageCode.bin";
    const ANSI_STRING output_name = {sizeof output - 1, sizeof output, output};
    const OBJECT_ATTRIBUTES output_path = {.name = &output_name};
    const uint32_t options = FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE;
    IO_STATUS_BLOCK io;
    HANDLE file;

    tu75_report("Starting village code capture to Usb1.");
    const NTSTATUS status = NtCreateFile(&file, GENERIC_WRITE | SYNCHRONIZE | DELETE, &output_path, &io, NULL,
        FILE_ATTRIBUTE_NORMAL, 0, FILE_OVERWRITE_IF, options);
    if (!NT_SUCCESS(status)) {
        xsdk_plugin_log("Could not create TU75VillageCode.bin on Usb1 (status 0x%08X).", (unsigned)status);
        return;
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
}
