# 経歴（经历）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Experience` |
| 系統 | 社会（`SOCIETY`） |
| 層 | L2 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/SOCIETY/经历.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `BASE.Bonds`、`BASE.Story`、`DRIVE.LLM`、`DRIVE.RuleAI` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Experience` | `Source/XWCore/Public/World/Experience.h`<br>`Source/XWCore/Private/World/Experience.cpp` |
| `XWCore: World/ExperienceParams` | `Source/XWCore/Public/World/ExperienceParams.h` |
| `XWCore: Entity/ExperienceTypes` | `Source/XWCore/Public/Entity/ExperienceTypes.h` |
| `XWCore: World/Dossier` | `Source/XWCore/Public/World/Dossier.h`<br>`Source/XWCore/Private/World/Dossier.cpp` |

### データ表（`Content/XW/Data/`）

- `RelationEvents.csv`
- `Params.csv#Experience`
- `DossierEvents.csv`
- `Params.csv#Dossier`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Chronicle` | 読み |
| `BASE.Network` | 読み書き |
<!-- AUTO:END -->

## 概要

人物が何を経験してきたかを、その時点ごとに記帳する系統である。帳簿をつけるだけで、規則には直接影響しない。
記録は人物ごとの「生涯の記録」1 冊にまとまっている：経歴の区間と累計回数（瀕死になった、人を救った、都市を築いた……）と、大モデルに渡す一生の大事の短文（旧・人物記録）。
読み手は後天の人物特性（経歴の回数が線に届くと付く）、出自の人物特性（親の経歴）、ルール AI の個人目標の考量、物語の配役条件、大モデルの人物記憶、人物パネルの「生涯」欄と心の声。重要な人が死ぬと生涯の記録ごと「故人」として世界に永久に残る。

## 構成要素

| 種類 | 名前 | 役割 |
| --- | --- | --- |
| 構造体 | `FExperienceDef` | 経歴の種類 1 つ：`Id`、`Name`（文字表 `Experiences.<Id>.Name`）、`MergeTurns`（その種類の最初の行の値） |
| 構造体 | `FExperienceSegment` | 経歴の 1 区間：`Kind`、`FirstTurn`、`LastTurn`、`Count`、最初のときの相手 `Other`・都市 `City`・文明 `Civ` |
| 構造体 | `FExperienceTotal` | 種類ごとの永久累計：`Kind`、`Count`、`Segments`（区間が捨てられても減らない） |
| 構造体 | `FDossierEntry` | 生涯の記録 1 件：`Turn`、`Kind`、`bOtherSide`（相手側の記録か）、`Other`・`City`（その時点の名前）、`Importance`。文は保存せず、使うときに組み立てる（セーブ 211 から） |
| 構造体 | `FExperienceLog` | 1 人の生涯の記録（`FPerson::Experiences`）：`Totals`、`Segments`、`Notes`。`FindTotal`、`GetCount`、`GetSegmentCount`、`FindFirst`、`FindLast` |
| 構造体 | `FDeceasedRecord` | 故人 1 人：`Name`、死亡時の `Rank`、`Civ`、`BornTurn`、`DiedTurn`、`Cause`、生涯の記録 `Life`、追贈の爵 `PosthumousRank`、葬儀を賜ったか `bFuneral` |
| 構造体 | `FExperienceParams` | `Params.csv` の Experience 段（`MaxSegmentsPerKind`） |
| 構造体 | `FDossierParams` | `Params.csv` の Dossier 段（`MaxEntries`、`Shown`、`ImportanceWeight`、`RecencyWeight`、`RecencyDecay`、`DefaultImportance`） |

| 関数群 | 主な関数 |
| --- | --- |
| 経歴 | `XWExperience::GetDefs`、`FindById`、`FindByName`、`Record`（記録する）、`Describe`、`DescribeWorld` |
| 故人 | `XWExperience::IsNotable`（重要な人か）、`OnDying`（死の直前に故人へ写す）、`FindDeceased` |
| 短文（旧・人物記録） | `XWDossier::Add`、`OnExperience`（経歴の新しい区間を記録する）、`Select`（大モデルに渡す数件を選ぶ）、`Describe`（1 件を文にする：`Prompt` は大モデル向けで常に中国語・「第 N 年：」付き、`Life` は人物パネルの生涯で現在の言語・年なし）、`ExportJson` |

処理の流れ：関係規則が世界イベント・死亡通知・信号を聞き、関係イベント表を行順に精算する。表末尾の `Experience.<Id>` 行で `XWExperience::Record` を呼ぶ（同じ出来事では関係が先、経歴が後）→ 新しい区間を開いたときは `XWDossier::OnExperience` で短文を 1 件追加 → `DossierEvents.csv` に載った世界イベントも `XWDossier` が聞いて短文にする → 物語はターンの精算時に読む。

## 主なルール

| 規則 | 内容 |
| --- | --- |
| 記帳だけ | 経歴そのものは規則を動かさない。読むのは人物特性、出自の人物特性、ルール AI の考量、物語の条件、大モデルの人物像、人物パネル |
| 種類の定義 | 経歴は関係イベント表 `RelationEvents.csv` の、`Kind` が `Experience.<経歴 Id>` の行で定義する（現在 37 種、39 行）。列は `Id`、`Event`（世界イベント Id / `Chronicle.<種類>` / `MonsterSlain`）、`From`（誰に記すか）、`To`（区間の相手＝ `To` の最初の 1 人）、`Kind`、`Condition`（`CountIs0` / `CountIs1` / `CountIs2` / `CountAtLeast1`、`AmountIs3`、`AmountBelow0`、`AmountAtLeast1` など）、`MergeTurns`。経歴 Id はセーブと物語条件に使うので変えない |
| 主な種類 | 瀕死になった、人を倒した、怪物を仕留めた、救われた、人を救った、処刑した、戦った、昇格した、布教に成功した、落ち葉の地で何かを拾った、探索を終えた、探索で一章進めなかった、都市を築いた、追放された、故郷を失った、最愛の人を失った、投獄された、捕虜になった、寵を失った、封じられた、降格された、減俸された、隠し立てが露見した、勅命に背いた、務めを完璧にこなした、務めをしくじった、密かな務めが露見した、伴侶に裏切られた、特赦を受けた、爵を削られた、爵を回復した、考課で上 / 下を得た、子をもうけた、王位を継いだ、爵位を継いだ、常ならぬ振る舞い |
| 新しい 4 種 | 子をもうけた `HadChild`：子の出生（信号 `Signal.Born`）で両親それぞれに記し、相手は子。王位を継いだ `Crowned`：年代記「王の交代」（`Chronicle.KingChanged`）で新王に記す。爵位を継いだ `InheritedFief`：勅令「襲爵の許可」（`ConfirmFiefHeir`）または「襲爵者の改立」（`ReassignFief`）の完了で継いだ人に記し、相手は王（2 行で 1 種）。常ならぬ振る舞い `NyarAnomaly`：ナイアーラトテップの憑依が明けた日（信号 `Signal.NyarLeft`）に宿主へ記す |
| ルール AI の考量 | 考量表 `AI/Considerations.csv` の入力 `Exp.<経歴 Id>`（`+` でつないだどれか 1 種）は、近 `GoalExpYears` = 5 年（`AIRules.csv`）にその経歴があれば 100、なければ 0。個人目標の「復讐」（瀕死・捕虜・投獄・最愛を失う・降格・爵を削られる）、「出世」（昇格・封じられる・考課で上）、「蓄財」（降格・爵を削られる・減俸）を押し上げる |
| 心の声 | 人物パネルの心の声は、恨み・恋慕・妬み・欲望がどれも線に届かないとき、近 `YogAbilities.InnerVoiceExpYears` = 10 年の目立つ経歴のうち最も新しい 1 つを語る（`Voice.Exp.<経歴 Id>`）。対象は最愛の人を失った、故郷を失った、投獄された、爵を削られた、救われた、人を救った、怪物を仕留めた、王位を継いだ、爵位を継いだ、子をもうけた。区間に相手がいれば `{Name}` に入れる。それもなければ性格のぼやきに移る |
| 合流 | 同じ種類の最後の区間から `MergeTurns` 年以内ならその区間に合流する（回数 +1、終了ターンを更新）。それ以外は新しい区間。`MergeTurns` = 0 は毎回別の区間 |
| 1 区間の中身 | 種類、開始・終了ターン、回数、最初のときの相手・都市・文明。種類ごとの累計回数と累計区間数は永久に数える |
| 区間の上限 | 1 人 1 種類につき `Experience.MaxSegmentsPerKind` = 64 区間。超えたら最も古い区間を捨てるが、最初の区間は必ず残す |
| 怪物退治 | 怪物が人に殺された（死亡通知で殺害者があり、献上ではない）とき、出来事 `MonsterSlain` として手を下した人に記す。怪物自身は記録しない |
| 生涯の短文 | 一生の大事を 1 文ずつ記し、大モデルにだけ見せる。出所は 2 つ：経歴が新しい区間を開いたとき（合流したときは記さない）と、`DossierEvents.csv`（39 行。うち世界イベント 23 種、残りは経歴の重要度）の世界イベント（結婚、離婚、恋人になった、行きずりの情事、禁じられた恋の露見、配偶者の裏切りの発覚、第三者の発覚、義兄弟の契り、誓いを破る、親友との仲違い、養子、処刑、捕虜、解放、命令拒否、恋のための命令拒否、神の注視、改宗、城主就任、家族を開く、族長になる、士気崩壊、奮起）。`Both` = Yes の出来事は相手側にも相手側の文で 1 件記す。文は記録時に作らず、使うときに `Describe` で組み立てる（相手と都市はその時点の名前、経歴名は現在の言語で経歴表から引く） |
| 短文の上限 | 1 人 `Dossier.MaxEntries` = 30 件。超えたら「重要度 × 最近さ」の最も低いものを捨てる。最近さ = `Dossier.RecencyDecay` = 0.9606 の「経過年数」乗 |
| 選び方 | 点 = `ImportanceWeight` 2 × 重要度 + `RecencyWeight` 0.5 × 最近さ。上位 `Dossier.Shown` = 5 件を大モデルに渡す（同点は元の順） |
| 重要度 | 表に書いた 0 ～ 1（結婚 0.8、処刑 0.9、最愛を失う 0.9、戦った 0.2 など）。表にない経歴は `Dossier.DefaultImportance` = 0.4 |
| 故人 | 死の直前に `XWExperience::IsNotable` で判定：主教以上、王、関係ネットワークで職守（組織と官爵の組 Post：城主・世継ぎ・指定担当など）か聖職 `Office.*` の身分を持つ、年代記に登場したことがある。重要な人は生涯の記録全体を `FXWWorld::Deceased` に写し、永久に残す。普通の人の記録は本人とともに消える。怪物は対象外 |
| 開発コマンド | `XW.Person.Exp <人>`（経歴の帳簿）、`XW.Dossier <人>`（短文の一覧）、`XW.Dossier export`（1 局分を JSON で `Saved/XW/Dossiers/` へ）。ヘッドレスの `XW.Sim.StoryWhy` を開けると、長期シミュレーションの最後に種類ごとの世界合計と区間が最も多い人の帳簿を出す |

## 状態とセーブ

| 項目 | 内容 |
| --- | --- |
| 持つ状態 | 人物ごとの `FPerson::Experiences`（`FExperienceLog`：`Totals`、`Segments`、`Notes`）。世界の故人表 `FXWWorld::Deceased`（`TMap<FPersonHandle, FDeceasedRecord>`）。種類表は読み込み結果 |
| セーブ（人物） | `FPerson::operator<<` の中で `Experiences` を書く。`FExperienceLog` は `Totals`、`Segments`、`Notes` の順。区間は `Kind`、`FirstTurn`、`LastTurn`、`Count`、`Other`、`City`、`Civ`。累計は `Kind`、`Count`、`Segments`。短文は `Turn`、`Kind`、`Text`、`Importance` |
| セーブ（世界） | `Deceased` 区画（並べ替えて書く）。1 件は `Name`、`Rank`、`Civ`、`BornTurn`、`DiedTurn`、`Cause`、`Life`、`PosthumousRank`、`bFuneral` |
| ターン時序 | 世界イベントが記録された時点で、関係規則の聞き手の中で関係と同じ回に記す。年次処理はない |

## 文字表

| ファイル | キー接頭辞 |
| --- | --- |
| `Content/XW/Text/<言語>/Data.csv` | `Experiences.<経歴 Id>.Name`（経歴の表示名。日本語は「〜したことがある」の口語） |
| `Content/XW/Text/<言語>/Voice.csv` | `Voice.Exp.<経歴 Id>`（心の声で語る経歴の一言。相手は `{Name}`） |
| `Content/XW/Text/<言語>/Dossier.csv`（中国語・日本語） | `Dossier.<世界イベント種類>`（短文、相手側は `.Other`）、`Dossier.Turn`、`Dossier.Experience`、`Dossier.With`、`Dossier.At`（短文の部品） |
| `Content/XW/Text/zh-Hans/Prompt.csv` | `Prompt.Dossier.Header`（大モデルに渡すときの見出し） |

経歴名と心の声は `zh-Hans` と `ja` の両方にある。`Prompt.csv` は大モデル向けの文なので `zh-Hans` だけで、`ja` にはない。開発コマンドとログは英語で、文字表を使わない。

## 画面

| 画面 | 参照 |
| --- | --- |
| 人物パネル「人の心」ページの「生涯」欄（経歴と、その人が出てくる年代記を年ごとにまとめる）。故人のパネルは `XWExperience::FindDeceased` の記録を読む | `DocsJA/ui.md` の「人物パネル（人物面板）」行 |
| 人物パネルの心の声（近 10 年の目立つ経歴の一言） | 同上 |
