param(
    [string]$Mode = "clean",          # clean | deep
    [string]$Suites = "perform,night,commute,junction,ride",
    [int]$Seconds = 30,
    [string]$Tag = "",
    [int]$ResX = 1920,
    [int]$ResY = 1080,
    [string]$IdleFlow = "",
    [string]$Ride = "",
    [int]$RideHour = -1,
    [string]$ExtraArgs = ""            # 原样追加到命令行，比如 "-dpcvars=r.TSR.History.ScreenPercentage=100"(对比单个画质变量)
)
$root = "C:\Workspace\UE5\Projects\Forever\Forever_UE"
$engine = "C:\Workspace\UE5\Engine\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe"
$stamp = Get-Date -Format yyyyMMdd_HHmmss
$out = "$root\Saved\PerfBaseline\${stamp}_${Mode}$Tag"
New-Item -ItemType Directory -Force $out | Out-Null
$args = @("`"$root\Forever.uproject`"", "`"$root\Source\Test\perf_config.json`"", "-game", "-windowed", "-ResX=$ResX", "-ResY=$ResY", "-ForceRes",
    "-unattended", "-nosplash", "-nosound", "-ABSLOG=`"$out\game.log`"",
    "-ForeverTest=$Suites", "-ForeverTestPerfSeconds=$Seconds", "-ForeverTestOut=`"$out`"")
if ($Mode -eq "deep") { $args += @("-ForeverTestDeep", "-statnamedevents", "-LLM") }
if ($Mode -eq "sample") { $args += @("-ForeverTestSample") }
if ($Ride -ne "") { $args += @("-ForeverTestRide=$Ride") }
if ($RideHour -ge 0) { $args += @("-ForeverTestRideHour=$RideHour") }
if ($IdleFlow -ne "") { $args += @("-ForeverTestIdleFlow=$IdleFlow") }
if ($ExtraArgs -ne "") { $args += @($ExtraArgs) }
$smi = Start-Job -ArgumentList "$out\gpu.csv" -ScriptBlock { param($f) while ($true) { $l = & nvidia-smi --query-gpu=timestamp,memory.used,utilization.gpu,temperature.gpu,power.draw --format=csv,noheader; Add-Content -Path $f -Value $l; Start-Sleep -Seconds 5 } }
$sw = [Diagnostics.Stopwatch]::StartNew()
$p = Start-Process -FilePath $engine -ArgumentList $args -PassThru -Wait
$sw.Stop()
Stop-Job $smi; Remove-Job $smi -Force
"out=$out"
"exit=$($p.ExitCode) seconds=$([int]$sw.Elapsed.TotalSeconds)"
Get-ChildItem $out | Select-Object Name, Length | Format-Table -AutoSize
