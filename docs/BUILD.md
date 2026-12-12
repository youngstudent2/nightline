# 在 Windows 上构建《夜航线》

## 准备环境

在 Windows x64 上安装 Visual Studio 2022 或 Build Tools 2022。在 Visual Studio Installer 中选择「使用 C++ 的桌面开发」，确认已安装以下组件。

- MSVC v143 的 x64/x86 C++ 生成工具
- Windows 11 SDK，验证使用的版本为 10.0.26100.0
- 适用于 Windows 的 C++ CMake 工具，也可自行将 CMake 3.24 或更高版本和 Ninja 加入 PATH

运行游戏需要支持 DirectX 12 和 Shader Model 6.6 的显卡。请把源码放在可写的目录中，保留 `shaders/` 和 `assets/city/textures/` 的相对位置。

## 编译与验证

在项目根目录打开 PowerShell，执行以下命令。

```powershell
.\build.bat
.\build.bat tests
.\run.bat
```

第一条命令生成 Release 版游戏和两个测试程序。第二条只构建并运行测试，通过后会显示 `100% tests passed`。第三条启动游戏。首次运行会编译着色器，日志保存在 `build/engine.log`。

| 命令 | 作用 |
| --- | --- |
| `.\build.bat debug` | 在同一构建目录生成 Debug 版本。再运行 `.\build.bat` 可切回 Release |
| `.\build\WindwardWitchTests.exe` | 检查 32 张 DDS 贴图、城市几何、飞行动力学、两条赛道、菜单和模拟手柄输入等 |
| `.\build\DepthTilesTests.exe` | 检查遮挡剔除边界，并用射线求交复核随机场景 |
| `.\run.bat --help` | 查看启动参数 |

要实际检查显卡渲染，可用下面的命令在鱼市夜街飞行 180 帧，将画面保存到 `captures/market.png` 后退出。

```powershell
.\run.bat --width 1280 --height 720 --no-dxr --no-hdr --upscaler off --mute --district 0 --drive --steps 180 --show-hud --smoke-capture captures/market.png
```

## 依赖与离线构建

首次配置时，CMake 会从 NuGet 下载 [D3D12 Agility SDK 1.619.6](https://www.nuget.org/packages/Microsoft.Direct3D.D3D12/1.619.6) 和 [DXC 1.9.2609.5](https://www.nuget.org/packages/Microsoft.Direct3D.DXC/1.9.2609.5)，按 [CMakeLists.txt](../CMakeLists.txt) 中的 SHA-256 校验并解包至 `build/_deps/`。构建会将对应的 DLL 和许可文件复制到游戏程序旁及 `build/D3D12/` 中。

如需离线构建，从已成功配置的电脑复制 `build/_deps/d3d12_agility-src` 和 `build/_deps/dxc-src` 两个完整目录，放在目标项目的 `third_party/` 下。打开可用 CMake 和 Ninja 的 VS x64 开发者 PowerShell，在项目根目录执行以下命令。

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  "-DFETCHCONTENT_SOURCE_DIR_D3D12_AGILITY=$PWD/third_party/d3d12_agility-src" `
  "-DFETCHCONTENT_SOURCE_DIR_DXC=$PWD/third_party/dxc-src"
cmake --build build
ctest --test-dir build --output-on-failure
```

## 可选图形功能

默认构建可以直接运行。需要 DLSS、Reflex 或 FSR 时，可按需获取对应 SDK。下表列出本项目使用的版本和解压后的目录结构。

| 功能 | SDK | 项目内的文件位置 |
| --- | --- | --- |
| DLSS 超分辨率、DLSS 帧生成、Reflex | [NVIDIA Streamline 2.14.16](https://github.com/NVIDIA-RTX/Streamline/releases/tag/v2.14.16) 的 Windows x64 预编译包 | `third_party/streamline/include/sl.h` 和 `third_party/streamline/bin/x64/` |
| FSR 3.1 超分辨率 | [AMD FSR SDK 2.4.0](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/releases/tag/v2.4.0) | `third_party/fidelityfx-sdk/Kits/FidelityFX/` 下的 `api/include/`、`upscalers/include/` 和 `signedbin/` |

重新运行 `.\build.bat`。配置日志中的 `Enabling NVIDIA Streamline` 或 `Enabling AMD FidelityFX` 表示该后端已参与编译。运行时仍需匹配的 DLL、显卡和驱动，可查看 `build/engine.log` 确认可用功能。SDK 也可存放在项目外，首次配置 CMake 时用 `-DNIGHTLINE_SDK_DIR=目录` 指向存放 `streamline` 和 `fidelityfx-sdk` 的父目录。

## 常见问题

- 找不到编译器时，先检查 Visual Studio Installer 中的 C++ 组件。脚本会读取开发者终端的 `VSINSTALLDIR`，或通过 `vswhere` 查找安装位置。有多套工具时，可在当前终端设置 `WW_VS` 指向包含 `VC` 子目录的安装根目录。
- 若移动过工程，或切换过 CMake 生成器，请将原来的 `build/` 改名后重新配置。切换可选 SDK 版本时也建议使用空构建目录，以免残留旧 DLL。
- 若测试提示某个 DDS 文件无效，检查 `assets/city/textures/` 中对应文件是否完整。若启动时找不到着色器，检查源码中的 `shaders/` 目录。
