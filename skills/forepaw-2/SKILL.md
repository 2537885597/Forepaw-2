---
name: forepaw-2
description: Control Forepaw-2 (前前), the open-source desktop cat cursor on Windows — the system cursor is a soft glowing dot (the real pointer; black for the black cat, orange for the orange tabby) and a chubby black British Shorthair (or orange tabby) chases it. Make it sit, walk, run, swat, drag a yarn ball, roll, sleep, get petted, meow, purr, spin, say a short line, switch coat (black / orange, the dot recolours too), or mirror an AI companion state (thinking / working / done / error). Use when the user mentions 猫猫鼠标, 光点, 黑色光点, 橘色光标, Forepaw-2, 前前, asks you to "let the cat say/do something", wants a visible desktop companion for an AI agent, or wants a fun status indicator while you work.
---

# Forepaw-2 — 桌面猫猫鼠标（前前）

Forepaw-2 是一只住在 Windows 桌面上的 Q 版猫猫（默认是黑英短「前前」，也可以换成橘猫）。系统光标本身是一枚**猫猫光点**（真实点击位置；黑猫时是黑色光点，橘猫时是橘色光点），大猫追着光点跑：点击时挥爪（肉垫轻轻拍地的软糯「噗叽」声，左右键音色略有不同）、拖动时推毛线球、滚轮时翻滚、快速甩动会转晕、静置时坐下打盹。除了陪玩，它还是一个**可被 AI 驱动的桌面伴侣**：你可以让它说一句话、做个动作，或者用它来可视化你正在思考 / 工作 / 完成 / 出错。

## 何时使用

- 用户说“让猫猫……”“前前，……”“让桌面上的猫说一声 / 庆祝一下 / 去睡觉 / 换只橘猫”，或提到 Forepaw-2、猫猫鼠标、黑色光点。
- 你正在执行一个较长的任务，想让用户**看到**进度：开始思考 → `thinking`，持续干活 → `working`，完成 → `done`，失败 → `error`，回到正常 → `idle`。
- 用户想把 Forepaw-2 接进别的 Agent / 脚本，询问 API、MCP、Skill 或插件。

不要滥用：普通问答不需要每次都调用；只在用户明确要求，或长任务的关键节点同步一次状态即可。气泡文字要短（≤ 40 个汉字，上限约 160 字节），语气可爱、自然，别刷屏。

## 如何连接

Forepaw-2 运行时在本机 `http://127.0.0.1:27601`（端口范围 27601–27621，实际端口可读 `%LOCALAPPDATA%\Forepaw-2\server.json`）提供两种接口：

1. **MCP（推荐）** — 已有 8 个工具，直接调用即可：
   - Streamable HTTP：`http://127.0.0.1:27601/mcp`，请求头 `X-Forepaw2-Client: 1`
   - stdio 桥接：`"<安装目录>\Forepaw-2.exe" --mcp`（离线也能 `initialize` / `tools/list`，运行时自动转发到已启动的猫猫）
2. **HTTP API** — 任何语言都能调（同样需要 `X-Forepaw2-Client: 1`，`/health` 除外）。

如果当前会话里**没有** Forepaw-2 的 MCP 工具，可以用终端 `curl` 走 HTTP API（Windows 自带 curl.exe）：

```powershell
curl.exe -s -H "X-Forepaw2-Client: 1" http://127.0.0.1:27601/v1/status
```

返回 `{"ok":false,...}` 或连接失败，说明 Forepaw-2 没在运行：告诉用户从开始菜单启动 Forepaw-2，或先执行 `& "$env:LOCALAPPDATA\Programs\Forepaw-2\Forepaw-2.exe"`。

## MCP 工具（名称 / 参数 / 效果）

| 工具 | 参数 | 效果 |
| --- | --- | --- |
| `forepaw2_status` | 无 | 返回运行状态：当前动作 `anim`、伴侣状态 `companion`、当前气泡 `bubble`、毛色 `coat`、大小 `size`、端口、是否已替换系统光标、当前光标光点颜色 `cursorColor`（`black` / `orange`）等 |
| `forepaw2_action` | `action`：`sit` `walk` `run` `swat` `drag` `roll` `sleep` `pet` `meow` `stretch` `purr` `spin`；可选 `duration`（秒，0 或省略 = 默认/持续） | 让猫猫做指定动作。`sit/walk/run/drag/sleep/stretch` 会持续到 `duration`（省略或 0 则一直保持到下一次动作/交互），`swat/roll/pet/meow/purr/spin` 是短动画 |
| `forepaw2_say` | `text`（≤160 字节，建议 ≤40 汉字）；可选 `duration`（秒，默认 3，范围 0.8–14） | 在猫猫头顶冒出对话气泡说一句话（UTF-8 超长会安全截断） |
| `forepaw2_companion` | `state`：`idle` `thinking` `working` `done` `error`；可选 `text` | 同步 AI 伴侣状态：`thinking` 坐下抬头思考，`working` 原地快步走，`done` 开心转圈呼噜，`error` 委屈趴下，`idle` 清除状态并恢复自由活动。**状态会持续保持，结束任务后记得发 `idle`** |
| `forepaw2_coat` | `id`：`black`（黑英短·前前）或 `orange`（橘猫） | 切换毛色（会保存到配置）；系统光标光点同步变色：黑猫黑色光点 / 橘猫橘色光点 |
| `forepaw2_coats` | 无 | 列出可用毛色（含 `active` 标记） |
| `forepaw2_config` | 任意组合：`coat`(`black`/`orange`)、`size`(`s`/`m`/`l`/`xl`)、`sounds`、`replaceCursor`、`fullscreenRestore`、`autostart`、`pluginsEnabled`、`allowPluginScripts`、`sleepAfterSec`(3–600) | 修改并保存配置（会写回 `config.json`）；返回最新配置 |
| `forepaw2_pause` | `paused`：`true` / `false` | 暂停跟随（猫隐藏、系统光标恢复默认）/ 恢复 |

工具返回 `content[0].text` 是字符串化的 `{"ok":true,"result":{...}}` 或 `{"ok":false,"error":"..."}`，同时带 `structuredContent`。失败时 `isError=true`，请读取 `error` 并如实告诉用户，不要假装成功。

## 典型用法

**给用户一个可见的进度伴侣（最常用）：**

1. 开始分析/思考：`forepaw2_companion {"state":"thinking","text":"让我想想…"}`
2. 长时间执行：`forepaw2_companion {"state":"working","text":"正在写代码"}`（可间隔更新 `text`）
3. 成功：`forepaw2_companion {"state":"done","text":"搞定啦！"}`
4. 失败：`forepaw2_companion {"state":"error","text":"出错了，我看看…"}`
5. 收尾：`forepaw2_companion {"state":"idle"}`

**互动彩蛋：**

- 用户说“庆祝一下”：`forepaw2_action {"action":"roll"}` + `forepaw2_say {"text":"转个圈圈庆祝！"}`
- 用户说“去睡吧”：`forepaw2_action {"action":"sleep","duration":20}`
- 用户说“摸摸头 / 辛苦了”：`forepaw2_action {"action":"pet"}`（转圈呼噜 + “呼噜呼噜～”）
- 换毛色：“换一只橘猫” → `forepaw2_coat {"id":"orange"}`（光标光点同时变成橘色）；“换回黑猫” → `forepaw2_coat {"id":"black"}`（光点变回黑色）
- 调整：“把猫调大一点” → `forepaw2_config {"size":"l"}`；“太吵了” → `forepaw2_config {"sounds":false}`；“让它别换光标” → `forepaw2_config {"replaceCursor":false}`

## HTTP API 速查（MCP 不可用时）

所有 `/v1/*` 请求都要带 `-H "X-Forepaw2-Client: 1"`；请求体是 JSON 对象。

```powershell
$h = "X-Forepaw2-Client: 1"
$b = "http://127.0.0.1:27601"
curl.exe -s -H $h "$b/v1/status"
curl.exe -s -H $h -d '{"action":"roll"}' "$b/v1/action"
curl.exe -s -H $h -d '{"text":"你好呀，我是前前","duration":4}' "$b/v1/say"
curl.exe -s -H $h -d '{"state":"working","text":"正在查资料"}' "$b/v1/companion"
curl.exe -s -H $h -d '{"id":"orange"}' "$b/v1/coats/select"
curl.exe -s -H $h -d '{"size":"l"}' "$b/v1/config"
curl.exe -s -H $h -d '{"paused":true}' "$b/v1/pause"
curl.exe -s -H $h -d '{}' "$b/v1/resume"
curl.exe -s -H $h "$b/v1/events"
```

其他端点：`GET /health`（无需请求头）、`GET /v1/coats`、`GET /v1/config`、`GET /v1/plugins`、`POST /v1/plugins/reload`、`POST /v1/pet`、`POST /v1/action {"action":"quit"}`。
`/v1/action` 的 `action` 还接受控制指令：`pause`、`resume`、`reload`、`quit`。
companion 的 `text` 可省略（`thinking` 默认“思考中…”，`done` 默认“搞定啦！”，`error` 默认“呜…出错了”，`working` 默认无气泡）；`say` 的定时气泡优先于 companion 气泡。

MCP over HTTP 示例：

```powershell
curl.exe -s -H "X-Forepaw2-Client: 1" -d '{"jsonrpc":"2.0","id":1,"method":"tools/list"}' "http://127.0.0.1:27601/mcp"
```

## 扩展（当用户想自定义时）

- **插件**：在 `%LOCALAPPDATA%\Forepaw-2\plugins\<id>\plugin.json` 写事件规则（`on`: `click` `swat` `drag.start` `drag.end` `roll` `pet` `meow` `sleep` `wake` `action` `say` `companion.thinking` `companion.working` `companion.done` `companion.error` `companion.idle` `coat.changed`），触发 `say` / `action` / `sound`，还可选回环 `webhook`（仅 `http://127.0.0.1:<port>/...`）。示例见 `examples\plugins\focus-buddy\plugin.json`；改完后 `POST /v1/plugins/reload` 或托盘菜单「重新加载插件」生效，`forepaw2_config {"pluginsEnabled":true}` 可重新启用插件。
- **音效**：`meow`（轻软合成喵叫）/ `purr`（真实小猫呼噜录音，内嵌资源）/ `bell`（肉垫「噗叽」轻拍音，对应左键版 `bell.wav`；右键为略低沉的 `bell_right.wav`，文件名沿用历史兼容），需 `sounds: true` 才会发声。

## 注意事项

- 只操作本机正在运行的 Forepaw-2；不要尝试读取或修改 `config.json` 以外的用户文件，不要执行 `action: "quit"` 除非用户明确要求退出。
- 不要同时快速连发大量动作/气泡；一个关键节点一次状态同步即可。
- `forepaw2_companion` 的状态是**持续保持**的：任务完成或失败后，除了发送 `done` / `error` 之外还要在收尾时发送 `idle`，否则猫猫会一直停在对应姿态和气泡上。
- `forepaw2_config` 会持久化配置（包括 `autostart` 开机自启与 `replaceCursor` 系统光标替换）。只有用户明确要求时才改 `autostart`、`replaceCursor`、`allowPluginScripts`。
- 如果返回 403，检查是否漏了 `X-Forepaw2-Client: 1`；返回 503 `busy` 说明猫猫正忙，稍等重试一次即可。
- 更多细节：仓库 `docs/API_MCP.md`、`docs/PLUGINS.md`、`docs/SECURITY.md`。

## 安装与自检（当用户在开发机上说“装给 AI 用”时）

```powershell
pwsh -File .\install-skill.ps1            # 安装本 Skill 到 ~\.claude\skills\forepaw-2 与 ~\.codex\skills\forepaw-2，并打印 MCP 配置
pwsh -File .\install-skill.ps1 -PrintOnly # 只打印，不写文件
pwsh -File .\install-skill.ps1 -Uninstall # 移除本 Skill
```