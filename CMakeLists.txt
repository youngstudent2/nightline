cmake_minimum_required(VERSION 3.24)
project(WindwardWitch LANGUAGES CXX)

if(NOT WIN32 OR NOT MSVC OR NOT MSVC_CXX_ARCHITECTURE_ID STREQUAL "x64")
    message(FATAL_ERROR "Nightline requires Windows x64 and MSVC. See docs/BUILD.md.")
endif()

# Some Chinese MSVC installations emit UTF-8 /showIncludes under a CP936 console.
# Correct the prefix if CMake decoded those bytes using the console code page.
if(CMAKE_CL_SHOWINCLUDES_PREFIX MATCHES "^娉ㄦ剰: 鍖呭惈鏂囦欢:")
    set(CMAKE_CL_SHOWINCLUDES_PREFIX "注意: 包含文件:  ")
endif()

include(FetchContent)
# DXR 1.2 traversal uses the retail SM 6.9 RayQuery opt-in. Keep the headers,
# import library and application-local runtime on the same SDK versions.
FetchContent_Declare(d3d12_agility
    URL https://api.nuget.org/v3-flatcontainer/microsoft.direct3d.d3d12/1.619.6/microsoft.direct3d.d3d12.1.619.6.nupkg
    URL_HASH SHA256=08f0489281401aa430fc37322d6c3fc98a8025175aacd714c10d562f4963f1e9
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(dxc
    URL https://api.nuget.org/v3-flatcontainer/microsoft.direct3d.dxc/1.9.2609.5/microsoft.direct3d.dxc.1.9.2609.5.nupkg
    URL_HASH SHA256=73cfa082245918c2cc1ec6740250eb7377e83a757b3b3a3e16e0d71535bfbfc3
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(d3d12_agility dxc)
set(agility_native "${d3d12_agility_SOURCE_DIR}/build/native")
set(dxc_native "${dxc_SOURCE_DIR}/build/native")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
add_compile_options(/W4 /permissive- /utf-8 /Zc:__cplusplus /fp:precise)

# Compile the procedural city and gameplay code once for the game and tests.
add_library(NightlineCore STATIC
    src/core/Settings.cpp
    src/core/Input.cpp
    src/ui/InGameMenu.cpp
    src/render/DdsLoader.cpp
    src/render/TextureUtil.cpp
    src/assets/GltfLoader.cpp
    src/gameplay/NeonFlight.cpp
    src/world/Skimmer.cpp
    src/world/Airspace.cpp
    src/world/CityWorld.cpp
    src/world/TimeOfDay.cpp
    src/world/WeatherSystem.cpp)
target_include_directories(NightlineCore SYSTEM BEFORE PUBLIC "${agility_native}/include" "${dxc_native}/include")
target_link_libraries(NightlineCore PUBLIC xinput windowscodecs ole32 d2d1 dwrite)

add_executable(WindwardWitch
    src/main.cpp
    src/core/Window.cpp
    src/core/Screenshot.cpp
    src/audio/ProceduralAudio.cpp
    src/render/AsyncQueue.cpp
    src/render/DxContext.cpp
    src/render/StreamlineBackend.cpp
    src/render/Fsr3Upscaler.cpp
    src/render/PsoCache.cpp
    src/render/RayTracing.cpp
    src/render/WorldRenderer.cpp
    src/render/ShaderCompiler.cpp)
target_link_libraries(WindwardWitch PRIVATE NightlineCore d3d12 dxgi wintrust crypt32
    "${dxc_native}/lib/x64/dxcompiler.lib" xaudio2 gdi32 user32)

add_custom_command(TARGET WindwardWitch POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:WindwardWitch>/D3D12"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${agility_native}/bin/x64/D3D12Core.dll" "${agility_native}/bin/x64/d3d12SDKLayers.dll"
        "${agility_native}/bin/x64/D3D12StateObjectCompiler.dll" "${d3d12_agility_SOURCE_DIR}/LICENSE.txt"
        "$<TARGET_FILE_DIR:WindwardWitch>/D3D12"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${dxc_native}/bin/x64/dxcompiler.dll" "${dxc_native}/bin/x64/dxil.dll"
        "${dxc_SOURCE_DIR}/LICENSE-LLVM.txt" "${dxc_SOURCE_DIR}/LICENSE-MS.txt"
        "$<TARGET_FILE_DIR:WindwardWitch>"
    VERBATIM)

function(stage_optional_dlls directory)
    foreach(dll IN LISTS ARGN)
        if(EXISTS "${directory}/${dll}")
            add_custom_command(TARGET WindwardWitch POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${directory}/${dll}" "$<TARGET_FILE_DIR:WindwardWitch>"
                VERBATIM)
        endif()
    endforeach()
endfunction()

set(NIGHTLINE_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party" CACHE PATH "Optional Streamline and FidelityFX SDKs")
set(streamline "${NIGHTLINE_SDK_DIR}/streamline")
set(ffx "${NIGHTLINE_SDK_DIR}/fidelityfx-sdk/Kits/FidelityFX")
if(EXISTS "${streamline}/include/sl.h")
    message(STATUS "Enabling NVIDIA Streamline")
    target_compile_definitions(WindwardWitch PRIVATE WW_HAS_STREAMLINE=1)
    target_include_directories(WindwardWitch SYSTEM PRIVATE "${streamline}/include")
    stage_optional_dlls("${streamline}/bin/x64" sl.interposer.dll sl.common.dll sl.dlss.dll sl.dlss_g.dll
        sl.reflex.dll sl.pcl.dll nvngx_dlss.dll nvngx_dlssg.dll)
endif()
if(EXISTS "${ffx}/api/include/ffx_api.h")
    message(STATUS "Enabling AMD FidelityFX")
    target_compile_definitions(WindwardWitch PRIVATE WW_HAS_FFX_API=1 PLATFORM_WINDOWS=1)
    target_include_directories(WindwardWitch SYSTEM PRIVATE "${ffx}/api/include" "${ffx}/upscalers/include")
    stage_optional_dlls("${ffx}/signedbin" amd_fidelityfx_loader_dx12.dll amd_fidelityfx_upscaler_dx12.dll)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(WindwardWitchTests tests/PhysicsTests.cpp)
    target_link_libraries(WindwardWitchTests PRIVATE NightlineCore)
    add_test(NAME Nightline COMMAND WindwardWitchTests)

    add_executable(DepthTilesTests tests/DepthTilesTests.cpp)
    add_test(NAME DepthTiles COMMAND DepthTilesTests)
endif()
