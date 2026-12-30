# 参与贡献（Contributing）

感谢你愿意帮助 Forepaw-2 变得更好！无论是修 bug、调美术烘焙、写插件示例、改文档还是提建议都欢迎。

## 开发环境

- **系统**：Windows 10 / 11 x64
- **工具链**：[MSYS2](https://www.msys2.org/) UCRT64（`g++` 15.x、`windres`、`zlib`）——在 MSYS2 里执行：

  ```bash
  pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-zlib
  ```

- **PowerShell**：5.1 或 7+（推荐 `pwsh`）
- **Node.js**：18+（仅构建期烘焙帧图集与预览图需要；`tools/bake` 依赖 `@napi-rs/canvas` 与 `sharp`）
- 无需 Visual Studio / CMake；运行时**零第三方库**，请保持这一原则（新依赖需在 PR 中充分说明理由）。

## 构建与测试

```powershell
pwsh -File .\build.ps1                 # 完整构建：Forepaw-2.exe、Uninstall.exe、zip、Forepaw-2-Setup.exe、SHA256SUMS.txt
pwsh -File .\build.ps1 -SkipInstaller  # 只构建主程序、卸载器与便携 zip（更快）
pwsh -File .\build.ps1 -Test           # 构建后跑单元测试（196 项）+ 集成测试（103 项）
pwsh -File .\build.ps1 -Clean          # 清理后重建
pwsh -File .\build.ps1 -RebuildFrames  # 强制重新烘焙美术帧图集
```

- 工具链不在默认路径时，设置 `FOREPAW2_TOOLCHAIN` 为 `g++.exe` 所在目录。
- 工程路径含中文 / 非 ASCII 字符时 `build.ps1` 会自动 `subst` 到临时盘符，不需要手动处理。
- 首次构建若 `dist\frames\frames.bin` 不存在，会自动在 `tools\bake` 执行 `npm ci` 与 `node bake.cjs`。
- 产物都在 `dist/`（已被 `.gitignore` 忽略）。

单独运行测试：

```powershell
.\dist\test_core.exe                                            # 单元测试
pwsh -File .\tests\integration.ps1 -Exe .\dist\Forepaw-2.exe    # 启动 headless 实例（独立临时数据目录，不碰你的真实设置与系统光标）
```

> 集成测试使用 `--no-pointer --headless --silent --data-dir <临时目录>`，不会替换系统光标、不安装托盘、不注册热键，也不会访问你的 `%LOCALAPPDATA%\Forepaw-2`。

## 代码结构

| 目录 | 职责 | 关键约束 |
| --- | --- | --- |
| `src/core/` | 字符串/路径/文件（common）、JSON（json）、配置（config）、zip 安全解压（zip）、回环 HTTP 客户端（http_client） | 不依赖 Win32 GUI；纯逻辑保持可单测 |
| `src/cat/` | 帧图集解码与缓存（atlas）、猫猫光点光标（黑 / 橘双色）与守护恢复（pointer）、对话气泡（bubble） | `atlas.h` 只读嵌入资源 `RCDATA 102`；`pointer.h` 必须保证任何退出路径都能恢复光标，切换毛色需重建并重新应用光标 |
| `src/platform/` | 分层窗口（layered） | GDI/Win32 句柄必须成对释放 |
| `src/ext/` | HTTP 服务（http_server）、MCP（mcp）、插件（plugins） | 仅监听回环；所有解析必须做边界检查 |
| `src/audio/` | 柔和合成音效（喵叫 / 左右肉垫「噗叽」）、真实呼噜录音（`RCDATA 104`）、旧默认音效迁移与播放（sound） | 仅 winmm；默认静音；自定义 wav 不得被覆盖 |
| `src/app/` | Pet 动画状态机与 App 编排（app.h/app.cpp）、`main.cpp`（含 `--guard`、`--mcp`、`--restore`） | UI 线程只通过 `PostMessage` 接收外部请求；`src/resource.h`、`app.rc`、`app.manifest` |
| `resources/` | CatCursor 的美术绑定（cat.js / yarn.js，MIT）与 KuroCat 的真实呼噜录音（sounds/purr.wav，MIT） | 运行时**不执行** JS，只作为构建输入 |
| `tools/bake/` | bake.cjs（帧图集烘焙）、preview.cjs（README 预览图） | 只在构建期使用 |
| `tools/pack_payload.cpp` | zip 打包工具（无第三方 zip 库） | 开发工具，不进入发布 zip |
| `installer/` | setup.cpp（安装器桩，嵌入 zip 载荷）、uninstall.cpp | 只写 HKCU 与用户目录；不请求管理员权限 |
| `tests/` | test_core.cpp、integration.ps1 | 新增功能请补测试 |
| `docs/`、`skills/`、`examples/` | 用户文档、AI Skill、示例插件 | 修改行为/接口/字段时同步更新 |

## 编码约定

- C++17；遵循现有风格：`fp` 命名空间、2 空格缩进、`lowerCamel_` 成员、`PascalCase` 函数/类型、`k` 前缀常量、UTF-8 源文件；
- 所有面向用户的文本（托盘、气泡、安装器）使用中文；标识符、JSON 键、API 路径、注释中的代码符号用英文；
- 字符串一律按 UTF-8 处理（`std::string` 存 UTF-8，跨 Win32 API 边界时 `Widen` / `Narrow`）；对外部输入（JSON、zip、HTTP、插件）必须校验长度与格式；
- 嵌入资源必须用 `windres` 进 exe（图标 101、帧图集 102、真实呼噜录音 104、清单 1），发布目录不携带散落资源；
- 不引入任何会发起外网请求的代码；不要修改用户的系统设置（系统光标除外，且必须可恢复）；
- 新增 Win32 API 时注意单文件编译告警（`-Wall -Wextra` 应保持零告警）。

## 提交规范

采用 [Conventional Commits](https://www.conventionalcommits.org/) 风格：

```
feat(cursor): orange pointer dot matching the orange coat
feat(audio): real kitten purr recording and soft pat-pat click
docs(readme): drop the QianCursor disclaimer sentence
fix(mcp): map forepaw2_config to config.set
docs(readme): credit SpaceX-Vision/CatCursor art pipeline
feat(installer): add silent setup with embedded payload
```

常用 scope：`app`、`cat`、`atlas`、`pointer`、`bubble`、`behavior`、`platform`、`ext`、`api`、`mcp`、`plugin`、`audio`、`core`、`installer`、`build`、`bake`、`docs`、`ci`。一个提交只做一件事，便于回退。

## 修改指引

- **调整美术 / 烘焙参数**：修改 `resources/cat.js`（或 `bake.cjs` 的 `SCALE` / 量化参数）→ `pwsh -File .\build.ps1 -RebuildFrames -Test` → `cd tools\bake; node preview.cjs` 更新 `assets/preview.png`；同步 `docs/ART_PIPELINE.md`。注意 `src/app/app.cpp` 的 `kAtlasBakeScale` 必须与 `bake.cjs` 的 `SCALE` 一致。
- **新增动作**：`tools/bake/bake.cjs` 的 `CLIPS`（若需要新 clip）→ `src/app/app.cpp` 的 `Pet::render` / `TriggerAction`（动作名、时长、事件）→ `src/ext/mcp.cpp` 的 `forepaw2_action` schema 枚举 → `docs/API_MCP.md`、`skills/forepaw-2/SKILL.md`、`tests/integration.ps1`。
- **新增 HTTP 端点 / MCP 工具**：`src/app/app.cpp` 的 `ExecOp` / `ExecOnUi` 路由表与 `src/ext/mcp.cpp` 的 `BuildTools` / `tools/call`；保持「未知路由 404、未知方法 405 / -32601、未知工具 -32602、坏 JSON 400 / -32700」；同步 `docs/API_MCP.md`、`skills/forepaw-2/SKILL.md` 并补 `tests/integration.ps1` 与 `tests/test_core.cpp`。
- **修改光标**：`src/cat/pointer.h` 的 `PaletteFor`（黑 / 橘调色板）、`MakeCursor`（核 / 边 / 白环 / 晕圈参数）与 `kIds` 角色列表；`App::UpdatePointerMode` 负责把当前毛色映射为 `kCursorDotBlack` / `kCursorDotOrange`，`/v1/status.cursorColor` 同步反映；改完手动验证 `--restore`、暂停、关闭开关、全屏切换、换毛色（黑↔橘）与异常结束（结束主进程后观察光标是否被 `--guard` 守护恢复）。
- **修改音效**：`src/audio/sound.cpp` 的 `SynthMeow` / `SynthPuji`（`SynthPatLeft` / `SynthPatRight` 分别为左键 `bell.wav` 与右键 `bell_right.wav`，右键音高/共鸣更低、时值略长）/ `SynthPurrFallback` 与 `EnsureDefaultSounds`（含旧默认文件尺寸迁移：meow 22976 / purr 46348 / 刺耳铃音 27386 / 「啪·啪」双拍 11950，±16 字节；其他大小视为用户自定义并保留，`bell_right.wav` 用户自定义同样保留）；替换 `resources/sounds/purr.wav` 后 `src/app.rc` 的 `RCDATA 104` 会随之更新，请同步 `docs/ART_PIPELINE.md` 与 `CHANGELOG.md`。
- **修改安装器 / 打包**：重新跑 `build.ps1`（不带 `-SkipInstaller`），并至少手动验证一次：

  ```powershell
  .\dist\Forepaw-2-Setup.exe --silent --no-shortcuts --no-launch --dir="$env:TEMP\fp2_test"
  & "$env:TEMP\fp2_test\Forepaw-2.exe" --version
  & "$env:TEMP\fp2_test\Uninstall.exe" --silent
  pwsh -File .\install.ps1 -FromZip .\dist\Forepaw-2-Windows-x64.zip -Dir "$env:TEMP\fp2_zip_test" -NoLaunch
  ```

## Pull Request 检查清单

- [ ] `pwsh -File .\build.ps1 -Test` 全部通过（单元 196+ 项、集成 103+ 项，新增功能有对应测试）
- [ ] 无新增编译告警；无新增运行时依赖
- [ ] 涉及界面/美术的改动：附上更新后的 `assets/preview.png` 或截图
- [ ] 涉及 API/MCP/插件字段：`docs/`、`skills/forepaw-2/SKILL.md` 与 `README.md` 已同步
- [ ] 涉及光标/安装/注册表：说明恢复与卸载路径，手动验证过 `--restore`、`Uninstall.exe` 与 `--silent` 安装
- [ ] `git log` 提交信息符合 Conventional Commits，改动范围清晰

## 报告问题与安全漏洞

- 普通 bug / 功能建议：使用 GitHub Issues，附带 Windows 版本、Forepaw-2 版本（`Forepaw-2.exe --version`）、复现步骤，以及 `/v1/status` 输出（注意隐去用户名路径）。
- **安全漏洞**：请不要公开开 Issue，使用 GitHub 仓库的 Security → Report a vulnerability（Security Advisory）私下联系维护者。

## 许可

提交贡献即表示你同意以 [MIT License](../LICENSE) 授权你的贡献。来自 [SpaceX-Vision/CatCursor](https://github.com/SpaceX-Vision/CatCursor) 的资源与实现、来自 [qianyiai/KuroCat](https://github.com/qianyiai/KuroCat) 的真实呼噜录音保留其原始 MIT 版权声明。