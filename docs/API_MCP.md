# Forepaw-2 HTTP API 与 MCP 参考

Forepaw-2 运行时会在 `http://127.0.0.1:<port>` 提供本地接口，默认端口 `27601`，被占用时顺延到 `27621`。实际端口写在数据目录的 `server.json`：

```json
{ "port": 27601, "pid": 1234, "name": "Forepaw-2", "version": "1.0.0" }
```

退出时 `server.json` 会被删除。`--data-dir <dir>`（或环境变量 `FOREPAW2_DATA_DIR`）可指定独立数据目录，用于测试或多实例并存。

## 安全约定（务必先读）

| 项目 | 规则 |
| --- | --- |
| 监听地址 | 只绑定 `127.0.0.1`，拒绝非回环对端 |
| 防跨站请求头 | 除 `GET /health` 外，所有请求必须带 `X-Forepaw2-Client: 1`，否则 `403` |
| CORS | **不返回**任何 `Access-Control-Allow-*` 头；浏览器页面无法携带自定义头跨域调用（预检不会被放行） |
| 请求体 | ≤ 64 KB；请求头 ≤ 16 KB；超过分别返回 `413` / `431` |
| 超时 | 连接读写 4 s；等待 UI 线程 2.8 s，超时返回 `503 {"ok":false,"error":"Forepaw-2 is busy"}` |
| 缓存 | 所有响应带 `Cache-Control: no-store`、`X-Content-Type-Options: nosniff`、`Connection: close` |

> 这层防护用于阻止网页在用户不知情时操纵桌宠或读取状态；它不是对抗本机恶意软件的沙箱。详见 [SECURITY.md](SECURITY.md)。

## HTTP 端点

### 公共

| 方法 | 路径 | 请求头 | 说明 |
| --- | --- | --- | --- |
| GET | `/health` | 不需要 | `{"ok":true,"name":"Forepaw-2","version":"1.0.0"}`，用于探活 |

### 读取

| 方法 | 路径 | 说明 |
| --- | --- | --- |
| GET | `/v1/status` | 运行状态（见下） |
| GET | `/v1/coats` | 毛色列表：`{"ok":true,"active":"black","coats":[{"id":"black","name":"黑猫 · 黑英短（前前）","description":"...","active":true},{"id":"orange",...}]}` |
| GET | `/v1/config` | 当前配置：`{"ok":true,"config":{...},"dataDir":"..."}` |
| GET | `/v1/plugins` | 插件列表与警告：`{"ok":true,"plugins":[{"id","name","version","description","enabled","rules":2,"webhook":false,"script":""}],"warnings":[]}`（`rules` 为规则条数，`webhook` 为布尔值） |
| GET | `/v1/events` | 最近事件（最多 80 条，最新在前）：`{"ok":true,"events":[{"ts":1766800000000,"event":"..."}]}` |

`/v1/status` 响应字段：

```json
{
  "ok": true, "name": "Forepaw-2", "version": "1.0.0",
  "tagline": "开源猫猫鼠标 · 追着光点跑",
  "paused": false,
  "x": 739.0, "y": 446.0,              // 猫猫锚点（屏幕物理像素）
  "anim": "sit",                       // 当前视觉动作：idle/walk/run/sit/lieDown/sleep/wake/stretch/drag/swat/roll/pet/meow/purr/spin
  "companion": "idle",                 // idle/thinking/working/done/error（持续保持，需显式 idle）
  "bubble": "",                        // 当前生效的气泡文字（定时气泡 > companion 气泡；没有则为空串）
  "coat": "black", "coatName": "黑猫 · 黑英短（前前）",
  "size": "m", "sizePx": 78, "dpi": 1.5,
  "drag": false,                       // 是否正叼着毛线球拖动
  "sleepAfterSec": 4,
  "cursorEnabled": true,               // 配置开启且未禁用光标（--no-pointer / --headless 时为 false）
  "cursorReplaced": true,              // 系统光标此刻是否已被替换
  "cursorMode": 1,                     // 0=系统默认，1=猫猫光点（颜色见 cursorColor），2=拖动时隐藏光标
  "cursorColor": "black",              // 光点颜色，随毛色联动：黑猫 "black"（黑色光点）/ 橘猫 "orange"（橘色光点）
  "fullscreen": false, "fps": 60.0,
  "dataDir": "C:\\Users\\me\\AppData\\Local\\Forepaw-2",
  "port": 27601,
  "pluginsEnabled": true, "pluginsCount": 0,
  "config": { ... },
  "api": "http://127.0.0.1:27601",
  "mcp": "\"C:\\...\\Forepaw-2.exe\" --mcp"
}
```

### 写入（POST，JSON 对象请求体）

| 路径 | 请求体 | 说明 |
| --- | --- | --- |
| `/v1/action` | `{"action":"roll"}`，可选 `"duration": 秒`（夹在 0–600） | 动作或控制指令，见下表 |
| `/v1/say` | `{"text":"你好呀","duration":3}` | 气泡说话；`text` 去除空白后不能为空，按 UTF-8 安全截断到 160 字节；`duration` 默认 3，夹在 0.8–14 |
| `/v1/companion` | `{"state":"thinking","text":"可选气泡"}` | AI 伴侣状态：`idle` / `thinking` / `working` / `done` / `error`；`text` 可选 |
| `/v1/coats/select` | `{"id":"orange"}` | 切换毛色并保存到 `config.json`；系统光标光点同步变色（`black` → 黑色光点，`orange` → 橘色光点）；未知 id 返回 400 `unknown coat: ... (try black or orange)` |
| `/v1/config` | 任意部分字段，见下 | 修改并**持久化**配置；全部验证通过后才应用，返回 `{"ok":true,"config":{...}}` |
| `/v1/plugins/reload` | `{}`（可省略） | 重新扫描 `plugins/`，返回插件列表（同 `GET /v1/plugins`），并记录 `plugins.reloaded` 事件 |
| `/v1/reload` | `{}` | 重新加载插件并返回最新状态 |
| `/v1/pause` | 忽略请求体 | 暂停跟随：猫隐藏、恢复系统光标 |
| `/v1/resume` | 忽略请求体 | 恢复跟随 |
| `/v1/pet` | `{}`（可省略） | 摸头：转圈呼噜 2.2 s + 气泡「呼噜呼噜～」+ 真实小猫呼噜声（若开启音效） |
| `/mcp` | JSON-RPC 2.0 | 见下文 MCP 章节（必须 POST，否则 405） |

`/v1/action` 的 `action` 取值：

| action | 类型 | 说明 |
| --- | --- | --- |
| `sit` `walk` `run` `drag` `sleep` `stretch` | 保持型 | 持续到 `duration` 秒；`duration` 省略或 0 表示一直保持，直到下一次动作/交互/状态变化。`drag` / `stretch` 播放伸懒腰推毛线球的循环动作 |
| `swat` `roll` `pet` `meow` `purr` `spin` | 瞬态 | 默认时长分别 0.42 / 0.64 / 2.2 / 0.52 / 2.4 / 2.2 秒；可用 `duration` 覆盖 |
| `pause` `resume` `reload` `quit` | 控制指令 | 暂停 / 恢复 / 重载插件 / 优雅退出（恢复系统光标）；`quit` 返回 `{"ok":true,"quitting":true}` |

未知动作返回 `400 {"ok":false,"error":"unknown action: ... (try sit, walk, run, swat, drag, roll, sleep, pet, meow, stretch, purr, spin)"}`。

`/v1/action` 成功后会派发插件/日志事件：`pet` → `pet`，`meow` → `meow`，`swat` / `roll` → 同名事件，其余动作 → `action`。

`/v1/companion` 各状态的视觉与默认气泡：

| state | anim | 默认气泡 | 说明 |
| --- | --- | --- | --- |
| `thinking` | `sit` | 思考中… | 坐下抬头思考 |
| `working` | `walk` | （无） | 原地快步走；可用 `text` 指定气泡 |
| `done` | `pet` | 搞定啦！ | 转圈呼噜 2.2 s |
| `error` | `lieDown` | 呜…出错了 | 委屈趴下 |
| `idle` | 自然状态 | — | 清除 companion 气泡，恢复自由追光点 |

> v2 中 companion 状态**持续保持**：`done` / `error` 不会自动回到 `idle`，也不会自动消失气泡；请显式发送 `{"state":"idle"}`。定时气泡（`say` / 插件 `say`）优先于 companion 气泡。

`/v1/config` 可修改字段（全部可选，只传想改的；未知 key 或非法值返回 400，绝不静默夹取）：

| 字段 | 类型 | 约束 / 默认 |
| --- | --- | --- |
| `coat` | string | `black` \| `orange`（默认 `black`）；切换后系统光标光点同步变色；错误：`coat must be black or orange` |
| `size` | string | `s` \| `m` \| `l` \| `xl`（默认 `m`；像素 55 / 78 / 116 / 150）；错误：`size must be s, m, l or xl` |
| `sounds` | bool | 默认 `false`；非布尔值 → `sounds must be boolean` |
| `replaceCursor` | bool | 默认 `true`；改 `false` 会立刻恢复系统光标 |
| `fullscreenRestore` | bool | 默认 `true`（全屏应用时隐藏并恢复光标） |
| `autostart` | bool | 默认 `false`；改 `true` 写 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\Forepaw-2` = `"<exe>" --autostart` |
| `pluginsEnabled` | bool | 默认 `true`；切换后会重载插件 |
| `allowPluginScripts` | bool | 默认 `false`；预留开关，当前版本不会执行脚本 |
| `sleepAfterSec` | number | 3–600 的整数，默认 4；越界 → `sleepAfterSec must be between 3 and 600` |

示例：`POST /v1/config {"size":"xl","sounds":true}`。`config.json` 中的 `sleepAfterSec` 等字段在手动编辑时会被夹到合法范围。

### 错误格式

- 业务错误：HTTP 400，`{"ok":false,"error":"<原因>"}`
- 未找到：HTTP 404，`{"ok":false,"error":"not found: <path>"}`
- 方法不允许：HTTP 405，`{"ok":false,"error":"method not allowed for <path>"}`
- 请求体不是 JSON 对象：HTTP 400，`{"ok":false,"error":"request body must be a JSON object"}`
- 服务未就绪 / UI 忙：HTTP 503

## MCP（Model Context Protocol）

### 传输方式

1. **Streamable HTTP**：`POST http://127.0.0.1:27601/mcp`，请求头 `X-Forepaw2-Client: 1`，响应为 `application/json`（非 SSE）。
   - 单个请求：返回 JSON-RPC 响应对象；
   - 通知（没有 `id` 的消息）：HTTP `202`，响应体为 `{}`；
   - 批量数组：返回只包含非通知响应的数组；全部是通知时返回 `202 {}`；
   - 请求体不是合法 JSON：HTTP `400` + `{"jsonrpc":"2.0","id":null,"error":{"code":-32700,"message":"Parse error"}}`；
   - `GET /mcp` → `405`。
2. **stdio 桥接**：`"<安装目录>\Forepaw-2.exe" --mcp`
   - 从 stdin 读 JSON-RPC，逐行输出 JSON（也兼容 LSP 风格的 `Content-Length:` 帧输入）；
   - 通知（无 `id` 或批量中含通知）不输出任何内容；
   - 优先转发到 `DataDir()/server.json` 指向的运行实例的 `POST /mcp`；
   - Forepaw-2 未运行时降级为离线响应：`initialize`、`ping`、`tools/list`、`resources/list`、`prompts/list` 照常可用，`tools/call` 返回 `isError: true`（“Forepaw-2 is not running. Start Forepaw-2.exe first.”）；猫猫启动后自动恢复转发；
   - 设置环境变量 `FOREPAW2_DATA_DIR` 可以让桥接找到使用自定义数据目录的实例。

### 支持的方法

| JSON-RPC 方法 | 说明 |
| --- | --- |
| `initialize` | 回显请求里的 `protocolVersion`（缺省 `2025-03-26`）；返回 `capabilities.tools.listChanged=false`、`serverInfo={name:"forepaw-2", title:"Forepaw-2 猫猫鼠标", version}` 与中文 `instructions` |
| `notifications/initialized` 等通知 | 无 `id` 的消息一律不回复 |
| `ping` | 返回空对象 `{}` |
| `tools/list` | 返回下方 8 个工具及其 `inputSchema` |
| `tools/call` | 调用工具，见下 |
| `resources/list` | `{"resources":[]}` |
| `prompts/list` | `{"prompts":[]}` |

错误码：`-32700` Parse error、`-32600` Invalid Request（非对象，或带 `id` 但缺 `method`）、`-32601` Method not found、`-32602` Invalid params / Unknown tool。

### 工具列表（8 个）

所有工具都接受对象型 `arguments`（省略视为 `{}`）。成功时返回：

```json
{
  "content": [{ "type": "text", "text": "{\"ok\":true,\"result\":{...}}" }],
  "isError": false,
  "structuredContent": { "ok": true, "...": "..." }
}
```

失败时 `isError: true`，`content[0].text` 为 `{"ok":false,"error":"..."}`，没有 `structuredContent`。工具层缺少必填参数（如 `forepaw2_say` 没给 `text`）会以 `isError: true` 返回。

| 工具 | 参数（`required` 加粗） | 映射到底层操作 |
| --- | --- | --- |
| `forepaw2_status` | 无 | `status` |
| `forepaw2_action` | **`action`**：`sit` `walk` `run` `swat` `drag` `roll` `sleep` `pet` `meow` `stretch` `purr` `spin`；可选 `duration`（number ≥ 0） | `action` |
| `forepaw2_say` | **`text`**（string，最多约 160 字节）；可选 `duration`（0.8–14） | `say` |
| `forepaw2_companion` | **`state`**：`idle` `thinking` `working` `done` `error`；可选 `text` | `companion` |
| `forepaw2_coat` | **`id`**：`black` \| `orange` | `coat`（同 `/v1/coats/select`；光点颜色同步变色） |
| `forepaw2_coats` | 无 | `coats` |
| `forepaw2_config` | 任意组合：`coat`、`size`、`sounds`、`replaceCursor`、`fullscreenRestore`、`autostart`、`pluginsEnabled`、`allowPluginScripts`、`sleepAfterSec` | `config.set`（同 `POST /v1/config`，会持久化） |
| `forepaw2_pause` | **`paused`**（boolean） | `paused=true` → `pause`，否则 `resume` |

示例：

```powershell
$h = "X-Forepaw2-Client: 1"; $b = "http://127.0.0.1:27601"
curl.exe -s -H $h -d '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"forepaw2_say","arguments":{"text":"我写完啦！"}}}' "$b/mcp"
curl.exe -s -H $h -d '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"forepaw2_companion","arguments":{"state":"working","text":"正在查资料"}}}' "$b/mcp"
```

### 客户端配置示例

Claude Code（stdio，推荐）：

```powershell
claude mcp add forepaw2 -- "C:\Users\<你>\AppData\Local\Programs\Forepaw-2\Forepaw-2.exe" --mcp
```

Claude Code（HTTP）：

```powershell
claude mcp add --transport http forepaw2 http://127.0.0.1:27601/mcp --header "X-Forepaw2-Client: 1"
```

Cursor / 其他 MCP 客户端（`mcp.json`）：

```json
{
  "mcpServers": {
    "forepaw2": {
      "url": "http://127.0.0.1:27601/mcp",
      "headers": { "X-Forepaw2-Client": "1" }
    }
  }
}
```

Codex（`~/.codex/config.toml`）：

```toml
[mcp_servers.forepaw2]
command = "C:\\Users\\<你>\\AppData\\Local\\Programs\\Forepaw-2\\Forepaw-2.exe"
args = ["--mcp"]
```

## 事件名

行为状态机与 API 触发的事件会进入 `/v1/events` 日志（上限 80 条，最新在前，每条形如 `{"ts":1766800000000,"event":"..."}`），也用于驱动插件与 webhook：

| 事件 | 触发时机 |
| --- | --- |
| `click` | 鼠标左/右/中键按下 |
| `swat` | 挥爪（左键 / 右键 / 中键按下，或 `action: swat`） |
| `drag.start` / `drag.end` | 按住拖动开始 / 松开（毛线球滚出） |
| `roll` | 滚轮、快速甩动转晕，或 `action: roll` |
| `pet` | 摸头（热键 `Ctrl+Alt+F`、托盘菜单、`/v1/pet`、`action: pet`、MCP `forepaw2_action pet`） |
| `meow` | `action: meow`（滚轮与中键只发 `roll` / `click`+`swat`，同时播放喵叫音效） |
| `sleep` / `wake` | 进入打盹 / 醒来 |
| `action` | `TriggerAction` 触发的其他动作（`sit` `walk` `run` `drag` `stretch` `purr` `spin` 等） |
| `say` | `POST /v1/say`（日志中附带 `text` 字段） |
| `companion.thinking` `companion.working` `companion.done` `companion.error` `companion.idle` | 伴侣状态变化 |
| `coat.changed`（附 `coat` 字段） | 切换毛色（API 或托盘） |
| `plugins.reloaded` | 插件重载完成 |
| `pause` / `resume` | 暂停 / 恢复 |

v2 中插件产生的效果**不会**再次派发事件，也不会记录 `plugin.effect` 日志；每次 Tick 的插件效果预算（8 条）仍然生效。

## 兼容性提示

- 端口不固定：请先读 `server.json`（或 `GET /health` 扫 27601–27621），不要硬编码。
- 监听在 UI 线程之外顺序处理请求；如果 UI 线程卡住，API 会返回 `503 Forepaw-2 is busy`，稍后重试即可。
- `quit` 之后 `/v1/status`、`/mcp` 不可用；`server.json` 与端口都会释放。
- 代码示例中 `curl.exe -d` 未加 `-H "Content-Type: application/json"` 也能被 Forepaw-2 接受（服务端只解析 JSON 请求体）。