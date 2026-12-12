#include "Screenshot.h"
#include "Types.h"
#include "../render/TextureUtil.h"
#include <array>
#include <cstring>
#include <wincodec.h>
#include <algorithm>
#include <limits>

namespace ww::Screenshot {
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

BackbufferReadback RecordBackbufferCopy(ID3D12Device& device, ID3D12GraphicsCommandList& commands,
                                       ID3D12Resource& backbuffer) {
    const auto sourceDesc = backbuffer.GetDesc();
    BackbufferReadback readback;
    UINT64 required = 0;
    device.GetCopyableFootprints(&sourceDesc, 0, 1, 0, &readback.layout, nullptr, nullptr, &required);
    const auto& pixels = readback.layout.Footprint;
    const UINT64 padded = readback.layout.Offset + UINT64{pixels.RowPitch} * pixels.Height;
    const UINT64 size = std::max(required, padded);
    if (size > std::numeric_limits<UINT>::max()) throw std::runtime_error("Screenshot exceeds WIC buffer size");
    readback.bytes = static_cast<UINT>(size - readback.layout.Offset);

    const D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_READBACK, D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
                                    D3D12_MEMORY_POOL_UNKNOWN, 1, 1};
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = size;
    buffer.Height = 1;
    buffer.DepthOrArraySize = buffer.MipLevels = 1;
    buffer.SampleDesc.Count = 1;
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    CheckHr(device.CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer,
                                            D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                            IID_PPV_ARGS(&readback.buffer)), "Create screenshot readback");
    D3D12_TEXTURE_COPY_LOCATION source{};
    source.pResource = &backbuffer;
    source.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    D3D12_TEXTURE_COPY_LOCATION destination{};
    destination.pResource = readback.buffer.Get();
    destination.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    destination.PlacedFootprint = readback.layout;
    commands.CopyTextureRegion(&destination, 0, 0, 0, &source, nullptr);
    return readback;
}

namespace {
void ConvertHdrRows(const BYTE* source, const D3D12_SUBRESOURCE_FOOTPRINT& fp, BYTE* rgba) {
    static const auto pq = [] {
        std::array<float, 1024> lut{};
        for (size_t i = 0; i < lut.size(); ++i)
            lut[i] = static_cast<float>(DecodePQ(static_cast<double>(i) / 1023.0) * (10000.0 / 220.0));
        return lut;
    }();
    for (UINT y = 0; y < fp.Height; ++y) {
        const auto* row = source + size_t{y} * fp.RowPitch;
        for (UINT x = 0; x < fp.Width; ++x) {
            uint32_t pixel;
            std::memcpy(&pixel, row + size_t{x} * 4, sizeof(pixel));
            const float r = pq[pixel & 1023], g = pq[(pixel >> 10) & 1023], b = pq[(pixel >> 20) & 1023];
            const float red = 1.660491f*r - 0.587641f*g - 0.072850f*b;
            const float green = -0.124550f*r + 1.132900f*g - 0.008349f*b;
            const float blue = -0.018151f*r - 0.100579f*g + 1.118730f*b;
            // Leave room below SDR white so super-white detail rolls off continuously.
            const float peak = std::max({red, green, blue});
            constexpr float knee = 0.80f;
            const float excess = peak - knee;
            const float scale = peak > knee ? (knee + (1-knee)*excess/(1-knee+excess)) / peak : 1.0f;
            *rgba++ = LinearToSrgbByte(red * scale);
            *rgba++ = LinearToSrgbByte(green * scale);
            *rgba++ = LinearToSrgbByte(blue * scale);
            *rgba++ = 255;
        }
    }
}

void Encode(const BackbufferReadback& readback, const fs::path& path) {
    ComPtr<IWICImagingFactory> factory;
    CheckHr(CoCreateInstance(CLSID_WICImagingFactory2, nullptr, CLSCTX_INPROC_SERVER,
                             IID_PPV_ARGS(&factory)), "Create WIC factory");
    ComPtr<IWICStream> stream;
    CheckHr(factory->CreateStream(&stream), "Create WIC stream");
    CheckHr(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE), "Open screenshot file");
    ComPtr<IWICBitmapEncoder> encoder;
    CheckHr(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder), "Create WIC PNG encoder");
    CheckHr(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "Initialize PNG encoder");
    ComPtr<IWICBitmapFrameEncode> frame;
    CheckHr(encoder->CreateNewFrame(&frame, nullptr), "Create PNG frame");
    CheckHr(frame->Initialize(nullptr), "Initialize PNG frame");
    const auto& layout = readback.layout;
    const auto& pixels = layout.Footprint;
    CheckHr(frame->SetSize(pixels.Width, pixels.Height), "Set PNG size");
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppRGBA;
    CheckHr(frame->SetPixelFormat(&format), "Set PNG RGBA format");

    // Tag the display-encoded pixels as sRGB.
    ComPtr<IWICMetadataQueryWriter> metadata;
    if (SUCCEEDED(frame->GetMetadataQueryWriter(&metadata))) {
        PROPVARIANT intent{};
        intent.vt = VT_UI1;
        intent.bVal = 0;
        metadata->SetMetadataByName(L"/sRGB/RenderingIntent", &intent);
    }

    const bool hdr = pixels.Format == DXGI_FORMAT_R10G10B10A2_UNORM;
    if (!hdr && pixels.Format != DXGI_FORMAT_R8G8B8A8_UNORM)
        throw std::invalid_argument("Unsupported screenshot pixel format");
    std::vector<BYTE> converted(hdr ? size_t{pixels.Width} * pixels.Height * 4 : 0);
    const UINT stride = hdr ? pixels.Width * 4 : pixels.RowPitch;
    const UINT bytes = hdr ? static_cast<UINT>(converted.size()) : readback.bytes;
    const auto offset = static_cast<SIZE_T>(layout.Offset);
    const D3D12_RANGE readRange{offset, offset + readback.bytes};
    void* data = nullptr;
    CheckHr(readback.buffer->Map(0, &readRange, &data), "Map screenshot readback");
    const auto writePixels = [&]() -> HRESULT {
        auto* rgba = static_cast<BYTE*>(data) + offset;
        if (hdr) {
            ConvertHdrRows(rgba, pixels, converted.data());
            rgba = converted.data();
        }
        if (format == GUID_WICPixelFormat32bppRGBA) {
            return frame->WritePixels(pixels.Height, stride, bytes, rgba);
        }
        // The built-in PNG encoder can negotiate BGRA, even when the swap chain is RGBA.
        ComPtr<IWICBitmap> bitmap;
        HRESULT result = factory->CreateBitmapFromMemory(pixels.Width, pixels.Height, GUID_WICPixelFormat32bppRGBA,
                                                         stride, bytes, rgba, &bitmap);
        if (FAILED(result)) return result;
        ComPtr<IWICFormatConverter> converter;
        result = factory->CreateFormatConverter(&converter);
        if (FAILED(result)) return result;
        result = converter->Initialize(bitmap.Get(), format, WICBitmapDitherTypeNone, nullptr, 0.0,
                                       WICBitmapPaletteTypeCustom);
        if (FAILED(result)) return result;
        return frame->WriteSource(converter.Get(), nullptr);
    };
    const HRESULT write = writePixels();
    constexpr D3D12_RANGE noWrite{0, 0};
    readback.buffer->Unmap(0, &noWrite);
    CheckHr(write, "Write PNG pixels");
    CheckHr(frame->Commit(), "Commit PNG frame");
    CheckHr(encoder->Commit(), "Commit PNG");
}
}

void SaveBackbufferPNG(const BackbufferReadback& readback, const fs::path& path) {
    if (path.has_parent_path()) fs::create_directories(path.parent_path());
    fs::path temporary = path;
    temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    try {
        Encode(readback, temporary);
        if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            CheckHr(HRESULT_FROM_WIN32(GetLastError()), "Publish screenshot PNG");
        }
    } catch (...) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        throw;
    }
}
}
