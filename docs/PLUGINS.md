# 插件（Plugins）

Forepaw-2 的插件是**声明式**的：一个文件夹 + 一个 `plugin.json`，用规则把「Forepaw-2 事件」映射成安全的内置效果（说话气泡 / 动作 / 音效）和可选的**回环 webhook** 通知。当前版本**不执行任何脚本**（`plugin.json` 里的 `script` 字段只会被记录并产生一条告警），因此安装一个插件不需要信任它的代码。

## 目录与加载

```
%LOCALAPPDATA%\Forepaw-2\plugins\
└── <id>\
    └── plugin.json
```

- 一级子目录名即插件 id（字母、数字、`_`、`-`，1–48 字符，不能以 `.` 或 `-` 开头）；`plugin.json` 内的 `"id"` 必须与文件夹同名（省略时默认取文件夹名，写了不一致会被跳过）；
- 目录按名字排序加载；`plugin.json` 读取上限 64 KB，每个插件最多 48 条规则；
- 解析失败的插件会被跳过并记入 `warnings`，不影响其他插件与程序运行；
- 修改后在托盘菜单「重新加载插件」或 `POST /v1/plugins/reload` 生效；
- 在托盘菜单里取消「启用插件」或 `POST /v1/config {"pluginsEnabled":false}` 后，所有插件规则与 webhook 都不再触发。

示例：[`examples/plugins/focus-buddy/plugin.json`](../examples/plugins/focus-buddy/plugin.json)。安装：把 `focus-buddy` 整个文件夹复制到 `%LOCALAPPDATA%\Forepaw-2\plugins\` 后重载。

## plugin.json 字段

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `id` | string | 必须等于文件夹名（缺失时默认文件夹名） |
| `name` | string | 显示名（默认 = id） |
| `version` | string | 版本号（默认 `1.0.0`，仅展示） |
| `description` | string | 一句话说明（仅展示） |
| `enabled` | bool | 是否启用（默认 `true`） |
| `webhook` | string | 可选。只接受 `http://127.0.0.1:<port>/<path>` 或 `http://localhost:<port>/<path>`，端口 1024–65535；其他地址会被忽略并产生告警 |
| `script` | string | 预留字段。当前版本不执行脚本；未开启 `allowPluginScripts` 时会产生告警。**即使开启，当前版本也不会运行脚本** |
| `rules` | array | 规则列表，见下 |

### 规则（rule）

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `on` | string | **必填**，要匹配的事件名（见下表，区分大小写，内部按小写归一化） |
| `state` | string | 可选，仅当当前伴侣状态等于该值时才匹配：`idle` `thinking` `working` `done` `error`。空 = 不限制 |
| `say` | string | 让猫猫冒气泡说这句话（建议 ≤ 40 汉字） |
| `saySec` | number | 气泡显示秒数（> 0 才生效，缺省用 3.0 秒） |
| `action` | string | 触发一个动作：`sit` `walk` `run` `swat` `drag` `roll` `sleep` `pet` `meow` `stretch` `purr` `spin`。**`pause` / `resume` / `quit` 等控制指令不允许**，会被清除；未知动作会被忽略（不会崩溃） |
| `actionSec` | number | 动作持续秒数（0/缺省 = 默认时长） |
| `sound` | string | `meow` / `purr` / `bell` 之一（仅在设置开启 `sounds` 时发声）：`meow` 轻软合成喵叫、`purr` 真实小猫呼噜录音、`bell` 肉垫「噗叽」轻拍音（对应左键版 `bell.wav`，右键为略低沉的 `bell_right.wav`；`bell` 文件名沿用历史兼容） |

规则必须至少保留一个效果（`say` / `action` / `sound`），否则整条被丢弃。一条规则可以同时有多个效果。

## 可用事件

| 事件 | 触发时机 |
| --- | --- |
| `click` | 鼠标左 / 右 / 中键按下 |
| `swat` | 挥爪动作开始 |
| `drag.start` / `drag.end` | 开始拖动 / 松开（毛线球滚出） |
| `roll` | 滚轮、快速甩动转晕或动作触发的翻滚 |
| `pet` | 摸头（热键 `Ctrl+Alt+F`、托盘菜单、`/v1/pet`、`action: pet`、MCP `forepaw2_action pet`） |
| `meow` | `action: meow` |
| `sleep` / `wake` | 打盹 / 醒来 |
| `action` | `TriggerAction` 触发的其他动作（`sit` `walk` `run` `drag` `stretch` `purr` `spin` 等） |
| `say` | 通过 `POST /v1/say` 说话（webhook 载荷附带 `text`） |
| `companion.thinking` `companion.working` `companion.done` `companion.error` `companion.idle` | AI 伴侣状态变化（`POST /v1/companion` 或 MCP `forepaw2_companion`） |
| `coat.changed` `plugins.reloaded` `pause` `resume` | 切换毛色 / 重载插件 / 暂停恢复（进入 `/v1/events` 日志；`coat.changed` 也参与插件匹配） |

> 与 v1 不同：v2 的 companion 状态是**持续保持**的，`done` / `error` 不会自动回到 `idle`，需要显式发送 `{"state":"idle"}`；`/v1/say` 也会派发 `say` 事件；`/v1/action` 触发的动作直接派发对应事件（`pet`/`meow`/`swat`/`roll`，其余为 `action`），不再同时派发 `action` + 动作名两条。

## 执行模型与限制

- 事件由 UI 线程直接调用 `App::DispatchEvents` 分发（API 请求在 UI 线程上执行，重放动画时在每帧 Tick 中分发鼠标交互事件）：
  1. 写入 `/v1/events` 日志（最多 80 条）；
  2. 若 `pluginsEnabled`：为启用的 webhook 插件在后台分离线程 POST 事件；随后按插件顺序收集匹配规则的效果并应用（气泡 / 动作 / 音效）。
- **效果预算**：每次 Tick 最多应用 8 条插件效果（预算随时间按 1 条/秒恢复，上限 8），防止“插件动作再次触发事件”的无限循环；
- 单次分发最多返回 16 条效果（按插件名顺序）；
- 插件产生的动作 / 气泡**不会**再次派发事件，也不会写入 `plugin.effect` 日志；
- 所有插件效果都不会修改配置、不会退出程序、不会触碰文件系统。

## Webhook

如果某个启用插件的 `webhook` 合法（回环地址），每次事件都会 POST JSON：

```json
{
  "event": "companion.done",
  "ts": 1766800000000,
  "companion": "done",
  "plugin": "focus-buddy"
}
```

（`say` 事件的载荷还会带 `"text"`。POST 由 `HttpLocalRequest` 发送，带 `X-Forepaw2-Client: 1` 与 `Connection: close`，超时 4 秒，在后台分离线程执行，不阻塞 UI。）

用途举例：本地运行的 Node / Python 小服务启动一个 `http://127.0.0.1:8787/forepaw2` 监听端点，收到 `companion.done` 后去发通知、记日志或联动智能家居。**非回环地址一律被拒绝**，避免把桌面事件发到外网。

## 完整示例

```json
{
  "id": "focus-buddy",
  "name": "专注小伙伴",
  "version": "1.0.0",
  "description": "示例插件：摸头时给你打气，AI 进入完成状态时冒爱心并转圈，报错时安慰你。",
  "rules": [
    { "on": "pet", "say": "摸摸头，加油写代码！", "saySec": 2.4, "sound": "purr" },
    { "on": "companion.done", "say": "太棒啦，又搞定一件事！", "saySec": 3.0, "action": "roll", "actionSec": 0.9 },
    { "on": "companion.error", "say": "没关系，深呼吸，我陪你一起看报错～", "saySec": 3.2, "sound": "meow" },
    { "on": "drag.end", "say": "毛线球滚走啦！", "saySec": 1.8 }
  ]
}
```

带状态过滤与 webhook 的例子：

```json
{
  "id": "my-watcher",
  "name": "My Watcher",
  "webhook": "http://127.0.0.1:8787/forepaw2",
  "rules": [
    { "on": "say", "say": "听到啦～", "saySec": 1.6 },
    { "on": "click", "say": "在呢在呢！", "saySec": 1.6, "sound": "bell" }
  ]
}
```

## 调试

```powershell
$h = "X-Forepaw2-Client: 1"; $b = "http://127.0.0.1:27601"
curl.exe -s -H $h "$b/v1/plugins"            # 查看已加载插件与 warnings
curl.exe -s -H $h -d '{}' "$b/v1/plugins/reload"
curl.exe -s -H $h "$b/v1/events"             # 查看事件流
curl.exe -s -H $h -d '{"action":"pet"}' "$b/v1/action"
```