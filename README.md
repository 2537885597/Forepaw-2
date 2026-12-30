# Forepaw-2 · 前前猫猫鼠标

> **Forepaw-2** — 开源猫猫鼠标（Windows）。沿用 [catcursor.space](https://www.catcursor.space/) 同源的 Q 版贴纸风黑英短「前前」与橘猫：**系统光标是一枚猫猫光点（真实点击位置一目了然；黑猫配黑色光点，橘猫配橘色光点）**，小猫追着光点跑、点击时挥爪、拖动时推毛线球、滚轮时翻滚、静置时打盹，还可以被 AI（HTTP API / MCP / Skill / 插件）驱动成桌面伴侣。

[![license](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
![platform](https://img.shields.io/badge/platform-Windows%2010%2F11%20x64-0078D6)
[![build](https://img.shields.io/github/actions/workflow/status/2537885597/Forepaw-2/build.yml?label=build)](https://github.com/2537885597/Forepaw-2/actions)

![Forepaw-2 预览：黑英短前前、橘猫、毛线球与黑色 / 橘色光点](assets/preview.png)

## 这是什么

- 这是开源项目 **Forepaw** 的**第二版（Forepaw-2）**，与前作 v1 是两个独立仓库、独立程序：
  - **Forepaw v1** 是纯 GDI+ 程序化自绘的原创风格，没有延续 catcursor.space 的美术；
  - **Forepaw-2** 以 [SpaceX-Vision/CatCursor](https://github.com/SpaceX-Vision/CatCursor) 的 Windows 原生实现与美术绑定为起点二次开发——所以猫猫的造型、表情、帧动画、毛线球和闭源站点的观感一致；在此基础上重做了**猫猫光点**光标（黑猫黑色光点、橘猫橘色光点）、行为状态机、柔和音效、扩展生态与安装体验。
- 开发风格与生态方向参考 [qianyiai/KuroCat](https://github.com/qianyiai/KuroCat)：小体积、Windows Setup 安装包 + PowerShell 安装两种方式、可扩展的 API / MCP / Skill / 插件生态；真实小猫呼噜录音也取自该项目（MIT）。
- 猫猫名叫 **前前**（一只黑色英国短毛猫），前爪是 forepaw

## 特性

- **catcursor.space 同源美术与动画**：`resources/cat.js` + `resources/yarn.js` 在构建期用 Node 烘焙成 3208 帧 PNG 图集（黑猫 1588 帧 + 橘猫 1588 帧 + 毛线球 32 帧），以资源形式内嵌进单个 exe，运行时用 WIC 解码 + 分层窗口逐像素透明合成，60 fps 高精度定时器驱动。1.5× 烘焙 + 调色板量化把图集从上游约 44 MB 压到约 **9.6 MB**。
- **猫猫光点 = 真实光标（随毛色变色）**：不再有“一大一小两只猫分不清真实光标”的问题。桌面上的大猫是追着光点跑的伙伴；系统光标被替换成一枚**猫猫光点**（实心色核 + 边缘描边 + 白色分离环 + 柔光晕圈，热点在圆心，随系统光标尺寸/DPI 缩放），点击位置永远清晰：**黑猫时是黑色光点**（`#0C0C0E` 黑核 + 淡白晕），**换成橘猫后变成橘色光点**（`#FF7A1A` 橘核 + `#D95A0A` 深橘描边 + 暖色晕），切换毛色立即生效。拖动时自动隐藏光标，暂停 / 关闭开关 / 全屏应用时自动恢复；另带 `--guard` 守护子进程，主进程异常退出也会自动恢复系统光标方案。
- **2 种毛色**：黑猫 · 黑英短（前前，默认）与橘猫（CatCursor 原版橘色虎斑）；毛色与光标光点颜色联动（黑 / 橘）。
- **4 档大小**：`s` 55 / `m` 78（默认）/ `l` 116 / `xl` 150 像素，随显示器 DPI 缩放。
- **10+ 种自然动作**：待机 idle、散步 walk、奔跑 run、坐下 sit、趴下 lieDown、打盹 sleep、醒来 wake、伸懒腰（拖动时叼着毛线球）stretch/drag、单爪挥 swat、翻滚 roll、转圈呼噜 pet/purr、转晕 spin、喵叫 meow。
- **全屏自动回避**：前台出现无边框全屏应用（游戏、视频、演示）时自动隐藏猫并恢复系统光标，退出全屏后自动回来。
- **托盘菜单 + 全局热键**：`Ctrl+Alt+F` 摸头（呼噜 + “呼噜呼噜～”），`Ctrl+Alt+P` 暂停 / 恢复；右键托盘图标可切换毛色 / 大小 / 音效 / 光标替换 / 全屏回避 / 开机自启 / 插件 / 打开数据目录 / 查看 API 信息。
- **柔和可爱的猫猫音效**（首次启动自动生成到数据目录 `sounds\`，默认静音，可在托盘菜单开启）：
  - `bell.wav` / `bell_right.wav`（左键 / 右键的**肉垫「噗叽」轻拍**：压陷下沉→柔和回弹的单次软糯轻拍，闷沉无脆响；左 0.24 s 稍亮、右 0.26 s 略低沉，文件名 `bell.wav` 沿用历史兼容，插件 `sound: "bell"` 播左键版）；
  - `purr.wav`：摸头时的**真实小猫呼噜**（取自 KuroCat 的真实猫呼噜录音，裁剪为 3.2 s 无缝循环片段并重采样为 16 kHz 单声道；内嵌在 exe 的 RCDATA 104 资源中，无需联网）；
  - `meow.wav`：中键喵叫 / 滚轮翻滚时的轻软合成喵声（共振峰合成，不刺耳）。
  - 旧版自动生成的刺耳铃音、0.27 s「啪·啪」双拍与“拖拉机”呼噜（按旧默认文件大小识别）会在升级后自动替换为新音效；你手动替换过的自定义 wav 不会被覆盖。
- **可扩展的 AI 生态**：
  - **本地 HTTP API**（仅 `127.0.0.1`，端口 `27601–27621`，需请求头 `X-Forepaw2-Client: 1` 防网页跨站调用）；
  - **MCP Server**（Streamable HTTP `POST /mcp` + `Forepaw-2.exe --mcp` stdio 桥接，内置 8 个 `forepaw2_*` 工具，支持 JSON-RPC 批量与通知）；
  - **Skill**：`skills/forepaw-2/SKILL.md`，一行脚本装进 Claude Code / Codex；
  - **声明式插件**：`plugins/<id>/plugin.json` 用事件规则（say / action / sound / 回环 webhook）扩展行为，不执行任意代码；
  - **AI 伴侣状态**：`thinking / working / done / error / idle` + 气泡，让猫猫成为 Agent 的可见进度指示器。
- **体积小、零运行时依赖**：单个静态链接 `Forepaw-2.exe` ≈ **11.3 MB**（其中 9.6 MB 是内嵌帧图集，约 0.1 MB 是真实呼噜录音，程序本体约 1.6 MB）；便携 zip ≈ **10.5 MB**；`Forepaw-2-Setup.exe` ≈ **11.9 MB**。不依赖 .NET / Python / WebView / Electron / VC 运行库。
- **两种安装方式**：Windows Setup 安装包 + PowerShell 安装脚本（支持在线校验 SHA256 安装与 `-FromZip` 离线安装）。
- **完整测试**：196 项 C++ 单元测试 + 103 项 PowerShell 集成测试（headless 启动真实进程验证 HTTP API / 事件与插件 / MCP / stdio 桥接 / 音效生成 / 光标颜色状态 / 优雅退出）；Setup 静默安装 / 卸载与 `install.ps1 -FromZip` 均已手动验证。

## 快速开始

系统要求：Windows 10 / 11 x64。无需管理员权限，安装到当前用户目录。

### 方式一：Windows Setup 安装包（推荐）

从 [Releases](https://github.com/2537885597/Forepaw-2/releases/latest) 下载 `Forepaw-2-Setup.exe` 双击即可：

1. 安装到 `%LOCALAPPDATA%\Programs\Forepaw-2`（可用 `--dir=<路径>` 指定）；
2. 创建开始菜单与桌面快捷方式；
3. 在「设置 → 应用」注册卸载项（`Forepaw-2`），也可运行安装目录下 `Uninstall.exe`；
4. 安装完成后可直接运行 Forepaw-2。

```powershell
# 静默安装（脚本 / CI 友好；不弹窗、不自动启动）
.\Forepaw-2-Setup.exe --silent
# 其他参数
.\Forepaw-2-Setup.exe --silent --no-shortcuts --no-launch --dir="D:\Apps\Forepaw-2"
```

### 方式二：PowerShell 安装

```powershell
# 一行安装最新 Release（下载 Forepaw-2-Setup.exe → 校验 SHA256 → 静默安装 → 启动）
irm https://raw.githubusercontent.com/2537885597/Forepaw-2/main/install.ps1 | iex

# 或者下载脚本后使用更多选项
pwsh -File .\install.ps1                       # 最新版
pwsh -File .\install.ps1 -Version v1.0.0       # 指定版本
pwsh -File .\install.ps1 -NoLaunch             # 装完不启动
pwsh -File .\install.ps1 -FromZip .\Forepaw-2-Windows-x64.zip   # 离线：直接解压便携包（不写注册表）
```

`install.ps1` 会从 GitHub Release 下载 `SHA256SUMS.txt` 并校验 `Forepaw-2-Setup.exe` 的 SHA-256，校验失败立即中止。

卸载：

```powershell
& "$env:LOCALAPPDATA\Programs\Forepaw-2\Uninstall.exe"                  # 图形确认
& "$env:LOCALAPPDATA\Programs\Forepaw-2\Uninstall.exe" --silent         # 静默卸载（保留个人设置与插件）
& "$env:LOCALAPPDATA\Programs\Forepaw-2\Uninstall.exe" --silent --purge # 连用户数据一并删除
```

卸载会先让 Forepaw-2 退出并恢复 Windows 默认系统光标，再删除程序文件、快捷方式与注册表项。个人数据（`%LOCALAPPDATA%\Forepaw-2`：配置、插件）默认保留，加 `--purge` 才清除。

### 方式三：从源码构建

需要：

- [MSYS2](https://www.msys2.org/) UCRT64：`mingw-w64-ucrt-x86_64-gcc`、`mingw-w64-ucrt-x86_64-zlib`（提供 `g++`、`windres`）；
- PowerShell 5.1+（推荐 `pwsh` 7）；
- 若 `dist\frames\frames.bin` 不存在（全新克隆时必然如此），还需要 **Node.js 18+** 与 npm：`build.ps1` 会自动在 `tools\bake` 执行 `npm ci` 并运行 `node bake.cjs` 烘焙帧图集（首次约 1 分钟，需要联网下载 npm 依赖）。

脚本会自动探测 `D:\VScode\msys64\ucrt64\bin`、`C:\msys64\ucrt64\bin` 等常见路径，或设置环境变量 `FOREPAW2_TOOLCHAIN=<bin 目录>`。

```powershell
pwsh -File .\build.ps1               # 产出 dist\Forepaw-2.exe、Forepaw-2-Setup.exe、Forepaw-2-Windows-x64.zip、SHA256SUMS.txt
pwsh -File .\build.ps1 -Test         # 同时跑单元测试 + 集成测试
pwsh -File .\build.ps1 -Clean        # 清理后重建
pwsh -File .\build.ps1 -RebuildFrames # 强制重新烘焙美术帧图集
pwsh -File .\build.ps1 -SkipInstaller # 只构建主程序、卸载器与便携 zip
```

构建细节：静态链接（`-static -s`）、UCRT64、C++17；工程路径含非 ASCII 字符时脚本自动用 `subst` 映射到临时盘符以绕开 GNU 汇编器限制。

## 玩法

启动后，前前追着系统光标（猫猫光点：黑猫黑色、橘猫橘色）跑，猫的落点锚定在光点旁：

| 操作 | 猫猫的反应 |
| --- | --- |
| 移动鼠标 | 光点移动，猫转身追过去：慢慢走 `walk`，被甩远时小跑 `run`；停下 0.35 s 后自然回正 |
| 左键单击 | 朝光点方向挥爪 `swat`（0.42 s）+ 肉垫「噗叽」轻拍音（左爪版，开启音效时） |
| 按住左键拖动（位移 ≥ 3 px） | 伸懒腰推着毛线球跟跑（`drag`），系统光标临时隐藏；松手后毛线球带着惯性滚出淡出 |
| 右键单击 | 右爪挥爪 `swat`（0.42 s）+ 肉垫「噗叽」轻拍音（右爪版，略低沉软糯） |
| 中键单击 | 双爪喵叫（`meow`）+ 轻软喵声 |
| 滚轮 | 原地翻滚一圈 `roll`（0.64 s）+ 喵声 |
| 快速来回甩鼠标（2 s 内急转 6 次） | 原地转圈转晕 `spin`（2.2 s） |
| 静置（`sleepAfterSec`，默认 4 s） | 依次坐下 `sit` → 趴下 `lieDown` → 打盹 `sleep`（带 Zzz）；鼠标一动 `wake` 醒来 |
| `Ctrl+Alt+F` 或托盘菜单「摸一摸」 | 摸头 `pet`：转圈呼噜 2.2 s + 气泡「呼噜呼噜～」+ 真实小猫呼噜声 |
| `Ctrl+Alt+P` | 暂停（猫隐藏、光标立即恢复）/ 恢复 |
| 右键托盘图标 | 菜单：暂停、摸一摸、毛色（黑猫/橘猫）、大小（小/中/大/超大）、音效、系统光标改为猫猫光点（随毛色黑/橘）、全屏回避、开机自启、启用插件、允许插件脚本（预留）、重新加载插件、打开插件目录、打开数据目录、查看 API / MCP 接入信息、退出 |

当 AI 通过 API / MCP 驱动它时：

| companion 状态 | 猫猫的表现 | 默认气泡 |
| --- | --- | --- |
| `thinking` | 坐下抬头思考（`sit`） | 思考中… |
| `working` | 原地快步走（`walk`） | （无，可用 `text` 指定） |
| `done` | 转圈呼噜（`pet`，2.2 s） | 搞定啦！ |
| `error` | 委屈趴下（`lieDown`） | 呜…出错了 |
| `idle` | 恢复自由追光点 | — |

> 与 v1 不同：companion 状态在 v2 中**持续保持**，不会自动回到 `idle`，需要显式发送 `{"state":"idle"}`。`text` 可覆盖默认气泡；定时气泡（`say`）优先于 companion 气泡。

## 猫猫光点：真实光标与恢复

- 实现位于 `src/cat/pointer.h`（`PointerDot`）：在 `SM_CXCURSOR` 尺寸的 32bpp 位图上按 96 DPI 的 32 px 设计单位程序化绘制，**颜色随当前毛色变化**（`Set(target, color)`）：
  - 黑猫（`black`）：半径约 4.6 的实心黑核（`#0C0C0E`，热点即圆心）+ 0.95 不透明度的白色分离环（约 6.6）+ 0.16 透明度的白晕圈（约 11）；
  - 橘猫（`orange`）：半径约 4.6 的橘色核心（`#FF7A1A`，边缘过渡到 `#D95A0A` 深橘描边）+ 白色分离环 + 暖橘色晕圈（`#FFB262`，约 0.24）。
  深浅背景都清晰可辨。切换毛色（托盘菜单 / `/v1/coats/select` / `forepaw2_coat` / `/v1/config`）时下一帧立即重建光标图标并重新应用到系统光标。
- 通过 `SetSystemCursor` 替换 14 种系统光标角色（普通、文本、手型、忙、十字、调整大小等）；拖动毛线球期间切换为全透明光标（`cursorMode: 2`）。`/v1/status` 的 `cursorColor` 字段给出当前光点颜色（`"black"` / `"orange"`）。
- 恢复时机：正常退出 / 托盘「退出」/ `--quit` / `Uninstall.exe` / 注销 `WM_ENDSESSION`；暂停；关闭「系统光标改为猫猫光点」；检测到全屏应用；`--no-pointer` 或 `--headless` 下完全不触碰光标。
- **异常退出兜底**：主进程会以内部参数 `--guard <hParent> <hEvent>` 拉起一个守护子进程；若主进程被强杀或崩溃（未正常清除 active 事件），守护进程会调用 `SystemParametersInfo(SPI_SETCURSORS)` 恢复；主进程也会监听守护进程句柄，守护进程意外退出时主动停机以免光标丢失。手动兜底：`Forepaw-2.exe --restore`。

## AI 接入（API / MCP / Skill / 插件）

Forepaw-2 运行时在 `http://127.0.0.1:27601`（端口范围 27601–27621，实际端口写在数据目录的 `server.json`）暴露接口。**除 `GET /health` 外都需要请求头 `X-Forepaw2-Client: 1`**，且只监听回环地址。

```powershell
$h = "X-Forepaw2-Client: 1"; $b = "http://127.0.0.1:27601"
curl.exe -s -H $h "$b/v1/status"
curl.exe -s -H $h -d '{"action":"roll"}' "$b/v1/action"
curl.exe -s -H $h -d '{"text":"你好呀，我是前前"}' "$b/v1/say"
curl.exe -s -H $h -d '{"state":"thinking","text":"让我想想…"}' "$b/v1/companion"
curl.exe -s -H $h -d '{"id":"orange"}' "$b/v1/coats/select"
```

- **MCP**：HTTP 端点 `http://127.0.0.1:27601/mcp`（Streamable HTTP，JSON-RPC 2.0，支持批量与通知，解析失败返回 `-32700`）；或 stdio：`"<安装目录>\Forepaw-2.exe" --mcp`。内置 8 个工具：`forepaw2_status`、`forepaw2_action`、`forepaw2_say`、`forepaw2_companion`、`forepaw2_coat`、`forepaw2_coats`、`forepaw2_config`、`forepaw2_pause`；`serverInfo.name = "forepaw-2"`。即使 Forepaw-2 没在运行，stdio 桥接也能离线响应 `initialize` / `tools/list` 等，并在猫猫启动后自动恢复转发。
- **Skill**：`.\install-skill.ps1` 会把 `skills\forepaw-2\SKILL.md` 安装到 `~\.claude\skills\forepaw-2\` 与 `~\.codex\skills\forepaw-2\`，生成 MCP 配置片段到 `~\.forepaw2\mcp-clients\`，并打印可粘贴的配置：

  ```powershell
  # Claude Code（stdio）
  claude mcp add forepaw2 -- "C:\Users\<你>\AppData\Local\Programs\Forepaw-2\Forepaw-2.exe" --mcp
  # Claude Code（HTTP）
  claude mcp add --transport http forepaw2 http://127.0.0.1:27601/mcp --header "X-Forepaw2-Client: 1"
  # Codex（~/.codex/config.toml）
  [mcp_servers.forepaw2]
  command = "C:\\Users\\<你>\\AppData\\Local\\Programs\\Forepaw-2\\Forepaw-2.exe"
  args = ["--mcp"]
  # Cursor（~/.cursor/mcp.json）
  { "mcpServers": { "forepaw2": { "url": "http://127.0.0.1:27601/mcp", "headers": { "X-Forepaw2-Client": "1" } } } }
  ```
- **插件**：把示例 `examples\plugins\focus-buddy` 复制到 `%LOCALAPPDATA%\Forepaw-2\plugins\`（或托盘菜单「打开插件目录」），然后 `POST /v1/plugins/reload` 或托盘菜单「重新加载插件」。
- **AI 伴侣状态**：`POST /v1/companion {"state":"working","text":"正在查资料"}`。

完整参考：

- [docs/API_MCP.md](docs/API_MCP.md) — HTTP API、状态字段、MCP 工具、错误码、事件名、stdio 桥接
- [docs/PLUGINS.md](docs/PLUGINS.md) — 插件规则、事件、限制、webhook
- [docs/SECURITY.md](docs/SECURITY.md) — 本地 API 安全模型、光标替换风险与恢复
- [docs/ART_PIPELINE.md](docs/ART_PIPELINE.md) — 美术资源来源、帧图集烘焙、图集格式与预览图生成
- [docs/CONTRIBUTING.md](docs/CONTRIBUTING.md) — 构建、测试、代码结构、提交规范
- [skills/forepaw-2/SKILL.md](skills/forepaw-2/SKILL.md) — 给 AI Agent 的 Skill

## 数据目录

`%LOCALAPPDATA%\Forepaw-2`（可用 `--data-dir <dir>` 或环境变量 `FOREPAW2_DATA_DIR` 覆盖；测试时用独立目录可实现多实例并存）：

```
%LOCALAPPDATA%\Forepaw-2\
├── config.json              # 设置（毛色、大小、声音、光标开关、全屏回避、自启、sleepAfterSec…）
├── server.json              # 运行时文件：{"port":27601,"pid":1234,"name":"Forepaw-2","version":"1.0.0"}，退出时删除
├── plugins\
│   └── <id>\plugin.json     # 你的插件（id 必须与文件夹同名）
└── sounds\
    └── meow.wav / purr.wav / bell.wav / bell_right.wav   # 默认音效：喵声 / 真实呼噜（内嵌录音）/ 左·右肉垫「噗叽」
```

`config.json` 默认值：

```json
{
  "coat": "black",
  "size": "m",
  "sounds": false,
  "replaceCursor": true,
  "fullscreenRestore": true,
  "autostart": false,
  "pluginsEnabled": true,
  "allowPluginScripts": false,
  "sleepAfterSec": 4
}
```

## 命令行参数

```
Forepaw-2.exe [选项]
  --version         显示版本
  --help            显示帮助
  --mcp             作为 MCP stdio 服务器运行（把 stdin 的 JSON-RPC 转发到本机运行实例）
  --no-pointer      不替换系统光标（不显示猫猫光点，只显示桌面猫猫）
  --headless        无界面 / 无托盘 / 不替换光标（测试用，仅保留本地 API）
  --silent          不弹提示框（--no-dialog 同义；安装器 / 自启动传入）
  --data-dir <dir>  使用自定义数据目录（也支持 --data-dir=<dir>）
  --autostart       开机自启动标记（等同正常启动）
  --restore         立即恢复 Windows 默认系统光标
  --quit            让正在运行的实例优雅退出并恢复系统光标
```

> GUI 子系统程序默认没有控制台；`--version` / `--help` / `--quit` / `--restore` 在终端中调用时会向 stdout 输出文本。

## 仓库结构

```
Forepaw-2/
├── src/
│   ├── main.cpp                 # wWinMain：参数解析、--guard 守护、单实例互斥、GDI+ 生命周期
│   ├── app/                     # app.h/.cpp：Pet 动画状态机（移植自 CatCursor）与 App 编排
│   │                            # （托盘、RawInput、热键、渲染调度、API 路由、猫猫光点模式切换）
│   ├── cat/                     # atlas（帧图集解码/缓存）、pointer（猫猫光点：黑/橘双色 + 守护恢复）、
│   │                            # bubble（对话气泡分层窗口）
│   ├── audio/                   # sound（柔和合成音效含左右肉垫「噗叽」、真实呼噜 RCDATA 读取、旧默认音效迁移与播放）
│   ├── core/                    # common（字符串/路径/时间）、json、config、zip、http_client
│   ├── ext/                     # http_server（127.0.0.1 HTTP 服务）、mcp（JSON-RPC/MCP/stdio 桥）、plugins
│   ├── platform/                # layered（WS_EX_LAYERED 分层窗口）
│   ├── app.rc / app.manifest    # 图标、版本信息、帧图集（RCDATA 102）、真实呼噜录音（RCDATA 104）、PerMonitorV2 DPI 清单
│   └── resource.h
├── resources/                   # cat.js / yarn.js —— 来自 SpaceX-Vision/CatCursor 的美术与动画绑定（MIT）
│   └── sounds/purr.wav          # 来自 qianyiai/KuroCat 的真实小猫呼噜录音（MIT，裁剪重采样为 3.2 s 循环片段）
├── tools/bake/                  # bake.cjs（烘焙帧图集）、preview.cjs（生成预览图）、package.json
├── tools/pack_payload.cpp       # zip 打包工具
├── installer/                   # setup.cpp（安装器桩，内嵌 zip 载荷）、uninstall.cpp
├── tests/                       # test_core.cpp（单元测试）、integration.ps1（集成测试）
├── skills/forepaw-2/SKILL.md    # AI Skill
├── examples/plugins/focus-buddy # 示例插件
├── docs/                        # API_MCP / PLUGINS / SECURITY / ART_PIPELINE / CONTRIBUTING
├── assets/                      # preview.png、app.ico
├── build.ps1 / install.ps1 / install-skill.ps1
├── .github/workflows/build.yml  # CI：Node 烘焙 + MinGW 构建 + 测试；打 v* 标签自动发布 Release
├── CHANGELOG.md / LICENSE
```

## 设计要点

- **美术管线**：`resources/cat.js` 定义猫的骨骼与姿态函数（`CatRig.draw`），`bake.cjs` 以 1.5× 设计单位把 29 组 clip（16 方向行走/奔跑/待机，8 方向挥爪，单方向坐/趴/睡/醒/翻滚/转晕/呼噜，以及毛线球）渲染为裁切后的调色板 PNG，并写入 `dist/frames/frames.bin`（24 字节/帧的索引表 + PNG 数据）与 `clips.h`；`app.rc` 把 `frames.bin` 作为 `RCDATA 102` 嵌入 exe；运行时 `atlas.h` 通过 WIC 把 PNG 解码为预乘 32bpp 位图并按需缓存，`layered.cpp` 用 `UpdateLayeredWindow` 每帧合成。
- **行为状态机**（`src/app/app.cpp` 的 `Pet`）：在 CatCursor 原始的跟随 / 拖动 / 毛线球逻辑之上，扩展了 `hold` 型动作覆盖、companion 状态、按 `sleepAfterSec` 比例推导的 坐→趴→睡 三段静置曲线、快速甩动转晕等；输出 `RenderParams` 与当前 `anim` 名称。
- **输入**：使用 `RegisterRawInputDevices(RIDEV_INPUTSINK)` 观察鼠标按键 / 滚轮，不再使用会拖慢系统的低级钩子；`GetCursorPos` 在渲染帧内读取光点位置。
- **本地服务**：`src/ext/http_server.cpp` 用 Winsock `select` 在独立线程顺序处理请求，`SO_EXCLUSIVEADDRUSE` 独占端口，只接受 loopback 对端；涉及 UI 状态的请求 `PostMessage` 回 UI 线程并带 2.8 s 超时（避免死锁，超时返回 503）。
- **MCP**：`src/ext/mcp.cpp` 实现 JSON-RPC 2.0 的 `initialize`（回显 `protocolVersion`，`serverInfo.name="forepaw-2"`）、`ping`、`tools/list`、`tools/call`、`resources/list`、`prompts/list` 与标准错误码（-32700 / -32600 / -32601 / -32602）；通知不应答（HTTP 202 `{}`、stdio 不输出）；stdio 桥接同时兼容换行分隔 JSON 与 `Content-Length` 帧。
- **零第三方运行时依赖**：除 Windows 自带 DLL（gdiplus、windowscodecs、shell32、winmm、ws2_32、shcore 等）外，仅静态链接 MSYS2 的 libstdc++/libgcc 与 zlib；没有 JSON 库、没有 HTTP 库、没有 UI 框架。

## 致谢与参考

- **美术、动画与渲染起点**：[SpaceX-Vision/CatCursor](https://github.com/SpaceX-Vision/CatCursor)（MIT License，Copyright (c) 2026 CatCursor contributors）。Forepaw-2 直接复用了其 `resources/cat.js`、`resources/yarn.js` 与 `assets/app.ico`，并移植了 `Windows/native` 中的 Pet 跟随/拖动逻辑、帧图集思路与红点光标守护机制（红点改为猫猫光点：黑猫黑点 / 橘猫橘点）；帧图集烘焙脚本 `tools/bake/bake.cjs` 也改编自其 `bake.cjs`（1.5× 缩放 + 调色板量化）。没有 CatCursor 就没有 Forepaw-2 的观感，在此致谢。
- **产品形态与生态参考**：[qianyiai/KuroCat](https://github.com/qianyiai/KuroCat)（MIT License，Copyright (c) 2026 KuroCat Contributors）—— 学习「小体积 + Windows Setup 安装包 + PowerShell 安装 + 可扩展生态（API / MCP / Skill）」的方向；Forepaw-2 的安装器、协议与插件实现为独立编写，不包含其代码。其 `src/assets/audio/purr.mp3` 真实猫呼噜录音被裁剪（3.30–6.50 s）、高通去低频、重采样为 `resources/sounds/purr.wav`（3.2 s / 16 kHz 单声道，内嵌为 RCDATA 104），用于替代原先的合成呼噜。
- **前作**：[2537885597/Forepaw](https://github.com/2537885597/Forepaw)（Forepaw v1，纯 GDI+ 自绘风格）；v2 复用了 v1 的 HTTP 服务、MCP、插件、配置、安装器与打包脚本骨架，并针对 CatCursor 美术管线重写了应用层。
- **猫猫「前前」**：一只黑色英国短毛猫。

## License

[MIT](LICENSE) © 2026 Forepaw-2 contributors；美术资源与部分实现来自 [SpaceX-Vision/CatCursor](https://github.com/SpaceX-Vision/CatCursor)，© 2026 CatCursor contributors（MIT）；呼噜录音来自 [qianyiai/KuroCat](https://github.com/qianyiai/KuroCat)，© 2026 KuroCat Contributors（MIT）。