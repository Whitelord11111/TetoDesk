param([string] $Out = "",[switch] $TestBuild,[switch] $Diagnostic,
      [string] $ReportUrl = "",[string] $ReportTokenFile = "")
$ErrorActionPreference="Stop"
if ([string]::IsNullOrWhiteSpace($Out)) { $Out = if ($TestBuild) { "TetoDesk.test.exe" } else { "TetoDesk.exe" } }
$reportHeader = $null
Push-Location $PSScriptRoot
try {
    zig rc /c65001 -- resources.rc app.res
    if ($LASTEXITCODE) {throw 'Resource error'}
    $Modes = if ($TestBuild) { "-DTETO_TEST" } else { "-DTETO_RELEASE" }
    if ($Diagnostic) { $Modes = @($Modes, "-DTETO_DIAGNOSTIC") }
    if ($ReportUrl -or $ReportTokenFile) {
        if (!$Diagnostic -or !$ReportUrl -or !$ReportTokenFile) {
            throw 'Report upload requires -Diagnostic, -ReportUrl and -ReportTokenFile.'
        }
        $receiver = [Uri]$ReportUrl
        if (!$receiver.IsAbsoluteUri -or $receiver.Scheme -ne 'https' -or
            $receiver.UserInfo -or $receiver.Query -or $receiver.Fragment -or
            $receiver.AbsoluteUri -match '["\\\s]') {
            throw 'ReportUrl must be an HTTPS address with a path and no credentials, query or fragment.'
        }
        $uploadToken = (Get-Content -LiteralPath $ReportTokenFile -Raw).Trim()
        if ($uploadToken -notmatch '^[A-Za-z0-9_-]{32,128}$') {
            throw 'Use an upload-only token of 32 to 128 URL-safe characters.'
        }
        $reportHeader = Join-Path ([System.IO.Path]::GetTempPath()) ("tetodesk-receiver-" + [Guid]::NewGuid() + ".hpp")
        $lines = @(
            ('#define TETO_DIAGNOSTIC_REPORT_URL L"{0}"' -f $receiver.AbsoluteUri),
            ('#define TETO_DIAGNOSTIC_REPORT_TOKEN L"{0}"' -f $uploadToken)
        )
        [System.IO.File]::WriteAllLines($reportHeader, $lines)
        $Modes = @($Modes) + @("-include", $reportHeader)
    }
    zig c++ -target x86_64-windows-gnu -mcpu=x86_64 $Modes -std=c++17 -Os -g0 -DNDEBUG -ffunction-sections -fdata-sections '-Wl,--gc-sections' '-Wl,--subsystem,windows' -municode Main.cpp app.res -o $Out -limm32 -lgdiplus -luser32 -lgdi32 -lshell32 -lshlwapi -lcomdlg32 -lole32 -loleaut32 -luuid -lwindowscodecs -lwinhttp -lcrypt32 -ldwmapi -lshcore -lwtsapi32 -ladvapi32 -lpsapi -ldcomp -ld3d11 -ldxgi -lmfuuid -lapi-ms-win-core-winrt-l1-1-0 -lapi-ms-win-core-winrt-string-l1-1-0
    if ($LASTEXITCODE) { throw 'C++ build error' }
    Get-Item -LiteralPath $Out | Select-Object Name,Length
} finally {
    if ($reportHeader -and (Test-Path -LiteralPath $reportHeader)) {
        Remove-Item -LiteralPath $reportHeader
    }
    Pop-Location
}

