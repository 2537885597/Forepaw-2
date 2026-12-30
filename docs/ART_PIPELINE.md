# 美术管线（Art Pipeline）

Forepaw-2 的猫猫形象与动画直接来自 [SpaceX-Vision/CatCursor](https://github.com/SpaceX-Vision/CatCursor)（MIT License，Copyright (c) 2026 CatCursor contributors）——这是保证“和 catcursor.space 一样的观感”的关键。本文件说明这些资源如何进入仓库、如何烘焙成运行时帧图集，以及如何重新生成。

## 1. 源文件（仓库内）

| 文件 | 来源 | 说明 |
| --- | --- | --- |
| `resources/cat.js` | CatCursor（MIT） | 黑猫 / 橘猫的矢量绑定 `CatRig` 与动作定义 `CatClips`：`walk` `run` `idle` `stretch` `pawLeft` `pawRight` `pawBoth` `sit` `lieDown` `sleep` `wake` `roll` `spinFall` `purr360` 共 14 组 clip，支持 16 方向 / 8 方向 / 单方向与 `coat` 配色 |
| `resources/yarn.js` | CatCursor（MIT） | 毛线球 `createYarn()`：球体与尾巴的物理拖拽动画 |
| `assets/app.ico` | CatCursor（MIT） | 程序 / 托盘 / 安装器图标 |
| `resources/sounds/purr.wav` | KuroCat（MIT） | 真实小猫呼噜录音：取自 KuroCat `src/assets/audio/purr.mp3` 的 3.30–6.50 s，45 Hz 一阶高通去低频 + 16 kHz 单声道重采样 + 70 ms 余弦淡入淡出 + RMS 归一化，共 3.20 s（102444 字节），作为 `RCDATA 104` 嵌入 exe |

> `resources/cat.js` 原本是给浏览器 / Canvas 用的脚本；`tools/bake/bake.cjs` 在 Node 里用 `@napi-rs/canvas` 的 `createCanvas` 提供同名 Canvas API，再调用 `CatRig.draw(ctx, pose, { coat })` 渲染。运行时程序**不会**执行任何 JS。

## 2. 烘焙脚本（`tools/bake/`）

依赖（`package.json`）：`@napi-rs/canvas@1.2.1`、`sharp@0.35.6`（仅构建期使用，不进发布包）。

```powershell
cd tools\bake
npm ci            # 或 npm install
node bake.cjs     # 生成 dist\frames\frames.bin、clips.h、preview_black.png（约 1 分钟）
node preview.cjs  # 用烘焙结果合成 assets\preview.png（README 预览图）
```

`build.ps1` 在 `dist\frames\frames.bin` 缺失或传 `-RebuildFrames` 时会自动执行前两条命令。

### 与上游烘焙的差异（`bake.cjs`）

| 项 | 上游 CatCursor | Forepaw-2 |
| --- | --- | --- |
| 渲染尺寸 | 2.0× 设计单位 | **1.5×**（100% 缩放下依然清晰，像素量减少约 44%） |
| PNG 编码 | 24 位真彩 | **调色板量化**（`sharp.png({palette:true, quality:90, compressionLevel:9, effort:10})`） |
| 图集体积 | 约 44 MB | **约 9.6 MB**（3208 帧） |
| 裁切 | 按 alpha 边界裁切并校验未贴边 | 同上游；记录每帧相对锚点的偏移 |

### 烘焙内容

- 顺序：先黑猫（`coat: "black"`）14 组 clip，再橘猫（`coat: "orange"`）14 组，最后毛线球 `ball`（32 帧旋转 + 尾巴摆动）；
- 每帧被裁切为 `w × h` 的透明背景 PNG，偏移 `(x0-300, y0-300)` 相对锚点（画布中心，对应 `CatRig` 坐标原点）；
- `clips.h` 记录每组 clip 的起始帧、方向数与帧数，例如 `constexpr Clip black_walk{0,16,24};`、`constexpr int coatOffset = 1588;`、`constexpr Clip ball{3176,1,32};`。

### `frames.bin` 格式

```
[ Frame 表: N × 24 字节，小端 int32 × 6 ] [ PNG 数据依次拼接 ]
Frame = { int x, int y, int w, int h, int offset, int length }
```

- `x, y, w, h`：在 1.5× 烘焙坐标下相对锚点的位置与尺寸；
- `offset, length`：该帧 PNG 字节在 `frames.bin` 中的偏移与长度；
- 运行时 `src/cat/atlas.h` 在内存中直接索引 Frame 表，用 WIC 把对应 PNG 解码、转换为 32bpp 预乘 BGRA、按需缩放到 `scale = s / 1.5`（`s = dpi × sizePx / 100`）并缓存最多 40 帧的 DIB。

## 3. 运行时渲染

- `src/app.rc` 把 `dist/frames/frames.bin` 作为 `RCDATA 102` 编进 `Forepaw-2.exe`（`src/cat/atlas.h` 中 `FindResource(..., MAKEINTRESOURCE(102), RT_RCDATA)` 读取），因此发布物只有一个 exe，不携带散图。
- 每一帧 `App::RenderFrame` 调 `Pet::render` 选出 clip、方向与进度，得到帧 id（橘猫加 `coatOffset`）；`atlas.h` 返回 DIB，交给 `src/platform/layered.cpp` 的 `UpdateLayeredWindow` 与毛线球、气泡分层窗口一起合成到桌面。
- 猫的落点锚点 `(x, y)` 由 Pet 根据猫猫光点位置与朝向计算：`tx = px - gap·sin(angle)`，`ty = py - gap·0.42·cos(angle)`，`gap = 36·s`（拖动时为 `48·s`），并夹在所在显示器工作区内。
- 系统光标本身（`src/cat/pointer.h`）也属于视觉的一部分：黑猫配黑色光点（`#0C0C0E`），橘猫配橘色光点（`#FF7A1A` 核心 + `#D95A0A` 深橘描边 + 暖橘色晕圈 `#FFB262`），随毛色切换即时重建。

## 4. 预览图

`assets/preview.png` 由 `tools/bake/preview.cjs` 生成：读取 `dist/frames/frames.bin` 中的真实烘焙帧（黑猫 `walk`/`sit`、橘猫 `run`/`sit`、毛线球），配上 SVG 绘制的奶油色背景、标题、黑色光点（黑猫）与橘色光点（橘猫）示意合成 1600×860 的 PNG。修改美术或烘焙参数后重新运行 `node preview.cjs` 即可更新。

## 5. 音效资源

- `resources/sounds/purr.wav`（KuroCat MIT，见上表）由 `src/audio/sound.cpp` 的 `EmbeddedPurrWav()` 通过 `FindResourceW(..., MAKEINTRESOURCEW(104), MAKEINTRESOURCEW(10))` 读取；`EnsureDefaultSounds` 在首次启动（或旧 v1.0.0 默认文件迁移）时将其写入数据目录 `sounds\purr.wav`。
- `meow.wav`（轻软喵叫，0.58 s）、`bell.wav`（左键肉垫「噗叽」，0.24 s）与 `bell_right.wav`（右键肉垫「噗叽」，0.26 s 略低沉）在运行时由 `SynthMeow()` / `SynthPatLeft()` / `SynthPatRight()`（共用 `SynthPuji()`）合成（22050 Hz 16-bit 单声道，1.7 kHz 双一阶低通）；无内嵌资源时呼噜退回 `SynthPurrFallback()`。
- 文件来源许可与署名见 [LICENSE](../LICENSE) 与 README 致谢。

## 6. 许可与署名

`resources/cat.js`、`resources/yarn.js`、`assets/app.ico` 及其烘焙产物均来自 SpaceX-Vision/CatCursor（MIT）。`resources/sounds/purr.wav` 来自 qianyiai/KuroCat（MIT，Copyright (c) 2026 KuroCat Contributors）。再分发或修改时请保留仓库 `LICENSE` 与 README 中的致谢署名。