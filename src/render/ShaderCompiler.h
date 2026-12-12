#pragma once
#include <unknwn.h>
#include <dxcapi.h>
#include <wrl/client.h>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace ww {
namespace render_cache {
struct Stats {
    std::uint64_t hits = 0;
    std::uint64_t misses = 0;
};

class Fnv1a {
public:
    void AddBytes(const void* data, std::size_t size) noexcept;
    template<class... T>
    void AddValues(const T&... values) noexcept {
        static_assert(((std::is_arithmetic_v<T> || std::is_enum_v<T>) && ...));
        (Mix(&values, sizeof(values)), ...);
    }
    void AddString(std::string_view value) noexcept { AddBytes(value.data(), value.size()); }
    void AddString(std::wstring_view value) noexcept { AddBytes(value.data(), value.size() * sizeof(wchar_t)); }
    [[nodiscard]] std::uint64_t Value() const noexcept { return hash_; }

private:
    void Mix(const void* data, std::size_t size) noexcept;
    std::uint64_t hash_ = 14695981039346656037ull;
};

std::optional<std::vector<std::byte>> ReadFile(const std::filesystem::path& path);
void WriteFileAtomically(const std::filesystem::path& path, std::span<const std::byte> bytes);
}

struct ShaderJob {
    const wchar_t* file = nullptr;
    const wchar_t* entry = nullptr;
    const wchar_t* target = nullptr;
};

struct ShaderPrewarmStats {
    unsigned compiled = 0;
    unsigned fromDisk = 0;
    unsigned failed = 0;
};

ShaderPrewarmStats PrewarmShaderCache(
    const std::filesystem::path& executableDirectory,
    std::span<const ShaderJob> jobs,
    const std::function<void(unsigned done, unsigned total)>& progress = {});

class ShaderCompiler {
public:
    struct Bytecode {
        Microsoft::WRL::ComPtr<IDxcBlob> object;
        std::uint64_t contentHash = 0;
        explicit operator bool() const noexcept { return object != nullptr; }
    };

    explicit ShaderCompiler(const std::filesystem::path& executableDirectory);
    // Targets include vs_6_6, ps_6_6 and cs_6_6. A failed compile returns no object.
    Bytecode Compile(const wchar_t* file, const wchar_t* entry,
                     const wchar_t* target, std::string& diagnostics,
                     bool* cacheHit = nullptr) const;
    static void ClearShaderMemoryCache();
    render_cache::Stats TakeCacheStats() const noexcept;
    [[nodiscard]] const std::filesystem::path& Root() const { return root_; }

private:
    std::filesystem::path root_;
    std::filesystem::path cacheDirectory_;
    Microsoft::WRL::ComPtr<IDxcUtils> utils_;
    Microsoft::WRL::ComPtr<IDxcCompiler3> compiler_;
    mutable render_cache::Stats cacheStats_;
};
}
