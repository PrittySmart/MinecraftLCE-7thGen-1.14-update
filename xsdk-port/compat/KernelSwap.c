#include "gpu_private.h"
#include "xsdk/texture.h"

// xsdk's regular presenter uses the same swap alongside its native scanout.
NTSTATUS lce_present_kernel_frame(const XsdkTexture *texture)
{
    GpuSurface system;
    xsdk_gpu_swap(texture->texels, texture->width, texture->height, &system);
    return xsdk_gpu_wait(xsdk_gpu_fence(), 1000);
}
