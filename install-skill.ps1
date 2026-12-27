<#
.SYNOPSIS
  把 Forepaw-2 Skill 安装到本地 AI 客户端（Claude Code / Codex CLI），并打印 MCP 接入配置。

.DESCRIPTION
  Forepaw-2 既是桌面猫猫鼠标，也是一个可以接入 AI 的“桌面伴侣”：
    · Skill  —— skills\forepaw-2\SKILL.md，告诉 AI 何时以及如何调用 Forepaw-2（forepaw2_status / forepaw2_action / forepaw2_say / forepaw2_companion ...）
    · MCP    —— http://127.0.0.1:27601/mcp （Streamable HTTP，需请求头 X-Forepaw2-Client: 1）
                或 stdio 桥接："Forepaw-2.exe" --mcp
    · HTTP   —— /v1/action /v1/say /v1/companion /v1/config ...（任何语言都能直接调）

  本脚本做三件事：
    1) 把 SKILL.md 复制到 ~\.claude\skills\forepaw-2\ 与 ~\.codex\skills\forepaw-2\（已存在的同名文件会备份为 .bak）
    2) 生成 ~\.forepaw2\mcp-clients\ 下的 MCP 配置片段（claude-desktop.json / cursor.json / codex.toml）
    3) 在屏幕上打印可直接粘贴的配置

.PARAMETER Client
  all（默认，同时安装到 Claude Code 与 Codex）、claude、codex，或 none（只打印配置，不写文件）。

.PARAMETER PrintOnly
  只打印配置与安装位置，不写任何文件。

.PARAMETER Uninstall
  移除本脚本安装的 Skill 目录（~\.claude\skills\forepaw-2 与 ~\.codex\skills\forepaw-2）。

.PARAMETER Repo
  GitHub 仓库（脚本旁边找不到 SKILL.md 时会从该仓库 main 分支下载）。

.EXAMPLE
  pwsh -File .\install-skill.ps1

.EXAMPLE
  pwsh -File .\install-skill.ps1 -PrintOnly
#>
[CmdletBinding()]
param(
  [ValidateSet("claude", "codex", "all", "none")]
  [string]$Client = "all",
  [switch]$PrintOnly,
  [switch]$Uninstall,
  [string]$Repo = "2537885597/Forepaw-2"
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version 2.0

function Write-Step([string]$msg) { Write-Host "==> $msg" -ForegroundColor Cyan }

$claudeDir = Join-Path $HOME ".claude\skills\forepaw-2"
$codexDir = Join-Path $HOME ".codex\skills\forepaw-2"

if ($Uninstall) {
  foreach ($d in @($claudeDir, $codexDir)) {
    if (Test-Path -LiteralPath $d) { Remove-Item -Recurse -Force -LiteralPath $d; Write-Host "已移除 $d" }
  }
  Write-Host "Skill 已卸载。MCP 配置片段仍在 $(Join-Path $HOME '.forepaw2\mcp-clients')，可自行删除。"
  return
}

# ---------------------------------------------------------------------------
# Locate SKILL.md: bundled next to this script, or download from the repo
# ---------------------------------------------------------------------------
$scriptDir = $PSScriptRoot
if (-not $scriptDir) { $scriptDir = (Get-Location).Path }
$candidates = @(
  (Join-Path $scriptDir "skills\forepaw-2\SKILL.md"),
  (Join-Path $scriptDir "SKILL.md")
)
$skillText = $null
$skillSource = $null
foreach ($c in $candidates) {
  if (Test-Path -LiteralPath $c) { $skillText = Get-Content -LiteralPath $c -Raw -Encoding UTF8; $skillSource = $c; break }
}
if (-not $skillText) {
  $url = "https://raw.githubusercontent.com/$Repo/main/skills/forepaw-2/SKILL.md"
  Write-Step "本地未找到 SKILL.md，正在从 $url 下载"
  try {
    $skillText = (Invoke-WebRequest -Uri $url -UseBasicParsing -Headers @{ "User-Agent" = "forepaw2-skill-installer" }).Content
    $skillSource = $url
  } catch {
    throw "无法获取 SKILL.md：$($_.Exception.Message)"
  }
}
Write-Host "Skill 来源: $skillSource ($($skillText.Length) chars)"

# ---------------------------------------------------------------------------
# Locate Forepaw-2.exe for the stdio config snippet
# ---------------------------------------------------------------------------
$exeCandidates = @(
  (Join-Path (Split-Path -Parent $scriptDir) "Forepaw-2.exe"),
  (Join-Path $scriptDir "Forepaw-2.exe"),
  (Join-Path $env:LOCALAPPDATA "Programs\Forepaw-2\Forepaw-2.exe")
)
$exePath = $null
foreach ($c in $exeCandidates) {
  if ($c -and (Test-Path -LiteralPath $c)) { $exePath = (Resolve-Path -LiteralPath $c).Path; break }
}
if (-not $exePath) { $exePath = Join-Path $env:LOCALAPPDATA "Programs\Forepaw-2\Forepaw-2.exe" }
$exeJson = $exePath.Replace('\', '\\')
$exeToml = $exePath.Replace('\', '\\')

# ---------------------------------------------------------------------------
# Install SKILL.md
# ---------------------------------------------------------------------------
$targets = @()
if ($Client -eq "claude" -or $Client -eq "all") { $targets += $claudeDir }
if ($Client -eq "codex" -or $Client -eq "all") { $targets += $codexDir }

if (-not $PrintOnly) {
  foreach ($dir in $targets) {
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    $dst = Join-Path $dir "SKILL.md"
    if (Test-Path -LiteralPath $dst) { Copy-Item -LiteralPath $dst -Destination ($dst + ".bak") -Force }
    [IO.File]::WriteAllText($dst, $skillText, (New-Object Text.UTF8Encoding($false)))
    Write-Host "已安装 Skill: $dst" -ForegroundColor Green
  }

  # MCP client config snippets (never edits your existing client config automatically)
  $cfgDir = Join-Path $HOME ".forepaw2\mcp-clients"
  New-Item -ItemType Directory -Force -Path $cfgDir | Out-Null

  $httpJson = @"
{
  "mcpServers": {
    "forepaw2": {
      "url": "http://127.0.0.1:27601/mcp",
      "headers": { "X-Forepaw2-Client": "1" }
    }
  }
}
"@
  $stdioJson = @"
{
  "mcpServers": {
    "forepaw2": {
      "command": "$exeJson",
      "args": ["--mcp"]
    }
  }
}
"@
  $codexToml = @"
[mcp_servers.forepaw2]
command = "$exeToml"
args = ["--mcp"]
"@
  $utf8 = New-Object Text.UTF8Encoding($false)
  [IO.File]::WriteAllText((Join-Path $cfgDir "claude-desktop-http.json"), $httpJson, $utf8)
  [IO.File]::WriteAllText((Join-Path $cfgDir "cursor-http.json"), $httpJson, $utf8)
  [IO.File]::WriteAllText((Join-Path $cfgDir "claude-desktop-stdio.json"), $stdioJson, $utf8)
  [IO.File]::WriteAllText((Join-Path $cfgDir "codex-config.toml"), $codexToml, $utf8)
  Write-Host "已生成 MCP 配置片段: $cfgDir" -ForegroundColor Green
}

# ---------------------------------------------------------------------------
# Print copy-paste instructions
# ---------------------------------------------------------------------------
Write-Host ""
Write-Host "==================== Forepaw-2 × AI 接入 ====================" -ForegroundColor Cyan
Write-Host ""
Write-Host "1) Claude Code（推荐，Skill + stdio MCP）" -ForegroundColor Yellow
Write-Host "   Skill 已安装到 ~\.claude\skills\forepaw-2\SKILL.md；注册 MCP 只需一条命令："
Write-Host "     claude mcp add forepaw2 -- `"$exePath`" --mcp"
Write-Host "   或使用 HTTP 方式（需要 Forepaw-2 正在运行）："
Write-Host "     claude mcp add --transport http forepaw2 http://127.0.0.1:27601/mcp --header `"X-Forepaw2-Client: 1`""
Write-Host ""
Write-Host "2) Codex CLI" -ForegroundColor Yellow
Write-Host "   Skill 在 ~\.codex\skills\forepaw-2\SKILL.md；把下面内容追加到 ~\.codex\config.toml："
Write-Host '     [mcp_servers.forepaw2]'
Write-Host "     command = `"$exePath`""
Write-Host '     args = ["--mcp"]'
Write-Host ""
Write-Host "3) Cursor / Claude Desktop / 其他支持 MCP 的客户端（Streamable HTTP）" -ForegroundColor Yellow
Write-Host "   配置（Cursor 写到 ~\.cursor\mcp.json，Claude Desktop 合并进 claude_desktop_config.json）："
Write-Host '     {'
Write-Host '       "mcpServers": {'
Write-Host '         "forepaw2": {'
Write-Host '           "url": "http://127.0.0.1:27601/mcp",'
Write-Host '           "headers": { "X-Forepaw2-Client": "1" }'
Write-Host '         }'
Write-Host '       }'
Write-Host '     }'
Write-Host ""
Write-Host "4) 任意语言 / Agent 框架（HTTP）" -ForegroundColor Yellow
Write-Host '   curl -H "X-Forepaw2-Client: 1" http://127.0.0.1:27601/v1/status'
Write-Host '   curl -H "X-Forepaw2-Client: 1" -d ''{"action":"roll"}'' http://127.0.0.1:27601/v1/action'
Write-Host '   curl -H "X-Forepaw2-Client: 1" -d ''{"text":"我写完啦"}'' http://127.0.0.1:27601/v1/say'
Write-Host ""
Write-Host "提示：请求头 X-Forepaw2-Client: 1 用于防止网页跨站调用；服务只监听 127.0.0.1。" -ForegroundColor DarkGray
Write-Host "详细工具列表见 $exePath 同目录的 docs\API_MCP.md（或仓库 docs/API_MCP.md）。" -ForegroundColor DarkGray