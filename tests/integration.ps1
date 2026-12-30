<#
.SYNOPSIS
  Forepaw-2 集成测试：以 --headless --no-pointer 模式启动应用，验证 HTTP API、MCP、stdio 桥接、插件与优雅退出。

.DESCRIPTION
  不触碰系统光标、不装托盘/热键/原始输入，所有状态写入独立的临时数据目录。
  用法：pwsh -File tests\integration.ps1 [-Exe <Forepaw-2.exe>] [-KeepData]
#>
[CmdletBinding()]
param(
  [string]$Exe = "",
  [switch]$KeepData
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version 2.0

$root = Split-Path -Parent $PSScriptRoot
if (-not $Exe) { $Exe = Join-Path $root "dist\Forepaw-2.exe" }
if (-not (Test-Path -LiteralPath $Exe)) { throw "Forepaw-2.exe not found: $Exe (run build.ps1 first)" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path

$tmp = Join-Path ([IO.Path]::GetTempPath()) ("forepaw2_it_" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
New-Item -ItemType Directory -Force -Path $tmp | Out-Null

$script:passed = 0
$script:failed = 0
function Check([bool]$cond, [string]$name) {
  if ($cond) { $script:passed++; Write-Host "  [PASS] $name" -ForegroundColor DarkGreen }
  else { $script:failed++; Write-Host "  [FAIL] $name" -ForegroundColor Red }
}

$utf8 = New-Object System.Text.UTF8Encoding($false)
$respFile = Join-Path $tmp "_resp.txt"
$bodyFile = Join-Path $tmp "_body.json"

function Api {
  param([string]$Method, [int]$Port, [string]$Path, [string]$Body = $null, [bool]$Header = $true)
  $a = @("-s", "-o", $respFile, "-w", "%{http_code}", "-X", $Method, "--max-time", "8")
  if ($Header) { $a += @("-H", "X-Forepaw2-Client: 1") }
  if ($null -ne $Body) {
    [IO.File]::WriteAllText($bodyFile, $Body, $utf8)
    $a += @("--data-binary", "@$bodyFile")
  }
  $a += "http://127.0.0.1:$Port$Path"
  $code = & curl.exe @a
  $text = ""
  if (Test-Path -LiteralPath $respFile) { $text = [IO.File]::ReadAllText($respFile, [Text.Encoding]::UTF8) }
  $json = $null
  if ($text) { try { $json = $text | ConvertFrom-Json } catch { } }
  return [pscustomobject]@{ Status = [int]$code; Text = $text; Json = $json }
}

$proc = $null
try {
  Write-Host "==> Launching headless instance (data dir: $tmp)"
  $proc = Start-Process -FilePath $Exe -ArgumentList @("--no-pointer", "--headless", "--silent", "--data-dir", $tmp) -PassThru
  $serverJson = Join-Path $tmp "server.json"
  $deadline = (Get-Date).AddSeconds(8)
  while (-not (Test-Path -LiteralPath $serverJson) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 100 }
  if (-not (Test-Path -LiteralPath $serverJson)) { throw "server.json was not created within 8s (app exited: $($proc.HasExited))" }
  $port = [int](Get-Content -LiteralPath $serverJson -Raw | ConvertFrom-Json).port
  Check ($port -ge 27601 -and $port -le 27621) "server.json port in range ($port)"

  # ---- health & auth --------------------------------------------------------
  $r = Api GET $port "/health" $null $false
  Check ($r.Status -eq 200 -and $r.Json.name -eq "Forepaw-2") "/health answers without header"
  $r = Api GET $port "/v1/status" $null $false
  Check ($r.Status -eq 403) "/v1/status without X-Forepaw2-Client is 403"
  $r = Api POST $port "/mcp" '{"jsonrpc":"2.0","id":1,"method":"ping"}' $false
  Check ($r.Status -eq 403) "/mcp without header is 403"

  # ---- status ---------------------------------------------------------------
  $r = Api GET $port "/v1/status"
  Check ($r.Status -eq 200 -and $r.Json.ok -eq $true) "/v1/status ok"
  Check ($r.Json.name -eq "Forepaw-2" -and $r.Json.version -eq "1.0.0") "status name/version"
  Check ($r.Json.coat -eq "black" -and $r.Json.coatName -match "黑") "default coat black (黑英短)"
  Check ($r.Json.cursorColor -eq "black") "default cursor dot colour is black"
  # Default sound files generated at startup: real purr recording embedded as RCDATA 104,
  # soft paw-pad "puji" clicks for left (bell.wav) and right (bell_right.wav) paw, synthesized mew.
  $purrWav = Get-Item -LiteralPath (Join-Path $tmp "sounds\purr.wav") -ErrorAction SilentlyContinue
  $bellWav = Get-Item -LiteralPath (Join-Path $tmp "sounds\bell.wav") -ErrorAction SilentlyContinue
  $bellRightWav = Get-Item -LiteralPath (Join-Path $tmp "sounds\bell_right.wav") -ErrorAction SilentlyContinue
  $meowWav = Get-Item -LiteralPath (Join-Path $tmp "sounds\meow.wav") -ErrorAction SilentlyContinue
  Check ($purrWav -and $purrWav.Length -gt 90000) "default purr.wav is the embedded real purr recording ($($purrWav.Length) bytes)"
  Check ($bellWav -and $bellWav.Length -gt 8000 -and $bellWav.Length -lt 16000) "default bell.wav is the soft left-paw puji ($($bellWav.Length) bytes)"
  Check ($bellRightWav -and $bellRightWav.Length -gt 8000 -and $bellRightWav.Length -lt 16000) "default bell_right.wav is the deeper right-paw puji ($($bellRightWav.Length) bytes)"
  if ($bellWav -and $bellRightWav) {
    $same = [Linq.Enumerable]::SequenceEqual([byte[]][IO.File]::ReadAllBytes($bellWav.FullName), [byte[]][IO.File]::ReadAllBytes($bellRightWav.FullName))
    Check (-not $same -and $bellRightWav.Length -gt $bellWav.Length) "left and right paw taps are different (right slightly deeper/longer)"
  }
  Check ($meowWav -and $meowWav.Length -gt 15000) "default meow.wav generated ($($meowWav.Length) bytes)"
  Check ($r.Json.cursorEnabled -eq $false -and $r.Json.cursorReplaced -eq $false) "--no-pointer/--headless keeps cursor untouched"
  Check ($r.Json.api -match "127\.0\.0\.1:$port" -and $r.Json.mcp -match "--mcp") "status advertises api & mcp"
  Check ($r.Json.config.coat -eq "black" -and $r.Json.config.size -eq "m" -and $r.Json.config.replaceCursor -eq $true) "default config values"
  Check ($r.Json.config.sounds -eq $false -and $r.Json.config.sleepAfterSec -eq 4) "default sounds off, sleepAfterSec 4"

  # ---- actions --------------------------------------------------------------
  $r = Api POST $port "/v1/action" '{"action":"roll"}'
  Check ($r.Status -eq 200 -and $r.Json.ok -eq $true -and $r.Json.anim -eq "roll") "/v1/action roll"
  Start-Sleep -Milliseconds 120
  $s = (Api GET $port "/v1/status").Json
  Check ($s.anim -eq "roll") "status anim reflects roll while playing"
  $r = Api POST $port "/v1/action" '{"action":"sleep","duration":5}'
  Check ($r.Status -eq 200 -and $r.Json.anim -eq "sleep") "/v1/action sleep hold"
  Start-Sleep -Milliseconds 120
  $s = (Api GET $port "/v1/status").Json
  Check ($s.anim -eq "sleep") "status anim reflects held sleep"
  $r = Api POST $port "/v1/action" '{"action":"sit","duration":0.3}'
  Check ($r.Status -eq 200 -and $r.Json.anim -eq "sit") "/v1/action sit with duration"
  Start-Sleep -Milliseconds 650
  $s = (Api GET $port "/v1/status").Json
  Check ($s.anim -ne "sleep" -and $s.anim -ne "sit") "hold pose expires back to natural behaviour"
  $r = Api POST $port "/v1/action" '{"action":"dance"}'
  Check ($r.Status -eq 400 -and $r.Json.ok -eq $false -and $r.Json.error -match "unknown action") "unknown action rejected"
  $r = Api POST $port "/v1/action" 'not-json'
  Check ($r.Status -eq 400) "malformed JSON body rejected"
  $r = Api POST $port "/v1/action" '{"action":"pause"}'
  Check ($r.Status -eq 200 -and $r.Json.paused -eq $true) "action pause works"
  $r = Api POST $port "/v1/action" '{"action":"resume"}'
  Check ($r.Status -eq 200 -and $r.Json.paused -eq $false) "action resume works"

  # ---- companion --------------------------------------------------------------
  $r = Api POST $port "/v1/companion" '{"state":"thinking","text":"让我想想"}'
  Check ($r.Status -eq 200 -and $r.Json.companion -eq "thinking" -and $r.Json.anim -eq "sit" -and $r.Json.bubble -eq "让我想想") "/v1/companion thinking (sit + bubble)"
  Start-Sleep -Milliseconds 150
  $s = (Api GET $port "/v1/status").Json
  Check ($s.companion -eq "thinking" -and $s.anim -eq "sit" -and $s.bubble -eq "让我想想") "status reflects thinking"
  $r = Api POST $port "/v1/companion" '{"state":"working"}'
  Check ($r.Status -eq 200 -and $r.Json.companion -eq "working" -and $r.Json.anim -eq "walk") "/v1/companion working (walk in place)"
  Start-Sleep -Milliseconds 120
  $s = (Api GET $port "/v1/status").Json
  Check ($s.anim -eq "walk" -and $s.companion -eq "working") "status anim walk while working"
  $r = Api POST $port "/v1/companion" '{"state":"error"}'
  Check ($r.Status -eq 200 -and $r.Json.anim -eq "lieDown" -and $r.Json.bubble -eq "呜…出错了") "/v1/companion error (lieDown + default bubble)"
  $r = Api POST $port "/v1/companion" '{"state":"done"}'
  Check ($r.Status -eq 200 -and $r.Json.anim -eq "pet" -and $r.Json.bubble -eq "搞定啦！") "/v1/companion done (purr + default bubble)"
  $r = Api POST $port "/v1/companion" '{"state":"flying"}'
  Check ($r.Status -eq 400 -and $r.Json.error -match "idle") "invalid companion state rejected"
  $r = Api POST $port "/v1/companion" '{"state":"idle"}'
  Check ($r.Status -eq 200 -and $r.Json.companion -eq "idle" -and $r.Json.bubble -eq "") "/v1/companion idle clears bubble"
  $r = Api POST $port "/v1/pet" '{}'
  Check ($r.Status -eq 200 -and $r.Json.anim -eq "pet" -and $r.Json.bubble -match "呼噜") "/v1/pet purrs"
  $r = Api GET $port "/v1/nope"
  Check ($r.Status -eq 404) "unknown route is 404"

  # ---- say ------------------------------------------------------------------
  $r = Api POST $port "/v1/say" '{"text":"你好呀，我是前前","duration":4}'
  Check ($r.Status -eq 200 -and $r.Json.ok -eq $true -and $r.Json.bubble -eq "你好呀，我是前前") "/v1/say utf-8 text"
  Start-Sleep -Milliseconds 150
  $s = (Api GET $port "/v1/status").Json
  Check ($s.bubble -eq "你好呀，我是前前") "status bubble reflects say"
  $r = Api POST $port "/v1/say" '{"text":"   "}'
  Check ($r.Status -eq 400) "empty say rejected"

  # ---- coats ----------------------------------------------------------------
  $r = Api GET $port "/v1/coats"
  $coatIds = @($r.Json.coats | ForEach-Object { $_.id })
  Check ($r.Status -eq 200 -and $r.Json.coats.Count -eq 2 -and $coatIds -contains "black" -and $coatIds -contains "orange") "/v1/coats lists black + orange"
  $r = Api POST $port "/v1/coats/select" '{"id":"orange"}'
  Check ($r.Status -eq 200 -and $r.Json.coat -eq "orange" -and $r.Json.coatName -match "橘") "/v1/coats/select orange"
  $s = (Api GET $port "/v1/status").Json
  Check ($s.coat -eq "orange" -and $s.config.coat -eq "orange") "status reflects orange coat"
  Check ($s.cursorColor -eq "orange") "orange coat turns the cursor dot orange"
  $r = Api POST $port "/v1/coats/select" '{"id":"nope"}'
  Check ($r.Status -eq 400 -and $r.Json.error -match "unknown coat") "unknown coat rejected"

  # ---- config ---------------------------------------------------------------
  $r = Api GET $port "/v1/config"
  Check ($r.Status -eq 200 -and $r.Json.ok -eq $true -and $r.Json.config.size -eq "m") "GET /v1/config"
  $r = Api POST $port "/v1/config" '{"size":"xl","sounds":true,"sleepAfterSec":12}'
  Check ($r.Status -eq 200 -and $r.Json.config.size -eq "xl" -and $r.Json.config.sounds -eq $true -and $r.Json.config.sleepAfterSec -eq 12) "/v1/config partial update"
  $s = (Api GET $port "/v1/status").Json
  Check ($s.size -eq "xl" -and $s.sizePx -eq 150 -and $s.sleepAfterSec -eq 12 -and $s.config.sounds -eq $true) "status reflects config changes"
  $r = Api POST $port "/v1/config" '{"size":"giant"}'
  Check ($r.Status -eq 400 -and $r.Json.error -match "s, m, l or xl") "invalid size rejected"
  $r = Api POST $port "/v1/config" '{"sounds":"yes"}'
  Check ($r.Status -eq 400 -and $r.Json.error -match "boolean") "non-boolean rejected"
  $r = Api POST $port "/v1/config" '{"sleepAfterSec":9999}'
  Check ($r.Status -eq 400 -and $r.Json.error -match "3 and 600") "sleepAfterSec out of range rejected"
  $r = Api POST $port "/v1/config" '{"bogus":1}'
  Check ($r.Status -eq 400 -and $r.Json.error -match "unknown config key") "unknown config key rejected"
  $r = Api POST $port "/v1/config" '{"coat":"black","size":"m","sounds":false,"sleepAfterSec":8}'
  Check ($r.Status -eq 200 -and $r.Json.config.coat -eq "black" -and $r.Json.config.size -eq "m") "config can switch coat too"
  $s = (Api GET $port "/v1/status").Json
  Check ($s.cursorColor -eq "black") "switching back to black coat restores the black cursor dot"
  $saved = Get-Content -LiteralPath (Join-Path $tmp "config.json") -Raw | ConvertFrom-Json
  Check ($saved.coat -eq "black" -and $saved.size -eq "m" -and $saved.sleepAfterSec -eq 8) "config persisted to disk"
  $r = Api POST $port "/v1/config" '{"replaceCursor":false}'
  Check ($r.Status -eq 200 -and $r.Json.config.replaceCursor -eq $false) "replaceCursor toggle via config"
  $r = Api POST $port "/v1/config" '{"replaceCursor":true,"sounds":false}'
  Check ($r.Status -eq 200) "restore defaults for later steps"

  # ---- pause / events ---------------------------------------------------------
  $r = Api POST $port "/v1/pause" '{"paused":true}'
  Check ($r.Status -eq 200 -and $r.Json.paused -eq $true) "/v1/pause true"
  $s = (Api GET $port "/v1/status").Json
  Check ($s.paused -eq $true) "status paused"
  $r = Api POST $port "/v1/resume" '{}'
  Check ($r.Status -eq 200 -and $r.Json.paused -eq $false) "/v1/resume"
  $r = Api GET $port "/v1/events"
  $names = @($r.Json.events | ForEach-Object { $_.event })
  Check ($names -contains "coat.changed" -and $names -contains "pause" -and $names -contains "resume") "/v1/events records coat.changed/pause/resume"
  Check ($names -contains "companion.thinking" -and $names -contains "companion.done" -and $names -contains "say") "/v1/events records companion/say"
  Check ($r.Json.events.Count -le 80 -and $r.Json.events.Count -gt 0) "event log bounded"

  # ---- plugins & event pipeline ------------------------------------------------
  $pluginDir = Join-Path $tmp "plugins\it-plugin"
  New-Item -ItemType Directory -Force -Path $pluginDir | Out-Null
  $pluginJson = @'
{"id":"it-plugin","name":"IT Plugin","rules":[
  {"on":"pet","say":"插件生效啦","saySec":2.0},
  {"on":"companion.done","say":"搞定啦","action":"roll","actionSec":0.4}
]}
'@
  [IO.File]::WriteAllText((Join-Path $pluginDir "plugin.json"), $pluginJson, $utf8)
  $r = Api POST $port "/v1/plugins/reload" '{}'
  Check ($r.Status -eq 200 -and $r.Json.plugins.Count -eq 1) "/v1/plugins/reload picks up new plugin"
  $r = Api GET $port "/v1/plugins"
  Check ($r.Status -eq 200 -and @($r.Json.plugins | Where-Object { $_.id -eq "it-plugin" }).Count -eq 1 -and $r.Json.warnings.Count -eq 0) "custom plugin loaded from data dir"
  $r = Api POST $port "/v1/action" '{"action":"pet"}'
  Check ($r.Status -eq 200) "pet action accepted"
  Start-Sleep -Milliseconds 250
  $s = (Api GET $port "/v1/status").Json
  Check ($s.bubble -eq "插件生效啦") "plugin rule fired on pet (bubble)"
  $r = Api POST $port "/v1/companion" '{"state":"done","text":"完成啦"}'
  Start-Sleep -Milliseconds 250
  $s = (Api GET $port "/v1/status").Json
  Check ($s.anim -eq "roll" -and $s.bubble -eq "搞定啦" -and $s.companion -eq "done") "plugin rule fired on companion.done (say + roll)"
  $r = Api POST $port "/v1/companion" '{"state":"idle"}'
  Check ($r.Status -eq 200) "companion back to idle"
  $r = Api POST $port "/v1/config" '{"pluginsEnabled":false}'
  $r = Api POST $port "/v1/action" '{"action":"pet"}'
  Start-Sleep -Milliseconds 250
  $s = (Api GET $port "/v1/status").Json
  Check ($s.bubble -match "呼噜") "disabling plugins stops plugin rules"
  $r = Api POST $port "/v1/config" '{"pluginsEnabled":true}'
  Check ($r.Status -eq 200 -and $r.Json.config.pluginsEnabled -eq $true) "plugins re-enabled"

  # ---- MCP over HTTP ----------------------------------------------------------
  $r = Api POST $port "/mcp" '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-03-26"}}'
  Check ($r.Status -eq 200 -and $r.Json.result.protocolVersion -eq "2025-03-26") "MCP initialize"
  Check ($r.Json.result.serverInfo.name -eq "forepaw-2") "MCP serverInfo.name == forepaw-2"
  $r = Api POST $port "/mcp" '{"jsonrpc":"2.0","id":2,"method":"tools/list"}'
  $toolNames = @($r.Json.result.tools | ForEach-Object { $_.name })
  Check ($toolNames.Count -eq 8) "MCP tools/list returns 8 tools"
  foreach ($t in @("forepaw2_status", "forepaw2_action", "forepaw2_say", "forepaw2_companion", "forepaw2_coat", "forepaw2_coats", "forepaw2_config", "forepaw2_pause")) {
    Check ($toolNames -contains $t) "MCP tool present: $t"
  }
  $r = Api POST $port "/mcp" '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"forepaw2_action","arguments":{"action":"meow"}}}'
  Check ($r.Status -eq 200 -and $r.Json.result.isError -eq $false -and $r.Json.result.structuredContent.ok -eq $true) "MCP tools/call forepaw2_action meow"
  $r = Api POST $port "/mcp" '{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"forepaw2_coat","arguments":{"id":"orange"}}}'
  Check ($r.Json.result.isError -eq $false -and $r.Json.result.structuredContent.coat -eq "orange") "MCP tools/call forepaw2_coat orange"
  $r = Api POST $port "/mcp" '{"jsonrpc":"2.0","id":5,"method":"tools/call","params":{"name":"forepaw2_config","arguments":{"size":"l"}}}'
  Check ($r.Json.result.isError -eq $false) "MCP tools/call forepaw2_config size=l"
  $r = Api POST $port "/mcp" '{"jsonrpc":"2.0","id":6,"method":"tools/call","params":{"name":"forepaw2_say","arguments":{"text":"来自 MCP 的问候","duration":3}}}'
  Check ($r.Json.result.isError -eq $false -and $r.Json.result.structuredContent.bubble -eq "来自 MCP 的问候") "MCP tools/call forepaw2_say"
  $s = (Api GET $port "/v1/status").Json
  Check ($s.coat -eq "orange" -and $s.size -eq "l") "MCP calls reached the running app"
  Check ($s.cursorColor -eq "orange") "MCP coat change also recolours the cursor dot"
  $r = Api POST $port "/mcp" '{"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"forepaw2_nope","arguments":{}}}'
  Check ($r.Json.error.code -eq -32602) "MCP unknown tool -> JSON-RPC error -32602"
  $r = Api POST $port "/mcp" '{"jsonrpc":"2.0","method":"notifications/initialized"}'
  Check ($r.Status -eq 202) "MCP notification -> 202"
  $r = Api POST $port "/mcp" '{broken json'
  Check ($r.Status -eq 400 -and $r.Json.error.code -eq -32700) "MCP parse error -> -32700"
  $r = Api POST $port "/mcp" '{"jsonrpc":"2.0","id":8,"method":"bogus/method"}'
  Check ($r.Json.error.code -eq -32601) "MCP unknown method -> -32601"
  $r = Api GET $port "/mcp"
  Check ($r.Status -eq 405) "GET /mcp -> 405"
  $r = Api POST $port "/mcp" '[{"jsonrpc":"2.0","id":10,"method":"ping"},{"jsonrpc":"2.0","method":"notifications/x"}]'
  Check ($r.Status -eq 200 -and $r.Json.Count -eq 1 -and $r.Json[0].id -eq 10) "MCP batch drops notifications"

  # ---- stdio bridge -------------------------------------------------------------
  Write-Host "  -- testing Forepaw-2.exe --mcp stdio bridge"
  $psi = New-Object System.Diagnostics.ProcessStartInfo
  $psi.FileName = $Exe
  $psi.Arguments = "--mcp"
  $psi.UseShellExecute = $false
  $psi.RedirectStandardInput = $true
  $psi.RedirectStandardOutput = $true
  $psi.RedirectStandardError = $true
  $psi.CreateNoWindow = $true
  $psi.EnvironmentVariables["FOREPAW2_DATA_DIR"] = $tmp
  $bridge = [System.Diagnostics.Process]::Start($psi)
  $lines = @(
    '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-03-26"}}'
    '{"jsonrpc":"2.0","method":"notifications/initialized"}'
    '{"jsonrpc":"2.0","id":2,"method":"tools/list"}'
    '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"forepaw2_status","arguments":{}}}'
    '{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"forepaw2_coats","arguments":{}}}'
  )
  foreach ($l in $lines) { $bridge.StandardInput.WriteLine($l) }
  $bridge.StandardInput.Close()
  $stdout = $bridge.StandardOutput.ReadToEnd()
  $bridge.WaitForExit(6000) | Out-Null
  if (-not $bridge.HasExited) { try { $bridge.Kill() } catch { } }
  $outLines = @($stdout -split "`r?`n" | Where-Object { $_.Trim() })
  Check ($outLines.Count -eq 4) "stdio bridge produced 4 responses (got $($outLines.Count))"
  $b1 = $null; $b2 = $null; $b3 = $null; $b4 = $null
  if ($outLines.Count -ge 1) { try { $b1 = $outLines[0] | ConvertFrom-Json } catch { } }
  if ($outLines.Count -ge 2) { try { $b2 = $outLines[1] | ConvertFrom-Json } catch { } }
  if ($outLines.Count -ge 3) { try { $b3 = $outLines[2] | ConvertFrom-Json } catch { } }
  if ($outLines.Count -ge 4) { try { $b4 = $outLines[3] | ConvertFrom-Json } catch { } }
  Check ($b1 -and $b1.id -eq 1 -and $b1.result.serverInfo.name -eq "forepaw-2") "stdio initialize forwarded to live app"
  Check ($b2 -and $b2.id -eq 2 -and @($b2.result.tools).Count -eq 8) "stdio tools/list forwarded to live app"
  Check ($b3 -and $b3.id -eq 3 -and $b3.result.isError -eq $false) "stdio tools/call status forwarded to live app"
  Check ($b4 -and $b4.id -eq 4 -and @($b4.result.structuredContent.coats).Count -eq 2) "stdio tools/call coats forwarded to live app"

  # ---- quit & cleanup -------------------------------------------------------------
  $r = Api POST $port "/v1/action" '{"action":"quit"}'
  Check ($r.Status -eq 200 -and $r.Json.ok -eq $true) "/v1/action quit"
  $exited = $proc.WaitForExit(5000)
  Check $exited "process exits after quit"
  Check (-not (Test-Path -LiteralPath $serverJson)) "server.json removed on shutdown"
  $after = Api GET $port "/health" $null $false
  Check ($after.Status -eq 0) "port is closed after exit"
} finally {
  if ($proc -and -not $proc.HasExited) { try { $proc.Kill() } catch { } }
  if (-not $KeepData) { Remove-Item -Recurse -Force -LiteralPath $tmp -ErrorAction SilentlyContinue }
  else { Write-Host "  data kept at: $tmp" }
}

Write-Host ""
Write-Host ("Integration result: {0} passed, {1} failed" -f $script:passed, $script:failed) -ForegroundColor $(if ($script:failed -eq 0) { "Green" } else { "Red" })
if ($script:failed -ne 0) { exit 1 }
exit 0