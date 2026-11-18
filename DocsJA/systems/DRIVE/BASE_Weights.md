# 規則 AI 重み表（规则 AI 权重表）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Weights` |
| 系統 | 駆動（AI・ツール）（`DRIVE`） |
| 層 | L1 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/DRIVE/规则AI权重表.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/AIRules` | `Source/XWCore/Public/World/AIRules.h`<br>`Source/XWCore/Private/World/AIRules.cpp` |

### データ表（`Content/XW/Data/`）

- `AIRules.csv`

### 骨格（共有データ）との関係

なし
<!-- AUTO:END -->

## 概要

規則 AI（規則による既定の判断。大規模言語モデルが答えないときも世界を回す層）が読む重みと閾値の表 `AIRules.csv` を保持し、国策による補正をかけて返すだけの系統。自分では何も判断しない。
読み手は規則 AI（王・城主・個人の決定、決定フレームワーク）、市民の割り当て、文化による境界拡張、城主の生産と土地購入、主人公の能力、LLM 窓口（`ModelDesk`）など。プレイヤーには直接見えないが、他国や代行中の自国の「性格の傾き」はほぼこの表と国策で決まる。

2026-10-14（解耦 J1）に規則 AI から分離した。名前空間は表名に合わせて `XWAIRules` のまま。交戦姿勢の表は規則 AI 側（`World/AITactics`、`XWAITactics`）に残っている。カード頭部は `refactor: 保留`。

## 構成要素

### 表 `Content/XW/Data/AIRules.csv`（列 `Kind,Key,Value,Note`）

| `Kind` | 内容 | 現在の行数 |
| --- | --- | --- |
| `ResearchUnlock` | 研究：解禁の種類ごとの点（`Key` は解禁種類 Id。例 `Institution` 3・`Regime` 3・`SequenceRank` 3・`Building` 2・`Policy` 1・`Edict` 1・`Unit` 0） | 13 |
| `ResearchBonus` | 研究：特定の解禁 Id への加点（`FoundMoreCities` 5） | 1 |
| `ResearchEffect` | 研究：星の効果 1 条ごとの点（`Default` 1） | 1 |
| `YieldWeight` | 産出の重み（`Food` 2・`Production` 1.5・`Gold` 0.8・`Science` 1・`Culture` 1・`Divinity` 1.2） | 6 |
| `LinePriority` | 生産する建物系列の優先度（`Worship` 4・`Learning` 4・`Trade` 3 ほか） | 11 |
| `Threshold` | 閾値（意味は `Note` 列） | 180 |

読表時の検査（`XWData` に `AIRules` として登録、熱再読込は `XW.Data.Reload`）：未知の `Kind`、`ResearchUnlock` の `Key` が解禁種類 Id でない、`YieldWeight` の `Key` が産出 Id でない、空キー・重複はエラー。`YieldWeight` は `EYieldType` の全種（現在 6 種）、`Threshold` はコード内の必須リストの全キーが一行も欠けてはならない。

### 関数（`Source/XWCore/Public/World/AIRules.h`、名前空間 `XWAIRules`）

| 関数・型 | 役割 |
| --- | --- |
| `GetWeight(Kind, Key, Default, Civ)` | ある `Kind` の重み。表になければ `Default`。`Civ` を渡すとその国の国策で補正 |
| `GetThreshold(Key, Civ)` | 閾値（必ず表にある）。`Civ` を渡すと国策で補正 |
| `WeightedYield(Yields, Civ)` | 1 つの産出を `YieldWeight` で 1 つの数に畳む（市民割り当て・境界拡張・城主の生産と土地購入で共用） |
| `GetKeys(Kind, Out)` | ある `Kind` に書かれた全キー（名前順）。表をまたぐ検査用 |
| `ParseAdjustList` / `FDirectionAdjust` / `FDirectionDef` | 「`類別 キー ×係数`」「`Threshold キー +数`」の並びを解析。国策表の `Leans` 列を読むのに使う |
| `SetPolicySources(FLeanSource)` | 国策側（`World/Policies`）が「ある国の立てている国策の傾き」を返す関数を登録。この系統から国策を呼び返さない |
| `GetDirectionThresholds` | 国策で補正できる閾値の一覧：`SettleMinPopulation`・`MaxSettlers`・`MaxPreachers`・`MaxExpeditions`・`EquipmentStockSurplus`・`WonderScore`・`MaxTrialTeams`・`TrialMaxDistance` |

## 主なルール

| ルール | 内容 |
| --- | --- |
| 国策の傾き | 国策表 `Policies.csv` の `Leans` 列に「類別 キー ×係数」「Threshold キー +数」を何項か書く（`ParseAdjustList`）。国がその国策を立てている間、規則 AI の重みと閾値を常に補正する。旧「方針」表・「方略の傾き」表は L3d-2 で国策表に統合、方針は 2026-11-08（D2-2）に削除 |
| 補正の計算 | `GetWeight` / `GetThreshold` に国を渡すと、係数を先に掛け、加算を後に足す。複数の国策は合算。立てていない・該当項目がなければ表の値をそのまま返す。閾値は `GetDirectionThresholds` の 8 キーだけ補正でき、他のキーや表にない項目を `Leans` に書くと `ParseAdjustList` が理由付きで拒否する |
| 研究の解禁点 | 解禁種類に「体制」`Regime`・「勅令」`Edict`・「機関」`Institution`（3）・「国策」`Policy`（1）を含む。後の 2 行は数値統一調整第 1 組（11-12）で追加（なかった頃は文化樹の幹が 0 点で研究されなかった）。国策そのものの選択は国策表の `AIWeight` で、この表ではない |
| 決定フレームワークの閾値（L8c3） | `KeepRatio` 0.5（同段の最良の何倍未満は抽選から外す）・`InertiaBonus` 1.3（いま実行中の選択肢の慣性）・`TendencyFactorSpan` 0.25（傾向を乗数 0.75～1.25 に変換する幅）・`GripMoodLine` 60 と `GripBoost` 30（心境が線に達すると劣勢機能が暴走）・`AIRecordsPerPerson` 5（1 人あたり残す決定記録数）。読むのは規則 AI の「決定フレームワーク」 |
| LLM 用の閾値 | `ModelCandidatesShown` 5・`ModelPeoplePerAsk` 4・`ModelRecentShown` 8・`MaxStoryRoutes` 6（`DRIVE.LLM` 参照） |
| 体制の選択 | 2026-11-08（D2-7）に削除。政体は 1 種固定。類別 `RegimeLean` と閾値 `RegimeNoNewCityPenalty`・`RegimeFewCities`・`RegimeManyCitiesFactor` も削除 |
| 判断しない | 保持と補正のみ。判断は呼び出し側 |

## 状態とセーブ

| 状態 | 説明 |
| --- | --- |
| 重みと閾値 | 読表時にメモリへ載せる（`Kind` → `Key` → 値）。セーブしない |
| 国策の傾き | ここには持たない。国が立てた国策は国の体制 `FCivilization::Regimes.Policies` にあり、国策側がセーブする |

セーブ欄なし。回合ごとの処理もなし。

## 文字表

なし（表の `Note` 列は人間向けの注で、ゲームには出ない）。国策の名前と説明は `Data.csv` の `Policies.<Id>.Name` / `.Description`（国策側の管轄）。

## 画面

なし（専用の画面はない）。決定がどの重みで選ばれたかは開発コマンド `XW.AI.Why <人物> [決定]` で見る。

## 長期実行と回帰

| 項目 | 内容 |
| --- | --- |
| 影響 | この表の値を変えると規則 AI の選択が変わり、長期実行は基線から分岐する。意図した変更なら基線を取り直し、その日の日志に書く |
| 先にモデル（C0-20） | 重み・閾値を調整する前に `Scripts/econ/model.py`（と関連する `Scripts/econ/model_*.py`）に代入して期待値を出す。長期実行はモデルの検証・較正に使い、数値の試行錯誤には使わない |
| 登録してから走らせる（C0-21） | 400 回合級の実行の前に `Saved/tools/sim/runs.md` を確認し、使える 1 局があればそれを読む。なければ「下一局」節に登録して他会話の検証項目を相乗りさせてから走らせ、終わったら表末に 1 行追記 |
| 実行 | 開発コマンド `XW.Sim.Run [turns=60] [seed] [width] [height]`（真の開局から無頭で回して統計を出す。`Source/XW/Private/Game/XWConsoleCommands.cpp`）。回帰判定は「理性保存誤差 0」「通常 / 先停再補（`XW.Sim.HoldRules 1`）の 2 局が行単位で一致し、基線とも一致」 |
| 場景テスト | `c-2-王的规则`・`c-3-城主的规则` が間接的に覆う |
