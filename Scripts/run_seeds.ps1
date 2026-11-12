param(
  [string]$Tag = "",
  [int]$Turns = 600,
  [string]$Seeds = "20260920,20261112,20261113",
  [string]$SaveAt = "",
  [string]$FromTag = "",
  [int]$FromTurn = 0,
  [string]$Extra = "",
  [int]$StaggerSec = 120,
  [int]$LimitMin = 720,
  [int]$WaitMin = 30,
  [string]$PerfRef = "",
  [switch]$Build,
  [string]$Dir = "E:\epic\XW-redesign\Saved\tools\sim")
# 多种子并行长跑（数值统一调 T3，2026-11-12 用户定）：几个地图种子错开启动、并行跑同样的长跑，跑完取中位数写汇总。睡前一键开跑、第二天看汇总。
#
#   一键：双击 Scripts\run_seeds.cmd（默认三个种子 × 600 年），或
#   powershell -ExecutionPolicy Bypass -File Scripts\run_seeds.ps1 -Tag n1 -Turns 600 -SaveAt 150+300+600 -Build
#
# 参数
#   -Seeds 20260920,20261112,20261113   地图种子（逗号分隔，几个就跑几局）
#   -SaveAt 150+300+600                 顺手存快照（T1），文件 Saved\XW\SimSnapshots\<Tag>_s<种子>_t<年>.xwsave
#   -FromTag n1 -FromTurn 300           不从开局跑，从各种子的快照 <FromTag>_s<种子>_t0300 接着跑 -Turns 年（T1）
#   -Extra "XW.Sim.Autopilot 1"         开跑前多下的命令（多条用逗号）
#   -StaggerSec 120                     每局错开几秒启动（同时起会卡）
#   -LimitMin 720                       每局最多跑几分钟，超了收掉、汇总里照实写
#   -PerfRef <日志>                     对照的一局：同一年 [XW.Perf] 最耗时一项涨到 2 倍以上就全部停（变慢就当场停）；
#                                       路径里写 {seed} 就每个种子各对各的（例 Saved	ools\sim\sim_n1_s{seed}.log），种子不同的局不好比
#   -Build                              开跑前先编译（关 Adaptive Unity）；不加就用现在编好的
#
# 结果都在 -Dir：每局日志 sim_<Tag>_s<种子>.log、进度 <Tag>_progress.txt、汇总 <Tag>_summary.md（Scripts\econ\seeds_summary.py）；
# 各局也读进链条库（Scripts\econ\read_diag.py，标签 <Tag>_s<种子>）。
# 跑之前照 C0-21 在 Saved\tools\sim\runs.md「下一局」登记，跑完表尾登记一行（脚本不替你写）。
# 只收自己起的进程；跑着的时候 Binaries 的 DLL 被占着，别的会话链接会 LNK1104。

$Root = "E:\epic\XW-redesign"
if (-not $Tag) { $Tag = "seeds" + (Get-Date -Format "MMdd_HHmm") }   # 不写标签就按开跑时间起，免得盖掉上一次
$exe = "E:\epic\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
New-Item -ItemType Directory -Force $Dir | Out-Null
$progress = "$Dir\${Tag}_progress.txt"
function Note([string]$s) { $line = (Get-Date -Format "MM-dd HH:mm:ss") + "  " + $s; $line; Add-Content -Path $progress -Value $line -Encoding UTF8 }

function Get-PerfTops([string]$log) {
  $h = @{}; $turn = $null
  if (-not (Test-Path $log)) { return $h }
  foreach ($m in (Select-String -Path $log -Pattern "\[XW\.Perf\]" -Encoding UTF8)) {
    $l = $m.Line
    if ($l -match "\[XW\.Perf\] turn (\d+):") { $turn = [int]$Matches[1]; continue }
    if ($turn -ne $null -and $l -match "\[XW\.Perf\]\s+([\d.]+) ms") {
      $v = [double]$Matches[1]
      if (-not $h.ContainsKey($turn) -or $h[$turn] -lt $v) { $h[$turn] = $v }
    }
  }
  return $h
}

if (Test-Path $progress) { Remove-Item $progress }
$head = (git -C $Root rev-parse --short HEAD) 2>$null
$dirty = (git -C $Root status --porcelain -- Source Content/XW/Data) 2>$null
Note ("run_seeds $Tag : turns $Turns, seeds $Seeds, SaveAt '$SaveAt', from '$FromTag' t$FromTurn, extra '$Extra' | HEAD $head" + $(if ($dirty) { " + uncommitted changes in Source / Data" } else { "" }))

if ($Build) {
  $blog = "$Dir\${Tag}_build.log"
  & "E:\epic\UE_5.7\Engine\Build\BatchFiles\Build.bat" XWEditor Win64 Development -Project="$Root\XW.uproject" -WaitMutex -DisableAdaptiveUnity *> $blog
  if (-not (Select-String -Path $blog -Pattern "Result: Succeeded" -Quiet)) { Note "BUILD FAILED, see $blog"; exit 1 }
  Note "build ok"
}

# 别的会话的编辑器还开着就等一会儿（不杀别人的进程）；等满 WaitMin 分钟照样开跑
for ($i = 0; $i -lt $WaitMin * 4; $i++) {
  if (-not (Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -like "UnrealEditor*" })) { break }
  if ($i -eq 0) { Note "another UnrealEditor is running; waiting up to $WaitMin min" }
  Start-Sleep -Seconds 15
}

$runs = @()
foreach ($s in ($Seeds -split ",")) {
  $seed = $s.Trim(); if (-not $seed) { continue }
  $log = "$Dir\sim_${Tag}_s$seed.log"; if (Test-Path $log) { Remove-Item $log }
  $cmds = @("XW.Text.Lang zh-Hans", "XW.Sim.SaveTag ${Tag}_s$seed")
  if ($SaveAt) { $cmds += "XW.Sim.SaveAt $SaveAt" }
  if ($Extra) { $cmds += $Extra }
  if ($FromTag) { $cmds += ("XW.Sim.RunFrom {0}_s{1}_t{2:D4} {3}" -f $FromTag, $seed, $FromTurn, $Turns) }
  else { $cmds += "XW.Sim.Run $Turns $seed" }
  $a = "`"$Root\XW.uproject`" -ExecCmds=`"" + ($cmds -join ",") + "`" -unattended -nopause -nosplash -NullRHI -abslog=`"$log`""
  $p = Start-Process -FilePath $exe -ArgumentList $a -PassThru
  $ref = if ($PerfRef) { Get-PerfTops ($PerfRef -replace "\{seed\}", $seed) } else { @{} }
  $runs += [pscustomobject]@{ Seed = $seed; Log = $log; Proc = $p; Start = Get-Date; State = "running"; Checked = 0; Ref = $ref }
  Note "seed $seed started (pid $($p.Id)), log $log"
  if ($s -ne ($Seeds -split ",")[-1]) { Start-Sleep -Seconds $StaggerSec }
}

$tick = 0
while (@($runs | Where-Object { $_.State -eq "running" }).Count -gt 0) {
  Start-Sleep -Seconds 15; $tick++
  foreach ($r in ($runs | Where-Object { $_.State -eq "running" })) {
    $finished = (Test-Path $r.Log) -and (Select-String -Path $r.Log -Pattern "\[XW\.Sim\] Trade routes|Cannot load the snapshot" -Encoding UTF8 -Quiet)
    if ($finished) { Start-Sleep -Seconds 3; Stop-Process -Id $r.Proc.Id -Force -ErrorAction SilentlyContinue; $r.State = "done"; Note "seed $($r.Seed) done in $([int]((Get-Date) - $r.Start).TotalMinutes) min"; continue }
    if ($r.Proc.HasExited) { $r.State = "exited"; Note "seed $($r.Seed) exited without finishing (see the log)"; continue }
    if (((Get-Date) - $r.Start).TotalMinutes -gt $LimitMin) { Stop-Process -Id $r.Proc.Id -Force -ErrorAction SilentlyContinue; $r.State = "timeout"; Note "seed $($r.Seed) stopped after $LimitMin min"; continue }
  }
  if ($tick % 4 -eq 0) {   # 每分钟看一次 [XW.Perf]
    $slow = $null
    foreach ($r in ($runs | Where-Object { $_.State -eq "running" })) {
      $tops = Get-PerfTops $r.Log
      foreach ($turn in ($tops.Keys | Where-Object { $_ -gt $r.Checked } | Sort-Object)) {   # 上次看过以后新打的每一截都比
        $r.Checked = $turn
        $msg = "seed $($r.Seed) turn $turn : top $([int]$tops[$turn]) ms per turn"
        if ($r.Ref.ContainsKey($turn)) { $msg += " (ref $([int]$r.Ref[$turn]))" }
        Note $msg
        if ($r.Ref.ContainsKey($turn) -and $tops[$turn] -ge 2 * $r.Ref[$turn]) { $slow = "seed $($r.Seed) turn $turn" }
      }
    }
    if ($slow) {
      Note "SLOW: $slow is 2x the reference; stopping all runs"
      foreach ($q in ($runs | Where-Object { $_.State -eq "running" })) { Stop-Process -Id $q.Proc.Id -Force -ErrorAction SilentlyContinue; $q.State = "stopped (slow)" }
    }
  }
}

$logs = @($runs | ForEach-Object { $_.Log } | Where-Object { Test-Path $_ })
$summary = "$Dir\${Tag}_summary.md"
& py -3 "$Root\Scripts\econ\seeds_summary.py" $Tag @logs --out $summary | Out-Null
Add-Content -Path $summary -Value ("`n" + (($runs | ForEach-Object { "- seed $($_.Seed): $($_.State)" }) -join "`n")) -Encoding UTF8
foreach ($r in $runs) { if (Test-Path $r.Log) { & py -3 "$Root\Scripts\econ\read_diag.py" $r.Log --tag "${Tag}_s$($r.Seed)" | Out-Null } }
Note "summary: $summary"
Note "remember: register this run at the end of Saved\tools\sim\runs.md (C0-21)"
