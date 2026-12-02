#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "xsdk/texture.h"

namespace XsdkCompat {
class Presenter {
public:
    Presenter() = default;
    ~Presenter();
    Presenter(const Presenter &) = delete;
    Presenter &operator=(const Presenter &) = delete;

    bool open();
    bool show(const std::uint32_t *pixels);

private:
    bool gpuOpen = false;
    bool nativeDisplay = false;
    std::uint32_t width = 0, height = 0;
    std::array<XsdkTexture, 2> swapTextures = {};
    XsdkTexture nativeTexture = {};
    unsigned int swapIndex = 0;
    std::vector<std::uint32_t> surface;
    std::vector<unsigned int> columns;
};
}
