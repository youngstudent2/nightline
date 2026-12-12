#pragma once
#include <dxgiformat.h>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace ww {
struct DdsImage {
    uint32_t width{}, height{};
    DXGI_FORMAT format{};
    std::vector<std::vector<uint8_t>> mips; // Tightly packed block rows in file order
};
DdsImage ParseDds(std::span<const uint8_t> data);
DdsImage LoadDds(const std::filesystem::path& path);
}
