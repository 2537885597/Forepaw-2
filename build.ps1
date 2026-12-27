<#
.SYNOPSIS
  Build Forepaw-2 from source with MSYS2 (UCRT64) g++ on Windows x64.

.DESCRIPTION
  Produces, under dist\:
    Forepaw-2.exe              main desktop app (static, stripped)
    Uninstall.exe              uninstaller
    Forepaw-2-Windows-x64.zip  portable zip (app + docs + examples + scripts)
    Forepaw-2-Setup.exe        single-file installer with embedded payload
    SHA256SUMS.txt             checksums of the release files

  The cat frame atlas (dist\frames\frames.bin + clips.h) is baked from
  resources\cat.js + resources\yarn.js with tools\bake\bake.cjs when missing
  (requires Node.js 18+; `npm ci` is run automatically on first use).

.PARAMETER SkipInstaller
  Only build Forepaw-2.exe / Uninstall.exe / portable zip (skip Forepaw-2-Setup.exe).

.PARAMETER Test
  Run unit + integration tests after building.

.PARAMETER Clean
  Delete dist\obj, dist\payload, dist\*.exe and dist\*.zip before building.

.PARAMETER RebuildFrames
  Force re-baking the frame atlas even if dist\frames\frames.bin exists.

.EXAMPLE
  pwsh -File .\build.ps1 -Test

.NOTES
  Requirements: PowerShell 5.1+ and an MSYS2 UCRT64 toolchain (g++, windres; zlib is
  bundled with MSYS2). If g++ is not on PATH the script probes common install dirs
  (D:\VScode\msys64\ucrt64\bin, C:\msys64\ucrt64\bin, ...). Project paths containing
  non-ASCII characters are mapped to a temporary drive letter with `subst`, because
  the GNU assembler cannot write temp files in non-ASCII directories.
#>
[CmdletBinding()]
param(
  [switch]$SkipInstaller,
  [switch]$Test,
  [switch]$Clean,
  [switch]$RebuildFrames,
  [string]$Version = "1.0.0"
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version 2.0

$Root = $PSScriptRoot
if (-not $Root) { $Root = Split-Path -Parent $MyInvocation.MyCommand.Path }
$Version = $Version

# ---------------------------------------------------------------------------
# Toolchain discovery
# ---------------------------------------------------------------------------
function Find-ToolBin {
  $candidates = @()
  if ($env:FOREPAW2_TOOLCHAIN) { $candidates += $env:FOREPAW2_TOOLCHAIN }
  $onPath = Get-Command g++ -ErrorAction SilentlyContinue
  if ($onPath) { return (Split-Path -Parent $onPath.Source) }
  $candidates += @(
    "D:\VScode\msys64\ucrt64\bin",
    "C:\msys64\ucrt64\bin",
    "C:\msys64\mingw64\bin",
    "$env:SystemDrive\msys64\ucrt64\bin",
    "C:\tools\msys64\ucrt64\bin"
  )
  foreach ($c in $candidates) {
    if ($c -and (Test-Path (Join-Path $c "g++.exe"))) { return $c }
  }
  throw "g++ not found. Install MSYS2 UCRT64 (g++, windres, zlib) or set FOREPAW2_TOOLCHAIN to the bin directory."
}

$ToolBin = Find-ToolBin
$env:Path = "$ToolBin;$env:Path"
$gxx = Join-Path $ToolBin "g++.exe"
$windres = Join-Path $ToolBin "windres.exe"
foreach ($t in @($gxx, $windres)) {
  if (-not (Test-Path $t)) { throw "Missing tool: $t" }
}
Write-Host "==> Toolchain: $ToolBin"

# ---------------------------------------------------------------------------
# Non-ASCII path workaround (subst)
# ---------------------------------------------------------------------------
$BuildRoot = $Root
$createdSubst = $null
if ($Root -match '[^\x00-\x7F]') {
  $existing = $null
  try {
    (& subst.exe) | ForEach-Object {
      if ($_ -match '^([A-Z]):\\: => (.+)$') {
        $drv = $Matches[1]; $target = $Matches[2].TrimEnd('\')
        if ($target -ieq $Root.TrimEnd('\')) { $existing = "${drv}:\" }
      }
    }
  } catch { }
  if ($existing) {
    $BuildRoot = $existing
  } else {
    $used = @()
    try { (& subst.exe) | ForEach-Object { if ($_ -match '^([A-Z]):') { $used += $Matches[1] } } } catch { }
    $letter = @('Y','Z','W','V','U','T','S','R','Q','P','O','N','M') | Where-Object { $used -notcontains $_ } | Select-Object -First 1
    if (-not $letter) { $letter = 'Y' }
    & subst.exe "${letter}:" "$Root"
    if ($LASTEXITCODE -ne 0) { throw "subst ${letter}: `"$Root`" failed" }
    $BuildRoot = "${letter}:\"
    $createdSubst = "${letter}:"
  }
}
Set-Location -LiteralPath $BuildRoot
Write-Host "==> Build root: $BuildRoot"

$Dist = Join-Path $BuildRoot "dist"
$Obj = Join-Path $Dist "obj"

function Invoke-Tool {
  param([string]$Exe, [string[]]$ToolArgs)
  $prev = $ErrorActionPreference
  $ErrorActionPreference = "Continue"
  $out = & $Exe @ToolArgs 2>&1
  $code = $LASTEXITCODE
  $ErrorActionPreference = $prev
  if ($code -ne 0) {
    $out | Select-Object -First 40 | ForEach-Object { Write-Host $_ }
    throw "Command failed ($code): $Exe $($ToolArgs -join ' ')"
  }
  return $out
}

try {
  if ($Clean) {
    foreach ($p in @($Obj, (Join-Path $Dist "payload"))) { if (Test-Path $p) { Remove-Item -Recurse -Force $p } }
    Get-ChildItem $Dist -Filter *.exe -ErrorAction SilentlyContinue | Remove-Item -Force
    Get-ChildItem $Dist -Filter *.zip -ErrorAction SilentlyContinue | Remove-Item -Force
  }
  New-Item -ItemType Directory -Force -Path $Dist | Out-Null
  New-Item -ItemType Directory -Force -Path $Obj | Out-Null

  # -------------------------------------------------------------------------
  # Frame atlas (baked from resources/cat.js + yarn.js with Node + sharp)
  # -------------------------------------------------------------------------
  $framesDir = Join-Path $Dist "frames"
  $framesBin = Join-Path $framesDir "frames.bin"
  $clipsH = Join-Path $framesDir "clips.h"
  if ($RebuildFrames -or -not (Test-Path $framesBin) -or -not (Test-Path $clipsH)) {
    $node = Get-Command node -ErrorAction SilentlyContinue
    if (-not $node) {
      throw "dist\frames\frames.bin is missing and Node.js was not found. Install Node.js 18+ (or copy a prebuilt dist\frames and re-run)."
    }
    $bakeDir = Join-Path $BuildRoot "tools\bake"
    if (-not (Test-Path (Join-Path $bakeDir "node_modules"))) {
      Write-Host "==> Installing bake tool dependencies (npm)"
      Push-Location -LiteralPath $bakeDir
      try {
        if (Test-Path (Join-Path $bakeDir "package-lock.json")) {
          Invoke-Tool "npm.cmd" @("ci", "--no-audit", "--no-fund") | Out-Null
        } else {
          Invoke-Tool "npm.cmd" @("install", "--no-audit", "--no-fund") | Out-Null
        }
      } finally { Pop-Location }
    }
    Write-Host "==> Baking cat frame atlas (this can take a couple of minutes)"
    Push-Location -LiteralPath $bakeDir
    try {
      Invoke-Tool "node" @("bake.cjs") | ForEach-Object { Write-Host "    $_" }
    } finally { Pop-Location }
    if (-not (Test-Path $framesBin)) { throw "bake.cjs did not produce dist\frames\frames.bin" }
  }
  Write-Host ("==> Frame atlas: {0:N0} bytes" -f (Get-Item $framesBin).Length)

  # -------------------------------------------------------------------------
  # Sources
  # -------------------------------------------------------------------------
  $AppSources = @(
    'src\core\common.cpp', 'src\core\json.cpp', 'src\core\config.cpp', 'src\core\zip.cpp', 'src\core\http_client.cpp',
    'src\cat\bubble.cpp', 'src\audio\sound.cpp',
    'src\platform\layered.cpp',
    'src\ext\http_server.cpp', 'src\ext\mcp.cpp', 'src\ext\plugins.cpp',
    'src\app\app.cpp', 'src\main.cpp'
  )

  # Newest header timestamp: any header newer than an object triggers a rebuild of that object.
  $headers = @(Get-ChildItem -Path (Join-Path $BuildRoot "src") -Recurse -Include *.h -File)
  $headers += Get-Item $clipsH
  $newestHeader = ($headers | Sort-Object LastWriteTime -Descending | Select-Object -First 1).LastWriteTime

  function Compile-Source {
    param([string]$RelSource, [string]$ObjPath, [string[]]$ExtraIncludes = @())
    $srcPath = Join-Path $BuildRoot $RelSource
    $need = $true
    if (Test-Path $ObjPath) {
      $objTime = (Get-Item $ObjPath).LastWriteTime
      $srcTime = (Get-Item $srcPath).LastWriteTime
      if ($objTime -ge $srcTime -and $objTime -ge $newestHeader) { $need = $false }
    }
    if ($need) {
      $inc = @("-I", "$BuildRoot\src", "-I", "$BuildRoot\dist\frames")
      foreach ($e in $ExtraIncludes) { $inc += @("-I", "$BuildRoot\$e") }
      $out = Invoke-Tool $gxx (@('-std=c++17', '-O2', '-Wall', '-Wextra') + $inc + @('-c', $RelSource, '-o', $ObjPath))
      $out | Where-Object { $_ -match 'warning|error' } | Select-Object -First 12 | ForEach-Object { Write-Host "    $_" }
    }
  }

  Write-Host "==> Compiling application ($($AppSources.Count) translation units)"
  $objs = @()
  foreach ($s in $AppSources) {
    $o = Join-Path $Obj ((Split-Path -Leaf $s) -replace '\.cpp$', '.o')
    Compile-Source $s $o
    $objs += $o
  }

  # -------------------------------------------------------------------------
  # Resources + link Forepaw-2.exe
  # -------------------------------------------------------------------------
  $resPath = Join-Path $Obj "app.res"
  $needRes = $Clean -or -not (Test-Path $resPath) -or -not (Test-Path $Obj)
  if (-not $needRes) {
    $resTime = (Get-Item $resPath).LastWriteTime
    foreach ($f in @('src\app.rc', 'src\app.manifest', 'src\resource.h', 'assets\app.ico', 'dist\frames\frames.bin')) {
      $p = Join-Path $BuildRoot $f
      if ((Test-Path $p) -and ((Get-Item $p).LastWriteTime -gt $resTime)) { $needRes = $true }
    }
  }
  if ($needRes -or -not (Test-Path $resPath)) {
    Write-Host "==> Compiling resources"
    Invoke-Tool $windres @('-I', '.', '-I', 'src', '-I', 'dist\frames', 'src\app.rc', '-O', 'coff', '-o', $resPath) | Out-Null
  }

  $appExe = Join-Path $Dist "Forepaw-2.exe"
  Write-Host "==> Linking Forepaw-2.exe"
  $needLink = $true
  if (Test-Path $appExe) {
    $exeTime = (Get-Item $appExe).LastWriteTime
    $newer = @($objs + $resPath) | Where-Object { (Get-Item $_).LastWriteTime -gt $exeTime }
    if (-not $newer) { $needLink = $false }
  }
  if ($needLink) {
    Invoke-Tool $gxx (@('-mwindows', '-municode', '-static', '-s') + $objs + @($resPath, '-o', $appExe,
      '-lgdiplus', '-lole32', '-luuid', '-lgdi32', '-lshell32', '-ladvapi32', '-luser32', '-lwinmm', '-lws2_32', '-lz',
      '-lwindowscodecs', '-lshcore', '-lm')) | Out-Null
  }
  Write-Host ("    Forepaw-2.exe  {0:N0} bytes" -f (Get-Item $appExe).Length)

  # -------------------------------------------------------------------------
  # Uninstall.exe
  # -------------------------------------------------------------------------
  Write-Host "==> Building Uninstall.exe"
  $unObj = Join-Path $Obj "uninstall.o"
  Compile-Source 'installer\uninstall.cpp' $unObj
  $unExe = Join-Path $Dist "Uninstall.exe"
  Invoke-Tool $gxx @('-mwindows', '-municode', '-static', '-s', $unObj, (Join-Path $Obj "common.o"), '-o', $unExe,
    '-lshell32', '-lole32', '-luuid', '-ladvapi32', '-luser32', '-lgdi32') | Out-Null
  Write-Host ("    Uninstall.exe  {0:N0} bytes" -f (Get-Item $unExe).Length)

  # -------------------------------------------------------------------------
  # Tests (optional)
  # -------------------------------------------------------------------------
  if ($Test) {
    Write-Host "==> Running unit tests"
    $testExe = Join-Path $Dist "test_core.exe"
    Invoke-Tool $gxx @('-std=c++17', '-O2', '-Wall', '-Wextra', "-I", "$BuildRoot\src", "-I", "$BuildRoot\dist\frames",
      'tests\test_core.cpp',
      'src\core\common.cpp', 'src\core\json.cpp', 'src\core\config.cpp', 'src\core\zip.cpp', 'src\core\http_client.cpp',
      'src\ext\http_server.cpp', 'src\ext\mcp.cpp', 'src\ext\plugins.cpp', 'src\audio\sound.cpp',
      '-lws2_32', '-lz', '-lwinmm', '-o', $testExe) | Out-Null
    $out = Invoke-Tool $testExe @()
    $out | ForEach-Object { Write-Host "    $_" }
    Write-Host "==> Running integration tests (headless)"
    & (Join-Path $BuildRoot "tests\integration.ps1") -Exe $appExe
    if ($LASTEXITCODE -ne 0) { throw "integration tests failed ($LASTEXITCODE)" }
  }

  # -------------------------------------------------------------------------
  # Portable payload staging + zip
  # -------------------------------------------------------------------------
  Write-Host "==> Staging portable payload"
  $stage = Join-Path $Dist "payload"
  if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
  New-Item -ItemType Directory -Force -Path $stage | Out-Null
  Copy-Item $appExe (Join-Path $stage "Forepaw-2.exe")
  Copy-Item $unExe (Join-Path $stage "Uninstall.exe")
  $extraDocs = @('LICENSE', 'README.md', 'CHANGELOG.md', 'install.ps1', 'install-skill.ps1')
  foreach ($f in $extraDocs) {
    $p = Join-Path $BuildRoot $f
    if (Test-Path $p) { Copy-Item $p (Join-Path $stage $f) }
  }
  foreach ($d in @('docs', 'skills', 'examples')) {
    $p = Join-Path $BuildRoot $d
    if (Test-Path $p) { Copy-Item -Recurse $p (Join-Path $stage $d) }
  }

  $packer = Join-Path $Dist "pack_payload.exe"
  $packerSrc = Join-Path $BuildRoot "tools\pack_payload.cpp"
  if (-not (Test-Path $packer) -or (Get-Item $packerSrc).LastWriteTime -gt (Get-Item $packer).LastWriteTime) {
    Invoke-Tool $gxx @('-std=c++17', '-O2', "-I", "$BuildRoot\src", 'tools\pack_payload.cpp', 'src\core\common.cpp', '-lz', '-o', $packer) | Out-Null
  }
  $portableZip = Join-Path $Dist "Forepaw-2-Windows-x64.zip"
  $packOut = Invoke-Tool $packer @("$BuildRoot\dist\payload", "$BuildRoot\dist\Forepaw-2-Windows-x64.zip")
  $packOut | ForEach-Object { Write-Host "    $_" }

  # -------------------------------------------------------------------------
  # Setup stub with embedded payload
  # -------------------------------------------------------------------------
  if (-not $SkipInstaller) {
    Write-Host "==> Building Forepaw-2-Setup.exe"
    $verParts = @($Version.Split('.')) + @('0', '0', '0')
    $verCsv = ($verParts[0..3] -join ',')
    $setupRc = Join-Path $Dist "setup_gen.rc"
    $rcText = @"
#include <winver.h>
#include "resource.h"
IDI_APP ICON "assets/app.ico"
1 24 "src/app.manifest"
IDR_PAYLOAD RCDATA "dist/payload.zip"
VS_VERSION_INFO VERSIONINFO
 FILEVERSION $verCsv
 PRODUCTVERSION $verCsv
 FILEOS VOS_NT_WINDOWS32
 FILETYPE VFT_APP
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "040904b0"
    BEGIN
      VALUE "CompanyName", "Forepaw-2 contributors\0"
      VALUE "FileDescription", "Forepaw-2 Setup - open-source cat cursor\0"
      VALUE "FileVersion", "$Version\0"
      VALUE "InternalName", "Forepaw-2-Setup\0"
      VALUE "LegalCopyright", "MIT License (c) 2026 Forepaw-2 contributors\0"
      VALUE "OriginalFilename", "Forepaw-2-Setup.exe\0"
      VALUE "ProductName", "Forepaw-2\0"
      VALUE "ProductVersion", "$Version\0"
    END
  END
  BLOCK "VarFileInfo"
  BEGIN
    VALUE "Translation", 0x409, 1200
  END
END
"@
    Set-Content -LiteralPath $setupRc -Value $rcText -Encoding ASCII
    Copy-Item $portableZip (Join-Path $Dist "payload.zip") -Force
    $setupRes = Join-Path $Obj "setup.res"
    Invoke-Tool $windres @('-I', '.', '-I', 'src', 'dist\setup_gen.rc', '-O', 'coff', '-o', $setupRes) | Out-Null

    $setupObj = Join-Path $Obj "setup.o"
    Compile-Source 'installer\setup.cpp' $setupObj
    $setupExe = Join-Path $Dist "Forepaw-2-Setup.exe"
    Invoke-Tool $gxx @('-mwindows', '-municode', '-static', '-s', $setupObj, (Join-Path $Obj "common.o"), (Join-Path $Obj "zip.o"), $setupRes,
      '-o', $setupExe, '-lcomctl32', '-lshell32', '-lole32', '-luuid', '-lgdi32', '-ladvapi32', '-luser32', '-lz') | Out-Null
    Write-Host ("    Forepaw-2-Setup.exe  {0:N0} bytes" -f (Get-Item $setupExe).Length)
  }

  # -------------------------------------------------------------------------
  # Checksums
  # -------------------------------------------------------------------------
  Write-Host "==> Writing SHA256SUMS.txt"
  $sums = @()
  foreach ($name in @('Forepaw-2-Setup.exe', 'Forepaw-2-Windows-x64.zip', 'Forepaw-2.exe')) {
    $p = Join-Path $Dist $name
    if (Test-Path $p) {
      $h = (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash.ToLower()
      $sums += "$h  $name"
    }
  }
  $sumsFile = Join-Path $Dist "SHA256SUMS.txt"
  [System.IO.File]::WriteAllText($sumsFile, ($sums -join "`n") + "`n", (New-Object System.Text.UTF8Encoding($false)))

  Write-Host ""
  Write-Host "==> Build complete. Artifacts in dist\"
  Get-ChildItem $Dist -File | Where-Object { $_.Extension -in '.exe', '.zip', '.txt' } |
    Sort-Object Name | ForEach-Object { Write-Host ("    {0,-28} {1,10:N0} bytes" -f $_.Name, $_.Length) }
} finally {
  if ($createdSubst) {
    Set-Location -LiteralPath $env:SystemRoot
    & subst.exe $createdSubst /D | Out-Null
  }
}