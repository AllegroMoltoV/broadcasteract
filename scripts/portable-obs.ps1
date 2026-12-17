# SPDX-License-Identifier: GPL-2.0-or-later
param([Parameter(Mandatory)][string]$Work)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$root = (Resolve-Path $Work).Path
$zip = "$root/obs.zip"
if (!(Test-Path $zip)) {
    curl.exe -fL --retry 3 -o $zip https://github.com/obsproject/obs-studio/releases/download/33.0.3/OBS-Studio-33.0.3-Windows-x64.zip
}
if ((Get-FileHash $zip).Hash -ne '18a68c325adbda6f6082d5281021a8d1e35a6432842800618e8690b71925c107') { throw 'OBS checksum mismatch' }
foreach ($name in 'test-obs','package-obs') {
    $obs = "$root/$name"
    if (Test-Path $obs) { throw "Use a fresh directory: $obs" }
    [IO.Compression.ZipFile]::ExtractToDirectory($zip, $obs)
    New-Item -ItemType File -Path "$obs/portable_mode.txt" -Force | Out-Null
}
