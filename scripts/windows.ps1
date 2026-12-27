# SPDX-License-Identifier: GPL-2.0-or-later
param([Parameter(Mandatory)][string]$Work, [string]$Python = 'python', [switch]$TraceUpdates)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$root = (Resolve-Path $Work).Path
$prefix = "$root/sdk;$root/obs-studio-33.0.3/.deps/obs-deps-2026-10-23-x64;$root/obs-studio-33.0.3/.deps/obs-deps-qt6-2026-10-23-x64"
foreach ($variant in 'plain','probe') {
    $probe = if ($variant -eq 'probe') {'ON'} else {'OFF'}
    $trace = if ($TraceUpdates -and $variant -eq 'probe') {'ON'} else {'OFF'}
    cmake -S . -B "$root/$variant" -G 'Visual Studio 17 2022' -A x64 "-DCMAKE_PREFIX_PATH=$prefix" "-DBROADCASTERACT_PROBE=$probe" "-DBROADCASTERACT_TRACE=$trace"
    cmake --build "$root/$variant" --config Release --parallel
}
ctest --test-dir "$root/probe" -C Release --output-on-failure --no-tests=error
& $Python samples/dodge-it/build.py "$root/dist/Dodge-It.bactgame"
& $Python samples/balance-it/build.py "$root/dist/Balance-It.bactgame"
& $Python samples/spin-it/build.py "$root/dist/Spin-It.bactgame"
& $Python scripts/package.py "$root/plain" "$root/dist/broadcasteract-windows-x64.zip"
