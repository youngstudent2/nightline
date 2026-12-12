#pragma once
#include <d3d12.h>
#include <wrl/client.h>
#include <filesystem>
#include <algorithm>
#include <cmath>

namespace ww::Screenshot {
// SMPTE ST 2084 EOTF, returning a fraction of 10,000 nits.
inline double DecodePQ(double code) {
    const double p = std::pow(code, 32.0 / 2523.0);
    return std::pow(std::max(0.0, p - 3424.0 / 4096.0) /
                    (2413.0 / 128.0 - 2392.0 / 128.0 * p), 16384.0 / 2610.0);
}
struct BackbufferReadback {
    Microsoft::WRL::ComPtr<ID3D12Resource> buffer;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout{};
    UINT bytes = 0;
};

// Source must be COPY_SOURCE. Wait for the recorded copy before encoding.
BackbufferReadback RecordBackbufferCopy(ID3D12Device& device, ID3D12GraphicsCommandList& commands,
                                       ID3D12Resource& backbuffer);
void SaveBackbufferPNG(const BackbufferReadback& readback, const std::filesystem::path& path);
}
