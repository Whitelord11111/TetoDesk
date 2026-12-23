param([string] $Out = "",[switch] $TestBuild)
$ErrorActionPreference="Stop"
if ([string]::IsNullOrWhiteSpace($Out)) { $Out = if ($TestBuild) { "TetoDesk.test.exe" } else { "TetoDesk.exe" } }
Push-Location $PSScriptRoot
try {
    zig rc /c65001 -- resources.rc app.res
    if ($LASTEXITCODE) {throw 'Resource error'}
    $Modes = if ($TestBuild) { "-DTETO_TEST" } else { "-DTETO_RELEASE" }
    zig c++ -target x86_64-windows-gnu -mcpu=x86_64 $Modes -std=c++17 -Os -g0 -DNDEBUG -ffunction-sections -fdata-sections '-Wl,--gc-sections' '-Wl,--subsystem,windows' -municode Main.cpp app.res -o $Out -lgdiplus -luser32 -lgdi32 -lshell32 -lshlwapi -lcomdlg32 -lole32 -loleaut32 -luuid -lwindowscodecs -lwinhttp -lcrypt32 -ldwmapi -lshcore -lwtsapi32 -ladvapi32 -lpsapi -ldcomp -ld3d11 -ldxgi -lmfuuid -lapi-ms-win-core-winrt-l1-1-0 -lapi-ms-win-core-winrt-string-l1-1-0
    if ($LASTEXITCODE) { throw 'C++ build error' }
    Get-Item -LiteralPath $Out | Select-Object Name,Length
} finally {Pop-Location}

