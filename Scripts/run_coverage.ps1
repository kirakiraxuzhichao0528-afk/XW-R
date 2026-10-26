param([string]$Tag = "d400", [int]$Turns = 400, [int]$Limit = 3000, [string]$Dir = "E:\epic\XW-redesign\Saved\tools\sim")
# 覆盖诊断（第一版落地 L8c1-7，2026-10-26 用户定）：只跑「照常」一局，默认 400 回合；回归基线照旧是 100 回合两局（docs/基地/测试与长跑脚本.md 第二节）
# 跑完看日志里的 [XW.Coverage]（覆盖表）、[XW.Branch]（分叉量尺）、[XW.Econ] 与 [XW.Perf]（每 50 回合的经济快照与各系统耗时）
New-Item -ItemType Directory -Force $Dir | Out-Null
$exe = "E:\epic\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
# 别的会话的编辑器还开着就等（不杀别人的进程）
for ($i = 0; $i -lt 240; $i++) { if (-not (Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -like "UnrealEditor*" })) { break }; Start-Sleep -Seconds 15 }
$start = Get-Date
$log = "$Dir\sim_$Tag.log"; if (Test-Path $log) { Remove-Item $log }
$a = '"E:\epic\XW-redesign\XW.uproject" -ExecCmds="XW.Text.Lang zh-Hans,XW.Sim.Run ' + $Turns + '" -unattended -nopause -nosplash -NullRHI -abslog="' + $log + '"'
$p = Start-Process -FilePath $exe -ArgumentList $a -PassThru
# Quit 不生效：看到最后一行「Trade routes」就自己收
$t = 0; while ($t -lt $Limit) { Start-Sleep 5; $t += 5; if ((Test-Path $log) -and (Select-String -Path $log -Pattern "\[XW\.Sim\] Trade routes" -Encoding UTF8 -Quiet)) { Start-Sleep 3; break } }
Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
"$Tag : " + [int]((Get-Date) - $start).TotalSeconds + " s, log $log"
