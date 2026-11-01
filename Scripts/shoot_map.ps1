param([string]$Tag = "lamb", [int]$Limit = 200, [string]$Extra = "")
# 画风重做：起一个游戏窗口、自动开新局建首都，按几个时段截地图（画风核对用；做法同 2026-11-01 L9a-16 的进游戏截图）。
# 网页层点「新游戏」→ 向导「开始」→ 跳过开场剧情 → 推荐地点建首都 → 停昼夜 → 白天 / 黄昏 / 夜里各截一张。
# 截图在 Saved\Screenshots\WindowsEditor\。会弹出一个游戏窗口一两分钟；别的会话的编辑器开着就等。
# $Extra：再加几条延时命令（逗号分隔，同 -ExecCmds），例如 "XW.Dev.Later 120 XW.Look.Find Forest"
$exe = "E:\epic\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe"
for ($i = 0; $i -lt 120; $i++) { if (-not (Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -like "UnrealEditor*" })) { break }; Start-Sleep -Seconds 10 }
$log = "E:\epic\XW-redesign\Saved\Logs\shoot_$Tag.log"; if (Test-Path $log) { Remove-Item $log }
$js = "XW.Web js import('https://xwui.local/xw.mjs').then(m=>m.action"
$cmds = @(
	"XW.Dev.Later 25 $js('shell.new'))",
	"XW.Dev.Later 55 $js('wizard.start'))",
	"XW.Dev.Later 75 $js('story.skip'))",
	"XW.Dev.Later 80 $js('story.skip'))",
	"XW.Dev.Later 85 XW.Capital.Click recommended",
	"XW.Dev.Later 88 XW.Capital.Confirm",
	"XW.Dev.Later 92 XW.Look.Find City 900","XW.Dev.Later 95 XW.Lamb.Cycle 0",
	"XW.Dev.Later 96 XW.Lamb.Hour 10",
	"XW.Dev.Later 100 HighResShot 1600x900",
	"XW.Dev.Later 104 XW.Lamb.Hour 18",
	"XW.Dev.Later 108 HighResShot 1600x900",
	"XW.Dev.Later 112 XW.Lamb.Hour 23",
	"XW.Dev.Later 116 HighResShot 1600x900"
) -join ","
if ($Extra) { $cmds = $cmds + "," + $Extra }
$a = '"E:\epic\XW-redesign\XW.uproject" -game -windowed -ResX=1600 -ResY=900 -nosplash -ExecCmds="' + $cmds + '" -abslog="' + $log + '"'
$p = Start-Process -FilePath $exe -ArgumentList $a -PassThru
$t = 0; while ($t -lt $Limit -and -not $p.HasExited) { Start-Sleep 5; $t += 5 }
Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
"$Tag : $t s, log $log"
Get-ChildItem "E:\epic\XW-redesign\Saved\Screenshots\WindowsEditor" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 4 FullName, LastWriteTime

