param([string]$Tag = "auto400", [int]$Turns = 400, [int]$Limit = 3000, [string]$Dir = "E:\epic\XW-redesign\Saved\tools\sim")
# 主角托管长跑（第一版落地 L8c5b，2026-10-27 用户定）：开局照真开局走到犹格文明，主角那一国以玩家的身份照规则兜底跑；单跑一局，默认 400 回合，不进回归基线
# 跑完看日志里的 [XW.Auto]（挡回合的事件每种出现 / 卡住几次、替身的指令、精力与劳累、主角死没死）与 [XW.Coverage]（这种局里 Player 项也算）
New-Item -ItemType Directory -Force $Dir | Out-Null
$exe = "E:\epic\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
# 别的会话的编辑器还开着就等（不杀别人的进程）
for ($i = 0; $i -lt 240; $i++) { if (-not (Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -like "UnrealEditor*" })) { break }; Start-Sleep -Seconds 15 }
$start = Get-Date
$log = "$Dir\sim_$Tag.log"; if (Test-Path $log) { Remove-Item $log }
$a = '"E:\epic\XW-redesign\XW.uproject" -ExecCmds="XW.Text.Lang zh-Hans,XW.Sim.Autopilot 1,XW.Sim.Run ' + $Turns + '" -unattended -nopause -nosplash -NullRHI -abslog="' + $log + '"'
$p = Start-Process -FilePath $exe -ArgumentList $a -PassThru
# Quit 不生效：看到最后一行「Trade routes」就自己收
$t = 0; while ($t -lt $Limit) { Start-Sleep 5; $t += 5; if ((Test-Path $log) -and (Select-String -Path $log -Pattern "\[XW\.Sim\] Trade routes" -Encoding UTF8 -Quiet)) { Start-Sleep 3; break } }
Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
"$Tag : " + [int]((Get-Date) - $start).TotalSeconds + " s, log $log"
