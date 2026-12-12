#pragma once
#include "Upscaler.h"
#include <filesystem>
#include <memory>
#include <ostream>

namespace ww {
class Fsr3Upscaler : public Upscaler {
public:
    static std::unique_ptr<Fsr3Upscaler> Open(const std::filesystem::path& directory, ID3D12Device* device,
                                              std::ostream& log);
    virtual bool Configure(UINT maxW, UINT maxH, UINT outW, UINT outH, bool dynamic) = 0;
    virtual void ReleaseContext() = 0;
};
}
