# ルール AI（规则 AI）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `DRIVE.RuleAI` |
| 系統 | 駆動（AI・ツール）（`DRIVE`） |
| 層 | L5 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/DRIVE/规则AI.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | `YOG.Faith`、`LAND.Trade`、`BASE.Experience`、`BASE.Story` |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Rules` | `Source/XWCore/Public/World/Rules.h` |
| `XWCore: World/Rules/RulesTurn` | `Source/XWCore/Private/World/Rules/RulesTurn.cpp` |
| `XWCore: World/Rules/RulesKing` | `Source/XWCore/Private/World/Rules/RulesKing.cpp` |
| `XWCore: World/Rules/RulesGovernor` | `Source/XWCore/Private/World/Rules/RulesGovernor.cpp` |
| `XWCore: World/Rules/RulesPeople` | `Source/XWCore/Private/World/Rules/RulesPeople.cpp` |
| `XWCore: World/Rules/RulesDispatch` | `Source/XWCore/Private/World/Rules/RulesDispatch.cpp` |
| `XWCore: World/Rules/RulesExpansion` | `Source/XWCore/Private/World/Rules/RulesExpansion.cpp` |
| `XWCore: World/Rules/RulesCombat` | `Source/XWCore/Private/World/Rules/RulesCombat.cpp` |
| `XWCore: World/Rules/RulesPromotion` | `Source/XWCore/Private/World/Rules/RulesPromotion.cpp` |
| `XWCore: World/Rules/RulesDispatchTree` | `Source/XWCore/Private/World/Rules/RulesDispatchTree.cpp` |
| `XWCore: World/Rules/RulesTrade` | `Source/XWCore/Private/World/Rules/RulesTrade.cpp` |
| `XWCore: World/Rules/RulesShared` | `Source/XWCore/Private/World/Rules/RulesShared.h` |
| `XWCore: World/RulesScratch` | `Source/XWCore/Public/World/RulesScratch.h` |
| `XWCore: World/RuleStats` | `Source/XWCore/Public/World/RuleStats.h` |
| `XWCore: World/BehaviorTree` | `Source/XWCore/Public/World/BehaviorTree.h`<br>`Source/XWCore/Private/World/BehaviorTree.cpp` |
| `XWCore: World/AIUtility` | `Source/XWCore/Public/World/AIUtility.h`<br>`Source/XWCore/Private/World/AIUtility.cpp` |
| `XWCore: World/AIDecisions` | `Source/XWCore/Public/World/AIDecisions.h`<br>`Source/XWCore/Private/World/AIDecisions.cpp` |

### データ表（`Content/XW/Data/`）

- `AI/*.json`
- `AI/Coverage.csv`
- `AI/Tendencies.csv`
- `AI/Considerations.csv`
- `AI/Options.csv`
- `Params.csv#AI`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Spatial` | 読み |
| `DRIVE.Commands` | 読み書き |
| `YOG.Reason` | 読み書き |
| `AGENT.Sequence` | 読み |
| `BASE.Network` | 読み書き |
| `BASE.Errands` | 読み書き |
| `BASE.Chronicle` | 読み |
| `BASE.Effects` | 読み |
<!-- AUTO:END -->

## 概要

大規模言語モデルに頼らない決定論的な AI（中国語では「规则兜底」とも呼ぶ）。各国の王・城主・派遣・一般の人・交戦を行動ツリーで動かし、出す命令はすべて指令層（`DRIVE.Commands`）の動詞を通す。
他国はこれだけで国を回し、ヨグの国でも神授されていない人と各都市の城主はこれで動く。交戦はすべてルールで決める（モデルには聞かない）。
王の宮廷部分（外交態度・御裁可・勅令・謀略）は `DRIVE.CourtAI`、プレイヤー側の自動操縦は `DRIVE.PlayerInput` が担い、どちらもここの関数を再利用する。
重み・閾値は `AIRules.csv` と `AI/*.csv`、ツリー構造は `AI/*.json` にあり、コードは葉のアルゴリズムだけを持つ。

## 構成要素

| 単位 | 主な識別子 | 役割 |
| --- | --- | --- |
| `World/Rules` | `XWRules::RunTurn`（`FRuleSkip` 版あり）、`DecideKing`、`DecideGovernor`、`ContinueBattles`、`TickJobErrands`、`TickDelegatedRescripts`、`PromotesWith`、`GetPromotionPicks`、`AnswerDealNow`、`DescribeStats`、`GetConfidenceDiag`；集計 `FRuleStats` | 1 ターン分のルール AI 本体と、各ツリーの葉（`PromoteOne`、`ReturnAppeasement`、`StaffSpecialists`、`SlotMortalSkills`、`EquipFromVault`、`BuyForPromotion`、`BuyContainLeaves`、`BuyAngelLeaves`、`KingSuppliesLeaves`、`OrderWonderForAngel`、`ExploreSites`、`PickSquad`、`PersonOnThreat`、`DecideGift`、`GetAuctionJoiners`、`IssueOne` など） |
| `World/BehaviorTree` | `XWAITree::RegisterLeaf`、`Run`、`ReloadAll`、`Validate`、`RegisterUtilityHandler`、`Describe`；`EAITreeKind`、`EAITreeNodeType` | JSON の行動ツリーを読み、葉を登録して走らせる。ノード種別 `Utility` は効用選択の決定点に処理を渡す |
| `World/AIUtility` | `XWAIUtility::GetTendency`、`GetTendencyFactor`、`IsInGrip`、`Consider`、`Score`、`Pick`、`PickAmong`、`PickBest`、`PickDry`、`Describe`；`FAICandidate`、`FAIScored`、`FAIRecord`、`FWorldAIRecords`、`FXWAIOptionRegistrar` | 意思決定の枠組み（傾向 × 考量 × 双効用抽選）と決定記録 |
| `World/AIDecisions` | `XWAIDecisions::RunKing`、`RunGoals`、`GetGoal`、`IssueAsKing`、`PreviewDecision`；`EAIApproach` | 総纲に沿って作り直した決定点（研究 `King.Research`、個人目標 `Person.Goal`） |

| ツリー（`Content/XW/Data/AI/`） | 誰が走らせるか |
| --- | --- |
| `King.json` | 王（研究・外交・供犠・贈り物・厭戦講和・使節・交易） |
| `Governor.json` | 城主（生産キュー・プロジェクト・交易路・鍛造・都市の行動） |
| `Dispatch.json` | 派遣（誰をどこへ出すか、市場の売買、昇格、術式の装備） |
| `Person.json` | 地図上の一般の人（処刑と捕獲 → 占領 → 遭敵対応 → 仕事 → 帰城） |
| `Battle.json` | 交戦キューで番が来た人 |

### 1 ターンの流れ（`XWRules::RunTurn`）

ターン開始の最後、各文明の決算の前に `FXWWorld` から呼ばれる（モデル使用時は `bHoldRuleAI` で止めて `RunHeldRules` で後から補う）。`AI.RuleAI` が切れていれば何もしない。

| 順 | 処理 | 備考 |
| --- | --- | --- |
| 0 | `PickErrandMethods` | 勅令の任務の進め方を選ぶ |
| 1 | 王：`DecideKing` → 発令 → `XWAIDecisions::RunCourt` | プレイヤーの国は飛ばす |
| 2 | プレイヤーの国だけ `XWAIDecisions::RunSchemeAdvice` | 年頭の謀略の献策 |
| 3 | 各都市：`DecideGovernor` → 発令 | ヨグの国の首都も含む |
| 4 | `RunPeople`（派遣ツリー → 一般の人） | 王と城主が今ターン出した命令を見てから動く |
| 5 | `XWAIDecisions::RunGoals`、`XWAssassins::RunPrivatePlots` | 個人目標、年頭の私的な暗殺 |
| 6 | `RunBattles` | 全文明の一般の人が動いた後に交戦ツリー |

## 主なルール

### 総覧

| 項目 | ルール |
| --- | --- |
| 対象 | 他国は全部。ヨグの国は王のルールを走らせず（プレイヤーが下す）、城主ツリーは首都も含めて走る。神授された人と主人公はプレイヤーの命令だけ。派遣ツリーは神授された人を選ばない |
| 未成年 | 個人指令を受けられない（`Minor`）。人を選んで個人指令を出す箇所はすべて未成年を飛ばし、拒否された命令は他の人を止めない（飛ばして次を試す） |
| 理由 | 命令ごとに `Reason` を書く。文は文字表 `Rule.Why.*` |
| 外派 | 都市から出す仕事（建設・建都・落葉の地の探査・布教・神跡挑戦・救出・出征・偵察・駐留）は任務台帳 `Errands.Walks` に記録。王本人以外は王が派遣の勅令（`SendExpedition` / `SendFoundCity` / `SendExplore` / `Preach` / `SendTrial` / `SendRescue` / `SendImprove` / `SendGarrison` / `SendScout`）を一隊一通下し、受諾判定を通れば出発する |
| 遭敵撤退 | 外派中の人は `RetreatEnemyDistance`（2）格以内に立っている脅威が見え、交戦中でなければ仕事を置いて帰城。国籍のない凡人は脅威に数えない |

### 決定の枠組み（`XWAIUtility`）

| 部分 | ルール |
| --- | --- |
| 傾向 | `AI/Tendencies.csv` の 11 項目。値の算出は人格モジュール（`XWPersonality::GetTendencyScore`）。心境「絶望・恐怖・怒り」のいずれかが `GripMoodLine`（60）以上なら劣勢機能に `GripBoost`（30）を足す。乗数 = 1 + (傾向 ÷ 100 − 0.5) × 2 × `TendencyFactorSpan`（0.25） |
| 考量 | `AI/Considerations.csv`：入力（`Tendency.` / `Function.` / `Net.` / `NetIn.` / `Mood.` / `Input.`）を Min ~ Max で正規化し曲線（Linear / Inverse / Step / Logistic）で 0 ~ 1 に |
| 選び方 | 重み = 基本重み × 候補の重み × 各考量 × 慣性（いま実行中の候補は `InertiaBonus` 1.3）。重み 0 を除く → 最上位の段だけ残す → 最良の `KeepRatio`（0.5）未満を除く → 重み付き抽選。乱数は（世界の種・ターン・人・決定点）から子ストリームを作り、世界の乱数を消費しない |
| 頻度 | 毎ターン / N ターンごと / 年頭 / 出来事時（`AI/Options.csv` の Cadence） |
| 記録 | 1 回ごとに上位 3 件を記録し、1 人 `AIRecordsPerPerson`（5）件保持。開発コマンド `XW.AI.Why` / `XW.AI.Try` |

### 研究と個人目標（`XWAIDecisions`）

| 決定点 | ルール |
| --- | --- |
| `King.Research` | 研究中でない幹ごとに、研究可能な星を「解禁物の点 ÷ 星の費用」で双効用抽選。果実の枝と次の果実への道に序列解禁分の重み、機構・政策の解禁にも重み（`AIRules.csv` の `ResearchUnlock.*`）。ヨグの国は臨世で王に委ねられる前は星位図の順で代わりに選ぶ |
| `Person.Goal` | 自国の成人全員が年頭に考え、最低 `GoalMinYears`（2）年は維持（結仇・結婚・死別などで即再考）。候補：求愛・復讐・立身・蓄財・家族・敬神・注視を求める（基本重み 3）・求知・なし（0.35）。関係網の Aim として書き、派遣・受諾・昇格・私的暗殺などがそれを読む（例：求知 → 探索系に × `GoalJobLean` 1.5） |

### 城主・派遣・一般の人

| 項目 | ルール |
| --- | --- |
| 生産 | 修理優先。建物は産出の重み ÷ 費用。都市が不安なら安寧 1 点ごとに `UnrestSerenityWeight`（16）を加点。天使の昇格を待つ主教がいれば `OrderWonderForAngel` で本途径の神跡を建都計画より先に積む（プレイヤーの国は除く） |
| 探索 | 神跡は推定勝率（全隊の神性 ÷（全隊の神性 + 守護者の体力））が `TrialMinSuccessRate`（0.5）以上で派遣。その他の探索点は最寄り都市から `ExploreSiteMaxDistance`（12）格以内・勝率 `ExploreSiteMinChance`（0.4）以上、同時 `MaxExploreTeams`（1）隊。落葉の地の探査は 1 都市 `MaxExplorersPerCity`（3）人・下限 `MaxExplorers`（12）人、葉だけ足りない昇格待ちがいれば `PromoteNeedExtraExplorers`（3）人追加 |
| 昇格 | 文明ごと毎ターン最大 1 人。王がどれだけ上げたいか（`PromoteWish`）順に、首都の庫の葉を賜って `CanPromote` を試し、だめなら返して次の人へ |
| 葉の返却 | 年頭 `ReturnAppeasement`：次の段に使える葉は残し、理性・神性で詰まっている人は昇格への自信（`IsConfidentToPromote`、線 `ConfidenceLine` 40）がある時だけ残す。それ以外は所在都市の市場に委託販売 |
| 王の買い付け | 年頭、選ばれた天使の容納用（`BuyContainLeaves`）と葉だけ足りない主教の完全な葉（`BuyAngelLeaves`）を、首都の庫から賜り、足りなければ国庫で各国市場から安い順に買う。国庫不足ならその年は買わない |
| 装備・術式 | 装備の良し悪しは「加値 × 得意倍率」（`EquipValueFor`）。空きの構築術式枠には解禁済みの術式を流派と武器の相性で選んで 1 ターン 1 本 |
| 交易・競売 | 派遣ツリー最後の葉 `Trade`：市場で自分の昇格に要る葉を買う、年頭に王と城主が出品、別国の出品には国ごとに 1 人だけ入札。数値は `AIRules.csv` の `Trade*` |
| 贈り物 | 年 1 回、王への忠誠が最も低くかつ `Tastes.AiGiftLoyaltyBelow`（40）未満の城主・役職者に、好きな珍品か補える葉・装備を贈る |
| 交戦 | 届く範囲の仇（恨み ≥ `GrudgeTargetLine` 30）を先に狙う。投降した者は捕獲、瀕死の信徒以上は捕らえ凡人は処刑。大切な人が `CherishedStayDistance`（3）格以内に倒れていれば撤退しない |
| 結盟の申し出 | 脅かされている王がヨグの国に友好的なら、返答期限 `Pacts.AllianceOfferTurns`（5）ターンの来書を関係網に記録し、首席が主人公に上奏する |

### 長期実行と回帰

| 項目 | 内容 |
| --- | --- |
| 回帰の判定 | ルール AI はモデルを使わない限り決定論的。`AGENTS.md` 第九節：① 理性の保存誤差 0.0000、② 100 ターン 2 局（通常 / `XW.Sim.HoldRules 1` の「止めてから補う」）が互いに、かつ基準線と行単位で一致（比べるのは `[XW.Sim]` 行）。意図した規則変更なら基準線を記録し直し、その日の日誌に書く |
| 覆盖診断 | `XW.Sim.Run` 400 ターン 1 局（`Scripts/run_coverage.ps1`）。`AI/Coverage.csv` に沿って `[XW.Coverage]` を出し、各国の拒否された命令（`RuleRejected`）と鍛造の詰まり（`CraftSkipped`）も集計に出る |
| 場景テスト | `XW.Core.Scenarios` のうち「測る系統」に `DRIVE.RuleAI` を書いた場景（c-2、c-3、d-1 ~ d-7、e-1 ~ e-5、f-1 ~ f-6、yog-4） |
| 詳細 | 開発コマンド・スクリプト・`runs.md`・数値モデル・自動化テスト 22 項は `DRIVE_PlayerInput.md` の「長期実行と回帰」 |

## 状態とセーブ

| 状態 | セーブ | 説明 |
| --- | --- | --- |
| `Errands.Walks`（`FPersonJob`） | 入る | 1 人 1 件の外派の仕事：種類、出発都市、目標の格・都市、開始ターン、連敗数 |
| `FXWWorld::AIRecords`（`FWorldAIRecords`） | 入る（`AIRecords`） | 決定記録 |
| 関係網の `Approach`、`Aim*`、`PactAllianceOffer` | 関係網と一緒に入る | 外交態度・個人目標・結盟来書の期限 |
| `FXWWorld::RuleStats`、`XWDiag` の計数 | 入らない | 長期実行の読み取り用 |
| `bRulesRunPlayerCiv` / `bPlayerStandIn` | 入らない | 自動操縦の 2 つのスイッチ（`DRIVE.PlayerInput`） |

ルール AI を変えたら、セーブ形式が変わらなくても長期実行の基準線を記録し直す。

## 文字表

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `Content/XW/Text/<言語>/Core.csv` | `Rule.Why.*` | 命令の理由（117 件） |
| 同上 | `Rule.Delegate.*`、`Rule.JobEnd.*` | 代理裁可・外派の終わり方の文 |
| 同上 | `AITree.<ツリー>.*` | 葉の説明 |
| `Content/XW/Text/<言語>/Enums.csv` | `Enum.EAITreeKind.*`、`Enum.EAITreeNodeType.*` | ツリー名・ノード種別名 |

`<言語>` は `zh-Hans` と `ja`。

## 画面

専用画面はない。結果は他の画面に出る：

| 出る場所 | 参照 |
| --- | --- |
| 命令の理由・人物の行動 | `DocsJA/ui.md` の「人物面板」の行 |
| 外派の仕事・任務 | `DocsJA/ui.md` の「差事」の行 |
| 結盟の申し出の上奏 | `DocsJA/ui.md` の「呈册页」の行 |
| 市場の売買・委託販売 | `DocsJA/ui.md` の「集市」の行 |
