<#
.SYNOPSIS
  Forepaw-2 PowerShell 安装器：从 GitHub Release 下载 Forepaw-2-Setup.exe，校验 SHA256 后静默安装。

.DESCRIPTION
  两种使用方式：
    1) 在线安装（默认）：下载最新（或指定）Release 的 Forepaw-2-Setup.exe 与 SHA256SUMS.txt，
       校验通过后静默安装到 %LOCALAPPDATA%\Programs\Forepaw-2（无需管理员权限）。
    2) 本地安装：-FromZip <Forepaw-2-Windows-x64.zip> 直接把便携包解压到安装目录，
       不联网、不写注册表，适合离线环境（可配合 -NoLaunch）。

  卸载：运行安装目录下的 Uninstall.exe，或在“设置 → 应用”中卸载 Forepaw-2；
        也可执行：& "$env:LOCALAPPDATA\Programs\Forepaw-2\Uninstall.exe" --silent

.PARAMETER Version
  Release 标签，例如 v1.0.0；默认 latest。

.PARAMETER FromZip
  本地 Forepaw-2-Windows-x64.zip 路径（跳过下载与 Setup，直接解压）。

.PARAMETER Dir
  安装目录，默认 %LOCALAPPDATA%\Programs\Forepaw-2。

.PARAMETER NoLaunch
  安装完成后不自动启动 Forepaw-2。

.PARAMETER Repo
  GitHub 仓库，默认 2537885597/Forepaw-2。

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\install.ps1

.EXAMPLE
  pwsh -File .\install.ps1 -Version v1.0.0 -NoLaunch

.EXAMPLE
  pwsh -File .\install.ps1 -FromZip .\dist\Forepaw-2-Windows-x64.zip
#>
[CmdletBinding()]
param(
  [string]$Version = "latest",
  [string]$FromZip = "",
  [string]$Dir = "",
  [switch]$NoLaunch,
  [string]$Repo = "2537885597/Forepaw-2"
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version 2.0

try { [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12 } catch { }

function Write-Step([string]$msg) { Write-Host "==> $msg" -ForegroundColor Cyan }
function Write-Ok([string]$msg) { Write-Host "    $msg" -ForegroundColor Green }

if (-not $Dir) { $Dir = Join-Path $env:LOCALAPPDATA "Programs\Forepaw-2" }
$Dir = $Dir.TrimEnd('\')

function Start-Forepaw-2 {
  $exe = Join-Path $Dir "Forepaw-2.exe"
  if (Test-Path -LiteralPath $exe) {
    Start-Process -FilePath $exe -WorkingDirectory $Dir | Out-Null
    Write-Ok "已启动 Forepaw-2，猫猫“前前”正在屏幕右下角的托盘里看着你。"
  }
}

function Show-NextSteps {
  Write-Host ""
  Write-Host "安装目录 : $Dir" -ForegroundColor DarkGray
  Write-Host "本地 API : http://127.0.0.1:27601/v1/status   (请求头 X-Forepaw2-Client: 1)" -ForegroundColor DarkGray
  Write-Host "MCP 端点 : http://127.0.0.1:27601/mcp  |  stdio: `"$Dir\Forepaw-2.exe`" --mcp" -ForegroundColor DarkGray
  Write-Host "接入 AI  : .\install-skill.ps1   （把 Forepaw-2 Skill 装进 Claude Code / Codex，并打印 MCP 配置）" -ForegroundColor DarkGray
  Write-Host "卸载     : 设置 → 应用 → Forepaw-2，或运行 `"$Dir\Uninstall.exe`"" -ForegroundColor DarkGray
}

# ---------------------------------------------------------------------------
# Mode 1: portable zip
# ---------------------------------------------------------------------------
if ($FromZip) {
  if (-not (Test-Path -LiteralPath $FromZip)) { throw "找不到本地安装包：$FromZip" }
  Write-Step "从本地压缩包安装：$FromZip"
  New-Item -ItemType Directory -Force -Path $Dir | Out-Null
  $running = Get-Process -Name Forepaw-2 -ErrorAction SilentlyContinue
  if ($running) {
    $exe = Join-Path $Dir "Forepaw-2.exe"
    if (Test-Path -LiteralPath $exe) { & $exe --quit --no-dialog | Out-Null; Start-Sleep -Milliseconds 800 }
  }
  Expand-Archive -LiteralPath $FromZip -DestinationPath $Dir -Force
  if (-not (Test-Path -LiteralPath (Join-Path $Dir "Forepaw-2.exe"))) { throw "压缩包里没有 Forepaw-2.exe，请确认下载的是 Forepaw-2-Windows-x64.zip" }
  Write-Ok "已解压到 $Dir"
  if (-not $NoLaunch) { Start-Forepaw-2 }
  Show-NextSteps
  return
}

# ---------------------------------------------------------------------------
# Mode 2: download from GitHub Releases
# ---------------------------------------------------------------------------
$headers = @{ "User-Agent" = "forepaw2-installer"; "Accept" = "application/vnd.github+json" }
if ($Version -eq "latest") {
  $apiUrl = "https://api.github.com/repos/$Repo/releases/latest"
} else {
  $tag = $Version
  if (-not $tag.StartsWith("v")) { $tag = "v$tag" }
  $apiUrl = "https://api.github.com/repos/$Repo/releases/tags/$tag"
}
Write-Step "获取 Release 信息：$apiUrl"
$release = $null
try {
  $release = Invoke-RestMethod -Uri $apiUrl -Headers $headers -UseBasicParsing
} catch {
  throw "无法访问 GitHub Release（$($_.Exception.Message)）。可以改用本地安装：-FromZip <Forepaw-2-Windows-x64.zip>，或从仓库 Actions 产物下载。"
}
$setupAsset = $release.assets | Where-Object { $_.name -eq "Forepaw-2-Setup.exe" } | Select-Object -First 1
$sumsAsset = $release.assets | Where-Object { $_.name -eq "SHA256SUMS.txt" } | Select-Object -First 1
if (-not $setupAsset) { throw "Release $($release.tag_name) 中没有 Forepaw-2-Setup.exe" }
if (-not $sumsAsset) { throw "Release $($release.tag_name) 中没有 SHA256SUMS.txt，无法校验完整性" }

$work = Join-Path ([IO.Path]::GetTempPath()) ("forepaw2_dl_" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
New-Item -ItemType Directory -Force -Path $work | Out-Null
$setupPath = Join-Path $work "Forepaw-2-Setup.exe"
$sumsPath = Join-Path $work "SHA256SUMS.txt"
try {
  Write-Step "下载 SHA256SUMS.txt 与 Forepaw-2-Setup.exe（$($release.tag_name)）"
  Invoke-WebRequest -Uri $sumsAsset.browser_download_url -OutFile $sumsPath -UseBasicParsing -Headers @{ "User-Agent" = "forepaw2-installer" }
  $sw = [Diagnostics.Stopwatch]::StartNew()
  $client = New-Object Net.WebClient
  $client.Headers.Add("User-Agent", "forepaw2-installer")
  $client.DownloadFile($setupAsset.browser_download_url, $setupPath)
  $sw.Stop()

  $expected = $null
  foreach ($line in Get-Content -LiteralPath $sumsPath) {
    if ($line -match '^([0-9a-fA-F]{64})\s+\*?Forepaw-2-Setup\.exe\s*$') { $expected = $Matches[1].ToLower() }
  }
  if (-not $expected) { throw "SHA256SUMS.txt 中没有 Forepaw-2-Setup.exe 的校验值" }
  $actual = (Get-FileHash -LiteralPath $setupPath -Algorithm SHA256).Hash.ToLower()
  if ($actual -ne $expected) {
    throw "SHA256 校验失败！期望 $expected，实际 $actual。安装已中止。"
  }
  Write-Ok ("SHA256 校验通过 ({0:N1} MB, {1:N1}s)" -f ((Get-Item $setupPath).Length / 1MB), $sw.Elapsed.TotalSeconds)

  Write-Step "静默安装到 $Dir"
  $args = @("--silent", "--dir=`"$Dir`"")
  $p = Start-Process -FilePath $setupPath -ArgumentList $args -Wait -PassThru
  if ($p.ExitCode -ne 0) { throw "Forepaw-2-Setup.exe 返回错误码 $($p.ExitCode)" }
  Write-Ok "安装完成"
} finally {
  Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}

if (-not $NoLaunch) { Start-Forepaw-2 }
Show-NextSteps