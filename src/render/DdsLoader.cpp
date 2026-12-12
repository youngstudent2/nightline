#include "DdsLoader.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace ww {
DdsImage ParseDds(std::span<const uint8_t> data) {
    auto word = [&](size_t offset) {
        uint32_t value;
        if (offset + sizeof(value) > data.size()) throw std::runtime_error("Truncated DDS header");
        std::memcpy(&value, data.data() + offset, sizeof(value));
        return value;
    };
    if (data.size() < 128 || word(0) != 0x20534444 || word(4) != 124 || word(76) != 32 ||
        (word(112) & 0x20fe00) || word(24) > 1) throw std::runtime_error("Invalid DDS 2D header");
    DdsImage image;
    image.width = word(16);
    image.height = word(12);
    const uint32_t count = std::max(1u, word(28));
    if (!image.width || !image.height || std::max(image.width,image.height) > 16384 ||
        count > static_cast<unsigned>(std::bit_width(std::max(image.width,image.height)))) throw std::runtime_error("Invalid DDS dimensions");
    size_t offset = 128;
    const uint32_t code = word(84);
    if (word(80) & 4) {
        if (code == 0x30315844) { // DX10
            if (data.size() < 148 || word(132) != 3 || (word(136) & 4) || word(140) != 1)
                throw std::runtime_error("Expected a single DDS 2D surface");
            image.format = static_cast<DXGI_FORMAT>(word(128));
            offset = 148;
        } else if (code == 0x32495441 || code == 0x55354342) image.format = DXGI_FORMAT_BC5_UNORM;
        else if (code == 0x31495441 || code == 0x55344342) image.format = DXGI_FORMAT_BC4_UNORM;
    } else if ((word(80) & 0x41) == 0x41 && word(88) == 32 && word(92) == 255 &&
               word(96) == 0xff00 && word(100) == 0xff0000 && word(104) == 0xff000000)
        image.format = DXGI_FORMAT_R8G8B8A8_UNORM;
    unsigned block = 4, bytes = 16;
    switch (image.format) {
    case DXGI_FORMAT_BC4_UNORM: bytes = 8; break;
    case DXGI_FORMAT_BC5_UNORM: case DXGI_FORMAT_BC7_UNORM: case DXGI_FORMAT_BC7_UNORM_SRGB: break;
    case DXGI_FORMAT_R8G8B8A8_UNORM: block = 1; bytes = 4; break;
    default: throw std::runtime_error("Unsupported DDS pixel format");
    }
    for (unsigned mip = 0; mip < count; ++mip) {
        const auto w = std::max(1u, image.width >> mip), h = std::max(1u, image.height >> mip);
        const size_t size = size_t((w+block-1)/block) * ((h+block-1)/block) * bytes;
        if (size > data.size() - offset) throw std::runtime_error("Truncated DDS mip");
        const auto src = data.subspan(offset, size);
        image.mips.emplace_back(src.begin(), src.end());
        offset += size;
    }
    return image;
}
DdsImage LoadDds(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    if (size < 128 || size > (1ll << 31)) throw std::runtime_error("Invalid DDS file size");
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), size)) throw std::runtime_error("DDS read failed");
    return ParseDds(bytes);
}
}
