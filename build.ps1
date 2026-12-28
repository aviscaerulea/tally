# tally ビルドスクリプト
# Visual Studio の開発環境を pwsh で有効化してコンパイルを実行
#
# 引数:
#   -Version  埋め込むバージョン文字列（例：v1.9.0、1.9.0-3-gabc1234-dirty）。先頭の v は除く
#   -Test     tally.exe の代わりに要件テストをビルドして実行する

param(
    [string]$Version = "0.0.0",
    [switch]$Test
)

$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { Write-Error "vswhere.exe が見つからない: $vswhere"; exit 1 }
$vsPath = & $vswhere -products '*' -latest -property installationPath
if (-not $vsPath) { Write-Error "Visual Studio / Build Tools が見つからない"; exit 1 }

$devShellDll = Join-Path $vsPath "Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Import-Module $devShellDll
Enter-VsDevShell -VsInstallPath $vsPath -SkipAutomaticLocation -DevCmdArguments "-arch=x64"

New-Item -ItemType Directory -Path "out" -Force | Out-Null

if ($Test) {
    cl /nologo /utf-8 /EHsc /std:c++17 /Zi /Od `
       /Fo:out/ /Fd:out/tally_test.pdb /Fe:out/tally_test.exe tally_test.cpp `
       advapi32.lib ole32.lib
    if ($LASTEXITCODE -ne 0) {
        Write-Host "Test build failed" -ForegroundColor Red
        exit 1
    }
    & out/tally_test.exe
    exit $LASTEXITCODE
}

$Version = $Version -replace '^v', ''
$verMatch = [regex]::Match($Version, '^(\d+)\.(\d+)\.(\d+)')
$verNum = if ($verMatch.Success) {
    "$($verMatch.Groups[1].Value),$($verMatch.Groups[2].Value),$($verMatch.Groups[3].Value),0"
}
else {
    "0,0,0,0"
}
@(
    "#define APP_VERSION_NUM $verNum",
    "#define APP_VERSION_STR `"$Version`""
) | Set-Content -Path "out\version.rc.h" -Encoding ascii

rc /nologo /c65001 /I out\ /fo out\tally.res tally.rc
if ($LASTEXITCODE -ne 0) {
    Write-Host "Resource compile failed" -ForegroundColor Red
    exit 1
}

cl /nologo /utf-8 /EHsc /std:c++17 /O2 /DNDEBUG `
   /Fo:out/ /Fe:out/tally.exe tally.cpp out\tally.res `
   advapi32.lib ole32.lib /link /SUBSYSTEM:CONSOLE
if ($LASTEXITCODE -ne 0) {
    Write-Host "Build failed" -ForegroundColor Red
    exit 1
}

$verInfo = [System.Diagnostics.FileVersionInfo]::GetVersionInfo((Resolve-Path "out/tally.exe").Path)
if ($verInfo.ProductVersion -ne $Version -or -not $verInfo.FileDescription) {
    Write-Host "Version resource check failed: ProductVersion='$($verInfo.ProductVersion)' expected='$Version'" -ForegroundColor Red
    exit 1
}

Write-Host "Build successful: $Version" -ForegroundColor Green
