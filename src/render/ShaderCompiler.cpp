#include "ShaderCompiler.h"
#include "../core/Types.h"
#include <algorithm>
#include <atomic>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <utility>

namespace ww {
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
namespace render_cache {
void Fnv1a::Mix(const void* data, std::size_t size) noexcept {
    for (const auto byte : std::span{static_cast<const std::byte*>(data), size}) {
        hash_ ^= std::to_integer<std::uint8_t>(byte);
        hash_ *= 1099511628211ull;
    }
}

void Fnv1a::AddBytes(const void* data, std::size_t size) noexcept {
    AddValues(static_cast<std::uint64_t>(size));
    Mix(data, size);
}

std::optional<std::vector<std::byte>> ReadFile(const fs::path& path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) return std::nullopt;
    const std::streamoff size = input.tellg();
    if (size < 0) return std::nullopt;
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    input.seekg(0);
    if (size && !input.read(reinterpret_cast<char*>(bytes.data()), size)) return std::nullopt;
    return bytes;
}

void WriteFileAtomically(const fs::path& path, std::span<const std::byte> bytes) {
    static std::atomic_uint64_t serial{0};
    fs::create_directories(path.parent_path());
    auto tmp = path;
    tmp += std::format(L".{}.{}.tmp", GetCurrentProcessId(), serial.fetch_add(1, std::memory_order_relaxed));
    try {
        std::ofstream output(tmp, std::ios::binary);
        output.exceptions(std::ios::badbit | std::ios::failbit);
        output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        output.close();
        if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            CheckHr(HRESULT_FROM_WIN32(GetLastError()), "Replace cache file " + Utf8(path.native()));
        }
    } catch (...) {
        std::error_code ignored;
        fs::remove(tmp, ignored);
        throw;
    }
}
}

namespace {
using render_cache::Fnv1a;
using render_cache::ReadFile;
using render_cache::WriteFileAtomically;

fs::path FindShaderRoot(const fs::path& executableDirectory) {
    const fs::path bases[] = {executableDirectory, fs::current_path()};
    for (const auto& base : bases) {
        fs::path probe = base;
        for (int depth = 0; depth < 5 && !probe.empty(); ++depth) {
            const fs::path candidate = probe / L"shaders";
            if (fs::is_regular_file(candidate / L"SkyCloudsPS.hlsl") &&
                fs::is_regular_file(candidate / L"PostProcess.hlsl")) {
                return fs::canonical(candidate);
            }
            if (!probe.has_parent_path() || probe.parent_path() == probe) break;
            probe = probe.parent_path();
        }
    }
    throw std::runtime_error("Cannot find shaders/SkyCloudsPS.hlsl and shaders/PostProcess.hlsl");
}

struct CachedShaderEntry {
    ShaderCompiler::Bytecode bytecode;
    std::string diagnostics;
};

struct GlobalShaderCache {
    std::mutex mutex;
    std::unordered_map<std::wstring, CachedShaderEntry> entries;
};

GlobalShaderCache& SharedCache() {
    static GlobalShaderCache cache;
    return cache;
}

std::wstring MakeCacheKey(const wchar_t* file, const wchar_t* entry, const wchar_t* target) {
    std::wstring key;
    key.reserve(64);
    key.append(file ? file : L"");
    key.push_back(L'|');
    key.append(entry ? entry : L"");
    key.push_back(L'|');
    key.append(target ? target : L"");
    return key;
}

// DXC supplies each candidate after applying its include search order. Replay the same
// requests on hits, including failed lookups that could be shadowed by a newly created file.
HRESULT ReadInclude(const fs::path& root, const fs::path& name, Fnv1a& hash,
                    std::optional<std::vector<std::byte>>& bytes) {
    std::error_code error;
    const fs::path path = fs::weakly_canonical(root / name, error);
    HRESULT status = HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
    if (!error) {
        auto parentPart = path.begin();
        for (const auto& part : root) {
            if (parentPart == path.end() || _wcsicmp(part.c_str(), parentPart->c_str()) != 0) {
                status = E_ACCESSDENIED;
                break;
            }
            ++parentPart;
        }
        if (status != E_ACCESSDENIED) {
            bytes = ReadFile(path);
            if (bytes && bytes->size() <= UINT32_MAX) status = S_OK;
        }
    }
    hash.AddString(name.native());
    hash.AddValues(status);
    if (SUCCEEDED(status)) {
        hash.AddString(path.native());
        hash.AddBytes(bytes->data(), bytes->size());
    }
    return status;
}

class RootedIncludes final : public IDxcIncludeHandler {
public:
    RootedIncludes(const fs::path& root, IDxcUtils* utils, Fnv1a hash) : root_(root), utils_(utils), hash_(hash) {}

    [[nodiscard]] std::uint64_t ContentHash() const noexcept { return hash_.Value(); }
    [[nodiscard]] bool Cacheable() const noexcept { return cacheable_; }
    [[nodiscard]] const std::vector<fs::path>& Requests() const noexcept { return requests_; }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** result) override {
        if (!result) return E_POINTER;
        *result = nullptr;
        if (iid != __uuidof(IUnknown) && iid != __uuidof(IDxcIncludeHandler)) return E_NOINTERFACE;
        *result = static_cast<IDxcIncludeHandler*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG count = --refs_;
        if (count == 0) delete this;
        return count;
    }
    HRESULT STDMETHODCALLTYPE LoadSource(LPCWSTR name, IDxcBlob** source) override {
        if (!name || !source) return E_POINTER;
        *source = nullptr;
        try {
            const auto& request = requests_.emplace_back(name);
            std::optional<std::vector<std::byte>> bytes;
            const HRESULT status = ReadInclude(root_, request, hash_, bytes);
            if (FAILED(status)) return status;
            ComPtr<IDxcBlobEncoding> blob;
            const void* data = bytes->empty() ? static_cast<const void*>("") : bytes->data();
            const HRESULT hr = utils_->CreateBlob(data, static_cast<UINT32>(bytes->size()), DXC_CP_ACP, &blob);
            if (SUCCEEDED(hr)) *source = blob.Detach();
            else cacheable_ = false;
            return hr;
        } catch (...) {
            cacheable_ = false;
            return E_FAIL;
        }
    }

private:
    std::atomic<ULONG> refs_{1};
    fs::path root_;
    ComPtr<IDxcUtils> utils_;
    Fnv1a hash_;
    std::vector<fs::path> requests_;
    bool cacheable_ = true;
};

ShaderCompiler::Bytecode LoadCachedShader(const fs::path& manifest, const fs::path& root,
                                          IDxcUtils* utils, Fnv1a hash) {
    std::ifstream deps(manifest, std::ios::binary);
    std::uint64_t contentHash = 0, objectHash = 0;
    std::size_t requestCount = 0;
    if (!(deps >> std::hex >> contentHash >> objectHash >> requestCount)) return {};
    for (std::size_t i = 0; i < requestCount; ++i) {
        std::string request;
        if (!(deps >> std::quoted(request)) || request.empty()) return {};
        std::optional<std::vector<std::byte>> bytes;
        ReadInclude(root, fs::path(std::u8string(request.begin(), request.end())), hash, bytes);
    }
    deps >> std::ws;
    if (!deps.eof() || hash.Value() != contentHash) return {};
    const auto bytes = ReadFile(manifest.parent_path() / std::format(L"{:016x}.dxil", contentHash));
    if (!bytes || bytes->empty() || bytes->size() > UINT32_MAX) return {};
    Fnv1a objectCheck;
    objectCheck.AddBytes(bytes->data(), bytes->size());
    if (objectCheck.Value() != objectHash) return {};
    ComPtr<IDxcBlobEncoding> object;
    if (FAILED(utils->CreateBlob(bytes->data(), static_cast<UINT32>(bytes->size()), DXC_CP_ACP, &object))) return {};
    return {std::move(object), contentHash};
}

void SaveCachedShader(const fs::path& manifest, const RootedIncludes& includes, IDxcBlob& object) {
    const auto bytes = std::span{static_cast<const std::byte*>(object.GetBufferPointer()), object.GetBufferSize()};
    Fnv1a objectHash;
    objectHash.AddBytes(bytes.data(), bytes.size());
    std::ostringstream deps;
    deps << std::hex << includes.ContentHash() << ' ' << objectHash.Value() << ' ' << includes.Requests().size() << '\n';
    for (const auto& request : includes.Requests()) deps << std::quoted(Utf8(request.native())) << '\n';
    const auto manifestText = deps.str();
    WriteFileAtomically(manifest.parent_path() / std::format(L"{:016x}.dxil", includes.ContentHash()), bytes);
    WriteFileAtomically(manifest, std::as_bytes(std::span{manifestText.data(), manifestText.size()}));
}

ShaderCompiler::Bytecode CompileSingle(const fs::path& root, const fs::path& cacheDirectory,
                                       IDxcUtils* utils, IDxcCompiler3* compiler,
                                       const ShaderJob& job, std::string& diagnostics, bool& diskHit) {
    diagnostics.clear();
    diskHit = false;
    try {
        const fs::path path = fs::canonical(root / job.file);
        const auto source = ReadFile(path);
        if (!source) throw std::runtime_error("Read shader failed");
        const DxcBuffer buffer{source->data(), source->size(), DXC_CP_UTF8};
        LPCWSTR args[]{path.c_str(), L"-E", job.entry, L"-T", job.target, L"-HV", L"2021",
                       L"-Zpr", L"-I", root.c_str(), L"-O3", L"-WX"};
        Fnv1a hash;
        hash.AddString("WindwardWitch DXIL v2 DXC 1.9.2609.5");
        for (const auto arg : args) hash.AddString(arg);
        const auto manifest = cacheDirectory / std::format(L"{:016x}.deps", hash.Value());
        hash.AddBytes(source->data(), source->size());
        try {
            if (auto cached = LoadCachedShader(manifest, root, utils, hash)) {
                diskHit = true;
                return cached;
            }
        } catch (const std::exception&) {
            // An unreadable cache entry is a miss. DXC still has the original source.
        }
        auto* recorded = new RootedIncludes(root, utils, hash);
        ComPtr<IDxcIncludeHandler> includes;
        includes.Attach(recorded);
        ComPtr<IDxcResult> result;
        CheckHr(compiler->Compile(&buffer, args, static_cast<UINT32>(std::size(args)),
                                  includes.Get(), IID_PPV_ARGS(&result)), "Compile shader");
        ComPtr<IDxcBlobUtf8> errors;
        if (SUCCEEDED(result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr)) &&
            errors && errors->GetStringLength() != 0) {
            diagnostics.assign(errors->GetStringPointer(), errors->GetStringLength());
        }
        HRESULT status{};
        CheckHr(result->GetStatus(&status), "Get shader compile status");
        if (FAILED(status)) {
            if (diagnostics.empty()) CheckHr(status, "Compile shader");
            return {};
        }
        ComPtr<IDxcBlob> object;
        CheckHr(result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&object), nullptr), "Get DXIL object");
        if (object && recorded->Cacheable()) {
            try {
                SaveCachedShader(manifest, *recorded, *object.Get());
            } catch (const std::exception& error) {
                if (!diagnostics.empty()) diagnostics += '\n';
                diagnostics += std::string("Warning: DXIL cache write failed: ") + error.what();
            }
        }
        return {std::move(object), recorded->ContentHash()};
    } catch (const std::exception& error) {
        diagnostics = Utf8((root / job.file).native()) + ": " + error.what();
        return {};
    }
}
} // namespace

ShaderPrewarmStats PrewarmShaderCache(const fs::path& executableDirectory,
                                        std::span<const ShaderJob> jobs,
                                        const std::function<void(unsigned done, unsigned total)>& progress) {
    ShaderPrewarmStats stats{};
    if (jobs.empty()) return stats;

    const fs::path root = FindShaderRoot(executableDirectory);
    const fs::path cacheDirectory = root.parent_path() / L"cache" / L"dxil";
    std::error_code ec;
    fs::create_directories(cacheDirectory, ec);

    const unsigned total = static_cast<unsigned>(jobs.size());
    const unsigned hw = std::thread::hardware_concurrency();
    const unsigned threadCount = std::min(total, std::clamp(hw > 1u ? hw - 1u : 2u, 2u, 8u));

    std::atomic<unsigned> nextIndex{0};
    std::atomic<unsigned> completed{0};
    std::atomic<unsigned> compiledCount{0};
    std::atomic<unsigned> fromDiskCount{0};
    std::atomic<unsigned> failedCount{0};

    auto worker = [&]() {
        ComPtr<IDxcUtils> utils;
        ComPtr<IDxcCompiler3> compiler;
        CheckHr(DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&utils)), "Create worker DXC utils");
        CheckHr(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler)), "Create worker DXC compiler");

        for (;;) {
            const unsigned idx = nextIndex.fetch_add(1, std::memory_order_relaxed);
            if (idx >= total) break;
            const ShaderJob& job = jobs[idx];
            const std::wstring key = MakeCacheKey(job.file, job.entry, job.target);

            bool alreadyCached = false;
            {
                auto& cache = SharedCache();
                std::lock_guard<std::mutex> lock(cache.mutex);
                alreadyCached = cache.entries.contains(key);
            }

            if (!alreadyCached) {
                std::string diagnostics;
                bool diskHit = false;
                auto bytecode = CompileSingle(root, cacheDirectory, utils.Get(), compiler.Get(),
                                              job, diagnostics, diskHit);
                if (bytecode) {
                    if (diskHit) fromDiskCount.fetch_add(1, std::memory_order_relaxed);
                    else compiledCount.fetch_add(1, std::memory_order_relaxed);
                } else {
                    failedCount.fetch_add(1, std::memory_order_relaxed);
                }
                if (bytecode || !diagnostics.empty()) {
                    auto& cache = SharedCache();
                    std::lock_guard<std::mutex> lock(cache.mutex);
                    cache.entries.emplace(key, CachedShaderEntry{std::move(bytecode), std::move(diagnostics)});
                }
            }

            const unsigned doneNow = completed.fetch_add(1, std::memory_order_acq_rel) + 1u;
            if (progress) progress(doneNow, total);
        }
    };

    std::vector<std::thread> threads;
    threads.reserve(threadCount);
    for (unsigned t = 0; t < threadCount; ++t) threads.emplace_back(worker);
    for (auto& t : threads) t.join();

    stats.compiled = compiledCount.load(std::memory_order_relaxed);
    stats.fromDisk = fromDiskCount.load(std::memory_order_relaxed);
    stats.failed = failedCount.load(std::memory_order_relaxed);
    return stats;
}

void ShaderCompiler::ClearShaderMemoryCache() {
    auto& cache = SharedCache();
    std::lock_guard<std::mutex> lock(cache.mutex);
    cache.entries.clear();
}

ShaderCompiler::ShaderCompiler(const fs::path& executableDirectory)
    : root_(FindShaderRoot(executableDirectory)), cacheDirectory_(root_.parent_path() / L"cache" / L"dxil") {
    CheckHr(DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&utils_)), "Create DXC utils");
    CheckHr(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler_)), "Create DXC compiler");
}

render_cache::Stats ShaderCompiler::TakeCacheStats() const noexcept {
    return std::exchange(cacheStats_, {});
}

ShaderCompiler::Bytecode ShaderCompiler::Compile(const wchar_t* file, const wchar_t* entry,
                                                 const wchar_t* target, std::string& diagnostics,
                                                 bool* cacheHit) const {
    diagnostics.clear();
    if (cacheHit) *cacheHit = false;
    const std::wstring key = MakeCacheKey(file, entry, target);

    {
        auto& cache = SharedCache();
        std::lock_guard<std::mutex> lock(cache.mutex);
        const auto it = cache.entries.find(key);
        if (it != cache.entries.end()) {
            diagnostics = it->second.diagnostics;
            if (it->second.bytecode) {
                ++cacheStats_.hits;
                if (cacheHit) *cacheHit = true;
                return it->second.bytecode;
            }
            if (!diagnostics.empty()) {
                ++cacheStats_.misses;
                return {};
            }
        }
    }

    bool diskHit = false;
    auto bytecode = CompileSingle(root_, cacheDirectory_, utils_.Get(), compiler_.Get(),
                                  ShaderJob{file, entry, target}, diagnostics, diskHit);
    if (diskHit) {
        ++cacheStats_.hits;
        if (cacheHit) *cacheHit = true;
    } else {
        ++cacheStats_.misses;
    }
    if (bytecode || !diagnostics.empty()) {
        auto& cache = SharedCache();
        std::lock_guard<std::mutex> lock(cache.mutex);
        cache.entries[key] = CachedShaderEntry{bytecode, diagnostics};
    }
    return bytecode;
}
}
