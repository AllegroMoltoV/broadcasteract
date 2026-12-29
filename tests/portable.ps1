param([string]$Dodge, [ValidateSet(15,30,60)] [int]$Fps, [string]$Output, [switch]$Music, [switch]$Packages, [switch]$Worker, [switch]$Extended, [Parameter(Mandatory)] [string]$Portable, [Parameter(Mandatory)] [string]$BuildDir)
$ErrorActionPreference='Stop'
$obs=(Resolve-Path -LiteralPath $Portable).Path
$root=(Resolve-Path -LiteralPath .tmp).Path + [IO.Path]::DirectorySeparatorChar
if (!$obs.StartsWith($root,[StringComparison]::OrdinalIgnoreCase) -or !(Test-Path -LiteralPath "$obs/portable_mode.txt")) {
 throw 'Use a dedicated portable OBS in the project .tmp directory.'
}
$bin="$obs/bin/64bit"
$build=(Resolve-Path -LiteralPath $BuildDir).Path
$config="$obs/config/obs-studio"
$plugin="$obs/plugins/broadcasteract"
foreach($dir in "$config/basic/scenes","$config/basic/profiles/Act","$plugin/data",$Output) {
 [void][IO.Directory]::CreateDirectory($dir)
}
Copy-Item -LiteralPath data/locale -Destination "$plugin/data" -Recurse -Force
Copy-Item -LiteralPath "$build/broadcasteract.dll" -Destination "$plugin/broadcasteract.dll"
Copy-Item -LiteralPath .soko-kun/logo.png -Destination "$Output/icon.png"
Copy-Item -LiteralPath "$build/mask-worker.exe" -Destination "$Output/mask-worker.exe"
Set-Content -LiteralPath "$obs/portable_mode.txt" -Value '' -Encoding utf8NoBom
Set-Content -LiteralPath "$config/global.ini" -Encoding utf8NoBom -Value @"
[General]
LastVersion=553648131
EnableAutoUpdates=false
"@
Set-Content -LiteralPath "$config/user.ini" -Encoding utf8NoBom -Value @"
[General]
FirstRun=true
Language=ja-JP
[Basic]
Profile=Act
ProfileDir=Act
SceneCollection=Probe
SceneCollectionFile=Probe.json
"@
Set-Content -LiteralPath "$config/basic/profiles/Act/basic.ini" -Encoding utf8NoBom -Value @"
[General]
Name=Act
[Video]
BaseCX=1920
BaseCY=1080
OutputCX=1920
OutputCY=1080
FPSType=1
FPSInt=$Fps
[Audio]
SampleRate=48000
ChannelSetup=Stereo
"@
Set-Content -LiteralPath "$config/basic/scenes/Probe.json" -Encoding utf8NoBom -Value '{"name":"Probe","sources":[{"name":"Stage","id":"scene","settings":{"items":[]}}],"current_scene":"Stage","current_program_scene":"Stage","scene_order":[{"name":"Stage"}]}'
$env:ACT_PROBE_DIR=(Resolve-Path $Output).Path
$env:ACT_DODGE=if ($Dodge) {'1'} else {$null}
if($Dodge){
 Copy-Item -LiteralPath $Dodge -Destination "$Output/dodge.bactgame"
 $hash = (Get-FileHash -LiteralPath "$Output/dodge.bactgame").Hash
 Write-Output "Dodge It! copy SHA256=$hash"
 if ($hash -ne (Get-FileHash -LiteralPath $Dodge).Hash) { throw 'Game Package copy mismatch' }
 Copy-Item "$build/broadcasteract-worker.exe" "$plugin/broadcasteract-worker.exe"
}
$env:ACT_MUSIC=if ($Music) {'1'} else {$null}
if ($Music) {
 Copy-Item "$build/broadcasteract-worker.exe" "$plugin/broadcasteract-worker.exe"
}
$env:ACT_PACKAGES=if ($Packages) {'1'} else {$null}
if ($Packages) {
 python tests/media.py $Output
 if($LASTEXITCODE){throw "media fixtures"}
 Copy-Item "$build/broadcasteract-worker.exe" "$plugin/broadcasteract-worker.exe"
 foreach($name in 'invalid','solo','video','loop'){
  $m=@{apiVersion=3;name='試験';author='ACT';version='1';width=640;height=360}
  $verify='game.width!==640'
  if($name -eq 'invalid'){$m.apiVersion=4}
  if($name -eq 'video'){
   $m.inputs=@{player=@{type='video'}}
   $m.width=1280
   $m.height=720
   $verify='game.width!==1280 || input("player").bounds().width!==1280'
  }
  Set-Content "$Output/manifest.json" ($m | ConvertTo-Json -Depth 5) -Encoding utf8NoBom
  Set-Content "$Output/main.js" "let n=0;function start(){} function update(dt){if(dt!==1/30 || $verify)throw 1;if(++n===5)game.end()} function render(){} function stop(){if(n!==5)throw 2}" -Encoding utf8NoBom
  if ($name -eq 'loop') { Set-Content "$Output/main.js" 'function start(){} function update(dt){} function render(){} function stop(){}' -Encoding utf8NoBom }
  Compress-Archive -LiteralPath "$Output/manifest.json","$Output/main.js" -DestinationPath "$Output/$name.zip" -Force
  Move-Item -LiteralPath "$Output/$name.zip" -Destination "$Output/$name.bactgame" -Force
 }
}
$env:ACT_EXTENDED=if ($Extended) {'1'} else {$null}
$env:ACT_IPC=if ($Worker -or $Extended) {'1'} else {$null}
$trace = Join-Path $env:ACT_PROBE_DIR ("trace-" + [guid]::NewGuid() + ".txt")
$env:ACT_PROBE_TRACE = $trace
$kind = if ($Dodge) {'dodge'} elseif ($Packages) {'packages'} else {'probe'}
$previousLogs = @(Get-ChildItem "$config/logs/*.txt" -ErrorAction SilentlyContinue | ForEach-Object FullName)
$started = [DateTime]::UtcNow
$p=Start-Process -FilePath "$bin/obs64.exe" -WorkingDirectory $bin -WindowStyle Hidden -ArgumentList '--portable','--multi','--disable-updater','--disable-shutdown-check' -PassThru
Write-Output "Test process $($p.Id) @ $Fps"

function Read-ProbeLog {
    foreach ($file in Get-ChildItem "$config/logs/*.txt" -ErrorAction SilentlyContinue) {
        if ($file.FullName -in $previousLogs) { continue }
        $content = @(Get-Content -LiteralPath $file.FullName -Encoding utf8)
        if ($content -cmatch ": ACT probe pid=$($p.Id)$") { return $content }
    }
}

function Read-ProbeProgress {
    if (!(Test-Path -LiteralPath $trace)) { return 'missing' }
    $events = @(Get-Content -LiteralPath $trace -Encoding utf8)
    if ($events[0] -cne "start $($p.Id)") { return 'missing' }
    # Publish only numeric measurements and known state names, never arbitrary log text.
    $scenario = '(still|still40|still60|move|thin|alpha|lost)'
    $level = '[0-9]+(\.[0-9]+)?([eE][+-]?[0-9]+)?'
    $events -cmatch "^(start [0-9]+|(begin|end) $scenario|progress $scenario [0-9]+|cleanup|complete|close [01]|(baseline|playing) ((send|receive)( [0-9]+){5} $level|total [0-9]+ $level truncated [01]))$"
}

$deadline = $null
$closeRequested = $false
$killed = $false
$lines = @()
try {
    # The probe counts video frames. At 15 fps the same frame sequence takes twice as long.
    $timeoutMs = 65000 * [Math]::Max(1.0, 30.0 / $Fps)
    if (!$p.WaitForExit([int]$timeoutMs)) {
        # The probe may still advance during the five-second shutdown grace period.
        try { $deadline = @(Read-ProbeProgress) } catch { $deadline = @('missing') }
        try { $closeRequested = $p.CloseMainWindow() } catch { Write-Warning 'Close request failed' }
        if (!$p.WaitForExit(5000)) {
            try { $p.Kill(); $killed = $true } catch { Write-Warning 'Process termination failed' }
        }
        throw "Timeout on PID $($p.Id)"
    }
    $lines = @(Read-ProbeLog)
    $lines -match 'ACT |Running as administrator|services\.json|Windows Version:|Loading up D3D11|rendering lag|D3D11 loaded|frames per second|fps:|Number of memory leaks|broadcasteract|Exception|failed to load'
    if(($Dodge -and !($lines -match "ACT PASS lost")) -or ($Packages -and !($lines -match "ACT PASS video.bactgame")) -or (($Worker -or $Extended) -and !($lines -match 'ACT PASS worker matched')) -or $p.ExitCode -or !($lines -match "ACT complete") -or ($lines -match "ACT FAIL") -or !($lines -match "fps:\s+$Fps/1")){throw "Probe failed exit $($p.ExitCode)"}
} catch {
    $failure = $_
    try {
        if (!$lines) {
            try { $lines = Read-ProbeLog } catch { $lines = @() }
        }
        $report = @(
            "test $kind fps $Fps pid $($p.Id) started $($started.ToString('o'))"
            if ($null -ne $deadline) {
                'deadline'
                $deadline
                "parent close $closeRequested killed $killed"
            }
            if ($p.HasExited) { "exit $($p.ExitCode)" } else { 'exit pending' }
            'final'
            try { Read-ProbeProgress } catch { 'missing' }
            if ($lines) {
                'obs'
                $lines -cmatch '^[0-9:.]+: ACT (complete|probe pid [0-9]+|(PASS|FAIL) (existing mix unchanged|still|still40|still60|move|thin|alpha|lost)|existing mix samples=[0-9]+ peak=[0-9.]+)$'
            } else { 'obs missing' }
        )
        $report | Set-Content -LiteralPath "$Output/diagnostics.txt" -Encoding utf8NoBOM
        if ($env:ACT_CI_DIAGNOSTICS) {
            $report | Set-Content -LiteralPath $env:ACT_CI_DIAGNOSTICS -Encoding utf8NoBOM
        }
    } catch { Write-Warning 'Probe diagnostics unavailable' }
    throw $failure
} finally {
    Remove-Item Env:ACT_PROBE_TRACE -ErrorAction SilentlyContinue
}
