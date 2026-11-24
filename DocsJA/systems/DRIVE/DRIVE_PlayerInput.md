# 開発・長時間シミュレーションツール（开发与长跑工具）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `DRIVE.PlayerInput` |
| 系統 | 駆動（AI・ツール）（`DRIVE`） |
| 層 | L5 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/DRIVE/开发与长跑工具.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XW: Game/XWDemoPlayerController` | `Source/XW/Public/Game/XWDemoPlayerController.h`<br>`Source/XW/Private/Game/XWDemoPlayerController.cpp` |
| `XW: Game/XWDemoPlayerControllerShell` | `Source/XW/Private/Game/XWDemoPlayerControllerShell.cpp` |
| `XW: Game/XWDevCommands` | `Source/XW/Private/Game/XWDevCommands.h`<br>`Source/XW/Private/Game/XWDevCommands.cpp` |
| `XW: Game/XWDevCommandsCity` | `Source/XW/Private/Game/XWDevCommandsCity.cpp` |
| `XW: Game/XWDevCommandsPeople` | `Source/XW/Private/Game/XWDevCommandsPeople.cpp` |
| `XW: Game/XWDevCommandsUI` | `Source/XW/Private/Game/XWDevCommandsUI.cpp` |
| `XW: Game/XWDevCommandsWar` | `Source/XW/Private/Game/XWDevCommandsWar.cpp` |
| `XW: Game/XWDevCommandsWorld` | `Source/XW/Private/Game/XWDevCommandsWorld.cpp` |
| `XW: Game/XWConsoleCommands` | `Source/XW/Private/Game/XWConsoleCommands.cpp` |
| `XWCore: World/SimStats` | `Source/XWCore/Public/World/SimStats.h`<br>`Source/XWCore/Private/World/SimStats.cpp` |
| `XWCore: World/Autopilot` | `Source/XWCore/Public/World/Autopilot.h`<br>`Source/XWCore/Private/World/Autopilot.cpp` |
| `XWEditorTools: XWEditorToolsModule` | `Source/XWEditorTools/Private/XWEditorToolsModule.cpp` |

### データ表（`Content/XW/Data/`）

- `Sandbox/era-promotion.json`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Effects` | 読み書き |
| `BASE.Spatial` | 読み |
| `DRIVE.Commands` | 読み書き |
| `BASE.Chronicle` | 読み |
| `YOG.Reason` | 読み書き |
| `BASE.Network` | 読み書き |
| `AGENT.Sequence` | 読み |
| `BASE.Errands` | 読み書き |
| `BASE.Documents` | 読み書き |
<!-- AUTO:END -->

## 概要

プレイヤーがどう命令を出すか（地図上の入力を指令層の動詞に変える）と、開発者用のコンソールコマンド、そして長時間シミュレーション（ヘッドレスで何百年も回すシミュレーション）とその統計・自動操縦をまとめた系統。
プレイヤーの操作もすべて指令層（`DRIVE.Commands`）を通る（`C0-08`）。
自動操縦（中国語「托管」）には 2 系統ある：長時間シミュレーション・代役用の `XWAutopilot::RunTurn` と、正式ゲームで主人公の雑務だけ代わりにこなす `XWAutopilot::RunChores`。
数値調整は「モデルで先に計算 → 長時間シミュレーションで検証」の順で行い、長時間シミュレーションは複数会話で 1 局にまとめる（`C0-20`、`C0-21`）。

## 構成要素

| 単位 | 主な識別子 | 役割 |
| --- | --- | --- |
| `XW: Game/XWDemoPlayerController`（+ `XWDemoPlayerControllerShell.cpp`） | `AXWDemoPlayerController`：`SelectPerson`、`OrderSelectedTo`、`PassSelected`、`SelectCity`、`PressTurnButton`、`CollectPlayerEvents`、`SetLens`、`ShowNotice`、`PlayStory` ほか | 地図入力・選択・通知・物語の表示 |
| `XW: Game/XWDevCommands` | `XW_DEV_COMMAND` で登録する `XW.*` 開発コマンド群（`XW.AI.Why`、`XW.AI.Try`、`XW.Cmd`、`XW.Obs`、`XW.Look.Find`、`XW.Dev.Later`、`XW.Text.Lang` ほか） | ゲーム中の調査・操作 |
| `XW: Game/XWConsoleCommands` | `XW.Sim.Run`、`XW.Sim.RunFrom`、`XW.Replay`、`XW.Turn.Step`、`XW.Data.Reload`、`XW.Characters.Generate` と `XW.Sim.*` コンソール変数 | 長時間シミュレーションとデータ再読込 |
| `XWCore: World/SimStats` | `XWSimStats::Begin`、`OnTurnEnd`、`PrintSummary`、`PrintEconNow` | 長時間シミュレーションの統計（読むだけで世界を書かない） |
| `XWCore: World/Autopilot` | `XWAutopilot::Begin`、`RunTurn(World, bInGame)`、`RunChores`、`Report` | 自動操縦 |
| `XWEditorTools: XWEditorToolsModule` | `FXWEditorToolsModule` | エディタ専用モジュール。現在は美術テストレベルのツール（`ArtTest/`）だけ |
| データ | `Sandbox/era-promotion.json` | 砂場（`XW.Sandbox.Run`）の例：時代の進行と昇格の連鎖 |

## 主なルール

### 入力

| 項目 | ルール |
| --- | --- |
| 命令 | 操作はすべて指令層の動詞に変換。左クリックで選択、右クリックで命令。「移動」「攻撃」ボタンは先に目標を選び、次の左クリックで格を指定 |
| 自動操縦ボタン | 近くに脅威がいると使えず、理由（`Rule.Delegate.ThreatNearby` など、`XWRules::CheckDelegate`）を出す |
| 命令待ち | 主人公と神授された人だけ通知する（神授されていない人は自分の AI で動く） |
| 攻撃範囲 | 選択中の人の射程内の格に加え、`XWCombat::IgniteReachable` が認める敵の格も強調 |

### 開発コマンド

| 種類 | コマンド |
| --- | --- |
| ルール AI | `XW.AI.Why <人> [決定点]`（決定記録）、`XW.AI.Try <人> [決定点]`（11 傾向と試し選択、世界は変えない。決定点を省くと `King.EdictBundle` を試す）、`XW.AI.Tree`、`XW.Rules.Stats` |
| 指令と観測 | `XW.Cmd`（指令を出す）、`XW.Cmd.Log`、`XW.Obs` / `XW.Obs.City` / `XW.Obs.Civ` |
| 画面を開く | C3 の新画面を開く：`XW.Diplo.Panel`、`XW.Policy`、`XW.Oracle`、`XW.Star`、`XW.City.Tab`、`XW.Dev.GameOver`、`XW.Log.Toggle`、`XW.Map.Menu`、その他は `XW.UI.Show` |
| 撮影補助 | `XW.Look.Find`（地形・地貌・起伏で格を探してカメラを向ける。`NW` で神跡一覧、`City [#n]`、`D.<区域 Id>`）、`XW.Dev.Later <秒> <コマンド>` |
| その他 | `XW.Text.Lang <zh-Hans / ja>`（一時的に言語切替）、`XW.Data.Reload`、探索 `XW.Explore.*`、落葉の地 `XW.Leaf.*` など |
| 外交診断 | `XW.Sim.DiploProbe`、`XW.Sim.DealProbe`：`[XW.Diplo]`、`[XW.Deal]` をルール層から組み立てて英語で出す |

開発コマンドで出した命令も指令ログに入り、再生できる。開発用の出力は英語（`XW_DEV_LOG`）。

### 自動操縦の 2 系統

世界には実行時だけの 2 つのスイッチがある（セーブしない）：`FXWWorld::bRulesRunPlayerCiv`（ヨグの国の人をルールで動かす）と `FXWWorld::bPlayerStandIn`（主人公を代役が務める）。

| 場面 | スイッチ | 毎ターン呼ぶもの |
| --- | --- | --- |
| 通常の長時間シミュレーション `XW.Sim.Run` | 両方切 | なし（プレイヤーの国は誰も操作しない） |
| 主人公自動操縦の長時間シミュレーション（`XW.Sim.Autopilot 1` の後に `XW.Sim.Run`） | `XWAutopilot::Begin` が両方入れる | `XWAutopilot::RunTurn(World)`（`AdvanceTurn` の前） |
| 正式ゲームで `xw.game.autopilot 1` | 両方入（ゲームモードが毎ターン設定） | `XWAutopilot::RunTurn(World, true)`。年報も臨世への入口も出ない |
| 正式ゲーム（既定） | `bRulesRunPlayerCiv` だけ入 | `XWAutopilot::RunChores(World)` |

| `RunTurn`（代役） | 内容 |
| --- | --- |
| 開局（`Begin`、長時間シミュレーションのみ） | 推薦地の第 1 の格にヨグの首都を建て（都市名は提案どおり）、2 つのスイッチを入れる |
| 臨世 | 臨世の年なら段ごとに：「文書の裁可」段で王ツリーと `XWAIDecisions::RunCourt`（主人公名義）、「奏上の冊」段で案を提案どおり処理 |
| 毎ターン | 物語は常に第 1 選択肢 → 年頭に定例・表・任務の 3 組を内殿執事院（`Inst.Chamberlain`）の長に代理裁可させる → 王ツリー → `RunCourt(…, true)` → 条件交渉に `AnswerBargainsAsPlayer` → ヨグの能力（`bInGame` なら使わない）→ ターンを止める出来事を処理 |
| 名義 | 命令は主人公の名義・出所 `Player` で出し、勅令の関門と受諾判定を通る |
| ヨグの国の人 | `bRulesRunPlayerCiv` が入っていると他国と同じように派遣され行動する（建城の派遣を含む）。主人公自身は派遣せず、代わりに動かしもしない。交戦は規則 AI。首都の排産は自動操縦の有無にかかわらず城主ツリーが行う（プレイヤーは排産・購入を直接出せない。`DRIVE.Commands`） |
| ヨグの能力 | 年 1 回、王が最も信じない二級官の面板を見る（`YogPanel`）。探索中の隊に臨在（`YogPresence`）、最も危ない任務に運命を動かす（`YogFate`）。序列不足なら試すだけで `Ability.<能力>.Locked` と記録 |
| 止める出来事 | `ResolveEvents` が種類ごとに処理：物語は第 1 選択肢、命令待ちは待機 `Standby`、飢えは城内の最年長（王・主人公を除く）、後回しできるもの（信仰の動揺・倒れた人・布教される人）は `PutOff`、急ぎの上奏は突発の案を提案どおり処理してから再裁可し、残りは保留 `Hold`。3 周しても残れば `[XW.Auto] turn N stuck` |

| `RunChores`（正式ゲームの雑務） | 内容 |
| --- | --- |
| すること | 物語の第 1 選択肢、年頭の代理裁可の割り当て、止める出来事（`ResolveEvents`） |
| 止める出来事 | `RunTurn` と同じ処理。ただし代役がいないので急ぎの上奏（`Memorials`）の分岐は丸ごと飛ばし、突発の案はプレイヤーに残す（祈願欄に残り、開いている間は「この年を終える」を止める）。`stuck` にも数えない |
| しないこと | 王ツリーを走らせない：他国からの講和・交易の書簡は文書の裁可に回り（事由 `ForeignPeace`・`ForeignDeal`）、研究が空いていても補わない。`RunCourt` も呼ばない（臨世外で上奏を裁かず、心の声も読まない）。条件交渉にも答えない（勅令書の第 4 歩で答え、未回答は次のターンに消える。その指令は出なかったことになり、「この年を終える」は止めない） |

### 長時間シミュレーションの統計（`XWSimStats`）

| 出力 | 内容 |
| --- | --- |
| `[XW.Perf]`（50 ターンごと） | 系統ごとの 1 ターンあたりの時間と回数（`XWDiag`） |
| `[XW.Econ]`（50 ターンごと） | 国ごとの都市数・人数・食料・建物・国庫・各段の人数・昇格の詰まり、全体の生存者・怪物・関係・時代・葉の数 |
| `[XW.Chain]` | 果実の年、古神化、神跡の状態、選ばれた天使、葉の出入り |
| `[XW.Confidence]`（50 ターンごと） | 昇格への自信の判定数と詰まった年数 |
| `[XW.Coverage]`（終了時） | `AI/Coverage.csv` に沿った各遊び方の発生回数と、どの国が行ったか。中核の遊び方が下限 `Min` 未満なら BELOW、1 項目が類全体の上限 `MaxShare` を超えたら OVER。`Scope` が `Player`（プレイヤーだけ。主人公自動操縦の局では数える）・`Model`（現在この印の行はない）・`Later`・`Via:<同類の別項目>` の項目は「起きていない」に数えず、not counted に並べる |
| `[XW.Branch]`（終了時） | 国ごとの行動分布の余弦類似度、0.8 超は TOO ALIKE |
| `[XW.Era]`（終了時） | 古典・蒸気・神々の各時代に入った年（入っていなければ -1。`run_seeds.ps1` の要約が読む） |
| `[XW.Auto]` | 自動操縦の局だけ：ターン数と主人公の生死（序列）、命令の成否 `Cmd.<名>.<結果>`、王ツリー `King.<動詞>.<結果>`、出来事 `Event.<種類>.Seen / Stuck`、序列不足の能力 `Ability.<能力>.Locked` |

これらは `[XW.Sim]` 以外の接頭辞なので基準線の比較に入らない。

### 長時間シミュレーションと回帰

| 項目 | 内容 |
| --- | --- |
| 起動 | `UnrealEditor-Cmd.exe XW.uproject -ExecCmds="…" -unattended -nopause -nosplash -NullRHI -abslog=<パス>`。`-ExecCmds` のコマンド内にカンマは書けない（区切りになる）。`Quit` は効かないので終わったら自分でプロセスを止める |
| `XW.Sim.Run [ターン=60] [種] [幅] [高さ]` | 実際の開局からヘッドレスで回し統計を出す。大規模言語モデルには聞かない。前に置くコンソール変数：`XW.Sim.Autopilot 1`（主人公自動操縦、基準線には使わない）、`XW.Sim.HoldRules 1`（止めてから補う）、`XW.Sim.Replay <ログ>`（再生ログと隣の指令ログで再生して照合）、`XW.Sim.SaveAt 150+300+600` と `XW.Sim.SaveTag`（既定 `sim`。スナップショットを `Saved/XW/SimSnapshots/<タグ>_t<年>.xwsave` に保存）。診断用に `XW.Sim.DiploProbe`・`DealProbe`・`LedgerProbe`・`NetworkProbe`・`PersonalityProbe`・`PostsProbe`・`StoryWhy`・`UseLastConfig` もある |
| `XW.Sim.RunFrom <スナップショット> [年数=100]` | スナップショットから続きを回す。世界の読み取り値は通しで回した同じ年と行単位で一致し、統計類は読み込んだ年から数え直す |
| `XW.Sandbox.Run <名>` | `Content/XW/Data/Sandbox/<名>.json` を単独で回す（場景と同形式、`{"Do":"Report"}` で `[XW.Econ]`、`"Params"` でその砂場だけ数値を上書き）。テストには数えない |
| スクリプト（`Scripts/`） | `run_coverage.ps1`（既定 400 ターン 1 局、覆盖診断）、`run_autopilot.ps1`（既定 400 ターン、`XW.Sim.Autopilot 1`）、`run_seeds.ps1`（下の行）。ログは `Saved/tools/sim/` |
| 複数の種の並列実行 `run_seeds.ps1` | 地図の種（既定 3 つ）を `-StaggerSec`（既定 120 秒）ずつずらして起動し、同じ `XW.Sim.Run`（既定 600 年）を並列に回す。終わったら `Scripts/econ/seeds_summary.py` が `Saved/tools/sim/<タグ>_summary.md` を書く（50 年ごとの時代・人・都市・国庫・信徒 / 司祭 / 主教以上・理性の池・諸神の吸収・準神・`[XW.Perf]` の最大項目を「中央値（最低 ~ 最高）」で、各局が各時代に入った年、保存誤差、到達年）。各局は `read_diag.py` で連鎖庫にも入る（タグ `<タグ>_s<種>`）。任意：`-SaveAt`（スナップショット `<タグ>_s<種>_t<年>`）、`-FromTag` / `-FromTurn`（各種のスナップショットから続ける）、`-Extra`（追加コマンド）、`-PerfRef <ログ>`（同じ年の `[XW.Perf]` 最大項目が対照の 2 倍に達したら全局停止）、`-LimitMin`（1 局の上限分、既定 720）、`-Build`（先にビルド、Adaptive Unity 無効）。進捗は `<タグ>_progress.txt`。自分で起こしたプロセスだけを止める。回している間は DLL が占有され、他の会話のリンクが LNK1104 になる。`runs.md` への登記は `C0-21` どおり手で書く。`run_seeds.cmd` をダブルクリックすると、ビルドしてから 3 種 × 600 年、第 150 / 300 / 600 年のスナップショット付きで回す |
| 登記表 `Saved/tools/sim/runs.md`（`C0-21`） | 400 ターンを回す前に必ず見る。使える局があればそのログを読む。なければ「下一局」節に「誰が回すか・どの変更を入れるか・各会話が何を見るか」を登記し、他の会話が検証したいものを掛けるのを待ってから回す。回したら各自が自分の分を読み、表の末尾に 1 行追記 |
| 数値モデル `Scripts/econ/model.py`（`C0-20`） | 数値や規則を変えるときは先にモデルに代入して予想を出す（足りない部分はモデルを補う）。方案には「モデルで算出」と書く。長時間シミュレーションはモデルの検証・校正のためだけで、数値を試すためには回さない。`--run <タグ>` で読み込んだ局と照合、`--check` で `targets.csv` の合否 |
| 回帰の判定（`AGENTS.md` 第九節） | モデルを使わないとき世界は決定論的：① 理性の保存誤差 == 0.0000、② 100 ターン 2 局（通常 / `XW.Sim.HoldRules 1`）が互いに、かつ基準線と行単位で一致（`[XW.Sim]` 行）。意図した規則変更なら基準線を記録し直しその日の日誌に書く。出生プール `Saved/XW/Characters.json` の内容と順序が変わると分岐するので手で変えない |
| 自動化テスト 22 項 | `XW.Core.*` 11（`XW.Core.Scenarios` は `Content/XW/Data/Scenarios/*.json` を全部回す、`XW.Core.Determinism` ほか）、`XW.CM2D.*` 3、`XW.Render.*` 3、`XW.Shell.*` 5。一覧は `IMPLEMENT_SIMPLE_AUTOMATION_TEST` を検索。`-ExecCmds="Automation RunTests XW"` で回す |
| 場景 | この系統を測る場景は `yog-3-有人没命令与待命`、`yog-4-托管` |

## 状態とセーブ

| 状態 | セーブ | 説明 |
| --- | --- | --- |
| プレイヤーコントローラの選択中・命令待ちの状態 | 入らない | 実行時のみ |
| `bRulesRunPlayerCiv` / `bPlayerStandIn` | 入らない | ゲームモードまたは長時間シミュレーションが毎回設定 |
| 自動操縦の統計 | 入らない | メモリ内だけ（世界が変わるとはじめから数え直す） |
| 指令ログ | 入らない | 別ファイル（`DRIVE.Commands`） |
| スナップショット `*.xwsave` | 正式のセーブ形式 | セーブ版が上がると古いスナップショットは使えない |

## 文字表

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `Content/XW/Text/<言語>/Game.csv` | `Demo.*` | 地図画面の通知・ホットキー・物語ページのボタンなど |
| `Content/XW/Text/<言語>/UI_Shell.csv` | `UI.Shell.*` | 外殻の文言 |
| `Content/XW/Text/<言語>/UI_NewGame.csv` | `UI.Capital.*` | 首都選択 |
| `Content/XW/Text/<言語>/Menu.csv` | `SavePage.*` | セーブ失敗など |
| `Content/XW/Text/<言語>/Core.csv` | `Rule.Delegate.*`、`Doc.Demo.*` | 自動操縦できない理由、開発用の文書 |

開発コマンド・長時間シミュレーションの出力は英語で文字表を使わない。

## 画面

| 関係 | 参照 |
| --- | --- |
| 地図の選択・命令、正式入口（`xw.game.autopilot 1` のときは開かない） | `DocsJA/ui.md` の「権能欄・右クリックメニュー（权能栏与右键菜单）」「タイル強調層」の行 |
| 右クリックメニュー | `DocsJA/ui.md` の「権能欄・右クリックメニュー（权能栏与右键菜单）」「タイル小カード（地块）」の行 |
| 臨世（`RunChores` が手を出さない部分） | `DocsJA/ui.md` の「臨世の外殻（临世外壳）」の行 |
| 条件交渉への返答 | `DocsJA/ui.md` の「勅令書（谕令单）」の行 |
| 開発コマンドが開く画面 | `DocsJA/ui.md` の「外交パネル（外交面板）」「勅令書（谕令单）」「教廷（教廷）」「神託ページ（神谕页）」「星位図（星位图）」「都市パネル（城市面板）」「結末と本朝史（结局）」「年代記（编年史）」の行 |
