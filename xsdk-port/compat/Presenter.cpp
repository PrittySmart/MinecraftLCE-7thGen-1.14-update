#include "Presenter.h"
#include "play/GameFrame.h"

#include "xsdk/gpu.h"
#include "xsdk/log.h"
#include "xsdk/present.h"

#include <cstring>

extern "C" NTSTATUS lce_present_kernel_frame(const XsdkTexture *texture);

namespace XsdkCompat {
Presenter::~Presenter()
{
    if (!gpuOpen) return;
    if (nativeDisplay) xsdk_present_close();
    for (const auto &texture : swapTextures) {
        if (texture.texels != nullptr) xsdk_gpu_free(texture.texels);
    }
    xsdk_gpu_close();
}

bool Presenter::open()
{
    NTSTATUS status = xsdk_gpu_open();
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("play: opening the GPU failed (0x%08X)", static_cast<unsigned int>(status));
        return false;
    }
    gpuOpen = true;
    status = xsdk_present_open(XSDK_DISPLAY_720P, 2, 2, &width, &height);
    nativeDisplay = NT_SUCCESS(status);
    if (nativeDisplay) {
        xsdk_log_write("play: native display %ux%u", width, height);
        status = xsdk_texture_init(&nativeTexture, XSDK_FORMAT_B8G8R8A8, width, height, 1, true);
        if (!NT_SUCCESS(status)) return false;
    } else {
        // Xenia implements VdSwap without the monitor registers xsdk needs for native scanout.
        xsdk_log_write("play: display controller unavailable (0x%08X), using kernel swap", static_cast<unsigned int>(status));
        width = 640;
        height = 360;
        for (auto &texture : swapTextures) {
            status = xsdk_texture_create(&texture, XSDK_FORMAT_B8G8R8A8, width, height, 1, true);
            if (!NT_SUCCESS(status)) return false;
        }
    }
    surface.resize(width * height);
    columns.resize(width);
    for (unsigned int x = 0; x < width; ++x) columns[x] = x * Play::FrameWidth / width;
    return true;
}

bool Presenter::show(const std::uint32_t *pixels)
{
    unsigned int previousSource = Play::FrameHeight;
    for (unsigned int y = 0; y < height; ++y) {
        const unsigned int sourceY = y * Play::FrameHeight / height;
        auto *row = surface.data() + y * width;
        if (sourceY == previousSource) {
            std::memcpy(row, row - width, width * sizeof(*row));
        } else {
            const auto *source = pixels + sourceY * Play::FrameWidth;
            for (unsigned int x = 0; x < width; ++x) row[x] = source[columns[x]];
        }
        previousSource = sourceY;
    }

    NTSTATUS status;
    if (nativeDisplay) {
        std::uint32_t address = 0;
        status = xsdk_present_begin(&address, 5000);
        if (NT_SUCCESS(status)) {
            XsdkTexture texture = nativeTexture;
            xsdk_texture_attach(&texture, xsdk_present_pixels(address));
            xsdk_texture_upload(&texture, 0, surface.data(), width * sizeof(surface.front()));
            xsdk_gpu_invalidate(texture.address, texture.size_bytes);
            xsdk_present_end();
        }
    } else {
        auto &texture = swapTextures[swapIndex];
        xsdk_texture_upload(&texture, 0, surface.data(), width * sizeof(surface.front()));
        xsdk_gpu_invalidate(texture.address, texture.size_bytes);
        status = lce_present_kernel_frame(&texture);
        swapIndex ^= 1;
    }
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("play: presenting a frame failed (0x%08X)", static_cast<unsigned int>(status));
        return false;
    }
    return true;
}
}
