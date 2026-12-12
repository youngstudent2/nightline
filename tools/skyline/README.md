# 重建夜航线的城市贴图

游戏从 `assets/city/textures/` 读取仓库中的 32 张 DDS。正常编译和运行无需安装这些工具。修改城市材质或广告图案时，可以用下面三个脚本分别重建。

| 命令入口 | 生成文件 | 内容 |
| --- | --- | --- |
| `build_materials.py` | 18 张 `mat_*.dds` 和 12 张 `interior_*.dds` | 512 × 512 的建筑材质、房间内景 |
| `build_signage.py` | `skyline_atlas.dds` | 4096 × 4096，4 × 4 块天际线灯箱 |
| `build_market.py` | `market_atlas.dds` | 4096 × 4096，8 × 8 块店招、海报和灯箱 |

建筑材质用固定种子的周期噪声和数学函数生成，室内和灯箱在本地绘制。三个脚本都不下载图片。颜色图与内景使用 BC7 sRGB，法线使用 BC5，粗糙度、金属度、环境遮蔽和高度按 RGBA 通道存入线性 BC7。所有 DDS 都包含完整的 mip 链。

## 安装依赖

使用 Python 3.10 或更新版本。从项目根目录运行以下命令。

```powershell
python -m pip install Pillow numpy
```

生成 DDS 还需 Microsoft DirectXTex 的 `texconv.exe`。可通过 `--texconv` 指定文件路径。未指定时，脚本依次查找项目下的 `third_party/directxtex/texconv.exe` 和系统 `PATH` 中的 `texconv`。

只有两个灯箱脚本需要字体。它们使用 Pillow 查找系统字体，也可通过 `--font-dir` 指定优先查找的目录。字体文件不随项目分发。

| 脚本 | 需要的字体文件 |
| --- | --- |
| 两个灯箱脚本共用 | `NotoSansSC-VF.ttf`、`arialbd.ttf`、`impact.ttf` |
| `build_signage.py` 另需 | `consolab.ttf` |
| `build_market.py` 另需 | `NotoSerifSC-VF.ttf`、`simkai.ttf`、`arialbi.ttf`、`georgiab.ttf` |

## 生成和检查

下面的命令把结果写到独立目录。省略 `--out` 会覆盖 `assets/city/textures/` 下的同名 DDS。

```powershell
python tools/skyline/build_materials.py --out build/texture-check
python tools/skyline/build_signage.py --out build/texture-check
python tools/skyline/build_market.py --out build/texture-check
```

比较每张贴图与仓库原件的 SHA-256。以下命令只列出不同的文件。

```powershell
$files = @(Get-ChildItem build/texture-check -File -Filter *.dds)
if ($files.Count -ne 32) { throw "检查目录内应有 32 张 DDS" }
$files | ForEach-Object {
    $original = Join-Path assets/city/textures $_.Name
    if ((Get-FileHash $_.FullName).Hash -ne (Get-FileHash $original).Hash) {
        $_.Name
    }
}
```

本次复现使用 Python 3.10.10、Pillow 12.2.0、NumPy 2.2.6 和 DirectXTex 2026.5.8.1。字体、渲染库或压缩环境变化可能导致结果存在字节差异。

加上 `--preview` 可以跳过 `texconv`，检查压缩前的 PNG。默认预览目录分别为 `build/materials`、`build/signage`、`build/market`，也能用 `--out` 指定。市场预览会额外写出 `sheet.jpg`，按实际招牌比例排列 64 个图案。

```powershell
python tools/skyline/build_materials.py --preview
python tools/skyline/build_signage.py --preview --font-dir "$env:WINDIR/Fonts"
python tools/skyline/build_market.py --preview
```
