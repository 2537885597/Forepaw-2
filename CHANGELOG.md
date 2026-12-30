# 更新日志（Changelog）

本项目遵循 [Keep a Changelog](https://keepachangelog.com/zh-CN/1.1.0/) 与 [语义化版本](https://semver.org/lang/zh-CN/)。

## [Unreleased]

### 新增（Added）

- **橘猫配橘色光标**：`PointerDot` 支持按毛色切换调色板——黑猫保持黑色光点（`#0C0C0E` 黑核 + 白环 + 淡白晕），橘猫切换为橘色光点（`#FF7A1A` 橘核、边缘 `#D95A0A` 深橘描边 + 白环 + 暖橘色晕圈 `#FFB262`）；切换毛色（托盘菜单 / `/v1/coats/select` / `forepaw2_coat` / `/v1/config`）后立即重建光标图标并重新应用。`/v1/status` 新增 `cursorColor` 字段（`"black"` / `"orange"`）。
- **真实小猫呼噜录音**：新增 `resources/sounds/purr.wav`（取自 [qianyiai/KuroCat](https://github.com/qianyiai/KuroCat) `src/assets/audio/purr.mp3` 3.30–6.50 s，45 Hz 高通去低频、16 kHz 单声道、70 ms 淡入淡出、RMS 归一），内嵌为 `RCDATA 104`，首次启动写入数据目录 `sounds\purr.wav`；单元测试二进制等无资源场景自动退回合成呼噜。
- `docs`：README / API / 安全 / 插件 / 美术管线 / Skill 文档同步说明双色光点与音效来源。

### 变更（Changed）

- **点击音效改为肉垫「噗叽」**：`bell.wav`（左键）从 2093 / 3136 / 4186 Hz 衰减正弦的刺耳「叮叮叮」、以及 0.27 s 的「啪·啪」双拍，最终改为 0.24 s 的单次肉垫轻拍——压陷式低沉 body（150→92 Hz 下滑）+ 300–1100 Hz 带限湿润 squelch 噪声与轻软正弦「叽」+ 约 70 ms 后的回弹绵感，1.7 kHz 双一阶低通去脆响（峰值 0.42）；文件名与 `sound: "bell"` 插件 API 保留兼容。
- **右键点击也有音效**：新增右键专属 `bell_right.wav`（0.26 s，音高与共鸣约低 10–12%，峰值 0.40，略低沉软糯）；左键播 `SoundKind::Bell`（`bell.wav`），右键播 `SoundKind::BellRight`（`bell_right.wav`），左右音效略有不同；`EnsureDefaultSounds` 同时生成/迁移两个文件。
- **喵叫更柔和**：`meow.wav` 改为共振峰合成的轻软喵声（0.58 s，基频 545→975→545 Hz，双 SVF 共振峰，少量鼻音与呼吸噪声，峰值 0.48）。
- **旧默认音效自动迁移**：`EnsureDefaultSounds` 按旧版本自动生成文件的字节数（meow 22976 / purr 46348 / bell 27386 与 0.27 s「啪·啪」版 11950，±16 字节）识别旧默认文件并在升级后自动替换为新音效；用户自定义的 wav（含 `bell_right.wav`）不会被覆盖。
- README「这是什么」段落移除“本项目与 QianCursor 无关，是重新命名的独立开源仓库。”一句；光标相关文案统一表述为“猫猫光点（黑猫黑色 / 橘猫橘色）”；致谢与 LICENSE 增补 KuroCat 呼噜录音来源（MIT，Copyright (c) 2026 KuroCat Contributors）。
- 托盘菜单文案改为「系统光标改为猫猫光点（随毛色黑/橘）」，`/v1/status` 的 `tagline` 改为“开源猫猫鼠标 · 追着光点跑”。

### 测试（Tests）

- `tests/test_core.cpp`：新增 `bell.wav` / `bell_right.wav` 的时长、峰值、过零率、平滑度、回弹包络与左右差异断言，旧默认音效（含 0.27 s「啪·啪」版 11950 字节）迁移与自定义文件保留断言。
- `tests/integration.ps1`：新增默认 `cursorColor = black`、默认音效文件尺寸（真实呼噜 > 90 KB、左右肉垫轻拍 8–16 KB 且两者不同）、切橘猫 / 切回黑猫 / MCP 切毛色后的 `cursorColor` 联动断言。

## [1.0.0] — 2026-12-27

Forepaw-2 首个正式版本：以 [SpaceX-Vision/CatCursor](https://github.com/SpaceX-Vision/CatCursor) 为美术与动画起点二次开发，面向 Windows 10/11 x64 的开源猫猫鼠标，附带完整 AI 生态（HTTP API / MCP / Skill / 插件）。

### 新增（Added）

- **美术与动画管线**：引入 CatCursor 的 `resources/cat.js` + `resources/yarn.js` 绑定与 `assets/app.ico`；新增 `tools/bake/bake.cjs`，以 1.5× 缩放 + 调色板量化烘焙 3208 帧（黑猫 / 橘猫各 1588 帧 + 毛线球 32 帧）为 `dist/frames/frames.bin`（约 9.6 MB，内嵌为 `RCDATA 102`）。
- **原生应用**（`src/app/app.cpp`、`src/cat/atlas.h`、`src/cat/bubble.*`、`src/platform/layered.*`）：WIC 解码 PNG 图集 + `UpdateLayeredWindow` 逐像素透明渲染、WIC 预乘缓存；移植 CatCursor 的 Pet 跟随 / 拖动毛线球 / 停顿坐趴睡 / 挥爪动作，并扩展 `sit walk run swat drag roll sleep pet meow stretch purr spin` 动作覆盖、companion 状态与对话气泡分层窗口。
- **黑色光点光标**（`src/cat/pointer.h`）：系统光标替换为黑色光点（黑核 + 白环 + 淡晕圈，热点居中，随系统光标尺寸缩放），覆盖 14 种系统光标角色；拖动时切换为透明光标；`--guard` 守护子进程在异常退出时自动恢复系统光标，`--restore` 可手动恢复。
- **输入**：改用 RawInput（`RIDEV_INPUTSINK`）监听按键 / 滚轮：左键挥爪、右键挥爪、中键喵叫、拖动推毛线球、滚轮翻滚、快速甩动转晕。
- **双毛色与四档大小**：黑猫（黑英短「前前」，默认）/ 橘猫；`s/m/l/xl`（55/78/116/150 px）。
- **托盘与热键**：托盘菜单（暂停、摸一摸、毛色、大小、音效、光标替换、全屏回避、开机自启、插件开关 / 重载、打开数据目录、查看 API 信息、退出）；全局热键 `Ctrl+Alt+F` 摸头、`Ctrl+Alt+P` 暂停 / 恢复。
- **AI 生态**：
  - 本地 HTTP API：`/health`、`/v1/status`、`/v1/action`、`/v1/say`、`/v1/companion`、`/v1/coats`、`/v1/coats/select`、`/v1/config`、`/v1/plugins`、`/v1/plugins/reload`、`/v1/reload`、`/v1/events`、`/v1/pause`、`/v1/resume`、`/v1/pet`，请求头 `X-Forepaw2-Client: 1`，端口 27601–27621；
  - MCP Server：Streamable HTTP `POST /mcp` 与 `Forepaw-2.exe --mcp` stdio 桥接；8 个工具 `forepaw2_status` / `forepaw2_action` / `forepaw2_say` / `forepaw2_companion` / `forepaw2_coat` / `forepaw2_coats` / `forepaw2_config` / `forepaw2_pause`；支持批量请求、通知与标准 JSON-RPC 错误码；
  - 声明式插件规则（`plugin.json`：事件 → say / action / sound / 回环 webhook），示例 `examples/plugins/focus-buddy`；
  - Skill：`skills/forepaw-2/SKILL.md` 与 `install-skill.ps1`；
  - 合成音效 `meow` / `purr` / `bell`（默认静音）。
- **安装与分发**：`Forepaw-2-Setup.exe`（单文件内嵌载荷，当前用户安装、快捷方式、卸载项、`--silent --no-shortcuts --no-launch --dir=`）、`Uninstall.exe`（`--silent --purge`）、便携包 `Forepaw-2-Windows-x64.zip`、`SHA256SUMS.txt`；PowerShell 安装器 `install.ps1`（在线下载 + SHA256 校验，或 `-FromZip` 离线安装）；`build.ps1` 一键构建 / 测试 / 烘焙；GitHub Actions CI 与打标签自动发布 Release。
- **测试与文档**：`tests/test_core.cpp`（161 项单元测试）、`tests/integration.ps1`（94 项 headless 集成测试）；`README.md`、`docs/API_MCP.md`、`docs/PLUGINS.md`、`docs/SECURITY.md`、`docs/ART_PIPELINE.md`、`docs/CONTRIBUTING.md`、`CHANGELOG.md`、`LICENSE`。

### 变更（Changed）

- 相对上游 CatCursor：去掉 macOS / Web 等非 Windows 平台支持，只保留并重构 Windows 原生单 exe；光标从红色激光点改为黑色光点；猫的落点锚点与跟随速度交由统一的 Pet 状态机驱动（不再有两个一大一小的猫形光标）。
- 相对 Forepaw v1：毛色由 6 款 GDI+ 矢量皮肤改为 CatCursor 同源的 `black` / `orange` 双毛色；配置字段 `skin` / `showMarker` 移除，新增 `coat`；端口改为 27601–27621、请求头改为 `X-Forepaw2-Client: 1`、数据目录改为 `%LOCALAPPDATA%\Forepaw-2`；companion 状态改为持续保持（`done` / `error` 不再自动回到 `idle`，需显式发送 `idle`）；`/v1/pause` 忽略请求体直接暂停；插件动作不再额外派发事件与 `plugin.effect` 日志；事件时间字段为 `ts`。
- 帧图集按 1.5× 烘焙后，渲染层用 `s / 1.5` 计算缩放，修正了猫猫显示偏小 25% 的问题（`kAtlasBakeScale`）。

### 修复（Fixed）

- `POST /v1/config` 被路由表误判为 `405 Method Not Allowed`：改为先匹配路径、方法不符时统一返回 405，未知路径返回 404。
- `/v1/say`、`/v1/companion` 响应中的 `bubble` 为旧值或为空、companion 的 `anim` 滞后：新增 `EffectiveBubbleText()` 统一计算当前有效气泡供渲染与状态共用；companion 切换时立即更新 `anim`。
- MCP `forepaw2_config` 调用到了不存在的内部操作名导致失败：改为映射 `config.set`。
- 格式错误的 JSON 发往 `/mcp` 时没有返回 JSON-RPC `-32700`：`/mcp` 路由改为自行解析请求体并返回 `400 + {"jsonrpc":"2.0","id":null,"error":{"code":-32700,...}}`。
- MCP 通知在 HTTP 下返回 `202 {}` 且不产生响应体，在 stdio 桥接中不再回包；桥接转发工具调用时会跳过 `{}` 确认并正确等待真实回复。
- Setup 安装包缺少 `requestedExecutionLevel=asInvoker` 清单，文件名含 “Setup” 触发 Windows UAC 安装程序检测而卡住：补齐 `app.manifest`（asInvoker、PerMonitorV2、longPathAware、Common Controls v6），Setup 静默安装恢复正常。