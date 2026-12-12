#include "WorldRenderer.h"
#include "DdsLoader.h"
#include "OceanFftMath.h"
#include "StructuredBuffer.h"
#include "TextureUtil.h"
#include "../world/IslandField.h"
#include <algorithm>
#include <bit>
#include <map>
#include <cmath>
#include <cstring>
#include <filesystem>
#include "../world/Skimmer.h"
#include "../world/Airspace.h"
#include "../ui/HudAtlas.h"

namespace ww {
using Microsoft::WRL::ComPtr;
namespace {
using GpuPass = DxContext::GpuPass;
constexpr auto ShaderRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
constexpr auto AllShaderRead = ShaderRead | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
constexpr auto Uav = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
constexpr RenderSlot GrassWakeRead[] = {SRV_WakeGrassA, SRV_WakeGrassB};
constexpr RenderSlot GrassWakeWrite[] = {UAV_WakeGrassA, UAV_WakeGrassB};
constexpr RenderSlot OceanWakeRead[] = {SRV_WakeOceanA, SRV_WakeOceanB};
constexpr RenderSlot OceanWakeWrite[] = {UAV_WakeOceanA, UAV_WakeOceanB};

struct Particle {
    XMFLOAT3 pos; float age;
    XMFLOAT3 vel; float life;
    XMFLOAT4 color;
    float size; UINT kind; float spin, seed;
};
static_assert(sizeof(Particle) == 64);

void Transition(ID3D12GraphicsCommandList* list, ID3D12Resource* resource,
                D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition = {resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to};
    list->ResourceBarrier(1, &barrier);
}

constexpr D3D12_INPUT_ELEMENT_DESC WorldInput[] = {
    {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(WorldVertex, position), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(WorldVertex, normal), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(WorldVertex, uv), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(WorldVertex, color), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    {"TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(WorldVertex, extra), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}
};
} // namespace

#include "AirTransitRanges.inl"
#include "DepthTiles.inl"
WorldRenderer::WorldRenderer() : tiles_(std::make_unique<DepthTiles>()) {}

WorldRenderer::~WorldRenderer() {
    if (lightMapping_ && lightUpload_) lightUpload_->Unmap(0, nullptr);

}

// Cull whole parcels against the frustum and solid cores. Each triangle is in
// exactly one parcel, including large bridge decks and sloping roofs.
// The same index ranges are used for depth, velocity and final colour.
void WorldRenderer::MeshBuffers::Select(const FrameConstants& frame,const DepthTiles& tiles) {
    const float time=frame.time;
    const auto eye=XMLoadFloat3(&frame.cameraPos);
    visible.clear();
    if(parcels.empty()) return;
    const auto m=XMMatrixTranspose(XMLoadFloat4x4(&frame.viewProj));
    const XMVECTOR planes[]{m.r[3]+m.r[0],m.r[3]-m.r[0],m.r[3]+m.r[1],m.r[3]-m.r[1],
                            m.r[2],m.r[3]-m.r[2]};
    for(const auto& b:parcels) {
        auto lo=XMLoadFloat3(&b.low), hi=XMLoadFloat3(&b.high);
        if(b.lane==-2) {
            // Match the arclength used by MatsuriPath. The radius encloses
            // the swinging tail, lanterns, flagpoles and all moving petals.
            const float leg=801.681409f;
            float distance=std::fmod(b.slot*.001f+10.5f*frame.marketInfo.y,2*leg);
            const float way=distance<leg?1.f:-1.f;
            if(distance>=leg) distance-=leg;
            const float a=std::max(0.f,distance-720.f)/26;
            auto c=XMVectorSet(26*std::cos(a)*way,127,
                -555+(360-std::min(distance,720.f)-26*std::sin(a))*way,0);
            auto r=XMVectorSet(32,18,32,0);
            lo=c-r; hi=c+r;
        } else if (b.lane>=184 && (b.lane<280 || b.lane>=284)) {
            XMFLOAT3 low{},high{};
            if(TransitBox(b.lane,b.slot,time,low,high)) {
                lo=XMLoadFloat3(&low); hi=XMLoadFloat3(&high);
            }
        } else if(b.lane>=0) {
            const int line=b.lane/2;
            const float way=b.lane%2?-1.f:1.f;
            const bool north=line<30 || line>=140;
            const int row=(line-30)/2-15;
            const float sign=line%2?1.f:-1.f;
            const float blocks=line>=140?10.f:north?30.f:
                (row==4 || row==5)?(sign>0?11.f:15.f):16.f;
            const float phase=line==141?.239f:blocks==16.f?.5f:0.f;
            const float cell=std::remainder(time*.15384615f+b.slot+phase,blocks);
            // Include driver spacing, the longest bus, the wave jitter and
            // both ends of the street whenever the pair wraps at a terminal.
            if(std::abs(cell) < blocks*.5f-.36f) {
                const float originX=line>=140?0.f:north?91.f*((line<15?line-16:line-14)+.5f):sign*(16.5f-.5f*blocks)*91;
                const float originZ=line>=140?1050.f:north?0.f:100.f*row;
                const auto pos=XMVectorSet(originX+(north?0.f:cell*91.f*way),5.5f,
                                           originZ+(north?cell*100.f*way:0.f),0);
                const auto pad=north?XMVectorSet(16,5,34,0):XMVectorSet(34,5,16,0);
                lo=pos-pad; hi=pos+pad;
            }
        }
        if(b.range>0.f) {
            auto delta=XMVectorClamp(eye,lo,hi)-eye;
            if(XMVectorGetX(XMVector3LengthSq(delta))>b.range*b.range) continue;
        }
        bool in=true;
        for(const auto& plane:planes) {
            const auto support=XMVectorSelect(lo,hi,XMVectorGreater(plane,XMVectorZero()));
            if(XMVectorGetX(XMPlaneDotCoord(plane,support))<-.15f) {in=false;break;}
        }
        if(!in || tiles.Hidden(lo,hi)) continue;
        if(!visible.empty() && visible.back().first+visible.back().second==b.first)
            visible.back().second+=b.count;
        else visible.emplace_back(b.first,b.count);
    }
}

void WorldRenderer::MeshBuffers::Draw(ID3D12GraphicsCommandList* commands, UINT instanceCount) const {
    commands->IASetVertexBuffers(0, 1, &vertexView);
    commands->IASetIndexBuffer(&indexView);
    if(parcels.empty()) commands->DrawIndexedInstanced(indexCount, instanceCount, 0, 0, 0);
    else for(const auto& [first,count]:visible)
        commands->DrawIndexedInstanced(count, instanceCount, first, 0, 0);
}

void WorldRenderer::UpdateLightFocus(XMFLOAT3 focus) {
    const float dx = focus.x - lightFocus_.x, dz = focus.z - lightFocus_.z;
    if (dx * dx + dz * dz < 16.0f * 16.0f && !sceneLights_.empty()) return;
    lightFocus_ = focus;
    sceneLights_ = SelectActiveSceneLights(city_.Lights(), focus);
    lightUploadPending_ = true;
}

void WorldRenderer::UploadWorld(const DxContext& context, std::ostream& log) {
    const auto uploadMesh = [&](const WorldMesh& source, MeshBuffers& target, const wchar_t* name, bool backCull,bool fixedCity=false) {
        // Reorder only the raster indices. The DXR primitive table and the
        // world-space physics data retain their original order.
        std::vector<std::uint32_t> packed;
        if(fixedCity && source.indices.size()>18000) {
            struct Bucket {
                XMFLOAT3 lo{1e6f,1e6f,1e6f}, hi{-1e6f,-1e6f,-1e6f};
                std::vector<uint32_t> indices;
            };
            // Rasterize fine hardware only while the narrow profile can
            // still cover a pixel. Keep the original, full geometry for
            // reflections and every skyline, sign and emitter at all ranges.
            std::map<int,Bucket> cells;
            for(size_t i=0;i<source.indices.size();i+=3) {
                const auto& p=source.vertices[source.indices[i]].position;
                const auto& vtx=source.vertices[source.indices[i]];
                bool fine=false;
                if(vtx.extra.w==1 || vtx.extra.w==32 || vtx.extra.w==5 || vtx.extra.w==0) {
                    auto a=XMLoadFloat3(&p);
                    auto b=XMLoadFloat3(&source.vertices[source.indices[i+1]].position);
                    auto c=XMLoadFloat3(&source.vertices[source.indices[i+2]].position);
                    auto area=XMVector3Cross(b-a,c-a);
                    fine=XMVectorGetX(XMVector3LengthSq(area))<.1089f;
                }
                const int key=int(std::floor((p.x+45.5f)/91))*10000+int(std::floor(p.z/100))*40+
                    int(std::floor((p.y+54)/82))+(fine?10000000:0);
                auto& cell=cells[key];
                auto lo=XMLoadFloat3(&cell.lo),hi=XMLoadFloat3(&cell.hi);
                for(int j=0;j<3;j++) {
                    const auto ix=source.indices[i+j];
                    auto q=XMLoadFloat3(&source.vertices[ix].position);
                    lo=XMVectorMin(lo,q); hi=XMVectorMax(hi,q);
                    cell.indices.push_back(ix);
                }
                XMStoreFloat3(&cell.lo,lo); XMStoreFloat3(&cell.hi,hi);
            }
            packed.reserve(source.indices.size());
            for(const auto& [key,cell]:cells) {
                target.parcels.push_back({cell.lo,cell.hi,UINT(packed.size()),UINT(cell.indices.size()),
                                          -1,0,key>5000000?608.f:0.f});
                packed.insert(packed.end(),cell.indices.begin(),cell.indices.end());
            }
        }
        const auto& order=packed.empty()?source.indices:packed;
        std::vector<uint16_t> shortIndices;
        if (source.vertices.size() <= 65536) {
            shortIndices.reserve(source.indices.size());
            for (uint32_t i : order) shortIndices.push_back(static_cast<uint16_t>(i));
        }
        const auto vBytes = std::as_bytes(std::span(source.vertices));
        const auto iBytes = shortIndices.empty() ? std::as_bytes(std::span(order)) : std::as_bytes(std::span(shortIndices));
        target.vertices = context.UploadToDefaultBuffer(vBytes, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER | ShaderRead);
        target.indices = context.UploadToDefaultBuffer(iBytes, D3D12_RESOURCE_STATE_INDEX_BUFFER);
        target.vertices->SetName(name);
        target.indices->SetName(name);
        target.vertexView = {target.vertices->GetGPUVirtualAddress(), static_cast<UINT>(vBytes.size()), sizeof(WorldVertex)};
        target.indexView = {target.indices->GetGPUVirtualAddress(), static_cast<UINT>(iBytes.size()),
                            shortIndices.empty() ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT};
        target.indexCount = static_cast<UINT>(source.indices.size());
        target.backCull = backCull;
    };

    const auto& entries = city_.Meshes();
    cityMeshes_.resize(entries.size());
    solid_.clear();
    size_t totalCityTris = 0;
    for (size_t i = 0; i < entries.size(); ++i) {
        const std::wstring label(entries[i].id.begin(), entries[i].id.end());
        uploadMesh(entries[i].mesh, cityMeshes_[i], label.c_str(), entries[i].backCull,true);
        totalCityTris += entries[i].mesh.indices.size() / 3u;
        solid_.insert(solid_.end(),entries[i].occluders.begin(),entries[i].occluders.end());
    }

    uploadMesh(city_.OceanMesh(), ocean_, L"Infinite radial ocean grid", true);

    skimmerIndex_ = entries.size();
    const auto ship = BuildSkimmer();
    cityMeshes_.resize(entries.size()+3);
    uploadMesh(ship, cityMeshes_[entries.size()], L"H7 / racer", false);
    uploadMesh(BuildGate(), cityMeshes_[entries.size()+1], L"Course", false);
    {
        auto traffic=BuildTraffic();
        auto& moving=cityMeshes_.back();
        uploadMesh(traffic,moving,L"Commuters",false);
        auto& runs=moving.parcels;
        for(UINT i=0;i<traffic.indices.size();i+=3) {
            const auto& a=traffic.vertices[traffic.indices[i]];
            const int tag=int(a.extra.w),line=int(a.uv.y)/2;
            const int lane=tag==86?-2:tag==81?int(a.uv.y):-1;
            const bool pair=line<92 || line==140 || line==141;
            const float slot=tag==86?std::round(1000*a.extra.y):lane<0?0.f:pair?std::trunc(a.uv.x):a.uv.x;
            XMFLOAT3 low{-1e5f,-1e5f,-1e5f},high{1e5f,1e5f,1e5f};
            if(tag==84) {
                float x=a.extra.y<0?4-a.extra.y:4,z=a.extra.y<0?4:4+a.extra.y;
                low={a.uv.x-x,3,a.uv.y-z};
                high={a.uv.x+x,9,a.uv.y+z};
            }
            if(tag==87) {
                const float cx=std::floor(a.position.x/100.f)*100+50;
                const float cz=std::floor(a.position.z/100.f)*100+50;
                low={cx-100,0,cz-100}; high={cx+100,280,cz+100};
            }
            if(runs.empty() || runs.back().lane!=lane || runs.back().slot!=slot ||
               runs.back().low.x!=low.x || runs.back().low.z!=low.z)
                runs.push_back({low,high,i,3,lane,slot,tag==84?545.f:0.f});
            else runs.back().count+=3;
        }
        log << "Moving city geometry: " << moving.indexCount/3 << " triangles in " << runs.size() << " runs\n";
    }
    hudAtlas_ = BuildHudAtlas(context);
    std::filesystem::path cityTexDir;
    {
        std::wstring executable(32768, L'\0');
        executable.resize(GetModuleFileNameW(nullptr,executable.data(),DWORD(executable.size())));
        auto cur = std::filesystem::path(executable).parent_path();
        for (int depth = 0; depth < 6; ++depth) {
            const auto candidate = cur / "assets" / "city" / "textures";
            if (std::filesystem::exists(candidate / "skyline_atlas.dds")) {
                cityTexDir = candidate;
                break;
            }
            if (!cur.has_parent_path()) break;
            cur = cur.parent_path();
        }
    }
    if (!cityTexDir.empty()) {
        auto loadArray = [&](const char* prefix, int count, RenderSlot slot, const wchar_t* label) {
            std::vector<DdsImage> slices;
            slices.reserve(static_cast<size_t>(count));
            for (int i = 0; i < count; ++i) {
                char fname[64];
                std::snprintf(fname, sizeof(fname), "%s%d.dds", prefix, i);
                slices.push_back(LoadDds(cityTexDir / fname));
            }
            return context.UploadTexture2DArrayDds(slices, slot, label);
        };
        cityAlbedoArray_    = loadArray("mat_albedo_", 6, SRV_MaterialArray,            L"City PBR Albedo Array");
        cityNormalArray_    = loadArray("mat_normal_", 6, SRV_MaterialNormalArray,      L"City PBR Normal Array");
        cityRmahArray_      = loadArray("mat_rmah_",   6, SRV_MaterialRoughHeightArray, L"City PBR RMAH Array");
        cityBillboardAtlas_ = context.UploadTexture2DDds(
            LoadDds(cityTexDir / "skyline_atlas.dds"), SRV_ArchTrim, L"City Billboard Atlas");
        marketAtlas_ = context.UploadTexture2DDds(
            LoadDds(cityTexDir / "market_atlas.dds"), SRV_MarketAtlas, L"Night market / live venue posters");
        {
            std::vector<DdsImage> rooms;
            rooms.reserve(12);
            for (int i = 0; i < 12; ++i) {
                char fname[64];
                std::snprintf(fname, sizeof(fname), "interior_%02d.dds", i);
                rooms.push_back(LoadDds(cityTexDir / fname));
            }
            cityInteriorArray_ = context.UploadTexture2DArrayDds(
                rooms, SRV_CityInteriorArray, L"City Interior Mapping Array");
        }
        log << "Loaded 32 cyber city DDS textures (6 PBR layers, two ad atlases, 12 interior rooms)\n";


    } else throw std::runtime_error("Missing Skyline city textures");

    sceneLights_ = SelectActiveSceneLights(city_.Lights(), lightFocus_);
    lightUploadPending_ = true;
    constexpr UINT64 lightBytes = sizeof(SceneLight) * MaxSceneLights;
    lightBuffer_ = context.CreateDefaultBuffer(lightBytes, AllShaderRead, D3D12_RESOURCE_FLAG_NONE);
    StructuredSrv<SceneLight>(context, lightBuffer_.Get(), SRV_SceneLights, MaxSceneLights);
    lightUpload_ = context.CreateUploadBuffer(lightBytes * context.FrameCount());
    constexpr D3D12_RANGE noReads{0, 0};
    void* mappedLights = nullptr;
    CheckHr(lightUpload_->Map(0, &noReads, &mappedLights), "Map scene light upload");
    lightMapping_ = static_cast<std::byte*>(mappedLights);

    CreateWindResources(context);
    rayTracing_.Initialize(context, city_, ship, log);

    log << "Nightline loaded: " << cityMeshes_.size() << " meshes (" << totalCityTris
        << " tris), ocean " << ocean_.indexCount / 3 << " tris, " << ActiveSceneLightCount()
        << " active lights, " << city_.Colliders().size() << " collision shapes\n";
    log << "H7 racer: " << ship.indices.size()/3 << " triangles\n";
}

void WorldRenderer::CreateWindResources(const DxContext& context) {
    for (unsigned i = 0; i < grassWake_.size(); ++i) {
        grassWake_[i] = context.CreateComputeTexture(WakeResolution, WakeResolution,
            GrassWakeRead[i], GrassWakeWrite[i], i == 0 ? L"Grass wake A" : L"Grass wake B");
        oceanWake_[i] = context.CreateComputeTexture(WakeResolution, WakeResolution,
            OceanWakeRead[i], OceanWakeWrite[i], i == 0 ? L"Ocean wake A" : L"Ocean wake B");
    }
    const auto array = [&](UINT slices, RenderSlot srv, RenderSlot uav, const wchar_t* name, DXGI_FORMAT format, D3D12_RESOURCE_STATES initial) {
        return context.CreateComputeTexture2DArray(ocean::Resolution, ocean::Resolution, slices, srv, uav, name, format, initial);
    };
    oceanH0_ = array(3, SRV_OceanH0, UAV_OceanH0, L"Ocean initial spectrum", DXGI_FORMAT_R32G32B32A32_FLOAT, ShaderRead);
    oceanFftPing_ = array(12, SRV_OceanFftPing, UAV_OceanFftPing, L"Ocean horizontal IFFT", DXGI_FORMAT_R32G32B32A32_FLOAT, ShaderRead);
    oceanDispArray_ = array(3, SRV_OceanDispArray, UAV_OceanDispArray, L"Ocean displacement", DXGI_FORMAT_R16G16B16A16_FLOAT, AllShaderRead);
    oceanSlopeArray_ = array(3, SRV_OceanSlopeArray, UAV_OceanSlopeArray, L"Ocean slopes", DXGI_FORMAT_R16G16B16A16_FLOAT, AllShaderRead);
    weatherParticles_ = StructuredStorage<XMFLOAT4>(context, WeatherParticleCount, SRV_WeatherParticles,
                                                     UAV_WeatherParticles, L"Weather precipitation");
    particles_ = StructuredStorage<Particle>(context, ParticleCount, SRV_Particles, UAV_Particles,
                                             L"GPU cyber sakura/spray particles");
}

void WorldRenderer::ReloadShaders(const DxContext& context, std::ostream& log) {
    const auto shader = [&](const wchar_t* file, const wchar_t* entry, const wchar_t* target) {
        std::string diagnostics;
        auto bytecode = context.Shaders().Compile(file, entry, target, diagnostics);
        if (!diagnostics.empty()) log << diagnostics << '\n';
        if (!bytecode) throw std::runtime_error("Shader compilation failed for " + Utf8(file));
        return bytecode;
    };
    enum class DrawPass { Prepass, PropPrepass, CityPrepass, WitchPrepass, WaterPrepass, Forward, OpaqueVelocity, Water, PremultipliedReactive };
    const auto vertex = [&](const wchar_t* file, const wchar_t* entry = L"VSMain") {
        return shader(file, entry, L"vs_6_6");
    };
    const auto graphics = [&](const wchar_t* file, const ShaderCompiler::Bytecode& vs, const wchar_t* psEntry,
                              DrawPass pass, D3D12_CULL_MODE cull, std::span<const D3D12_INPUT_ELEMENT_DESC> inputLayout = WorldInput,
                              int depthBias = 0, float slopeDepthBias = 0.0f) {
        const bool prepass = pass == DrawPass::Prepass || pass == DrawPass::PropPrepass ||
                             pass == DrawPass::CityPrepass || pass == DrawPass::WitchPrepass || pass == DrawPass::WaterPrepass;
        const bool transparent = pass == DrawPass::Water || pass == DrawPass::PremultipliedReactive;
        const auto ps = shader(file, psEntry, L"ps_6_6");
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = context.RootSignature();
        if (!inputLayout.empty()) desc.InputLayout = {inputLayout.data(), static_cast<UINT>(inputLayout.size())};
        desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode = cull;
        desc.RasterizerState.DepthClipEnable = TRUE;
        desc.RasterizerState.DepthBias = depthBias;
        desc.RasterizerState.SlopeScaledDepthBias = slopeDepthBias;
        desc.DepthStencilState.DepthEnable = TRUE;
        desc.DepthStencilState.DepthWriteMask = pass == DrawPass::Forward || transparent
            ? D3D12_DEPTH_WRITE_MASK_ZERO : D3D12_DEPTH_WRITE_MASK_ALL;
        desc.DepthStencilState.DepthFunc = pass == DrawPass::Forward || pass == DrawPass::Water
            ? D3D12_COMPARISON_FUNC_EQUAL : D3D12_COMPARISON_FUNC_GREATER_EQUAL;
        auto& blend = desc.BlendState.RenderTarget[0];
        blend.BlendEnable = transparent;
        blend.SrcBlend = pass == DrawPass::Water ? D3D12_BLEND_SRC_ALPHA : D3D12_BLEND_ONE;
        blend.SrcBlendAlpha = D3D12_BLEND_ONE;
        blend.DestBlend = blend.DestBlendAlpha = transparent ? D3D12_BLEND_INV_SRC_ALPHA : D3D12_BLEND_ZERO;
        blend.BlendOp = blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        blend.LogicOp = D3D12_LOGIC_OP_NOOP;
        blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        desc.SampleMask = UINT_MAX;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = prepass ? DxContext::NormalFormat : context.SceneColorFormat();
        if (pass == DrawPass::PropPrepass || pass == DrawPass::CityPrepass || pass == DrawPass::WitchPrepass ||
            pass == DrawPass::WaterPrepass || pass == DrawPass::OpaqueVelocity) {
            desc.RTVFormats[desc.NumRenderTargets++] = DxContext::VelocityFormat;
            if (pass == DrawPass::CityPrepass)
                desc.RTVFormats[desc.NumRenderTargets++] = DXGI_FORMAT_R8G8_UNORM;
            if (pass == DrawPass::WitchPrepass || pass == DrawPass::WaterPrepass)
                desc.RTVFormats[desc.NumRenderTargets++] = DXGI_FORMAT_R8_UNORM;
            if (pass == DrawPass::WaterPrepass) desc.RTVFormats[desc.NumRenderTargets++] = DXGI_FORMAT_R8_UNORM;
        } else if (pass == DrawPass::PremultipliedReactive) {
            desc.RTVFormats[desc.NumRenderTargets++] = DXGI_FORMAT_R8_UNORM;
            desc.BlendState.IndependentBlendEnable = TRUE;
            auto& mask = desc.BlendState.RenderTarget[1];
            mask = blend;
            mask.DestBlend = mask.DestBlendAlpha = D3D12_BLEND_ONE;
            mask.BlendOp = mask.BlendOpAlpha = D3D12_BLEND_OP_MAX;
            mask.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_RED;
        }
        desc.DSVFormat = DxContext::SceneDepthFormat;
        desc.SampleDesc.Count = 1;
        return context.CreateGraphicsPipeline(std::format(L"{}_{}", file, psEntry), desc, vs, ps);
    };

    const auto* lit = context.DxrEnabled() ? L"PSMain" : L"RasterPS";
    constexpr auto bothSides = D3D12_CULL_MODE_NONE;
    constexpr auto backCull = D3D12_CULL_MODE_BACK;

    const auto cityVs = vertex(L"CyberCity.hlsl");
    const auto cityDepthVs = vertex(L"CyberCity.hlsl", L"DepthVS");
    auto cityZBack = graphics(L"CyberCity.hlsl", cityDepthVs, L"DepthPS", DrawPass::CityPrepass, backCull);
    auto cityZBoth = graphics(L"CyberCity.hlsl", cityDepthVs, L"DepthPS", DrawPass::CityPrepass, bothSides);
    auto cityBack = graphics(L"CyberCity.hlsl", cityVs, lit, DrawPass::Forward, backCull);
    auto cityBoth = graphics(L"CyberCity.hlsl", cityVs, lit, DrawPass::Forward, bothSides);

    const auto oceanVs = vertex(L"Ocean.hlsl");
    auto oceanZ = graphics(L"Ocean.hlsl", oceanVs, L"OceanDepthPS", DrawPass::WaterPrepass, backCull);
    auto ocean = graphics(L"Ocean.hlsl", oceanVs, lit, DrawPass::Water, backCull);
    auto particles = graphics(L"Particles.hlsl", vertex(L"Particles.hlsl"), L"PSMain", DrawPass::PremultipliedReactive, bothSides, {});
    auto wake = context.CreateComputePipeline(L"Compute/WakeSimCS.hlsl", L"CSMain", log);
    auto particleSim = context.CreateComputePipeline(L"Compute/ParticlesCS.hlsl", L"CSMain", log);
    auto init = context.CreateComputePipeline(L"Compute/OceanFftCS.hlsl", L"InitSpectrumCS", log);
    auto horizontal = context.CreateComputePipeline(L"Compute/OceanFftCS.hlsl", L"FftHorizontalCS", log);
    auto vertical = context.CreateComputePipeline(L"Compute/OceanFftCS.hlsl", L"FftVerticalPackCS", log);
    auto weatherSim = context.CreateComputePipeline(L"Compute/WeatherParticlesCS.hlsl", L"CSMain", log);
    auto weatherDraw = graphics(L"WeatherParticles.hlsl", vertex(L"WeatherParticles.hlsl"), L"PSMain",
                                DrawPass::PremultipliedReactive, bothSides, {});
    const bool firstLoad = cityMeshes_.empty();
    if (firstLoad) UploadWorld(context, log);

    cityDepthBack_ = std::move(cityZBack);
    cityDepthBoth_ = std::move(cityZBoth);
    cityPsoBack_ = std::move(cityBack);
    cityPsoBoth_ = std::move(cityBoth);
    oceanPso_ = std::move(ocean);
    oceanDepthPso_ = std::move(oceanZ);
    wakePso_ = std::move(wake);
    particleSimPso_ = std::move(particleSim);
    oceanInit_ = std::move(init);
    oceanHorizontal_ = std::move(horizontal);
    oceanVertical_ = std::move(vertical);
    bakedWindSpeed_ = -100.f;
    weatherSim_ = std::move(weatherSim);
    weatherDraw_ = std::move(weatherDraw);
    particlesPso_ = std::move(particles);
    log << "Nightline world shaders ready\n";
}

void WorldRenderer::RecordCompute(const DxContext& context, ID3D12GraphicsCommandList* commands,
                                  UINT frameIndex, const FrameConstants& frame) {
    tiles_->Build(frame,solid_);
    for(auto& mesh:cityMeshes_) mesh.Select(frame,*tiles_);
    showPace_ = frame.pacePosition.w > 0;
    liveGateCount_ = static_cast<UINT>(frame.circuitInfo.z);
    context.BeginGpuPass(commands, frameIndex, GpuPass::UploadsAndCull);
    if (lightUploadPending_) {
        if (!sceneLights_.empty()) {
            const UINT64 offset = UINT64{frameIndex} * sizeof(SceneLight) * MaxSceneLights;
            const auto bytes = std::as_bytes(std::span(sceneLights_));
            std::memcpy(lightMapping_ + offset, bytes.data(), bytes.size());
            Transition(commands, lightBuffer_.Get(), AllShaderRead, D3D12_RESOURCE_STATE_COPY_DEST);
            commands->CopyBufferRegion(lightBuffer_.Get(), 0, lightUpload_.Get(), offset, bytes.size());
            Transition(commands, lightBuffer_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, AllShaderRead);
        }
        lightUploadPending_ = false;
    }
    context.EndGpuPass(commands, frameIndex, GpuPass::UploadsAndCull);

    if (context.DxrEnabled()) {
        context.BeginGpuPass(commands, frameIndex, GpuPass::RayTracingAS);
        rayTracing_.Record(context.RaytracingCommands(), frameIndex, frame);
        context.EndGpuPass(commands, frameIndex, GpuPass::RayTracingAS);
    }
    commands->SetComputeRootSignature(context.ComputeRootSignature());
    commands->SetComputeRootConstantBufferView(DxContext::FrameCB, context.ConstantsAddress(frameIndex));
    commands->SetComputeRootDescriptorTable(DxContext::Samplers, context.SamplerTable());
    RecordWind(context, commands, frameIndex, frame);
}

void WorldRenderer::TransferComputeTextures(BarrierBatcher& batch, D3D12_RESOURCE_STATES before,
                                           D3D12_RESOURCE_STATES after) {
    for (auto* tex : {oceanDispArray_.Get(), oceanSlopeArray_.Get()})
        batch.Transition(tex, before, after);
}

void WorldRenderer::RecordAsyncCompute(const DxContext& context, ID3D12GraphicsCommandList* commands,
                                       UINT frameIndex, const FrameConstants& frame) {
    const auto idle = commands->GetType() == D3D12_COMMAND_LIST_TYPE_COMPUTE ? ShaderRead : AllShaderRead;
    commands->SetComputeRootSignature(context.ComputeRootSignature());
    commands->SetComputeRootConstantBufferView(DxContext::FrameCB, context.ConstantsAddress(frameIndex));
    context.BeginGpuPass(commands, frameIndex, GpuPass::OceanFft);
    const auto dispatch = [&](ID3D12PipelineState* pso, UINT x, UINT y, UINT z) {
        commands->SetPipelineState(pso);
        commands->SetComputeRootDescriptorTable(DxContext::Samplers, context.SamplerTable());
        commands->Dispatch(x, y, z);
    };
    if (std::abs(frame.weatherParamsB.z - bakedWindSpeed_) > .75f) {
        Transition(commands, oceanH0_.Get(), ShaderRead, Uav);
        dispatch(oceanInit_.Get(), ocean::Resolution / 8, ocean::Resolution / 8, 3);
        Transition(commands, oceanH0_.Get(), Uav, ShaderRead);
        bakedWindSpeed_ = frame.weatherParamsB.z;
    }
    Transition(commands, oceanFftPing_.Get(), ShaderRead, Uav);
    dispatch(oceanHorizontal_.Get(), 1, ocean::Resolution, 3);
    Transition(commands, oceanFftPing_.Get(), Uav, ShaderRead);
    Transition(commands, oceanDispArray_.Get(), idle, Uav);
    Transition(commands, oceanSlopeArray_.Get(), idle, Uav);
    dispatch(oceanVertical_.Get(), 1, ocean::Resolution, 3);
    Transition(commands, oceanDispArray_.Get(), Uav, idle);
    Transition(commands, oceanSlopeArray_.Get(), Uav, idle);
    context.EndGpuPass(commands, frameIndex, GpuPass::OceanFft);

    const bool continuingWeather = drawWeather_;
    drawWeather_ = std::max(frame.weatherParamsA.y, frame.weatherParamsA.z) > .01f;
    if (drawWeather_) {
        context.BeginGpuPass(commands, frameIndex, GpuPass::WeatherParticleSim);
        Transition(commands, weatherParticles_.Get(), ShaderRead, Uav);
        commands->SetComputeRoot32BitConstant(DxContext::PassConstants, continuingWeather ? 0u : 1u, 0);
        dispatch(weatherSim_.Get(), WeatherParticleCount / 128, 1, 1);
        Transition(commands, weatherParticles_.Get(), Uav, ShaderRead);
        context.EndGpuPass(commands, frameIndex, GpuPass::WeatherParticleSim);
    }
    context.BeginGpuPass(commands, frameIndex, GpuPass::ParticlesCS);
    Transition(commands, particles_.Get(), ShaderRead, Uav);
    const UINT particleArgs[] = {UAV_Particles, ParticleCount, (resetWake_ || frame.wakeResetFlag > .5f) ? 1u : 0u};
    commands->SetComputeRoot32BitConstants(DxContext::PassConstants, 3, particleArgs, 0);
    commands->SetPipelineState(particleSimPso_.Get());
    commands->SetComputeRootDescriptorTable(DxContext::Samplers, context.SamplerTable());
    commands->Dispatch(ParticleCount / 128, 1, 1);
    Transition(commands, particles_.Get(), Uav, ShaderRead);
    context.EndGpuPass(commands, frameIndex, GpuPass::ParticlesCS);
}

void WorldRenderer::RecordWind(const DxContext& context, ID3D12GraphicsCommandList* commands,
                               UINT frameIndex, const FrameConstants& frame) {
    const auto dispatchWake = [&](unsigned write, int deltaX, int deltaZ, UINT mode,
                                  UINT injection, float secondsAgo) {
        const UINT args[] = {GrassWakeRead[readWake_], OceanWakeRead[readWake_],
            GrassWakeWrite[write], OceanWakeWrite[write], static_cast<UINT>(deltaX), static_cast<UINT>(deltaZ),
            mode | injection, std::bit_cast<UINT>(secondsAgo)};
        commands->SetComputeRoot32BitConstants(DxContext::PassConstants, static_cast<UINT>(std::size(args)), args, 0);
        commands->SetComputeRootDescriptorTable(DxContext::Samplers, context.SamplerTable());
        commands->Dispatch(WakeResolution / 8, WakeResolution / 8, 1);
    };
    const bool reset = resetWake_ || frame.wakeResetFlag > 0.5f;
    commands->SetPipelineState(wakePso_.Get());
    if (reset) {
        context.BeginGpuPass(commands, frameIndex, GpuPass::WakeSimCS);
        for (unsigned i = 0; i < grassWake_.size(); ++i) {
            Transition(commands, grassWake_[i].Get(), AllShaderRead, Uav);
            Transition(commands, oceanWake_[i].Get(), AllShaderRead, Uav);
        }
        dispatchWake(0, 0, 0, 1, 0, 0);
        dispatchWake(1, 0, 0, 1, 0, 0);
        for (unsigned i = 0; i < grassWake_.size(); ++i) {
            Transition(commands, grassWake_[i].Get(), Uav, AllShaderRead);
            Transition(commands, oceanWake_[i].Get(), Uav, AllShaderRead);
        }
        readWake_ = 0;
        wakeRemainder_ = 0;
        resetWake_ = false;
        context.EndGpuPass(commands, frameIndex, GpuPass::WakeSimCS);
    } else {
        constexpr float tick = 1.0f / 60.0f;
        const float texelsPerMetre = WakeResolution / frame.wakeWorldSize;
        const int dx = static_cast<int>(std::lround((frame.wakeCenterXZ.x - previousWakeCenter_.x) * texelsPerMetre));
        const int dz = static_cast<int>(std::lround((frame.wakeCenterXZ.y - previousWakeCenter_.y) * texelsPerMetre));
        const float ground = SampleIslandHeight({frame.witchPos.x, frame.witchPos.z});
        const UINT injection = (ground < 1.5f && frame.witchPos.y < 15.0f) ? 8u : 0u;
        wakeRemainder_ += std::clamp(frame.dt, 0.0f, 3.0f * tick);
        const int steps = std::min(3, static_cast<int>((wakeRemainder_ + 0.000001f) / tick));
        wakeRemainder_ = std::max(0.0f, wakeRemainder_ - steps * tick);
        const int passes = std::max(steps, dx != 0 || dz != 0 ? 1 : 0);
        if (passes > 0) context.BeginGpuPass(commands, frameIndex, GpuPass::WakeSimCS);
        for (int step = 0; step < passes; ++step) {
            const unsigned write = 1u - readWake_;
            Transition(commands, grassWake_[write].Get(), AllShaderRead, Uav);
            Transition(commands, oceanWake_[write].Get(), AllShaderRead, Uav);
            const float secondsAgo = std::min(frame.dt, wakeRemainder_ + std::max(0, steps - 1 - step) * tick);
            dispatchWake(write, step == 0 ? dx : 0, step == 0 ? dz : 0, steps == 0 ? 2u : 0u,
                         injection, secondsAgo);
            Transition(commands, grassWake_[write].Get(), Uav, AllShaderRead);
            Transition(commands, oceanWake_[write].Get(), Uav, AllShaderRead);
            readWake_ = write;
        }
        if (passes > 0) context.EndGpuPass(commands, frameIndex, GpuPass::WakeSimCS);
    }
    previousWakeCenter_ = frame.wakeCenterXZ;
}

void WorldRenderer::DrawCity(ID3D12GraphicsCommandList* commands, bool prepass) const {
    ID3D12PipelineState* bound = nullptr;
    for (size_t i = 0; i < cityMeshes_.size(); ++i) {
        const auto& m = cityMeshes_[i];
        if (!m.indexCount) continue;
        const bool gate=i==skimmerIndex_+1;
        if(gate && !liveGateCount_) continue;
        auto* pso = prepass
            ? (m.backCull ? cityDepthBack_.Get() : cityDepthBoth_.Get())
            : (m.backCull ? cityPsoBack_.Get() : cityPsoBoth_.Get());
        if (bound != pso) {
            commands->SetPipelineState(pso);
            bound = pso;
        }
        commands->SetGraphicsRoot32BitConstant(DxContext::PassConstants, static_cast<UINT>(i), 0);
        m.Draw(commands, gate ? liveGateCount_ : (i == skimmerIndex_ && showPace_ ? 2u : 1u));
    }
}

void WorldRenderer::RecordZPrepass(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT) {
    const D3D12_CPU_DESCRIPTOR_HANDLE cityTargets[]{context.NormalRtv(), context.VelocityRtv(), context.CityRoughnessRtv()};
    const auto depth = context.SceneDsv();
    commands->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    commands->OMSetRenderTargets(3, cityTargets, FALSE, &depth);
    DrawCity(commands, true);
}

void WorldRenderer::Record(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex) {
    commands->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context.SetVrsActive(commands, true);
    context.BeginGpuPass(commands, frameIndex, GpuPass::PropsOpaque);
    DrawCity(commands, false);
    context.SetVrsActive(commands, false);
    context.EndGpuPass(commands, frameIndex, GpuPass::PropsOpaque);
}

void WorldRenderer::RecordBirds(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex) {
    // Air traffic now uses the city depth and forward passes.
    (void)context; (void)commands; (void)frameIndex;
}

void WorldRenderer::DrawWater(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex, bool prepass) const {
    commands->SetGraphicsRootDescriptorTable(DxContext::Samplers, context.SamplerTable());
    commands->SetGraphicsRoot32BitConstant(DxContext::PassConstants, OceanWakeRead[readWake_], 0);
    commands->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    if (!prepass) context.BeginGpuPass(commands, frameIndex, GpuPass::Ocean);
    commands->SetPipelineState(prepass ? oceanDepthPso_.Get() : oceanPso_.Get());
    ocean_.Draw(commands);
    if (!prepass) context.EndGpuPass(commands, frameIndex, GpuPass::Ocean);
}

void WorldRenderer::RecordWaterPrepass(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex) {
    DrawWater(context, commands, frameIndex, true);
}

void WorldRenderer::RecordWater(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex) {
    const auto depth = context.SceneReadOnlyDsv();
    const D3D12_CPU_DESCRIPTOR_HANDLE targets[]{context.SceneRtv(), context.ReactiveRtv()};
    commands->OMSetRenderTargets(1, targets, FALSE, &depth);
    context.SetVrsActive(commands, true);
    DrawWater(context, commands, frameIndex, false);
    context.SetVrsActive(commands, false);
}

void WorldRenderer::RecordAfterSky(const DxContext& context, ID3D12GraphicsCommandList* commands, UINT frameIndex) {
    const auto depth = context.SceneReadOnlyDsv();
    const D3D12_CPU_DESCRIPTOR_HANDLE targets[]{context.SceneRtv(), context.ReactiveRtv()};
    commands->SetGraphicsRootDescriptorTable(DxContext::Samplers, context.SamplerTable());
    commands->OMSetRenderTargets(2, targets, FALSE, &depth);
    context.BeginGpuPass(commands, frameIndex, GpuPass::RibbonsAndParticles);
    commands->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    commands->SetPipelineState(particlesPso_.Get());
    commands->SetGraphicsRoot32BitConstant(DxContext::PassConstants, SRV_Particles, 0);
    commands->DrawInstanced(4, ParticleCount, 0, 0);
    context.EndGpuPass(commands, frameIndex, GpuPass::RibbonsAndParticles);
    if (drawWeather_) {
        context.BeginGpuPass(commands, frameIndex, GpuPass::WeatherParticles);
        commands->SetPipelineState(weatherDraw_.Get());
        commands->SetGraphicsRootDescriptorTable(DxContext::Samplers, context.SamplerTable());
        commands->DrawInstanced(4, WeatherParticleCount, 0, 0);
        context.EndGpuPass(commands, frameIndex, GpuPass::WeatherParticles);
    }
}
} // namespace ww
