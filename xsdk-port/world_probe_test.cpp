#include "world_probe.h"

#include <cstdio>

const char *checkSandboxCode();

int main()
{
    const char *failure = checkWorldCode();
    if (failure == nullptr) failure = checkPlatformCode();
    if (failure == nullptr) failure = checkTerrainCode();
    if (failure == nullptr) failure = checkChunkStorageCode();
    if (failure == nullptr) failure = checkSandboxCode();
    if (failure != nullptr) {
        std::fprintf(stderr, "%s\n", failure);
        return 1;
    }

    std::puts("Minecraft world and platform checks passed");
    return 0;
}
