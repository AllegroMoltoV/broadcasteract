# SPDX-License-Identifier: GPL-2.0-or-later
param([Parameter(Mandatory)][string]$Work)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$root = [IO.Directory]::CreateDirectory($Work).FullName
$src = "$root/obs-studio-33.0.3"
$zip = "$root/source.zip"
if (!(Test-Path $zip)) {
    curl.exe -fL --retry 3 -o $zip https://github.com/obsproject/obs-studio/archive/refs/tags/33.0.3.zip
}
if ((Get-FileHash $zip).Hash -ne '85a9d6d3dcdb6c972a445e8f0b3c03e1db9d914e9666c3a94bf0a15df4cadce7') { throw 'OBS source checksum mismatch' }
[IO.Compression.ZipFile]::ExtractToDirectory($zip, $root, $true)
cmake -S $src -B "$root/core" -G 'Visual Studio 17 2022' -A x64 '-DOBS_VERSION_OVERRIDE=33.0.3' -DENABLE_PLUGINS=OFF -DENABLE_FRONTEND=OFF -DENABLE_BROWSER=OFF -DCMAKE_ENABLE_SCRIPTING=OFF
cmake --build "$root/core" --target obs-frontend-api --config Release --parallel
cmake --install "$root/core" --component Development --config Release --prefix "$root/sdk"
