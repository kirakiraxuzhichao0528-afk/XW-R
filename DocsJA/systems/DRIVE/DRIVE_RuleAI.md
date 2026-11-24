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
他国はこれだけで国を回し、ヨグの国でも神授されていない人と各都市の城主はこれで動く。交戦を含め、決定はすべてルールで決める（モデルには聞かない）。
「向こうがどうなっているか」の判断は自国の認知（認知地図、霧の三態）を読み、実行・経路探索・立てるかどうかは現状を読む。
王の宮廷部分（外交態度・御裁可・勅令・謀略）は `DRIVE.CourtAI`、プレイヤー側の自動操縦は `DRIVE.PlayerInput` が担い、どちらもここの関数を再利用する。
重み・閾値は `AIRules.csv` と `AI/*.csv`、ツリー構造は `AI/*.json` にあり、コードは葉のアルゴリズムだけを持つ。

## 構成要素

| 単位 | 主な識別子 | 役割 |
| --- | --- | --- |
| `World/Rules` | `XWRules::RunTurn`（`FRuleSkip` 版あり）、`DecideKing`、`DecideGovernor`、`ContinueBattles`、`TickJobErrands`、`TickDelegatedRescripts`、`GetPromotionPicks`、`IsHeldByService`、`ListExpandCandidates`、`RunExpandSlot`、`AnswerDealNow`、`DescribeStats`、`GetConfidenceDiag`；集計 `FRuleStats` | 1 ターン分のルール AI 本体と、各ツリーの葉（`PromoteOne`、`ReturnAppeasement`、`StaffSpecialists`、`SlotMortalSkills`、`EquipFromVault`、`BuyForPromotion`、`BuyContainLeaves`、`BuyAngelLeaves`、`KingSuppliesLeaves`、`OrderWonderForAngel`、`ExploreSites`、`ExploreInitiative`、`FindImproveTarget`、`PickSquad`、`PersonOnThreat`、`DecideGift`、`GetAuctionJoiners`、`IssueOne` など）。認知を読む判断：`IsFoundableNow`（`RulesExpansion.cpp`）、`IsScoutFrontier`（`RulesPeople.cpp`）、`ExpeditionTargets` / `FindTargetNear` / `DoExpedition`（`RulesCombat.cpp`） |
| `World/BehaviorTree` | `XWAITree::RegisterLeaf`、`Run`、`ReloadAll`、`Validate`、`RegisterUtilityHandler`、`Describe`；`EAITreeKind`、`EAITreeNodeType` | JSON の行動ツリーを読み、葉を登録して走らせる。ノード種別 `Utility` は効用選択の決定点に処理を渡す |
| `World/AIUtility` | `XWAIUtility::GetTendency`、`GetTendencyFactor`、`IsInGrip`、`Consider`、`Score`、`Pick`、`PickAmong`、`PickBest`、`PickDry`、`Describe`；`FAICandidate`、`FAIScored`、`FAIRecord`、`FWorldAIRecords`、`FXWAIOptionRegistrar` | 意思決定の枠組み（傾向 × 考量 × 双効用抽選）と決定記録 |
| `World/AIDecisions` | `XWAIDecisions::RunKing`、`RunGoals`、`GetGoal`、`IssueAsKing`；`EAIApproach` | 総綱に沿って作り直した決定点（研究 `King.Research`、個人目標 `Person.Goal`） |

| ツリー（`Content/XW/Data/AI/`） | 誰が走らせるか |
| --- | --- |
| `King.json` | 王（研究は効用選択ノード、外交の葉〔厭戦講和・使節・交易〕、贈り物の葉）。供犠は王ツリーにない |
| `Governor.json` | 城主（生産キュー・プロジェクト・交易路・鍛造・都市の行動） |
| `Dispatch.json` | 派遣（救出・建都・改良・探査・布教・神跡挑戦・探索点・専門職・葉の返却・昇格・術式の装備・装備・交易）。出征はない（他国の単独枠）。開拓の葉は職守の担当者が経手する（「二つの入口」） |
| `Person.json` | 地図上の一般の人（処刑と捕獲 → 占領 → 遭敵対応 → 仕事 → 帰城） |
| `Battle.json` | 交戦キューで番が来た人 |

### 1 ターンの流れ（`XWRules::RunTurn`）

ターン開始の最後、各文明の決算の前に `FXWWorld` から呼ばれる（モデル使用時は `bHoldRuleAI` で止めて `RunHeldRules` で後から補う）。`AI.RuleAI` が切れていれば何もしない。

| 順 | 処理 | 備考 |
| --- | --- | --- |
| 0 | `PickErrandMethods` | 勅令の任務の進め方を選ぶ |
| 1 | 王：`DecideKing` → 発令 → `XWAIDecisions::RunCourt` | プレイヤーの国は飛ばす。`RunCourt` の最後に在外の職守の指名と単独枠（`DRIVE.CourtAI`） |
| 2 | プレイヤーの国だけ `XWAIDecisions::RunSchemeAdvice` | 年頭の謀略の献策 |
| 3 | 各都市：`DecideGovernor` → 発令 | ヨグの国の首都も含む |
| 4 | `RunPeople`（派遣ツリー → 一般の人） | 王と城主が今ターン出した命令を見てから動く |
| 5 | `XWAIDecisions::RunGoals`、`XWAssassins::RunPrivatePlots` | 個人目標、年頭の私的な暗殺 |
| 6 | `RunBattles` | 全文明の一般の人が動いた後に交戦ツリー |

## 主なルール

### 総覧

| 項目 | ルール |
| --- | --- |
| 対象 | 他国は全部。ヨグの国は王のルールを走らせず（プレイヤーが下す）、城主ツリーは首都も含めて走る。派遣ツリーは正式ゲームでも走る（`bRulesRunPlayerCiv`）が、開拓はプレイヤーが臨世で指名した職守だけが行う。神授された人と主人公はプレイヤーの命令だけ。派遣ツリーは神授された人を選ばない |
| 未成年 | 個人指令を受けられない（`Minor`）。人を選んで個人指令を出す箇所はすべて未成年を飛ばし、拒否された命令は他の人を止めない（飛ばして次を試す） |
| 理由 | 命令ごとに `Reason` を書く。文は文字表 `Rule.Why.*` |
| 外派 | 都市から出す仕事（建設・建都・落葉の地の探査・布教・神跡挑戦・救出・出征・偵察・駐留）は任務台帳 `Errands.Walks` に記録。王本人以外は王が派遣の勅令（`SendExpedition` / `SendFoundCity` / `SendExplore` / `Preach` / `SendTrial` / `SendRescue` / `SendImprove` / `SendGarrison` / `SendScout`）を一隊一通下し、受諾判定を通れば出発する。選ぶのは出せる人だけ（主人公でない・成年・手元に進行中の任務がない） |
| 遭敵撤退 | 外派中の人は `RetreatEnemyDistance`（2）格以内に立っている脅威が見え、交戦中でなければ仕事を置いて帰城。国籍のない凡人は脅威に数えない |
| 感知は認知を読む | 下の「感知は認知を読む」節 |

### 決定の枠組み（`XWAIUtility`）

| 部分 | ルール |
| --- | --- |
| 傾向 | `AI/Tendencies.csv` の 11 項目。値の算出は人格モジュール（`XWPersonality::GetTendencyScore`）。心境「絶望・恐怖・怒り」のいずれかが `GripMoodLine`（60）以上なら劣勢機能に `GripBoost`（30）を足す。乗数 = 1 + (傾向 ÷ 100 − 0.5) × 2 × `TendencyFactorSpan`（0.25） |
| 考量 | `AI/Considerations.csv`：入力（`Tendency.` / `Function.` / `Net.` / `NetIn.` / `Mood.` / `Input.`）を Min ~ Max で正規化し曲線（Linear / Inverse / Step / Logistic）で 0 ~ 1 に |
| 選び方 | 重み = 基本重み × 候補の重み × 各考量 × 慣性（いま実行中の候補は `InertiaBonus` 1.3）。重み 0 を除く → 最上位の段だけ残す → 最良の `KeepRatio`（0.5）未満を除く → 重み付き抽選。乱数は（世界の種・ターン・人・決定点）から子ストリームを作り、世界の乱数を消費しない |
| 決定点と選択肢 | `AI/Options.csv` 1 行 1 選択肢：段・基本重み・考量（掛け合わせ）。候補は各系統が `FXWAIOptionRegistrar(決定点, 選択肢, 生成関数)` で登録して出す。どれだけの頻度で考えるか（毎ターン・年頭・出来事時）は呼び出し側が決める。モデルには聞かない |
| 記録 | 1 回ごとに上位 3 件を記録し、1 人 `AIRecordsPerPerson`（5）件保持。開発コマンド `XW.AI.Why` / `XW.AI.Try` |

### 研究と個人目標（`XWAIDecisions`）

| 決定点 | ルール |
| --- | --- |
| `King.Research` | 研究中でない幹ごとに、研究可能な星を「解禁物の点 ÷ 星の費用」で双効用抽選。果実の枝と次の果実への道に序列解禁分の重み、機構・政策の解禁にも重み（`AIRules.csv` の `ResearchUnlock.*`）。さらに星の種類ごとに王の傾向を掛ける：禁忌の学の星 × 好奇（`R.Curious`）、文化の幹で機構・国策を解禁する星 × 従順と理智の平均（`R.Order`）、神々の星と次の果実への道 × 野心（`R.Ambition`）。ヨグの国は臨世で王に委ねられる前は星位図の順で代わりに選ぶ |
| `Person.Goal` | 自国の成人全員が年頭に考え、最低 `GoalMinYears`（2）年は維持（結仇・結婚・恋人になる・最愛を失う・注視される・配偶者を失うと即再考）。候補：求愛・復讐・立身・蓄財・家族・敬神・注視を求める（基本重み 3）・求知・なし（0.35）。心境（悲痛・怒り → 復讐、恐慌 → 家族、喜び → 求愛）と近 `GoalExpYears`（5）年の経歴（打ち倒された・捕らわれた・降格など → 復讐、昇格・受封 → 立身、降格・削爵・減俸 → 蓄財）を考量として掛ける。関係ネットワークの Aim として書き、派遣・受諾・昇格・私的暗殺などがそれを読む（例：求知 → 探索系に × `GoalJobLean` 1.5） |
| `Errand.Method` 任務のやり方 | 四維の高低 × 大胆との相性 × 任務の対象との関係（危険なやり方は恨み、穏当なやり方は気にかけ）× 個人目標（蓄財 → 費用最少、立身 → 進みが最速）× 恐慌（穏当なやり方だけ） |

### 城主・派遣・一般の人

| 項目 | ルール |
| --- | --- |
| 生産 | 修理優先。建物は産出の重み ÷ 費用。都市が不安なら安寧 1 点ごとに `UnrestSerenityWeight`（16）を加点。天使の昇格を待つ主教がいれば `OrderWonderForAngel` で本途径の神跡を建都計画より先に積む（プレイヤーの国は除く） |
| 探索 | 神跡は自国が発見済み・未勝利・挑戦者なし・難度が隊の最強者の序列 + 1 以下のものだけ、推定勝率（全隊の神性 ÷（全隊の神性 + 守護者の体力））が `TrialMinSuccessRate`（0.5）以上で派遣。その他の探索点は最寄り都市から `ExploreSiteMaxDistance`（12）格以内・勝率 `ExploreSiteMinChance`（0.4）以上、同時 `MaxExploreTeams`（1）隊。どこにも出せず、外の隊も手持ちの図もなければ、首都から 1 人を最寄りの見たことのない場所へ探路に出す（1 国 1 人、首都の外派枠が 2 以上残るときだけ）。落葉の地の探査は 1 都市 `MaxExplorersPerCity`（3）人・下限 `MaxExplorers`（12）人、葉だけ足りない昇格待ちがいれば `PromoteNeedExtraExplorers`（3）人追加 |
| 昇格 | 文明ごと毎ターン最大 1 人。王がどれだけ上げたいか（`PromoteWish`）順に、首都の庫の葉を賜って `CanPromote` を試し、だめなら返して次の人へ |
| 葉の返却 | 年頭 `ReturnAppeasement`：次の段に使える葉は残し、理性・神性で詰まっている人は昇格への自信（`IsConfidentToPromote`、線 `ConfidenceLine` 40）がある時だけ残す。それ以外は所在都市の市場に委託販売 |
| 王の買い付け | 年頭、選ばれた天使の容納用（`BuyContainLeaves`）と葉だけ足りない主教の完全な葉（`BuyAngelLeaves`）を、首都の庫から賜り、足りなければ国庫で各国市場から安い順に買う。国庫不足ならその年は買わない |
| 装備・術式 | 装備の良し悪しは「加値 × 得意倍率」（`EquipValueFor`）。空きの構築術式枠には解禁済みの術式を流派と武器の相性で選んで 1 ターン 1 本 |
| 交易・競売 | 派遣ツリー最後の葉 `Trade`：市場で自分の昇格に要る葉を買う、年頭に王と城主が出品、別国の出品には国ごとに 1 人だけ入札。数値は `AIRules.csv` の `Trade*` |
| 贈り物 | 年 1 回、王への忠誠が最も低くかつ `Tastes.AiGiftLoyaltyBelow`（40）未満の城主・役職者に、好きな珍品か補える葉・装備を贈る |
| 交戦 | 届く範囲の仇（恨み ≥ `GrudgeTargetLine` 30）を先に狙う。投降した者は捕獲、瀕死の信徒以上は捕らえ凡人は処刑。大切な人が `CherishedStayDistance`（3）格以内に倒れていれば撤退しない |
| 結盟の申し出 | 脅かされている王がヨグの国に友好的なら、返答期限 `Pacts.AllianceOfferTurns`（5）ターンの来書を関係ネットワークに記録し、首席が主人公に上奏する |

### 二つの入口（開拓は職守が行う）

| 項目 | ルール |
| --- | --- |
| 職守が開拓を行う | 開拓の葉（`DispatchExplorers`、`ExploreInitiative`、`DispatchSettler`、`DispatchTrialTeam`、`DispatchRescuers` の「都市から出す」部分、`DispatchPreachers`）は、機構の職守・他国の単独枠・候補の列挙のときだけ走る。職守は派遣ツリーの元の位置で処理される：その職守の担当者（`XWInstitutions::GetDutyDoer`。機構が引き受けていなければ指名された人、引き受けていれば機構の主事）が経手して元の選び方で出し、担当がいなければ出さない。対象は探索（落葉の地・探索点・探路）・布教・建都・神跡挑戦・救出で、どの国も同じ。ヨグの国で人がプレイヤーの命令を待っていても職守は走る。診断 `[XW.AI] Duty <職守>.<派出隊数>` |
| 機構経由の派遣 | 発令者は王のまま、経手者 `Delegate` に主事か指名された人を記す。受諾判定は王に対して行う。担い手が条件を出したら主事が王の授権で `XWObedience::AnswerByRule` に従いその場で答え、受ければ条件は国庫から払う。引き延ばし・拒否されたらその年は出さない。圧力・強行はしない。臨世の回数を使わない |
| 担当がいない | その年は誰もしない。王が臨世で自ら下す（最初の臨世から「専任の指名」ができ、回数を使わない） |
| 他国 | 宮廷が空いている在外の職守を指名し、出征と未指名の建都は単独枠で王が下す（`DRIVE.CourtAI`） |
| 候補の列挙 | `XWRules::ListExpandCandidates`：派遣ツリーの選び方で、この国が今出すであろう隊を列挙するだけ（世界は変えない）。勅令書（谕令单）と単独枠が使う |
| 城主が不在の都市 | 城主が空席か出城中なら、城主ツリーの命令は教区署の主事が経手、教区署がない（か人がいない）なら内殿執事院の主事。誰もいなければヨグの国はその年は生産を組まず、他国は王が自ら組む |
| 改良の経手 | 城主が在任で王でなければ城主が経手。城主が王本人か空席なら上の行。ヨグの国で経手する人がいなければその年は出さない |
| 改良は建都計画を先に | `FindImproveTarget`：その都市の建都計画に改良があれば最初の改良項目を取る（その格が自都市にあり、他人に取られておらず、見たことがあり、立てて、建てられ、都市の周りから歩いて行けるなら点数付けなしで向かう）。満たさなければ点数で選ぶ。規則の王は計画に改良を入れないので、他国は点数で選ぶ |
| 王の名の下に残るもの | ヨグの国の首都の城主ツリーのプロジェクト・交易路・鍛造、自動操縦の代役（`XWAutopilot`） |

### 感知は認知を読む

「向こうがどうなっているか」の判断は自国の認知（`World.GetBelievedMapOf(Civ)`、霧の三態 `IsExplored` / `IsVisible`、神跡は `XWExploration::IsKnownBy`）を読み、実行・経路探索・立てるかどうかは現状を読む。

| 判断 | 認知で読むもの | 現状で読むもの |
| --- | --- | --- |
| 建都の城址選び（`CitySites`）と建都する人の毎ターンの再確認（`DoFoundCity`） | 見たことのある格だけ。その格の地形・起伏・神跡は認知地図で判定（`IsFoundableNow`） | 領土、他都市との最小間距、立てるかどうか。遠くで見た場所が後で変わっていたら、近づいて見えた時点で選び直す。着いた後の「建都」指令も現状で検査する |
| 自動探索の縁（`IsScoutFrontier`） | 見たことがあり、認知地図で水でなく、未探索の格に接する格 | — |
| 出征の目標（`ExpeditionTargets`） | 巣穴の母は巣穴の格を見たことがあれば候補にし、目標は巣穴の格を記す（霧の中の巣母の位置は追わない） | — |
| 出征中の追跡（`FindTargetNear`、`DoExpedition`） | 目標の固定は自国から見えている敵だけ。目標の格が霧の中なら記した格へそのまま歩き（目標消失とは扱わない）、近づいて見えたら固定し直し、その群れに要る人数を数え直す | 経路、交戦 |

診断（`AI/Coverage.csv`）：`[XW.Coverage] BelievedMap.SettlerRecheck`（自国ではまだ建てられると思っているが実際にはもう建てられない城址へ向かっている人・ターン）、`BelievedMap.ExpeditionMarch`（出征隊が見えない目標の格へ歩いたターン、隊長で数える）。

### 長時間シミュレーションと回帰

| 項目 | 内容 |
| --- | --- |
| 回帰の判定 | ルール AI はモデルを使わない限り決定論的。`AGENTS.md` 第九節：① 理性の保存誤差 0.0000、② 100 ターン 2 局（通常 / `XW.Sim.HoldRules 1` の「止めてから補う」）が互いに、かつ基準線と行単位で一致（比べるのは `[XW.Sim]` 行）。意図した規則変更なら基準線を記録し直し、その日の日誌に書く |
| 覆盖診断 | `XW.Sim.Run` 400 ターン 1 局（`Scripts/run_coverage.ps1`）。`AI/Coverage.csv` に沿って `[XW.Coverage]` を出し（認知の計数 `BelievedMap.*` を含む）、各国の拒否された命令（`RuleRejected`、「指令.拒否コード」ごと）と鍛造の詰まり（`CraftSkipped`：`GearStockFull` / `NoMoney` / `NoAppeasement` / `NoLuxury` / `NoMoneyForMaterials` / `Check.<鍛造検査>`）も集計に出る |
| 場景テスト | `XW.Core.Scenarios` のうち「測る系統」に `DRIVE.RuleAI` を書いた場景（c-2、c-3、d-1 ~ d-7、e-1 ~ e-5、f-1 ~ f-6、yog-4） |
| 詳細 | 開発コマンド・スクリプト・`runs.md`・数値モデル・自動化テスト 22 項は `DRIVE_PlayerInput.md` の「長時間シミュレーションと回帰」 |

## 状態とセーブ

| 状態 | セーブ | 説明 |
| --- | --- | --- |
| `Errands.Walks`（`FPersonJob`） | 入る | 1 人 1 件の外派の仕事：種類、出発都市、目標の格・都市、開始ターン、連敗数 |
| `FXWWorld::AIRecords`（`FWorldAIRecords`） | 入る（`AIRecords`） | 決定記録 |
| 関係ネットワークの `Approach`、`Aim*`、`PactAllianceOffer` | 関係ネットワークと一緒に入る | 外交態度・個人目標・結盟来書の期限 |
| `FXWWorld::RuleStats`、`XWDiag` の計数 | 入らない | 長時間シミュレーションの読み取り用 |
| `bRulesRunPlayerCiv` / `bPlayerStandIn` | 入らない | 自動操縦の 2 つのスイッチ（`DRIVE.PlayerInput`） |

ルール AI を変えたら、セーブ形式が変わらなくても長時間シミュレーションの基準線を記録し直す。

## 文字表

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `Content/XW/Text/<言語>/Core.csv` | `Rule.Why.*` | 命令の理由（100 件） |
| 同上 | `Rule.Delegate.*`、`Rule.JobEnd.*` | 代理裁可・外派の終わり方の文 |
| 同上 | `AITree.<ツリー>.*` | 葉の説明 |
| `Content/XW/Text/<言語>/Enums.csv` | `Enum.EAITreeKind.*`、`Enum.EAITreeNodeType.*` | ツリー名・ノード種別名 |

`<言語>` は `zh-Hans` と `ja`。

## 画面

専用画面はない。結果は他の画面に出る：

| 出る場所 | 参照 |
| --- | --- |
| 命令の理由・人物の行動 | `DocsJA/ui.md` の「人物パネル（人物面板）」の行 |
| 外派の仕事・任務 | `DocsJA/ui.md` の「任務（差事）」の行 |
| 結盟の申し出の上奏 | `DocsJA/ui.md` の「奏上の冊（呈册页）」の行 |
| 市場の売買・委託販売 | `DocsJA/ui.md` の「市場（集市）」の行 |
