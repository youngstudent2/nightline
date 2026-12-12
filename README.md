# 夜航线 · NIGHTLINE

驾驶 H7 双发反重力艇，在一座沿运河生长的雨夜都市自由飞行。你可以贴着鱼市的雨棚掠过，悬停看锦鲤花车巡游，也可以在两条计时赛道上挑战自己的最佳航迹。

![运河上空，H7 与锦鲤花车并行](docs/images/parade.jpg)

**Windows x64 · C++20 · DirectX 12 · 键鼠及 Xbox 手柄**

## 开始飞行

需要支持 Shader Model 6.6 的显卡，以及 Visual Studio 2022 或 Build Tools 的 C++ 桌面开发组件。首次构建会下载 DirectX Agility SDK 与着色器编译器。仓库包含完整运行贴图，可直接从源码构建。详情见 [Windows 构建和测试](docs/BUILD.md)。

```powershell
git clone https://github.com/youngstudent2/nightline.git
cd nightline
.\build.bat
.\run.bat
```

第一次启动会编译着色器。想先逛北辰灯市，可以在根目录运行以下命令。

```powershell
.\run.bat --district 7 --width 1920 --height 1080 --no-hdr --no-dxr
```

| 鱼市夜街 | 北辰灯市 |
| --- | --- |
| ![鱼市夜街低空飞行](docs/images/night-market.jpg) | ![北辰灯市商业街](docs/images/beichen.jpg) |

## 第一次飞

- 选第二项「自由飞行 · 鱼市夜街」。轻扣 RT，或间歇按 W，留在路灯高度慢飞。按 LB 或 F2 依次切换到霓虹夜祭、北辰灯市、环港商业街、西岸食集、东港车站、云顶天际线和中央运河。按 X 或 R 回到当前起点。
- 选第三项「空中巡游 · 霓虹夜祭」。先让飞行艇悬停，镜头会随锦鲤、太鼓和狐面花车缓慢转动。摸摇杆或给油会回到手动飞行。按 X 或 R 可回到第一辆花车旁重新观看。鱼市出发按一次 LB / F2 也能到达。
- 选第一项开始计时赛。左右键或 LB、RB 切换 15 门的环港计时赛与 34 门的西岸长航线。青绿色是当前门，橙色是终点。菱形估计按当前速度穿过门平面的位置，精准穿门会补充加速能量，复位罚时 2 秒。
- 在画面与声音中可以调整画质、抗锯齿、垂直同步、静音和手柄振动。部分渲染选项需要重新启动。显卡负担较大时可降低分辨率或关闭光追。

| 操作 | Xbox / XInput | 键鼠 |
| --- | --- | --- |
| 菜单移动、确认、后退 | 左杆或十字键，A，B | 方向键、回车、Esc 或鼠标 |
| 油门、刹车 | RT、LT | W、S |
| 转向、仰俯 | 左杆 | A / D、↑ / ↓，或用鼠标 |
| 平移、升降 | 右杆 | Q / E、空格 / Ctrl |
| 增压 | A 或 RB | Shift |
| 切视角、复位 | Y、X | V 或 Tab、R |
| 切街区（自由飞行） | LB | F2 |
| 显示个人最佳航迹、仪表 | 十字键上、下 | G、H |
| 暂停、摄影 | Menu、View | Esc、F |
| 摄影环绕、变焦、拍摄 | 右杆、扳机、X | 方向键或鼠标、滚轮或 W / S、F12 |

鼠标左键锁定，按住右键临时操纵。U 改变天气，P 切换时间流逝，方括号调时，F11 切换全屏。普通飞行中 F12 也可截图。直线满油门约 295 km/h，能量充足时增压可达 540 km/h。手柄接管时游戏窗口内会隐去鼠标光标，移动鼠标或点击可恢复。手柄断开后游戏自动暂停。飞行时按 Menu 或 Esc 可查看对应的操控图。手柄测试使用了模拟的 XInput 数据。

## 地图和存档

主城约 3 公里见方，主体道路、桥梁、楼体和部分店铺有碰撞。街道车流、高架车、悬浮列车、飞车、九辆巡游花车与动态行人采用预设路径，属于环境演出。食客与厨师是静态角色，店铺不能进入。远岸楼群用于构成天际线。音频由实时合成器产生，包括引擎、风雨、店内电钢琴、餐具、街市和近处交通声。

运行目录中的 `settings.ini` 保存设置。`nightline.best`、`nightline.ghost`、`west.best` 和 `west.ghost` 保存两条赛道的成绩与航迹。截图输出到 `captures/`，引擎日志保存在可执行文件旁。

![环港计时赛中追逐下一道光门](docs/images/time-trial.jpg)

![夜航线高空俯瞰](docs/images/skyline.jpg)

## 项目导览

本项目由创作者使用 Astra 6.3 协同开发。楼群、沿街商铺、花车和 H7 的主体网格由 C++ 生成。图集与材质生成器在 [tools/skyline](tools/skyline/README.md)，常规构建无需重新制作贴图。程序保留原工程的内部目标名 `WindwardWitch`。

| 模块 | 入口 |
| --- | --- |
| 飞行运动、竞速、个人航迹 | src/gameplay/NeonFlight.cpp、PaceTrace.h |
| 输入与交互 | src/core/Input.cpp、src/ui/InGameMenu.cpp、FlightGuide.inl、HudAtlas.h、shaders/Common/HudInstruments.hlsli |
| 飞行艇和都市 | src/world/Skimmer.cpp、Metropolis.h、AvenueFace.inl |
| 沿街店铺、灯笼与路口 | src/world/MarketStreet.inl、ShopProps.inl、NeonTubes.inl、NightArcade.inl、Crossings.inl、Pavement.inl |
| 北辰灯市和楼群 | src/world/NorthPromenade.inl、FacadeRelief.inl、CrownGallery.inl、TerminalDetail.inl、SkywayDetail.inl |
| 地标和跨河工业设施 | src/world/LandmarkDetail.inl、CanalFoundry.inl |
| 可见性 | src/render/DepthTiles.inl、AirTransitRanges.inl、WorldRenderer.cpp。用塔楼内接盒保守测试城市小块和行驶中的车列，光追保留完整静态网格 |
| 空中夜祭 | src/world/FloatParade.inl、FestivalDeck.inl、BrocadeKoi.inl、DrumFloat.inl、MoonFloat.inl、shaders/Common/Matsuri.hlsli、src/audio/ParadeBand.inl |
| 交通、行人与动画 | src/world/Airspace.cpp、SkyFerries.inl、EveningWalk.inl、shaders/Common/Traffic.hlsli、EveningWalk.hlsli |
| 城市绘制与光照 | shaders/CyberCity.hlsl、shaders/Common/StreetLight.hlsli、HarborAir.hlsli、StallLight.hlsli、MarketSteam.hlsli |
| 贴图生成工具 | tools/skyline/build_signage.py、build_market.py |
| 环境声音与回放 | src/audio/ProceduralAudio.cpp、StreetScene.inl、StreetSynth.inl、tools/audioqa |

## 测试与截图

```powershell
.\build.bat tests
.\run.bat --help
.\run.bat --district 0 --drive --steps 180 --show-hud --smoke-capture captures/market.png
.\run.bat --race --drive --west --steps 1400 --smoke-capture captures/west.png
```

城市建模检查的历史数据见 [第 12 版与第 14 版对照表](docs/mesh-comparison.csv)。928 栋常规楼按同一坐标逐栋对照。数据记录的是生成网格的三角面数，屏幕实际可见面数会随镜头和遮挡改变。此后夜市又增加了面碗、餐具和用餐动作细节。
