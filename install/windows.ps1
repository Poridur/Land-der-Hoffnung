# Land der Hoffnung: lädt den Patch für Windows und startet Setup.
#   irm https://raw.githubusercontent.com/Poridur/Land-der-Hoffnung/main/install/windows.ps1 | iex
# Über PowerShell geladene Dateien tragen keinen Download-Vermerk, deshalb erscheint keine
# SmartScreen-Warnung. Spiel und Spielstände landen in %USERPROFILE%\Spiele\LandDerHoffnung\LDH.
# Optional: $env:LDH_ABBILD = 'D:\LDH.cue' (Abbild ohne Nachfrage), $env:LDH_ZIEL, $env:LDH_PAKET (bereits geladenes Paket).
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
$repo = 'Poridur/Land-der-Hoffnung'
$ziel = if ($env:LDH_ZIEL) { $env:LDH_ZIEL } else { Join-Path $env:USERPROFILE 'Spiele\LandDerHoffnung' }
$tmp = Join-Path ([IO.Path]::GetTempPath()) ("ldh-" + [guid]::NewGuid())
New-Item -ItemType Directory -Force $tmp | Out-Null
try {
    $zip = Join-Path $tmp 'ldh.zip'
    if ($env:LDH_PAKET) { Copy-Item $env:LDH_PAKET $zip }
    else {
        Write-Host 'Suche die neueste Version ...'
        $rel = Invoke-RestMethod "https://api.github.com/repos/$repo/releases"
        $asset = @($rel | ForEach-Object { $_.assets } | Where-Object { $_.name -like '*-Windows.zip' })[0]
        if (-not $asset) { throw 'Kein Windows-Paket gefunden.' }
        Write-Host "Lade $($asset.name) ..."
        Invoke-WebRequest $asset.browser_download_url -OutFile $zip -UseBasicParsing
    }
    Write-Host 'Entpacke ...'
    Expand-Archive $zip (Join-Path $tmp 'x') -Force
    $paket = Get-ChildItem (Join-Path $tmp 'x') -Directory | Select-Object -First 1
    New-Item -ItemType Directory -Force $ziel | Out-Null
    Copy-Item (Join-Path $paket.FullName '*') $ziel -Recurse -Force
} finally {
    Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
}
Write-Host "Patch liegt in $ziel. Setup startet ..."
Write-Host ''
Push-Location $ziel
$setupArgs = @(); if ($env:LDH_ABBILD) { $setupArgs = @($env:LDH_ABBILD) }
try { & (Join-Path $ziel 'Setup.exe') @setupArgs } finally { Pop-Location }
