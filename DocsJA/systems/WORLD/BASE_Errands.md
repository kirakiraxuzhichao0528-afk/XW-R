# 任務（差事）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Errands` |
| 系統 | 世界基盤（`WORLD`） |
| 層 | L2 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/WORLD/差事.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Errands` | `Source/XWCore/Public/World/Errands.h`<br>`Source/XWCore/Private/World/Errands.cpp` |
| `XWCore: World/ErrandPlans` | `Source/XWCore/Public/World/ErrandPlans.h`<br>`Source/XWCore/Private/World/ErrandPlans.cpp` |

### データ表（`Content/XW/Data/`）

- `ErrandKinds.csv`
- `ErrandPlans.json`
- `RewardPools.csv`
- `Params.csv#Errands`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `YOG.Reason` | 読み書き |
| `BASE.Network` | 読み書き |
| `BASE.Chronicle` | 書き |
| `BASE.Effects` | 読み |
<!-- AUTO:END -->

## 概要

「人を遣わして 1 つの事をさせる」ための共有データ（骨格、原則 `C0-17`）。担当者 1 人または小隊、目標、授権（預ける金貨・神性）、期限、公然か隠密かを持ち、毎ターン進度と露見を判定し、成功時には評価を付けて報酬を抽選し、各段階で世界イベントを出す。
勅令の差遣・密命、改良の建設、布教・出征、探索、移住、行商、駐屯など、人が「今年何をしているか」はすべて 1 件の任務として記録される（1 人 1 件）。種類ごとの違いは種類表 `ErrandKinds.csv` に書き、流れは共通。
プレイヤー（化身）は勅令で任務を出し、任務画面で進み具合を見て、権能「血脈牽引」で運命を一押しできる。カード頭の `refactor` は「重做」（勅令書 6 欄、新しい任務種類など 2.0 の再設計が D8 で予定）。

## 構成要素

### データ構造（`World/Errands.h`）

| 名前 | 種類 | 中身 |
| --- | --- | --- |
| `FErrandParams` | 構造体 | `Params.csv` の Errands 段（下の「主なルール」に値） |
| `EErrandStatus` | 列挙 | `Active`・`Succeeded`・`Failed`・`Abandoned` |
| `EErrandGrade` | 列挙 | 評価：`Common`（普通）・`Medium`（中）・`High`（上）・`Perfect`（完璧） |
| `FErrandKindDef` | 構造体 | 種類表 1 行：`Id`・表示名・`bSecret`（隠密）・`DefaultTurns`（既定期限）・`Attributes`（進度に使う四能力）・`Secrecy`（秘匿度）・`RewardTags`・`bWalks`（歩く物）・`bOccupies`（手を塞ぐ）・`bOngoing`（続けてやる物） |
| `FErrand` | 構造体 | 任務 1 件：`Id`・`Kind`・`Issuer`（命じた者）・`Beneficiary`（報酬の受取先）・`Leader`・`Members`・`Target` / `TargetTile`・`Goal`・`Organization`（関係ネットワーク上の組織）・`GrantGold` / `GrantDivinity`・`StartTurn` / `Deadline`・`Progress`・`Exposures`・`Stage`・`Clues`・`Status`・`Grade`・`EndTurn`・`Rewards`・計画網の `PlanNode` / `PlanMethod` / `PlanTried`・`Case`（出どころの案件）・`FromCity`（出発した都市、移住のみ） |
| `FErrandOrder` | 構造体 | 任務を出す注文（`FErrand` の入力側 + `Turns`（0 = 既定期限）・`GrantFrom`（授権の出どころ、既定は国庫）） |
| `FRewardPoolRow` | 構造体 | 報酬プール 1 行：`Tags`・`Yield`・`Amount`・`Item`・評価 4 段の重み `Weights`・`Grade`（図面の品級） |
| `EPersonJobKind` / `FPersonJob` | 列挙・構造体 | 派遣作業（規則 AI が人を外へ出すとき）：`Improve`・`FoundCity`・`Explore`・`Preach`・`Trial`・`Rescue`・`Expedition`・`Scout`・`Garrison`・`Return`。行き先・目標都市・出発都市・隊の Id・開始ターン |
| `FXWErrands` | 構造体 | 全任務 `List`・`NextId`・運命を弾かれた任務 `Nudged`・歩きの帳簿 `Walks`（人 → `FPersonJob`）。世界の `FXWWorld::Errands` |

### 計画網（`World/ErrandPlans.h`、`ErrandPlans.json`）

| 名前 | 中身 |
| --- | --- |
| `FErrandPlanDef` / `FErrandNodeDef` / `FErrandMethodDef` | 任務種類ごとの網：子目標（節点）を順に進み、各子目標に手立てが数種。手立ては「進度に使う四能力・進度の速さ `ProgressPct`・秘匿度・費用の金貨・大胆さ `Bold`・次の子目標 `Next`」を変える |
| `XWErrandPlans::Find` / `FindNode` / `FindMethod` / `GetNext` | 網・節点・手立て・次の節点の検索 |

現在網があるのは 14 種：`Preach`・`Expedition`・`Training`・`Inspect`・`Watch`・`Proxy`・`Bribe`・`SowDiscord`・`Rumor`・`Incite`・`Scandal`・`Honeytrap`・`Hostage`・`Assassinate`。

### 関数（`XWErrands`）

| 関数 | 読み／書き | 役割 |
| --- | --- | --- |
| `Start` | 書き | 注文から 1 件開始。失敗理由：`UnknownKind`・`NoLeader`・`LeaderBusy`・`NoMember`・`MemberBusy`・`NotEnoughGold`・`NotEnoughDivinity` |
| `AddProgress` / `AddReward` / `SetDeadline` / `AddMember` / `SetLeader` / `SetMethod` | 書き | 使う側が進度を足す・手掛かりや報酬を記録・期限を変える・隊員を加える・隊長を替える・手立てを決める |
| `Abandon` / `Finish` / `Expose` | 書き | 放棄 / 使う側が成否を決めて終える / 露見させる |
| `Nudge` | 書き | 運命を弾く（次の判定を良い側へ 1 段） |
| `TickTurn` | 書き | 毎ターンの前進 |
| `SetSkimRate` | 登録 | 隊長の着服率の読み方（収入系統が登録） |
| `Find` / `FindKind` / `FindActiveOf` / `FindOngoingOf` / `GetActiveOf` / `CountActiveOf` | 読み | 任務・種類の検索、人がいま担っている任務（続けてやる物を除く / 続けてやる物） |
| `IsBusy` / `IsOccupied` / `GetOccupied` | 読み | 忙しいか（別の任務に出せない）、手が塞がっているか（耕作・建物での仕事から外す） |
| `GetProgressPerTurn` / `GetExposureChance` | 読み | 1 ターンの進度、露見確率 |
| `NeedsMethod` / `CanUseMethod` / `CanNudge` / `IsNudged` | 読み | 手立てが要るか・使えるか、弾けるか・弾かれているか |
| `Serialize` | — | セーブ |

### 1 件の流れ

| 段階 | 何が起きるか |
| --- | --- |
| 開始 `Start` | 種類・人・授権を検査 → 関係ネットワークに「任務」組織を作り、隊長に「任務隊長」「任務隊員」、隊員に「任務隊員」の標識（いずれも排他）→ 授権の金貨を国庫から隊長の懐へ、神性を隊長へ（持ち物の帳簿、経手人は隊長）→ 世界イベント `ErrandStarted` |
| 毎ターン `TickTurn` | 隊長不在なら生きている最初の隊員が継ぐ（全滅で失敗）→ 進度 += 1 ターンの進度 → 隠密なら露見判定（`ErrandExposed`）、上限で失敗 → `StageProgress` ごとに `ErrandAdvanced` → 100 で成功 → 期限を過ぎて未達なら失敗 |
| 終了 | 隊の標識を外し組織を断絶に → 授権の金貨を隊長が出せる分だけ戻す（着服率の分は手元に残す）→ 成功なら評価と報酬抽選 → `ErrandEnded`（成功時は評価、失敗・放棄は −1） |

## 共有データとしての使い方

原則 `C0-17`（骨格先行）：勅令（差遣・密命・対外）、神託、探索、戦闘の小隊は、それぞれ独自の「人を出す」仕組みを持たずにこの 1 組を使う。種類の違いは種類表に書き、特殊な物だけ使う側がフックする。

| 使う系統 | 読む／書く | 使う関数 | 何のため |
| --- | --- | --- | --- |
| 勅令の実行（`World/EdictActions`・`World/Edicts`） | 書き・読み | `Start`・`Find`・`FindKind`・`IsBusy`・`CountActiveOf` | 差遣・密命・救済・買い付け・一件の巡察を任務として出す。案件番号を `Case` に入れる |
| 規則 AI（`World/Rules`） | 書き・読み | `Start`・`Finish`・`Abandon`・`AddProgress`・`SetMethod`・`NeedsMethod`・`CanUseMethod`・`FindActiveOf`・`FindOngoingOf`・`IsBusy`・`IsOccupied`・`World.Errands.Walks` | 派遣作業ごとに任務を開閉し（`StartJobErrand`・`TickJobErrands`）、歩きの帳簿を毎ターン照合。手立てを選ぶ |
| 改良（`World/Improving`） | 書き | `Start`・`Abandon`・`IsBusy` | 改良の建設・修復（`TileWork`）、伐採など（`TileWorkQuick`） |
| 探索（`World/Exploration`） | 書き | `Start`・`Finish`・`Abandon`・`AddReward`・`SetDeadline`・`IsBusy` | 探索隊の任務。残りの章数で期限を決め、手掛かりを記録 |
| 暗殺（`World/Assassination`） | 書き | `Start`・`Finish`・`Expose`・`IsBusy` | 刺客の任務と露見 |
| 移住（`World/Relocation`）・行商（`World/TradeRoutes`）・呑舟淵（`World/Abyss`） | 書き | `Start`・`Finish`・`Abandon`・`SetDeadline`・`FindActiveOf`・`FindOngoingOf` | 移住 `Relocate`、行商 `Trade`、漂流 `Adrift` の開閉 |
| 心気（`World/Morale`） | 書き・読み | `SetLeader`・`FindActiveOf` | 隊長が瀕死なら序列の最も高い隊員に替える |
| 物語（`Story/StoryEngine`） | 書き | `AddMember`・`FindActiveOf` | 取引で「恋人を連れていく」と応じたとき隊員を加える |
| 権能（`World/YogAbilities`） | 書き | `CanNudge`・`Nudge`・`IsNudged` | 主人公の「運命を弾く」 |
| 収入（`World/Revenue`） | 登録 | `SetSkimRate` | 隊長の着服率の読み方を登録 |
| 上奏・案件（`World/Memorials`・`World/Cases`）・朝廷 AI・自動操作・命令・都市の出入り・布教・道具・俘虜・外交・恋愛・警報・世界（`XWWorld` が `TickTurn`・`GetOccupied`） | 読み | `Find`・`IsBusy`・`FindActiveOf`・`GetExposureChance`・`World.Errands.List` | 任務の報告を書く、忙しい人を外す、表示・集計 |
| 画面（`SXWErrandsPanel`・`SXWCityPage`・`XWC3Person`・`SXWExplorePanel`・`SXWMapLabelLayer`・`SXWDocsPage`・`SXWTalkWindow`・`SXWVoiceBubbles`・`SXWGodWarTeam`・`SXWHud`・`SXWTileCard`） | 読み | `Find`・`FindKind`・`FindActiveOf`・`GetActiveOf`・`GetProgressPerTurn`・`CanNudge`・`IsNudged`・`IsBusy` | 任務一覧、人物の「今年」、地図の標識 |
| 開発コマンド `XW.Errand` | 書き・読み | `Start`・`AddProgress`・`Abandon` ほか | 一覧・開始・進度・放棄 |

| 守ること | 内容 |
| --- | --- |
| 1 人 1 件 | 任務帳簿が「その人が今年していること」の唯一の出どころ。新しく出す前に `IsBusy` を見る（`Start` も拒む） |
| 書くのは入口経由 | 開始は `Start`、終了は `Finish` / `Abandon`。状態や組織の標識を直接書き換えない（授権の返却・標識の解除・イベントが抜ける） |
| 小隊は関係ネットワークに | 隊員関係は任務組織への標識として関係ネットワークに置く（`C0-13`）。同行を嫌う関係（担当者への恨み ≥ 40）は勅令側で判定 |
| お金は帳簿で | 授権・返却・報酬はすべて持ち物の帳簿（`XWHoldings`）の 1 件として動かす |
| 進度の加算は効果で | 進度のボーナスは人の効果 `ErrandProgress`（効果骨格）から読む（`C0-14`） |
| 乱数 | 露見と抽選は「任務」ストリーム（`EXWRandom::Errands`）、手立て選びの種は「人 + 種類 + 開始ターン」から作り、全体の任務番号に依存させない |

## 主なルール

| ルール | 内容 |
| --- | --- |
| 開始の条件 | 種類が表にある。隊長・隊員が生きていて怪物でなく、他の進行中の任務にいない。授権の金貨と神性が出どころに足りる |
| 1 ターンの進度 | 100 ÷ 種類の既定期限 × 小隊の力 ÷ `Errands.ReferencePower`（22、凡人の四能力平均くらい）、さらに人の効果 `ErrandProgress`（百分率）。小隊の力 = 隊長の「種類が見る四能力」の平均 + 各隊員の同平均 × `Errands.MemberShare`（0.5）。瀕死の人は数えない |
| 露見確率 | 隠密の種類だけ：`Errands.ExposureBase`（18.5%、1 年あたり）×（1 + `Errands.ExposurePerMember`（0.5）×（知る人数 − 1））×（1 − 秘匿度 ÷ 100）。露見が `Errands.ExposureLimit`（3）回で失敗。露見すると計画網ではその手立てを捨てて別の手立てへ |
| 段階 | `Errands.StageProgress`（25）進度ごとに次の子目標へ進み、`ErrandAdvanced` を出す |
| 運命を弾く | 主人公の権能が `Nudge` で印を付けると、次の判定を良い側へ 1 段：自分で進度が伸びる任務はそのターンの進度 × `Errands.NudgeProgress`（1.5）、隠密ならそのターンは露見判定なし。歩いて成否が決まる公然の任務（布教・出征）は弾けない（`CanNudge` が偽）。任務が終われば未使用の印は消える |
| 評価 | 成功時のみ：露見なし +1、負傷者（瀕死・死亡）なし +1、残り期限が総期限の `Errands.EvalTurnsLeftShare`（0.3）以上 +1。0 普通・1 中・2 上・3 完璧（仮値） |
| 抽選 | 成功後、種類の報酬タグのいずれかを持つ行から、その評価段の重みで 1 行抽き（`C0-12`）、「世界」から受取先へ渡す。道具系の行（`Item`）は任務自身は配らない。巡察・監視には報酬プールが無い（巡察は見つけた着服をその場で国庫へ取り戻す `XWRevenue::Recover`、監視は弱みだけ） |
| 任務の給金 | 外で任務・派遣作業をしている人は毎ターン `Revenue.ErrandWage`（4.2）を、その任務の受取先（王の命なら国庫、受取先なしなら自国の国庫）から受け取る。足りなくても払い、負になれば未払い扱い |
| 終了時 | 成功・失敗・放棄いずれも隊の標識を外し組織を断絶に。授権の金貨は隊長が出せる分だけ戻し、着服率の分は手元に残す（着服率は収入側が `SetSkimRate` で登録） |
| 1 人 1 件 | 都市の持ち場（続けてやる・歩かない物：耕作・建物での仕事 `Farm`）は新しい任務を開けば自動で手放す（成功で締める）。他の任務はすべて「忙しい」——外で続けている駐屯・偵察・行商も含む——ので新しく出せば `LeaderBusy` で拒む |
| 移動中 | 種類 `Travel`（続けてやる・歩く。持ち場と同じく差し替え可、忙しくない）：改良の建設・探査・神跡への挑戦・召還の 4 種の派遣作業は出発時に 1 件開き、着いて正式な任務（`TileWork`・探索）が開くと自動で締める |
| 続けてやる物 | 種類表の `Ongoing = Yes`（`Garrison`・`Scout`・`Farm`・`Trade`・`Travel`）：期限なし・進度なし、`FindActiveOf` は数えず `FindOngoingOf` で引く。駐屯・偵察は人が立っていれば撤収時に成功 |
| 手を塞ぐ | 種類表の `Occupies = Yes`（現在は修行 `Training` のみ）：担当者は耕作も建物での仕事もしない |
| 派遣の種類 | 築城 `FoundCity`、救助 `Rescue`（歩く・期限あり）、駐屯 `Garrison`、偵察 `Scout`、耕作 `Farm`（土地でも建物でも）。派遣作業を手放したとき、その間に成った世界イベント（布教 `PreachDone`、築城 `CityFounded`、救出 `Rescued`）で成否を決める。道中の進度は「歩いた距離 × 50」（道中だけでは 50 を超えない） |
| 布教・出征の手立て | 布教：公然と説く `Open`（布教 +30%、他の神の信者が布教者を嫌う +3）・知人を誘う `Friends`（好意か信頼 ≥ 20 の人だけ、+60%）・施し `Alms`（1 回 30 金貨、+20%、都市の心気が不安以下ならさらに +50%）。出征：強攻 `Assault`（相手の群れに必要な人数の 7 割（`AIRules.csv` の `ExpeditionAssaultNeed` 0.7）を切るまで撤収しない）・堅実 `Steady` |
| 手立ての選択 | 派遣時に指定すれば最初の段をそれで走る（費用は隊長持ち）。後の段や未指定は先頭の人が自分で選ぶ（決定点 `Errand.Method`）。召還（`Recall`）は進行中を放棄、続けてやる物は締める |
| 漂流 | 種類 `Adrift`（歩く・続けてやる物ではない＝忙しい）：呑舟淵に巻かれて立てない海に落ちた人に開く。毎年陸へ流され、上陸か自国の航海術で成功。流されている間は毎年期限を延ばす |
| 移住 | 種類 `Relocate`（歩く）：期限 = 道のり年数 + 2、着いて都市に入れば成功 |
| 内容審査第 1 批の任務 | 救済 `Relief`・買い付け `Purchase`（目標 `Purchase.<品>`）・一件の巡察 `InspectCase`（目標 `InspectCase.<案件番号>`）。いずれも 1 年で終わり歩かない |
| 案件への帰属 | 任務は出どころの案件 `Case` を覚え、報告はその案件へ戻る |
| 開発コマンド | `XW.Errand`：引数なしで全件、`start <種類> <隊長> [隊員…]`、`progress <Id> <進度>`、`abandon <Id>` |

注（中国語原本とデータの食い違い、2026-11-18 時点）：

| 項目 | 原本 | 現在のデータ・コード |
| --- | --- | --- |
| 報酬の抽選 | 成功後に報酬プールから抽く | `RewardPools.csv` は見出し行だけで行が無く、`ErrandKinds.csv` の `RewardTags` も全種類空。抽選の仕組みは動くが、実際に当たる行は無い |
| 神託の小隊 `Oracle`・建物での仕事 `Specialist` | 種類として記載 | `ErrandKinds.csv` にこの 2 種は無い（建物での仕事は `Farm` に統合済み） |
| 巡察・監視・代理人の擁立の期限 | 巡察 6、監視と擁立 8 | `ErrandKinds.csv` ではいずれも 2（1 ターン = 1 年に変わった後の値） |
| 運命を弾けない任務 | 歩く公然の任務は不可 | コードは探索 `Explore`（歩く・公然）だけ例外として弾ける |

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 全任務（進行中も終了済みも）と次の Id | `FXWWorld::Errands`（`List`・`NextId`） | 世界のセーブ `Errands` 区画（版 137 で追加。201 で `Case`、205 で `FromCity` を追加） |
| 運命を弾かれた任務 | `FXWErrands::Nudged` | 同区画 |
| 歩きの帳簿（派遣作業） | `FXWErrands::Walks` | 同区画（キー順で書く。版 187 で世界から移設） |
| 種類表・計画網・報酬プール | 各モジュール内（読表結果） | 入らない |
| 「任務」乱数ストリーム | 世界 | `RandomStreams` 区画 |

版が合わない古いセーブは読み込まない（互換処理なし）。

## 文字表

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `zh-Hans/Data.csv`・`ja/Data.csv` | `ErrandKinds.<Id>.Name` | 種類の表示名（探索 `Explore` は `Explore.csv`） |
| 同上 | `ErrandPlans.<種類>.<手立て>.Name` | 計画網の手立ての表示名 |
| 同上 | `Errand.OrgName` | 関係ネットワーク上の任務組織の名前（`{Leader}` の `{Kind}`） |
| `zh-Hans/Enums.csv`・`ja/Enums.csv` | `Enum.EPersonJobKind.*` | 派遣作業の表示名 |
| `zh-Hans/UI_Errands.csv`・`ja/UI_Errands.csv` | `UI.Errands.*` | 任務画面の文言（画面側が使う） |

## 画面

| 画面 | 参照先 |
| --- | --- |
| 任務（勅令の任務・機関の年度職務・直近 5 年の完了の 3 組、右に進度・担当と手立て・手掛かり・金額・出どころ・結果。右クリックの「血脈牽引」で `YogFate`） | `DocsJA/ui.md` の `UI.Errands`（差事）の行 |
| 人物画面（「今年していること」1 行：`FindActiveOf`、無ければ `FindOngoingOf` の種類と目標。無ければ「閑」。歩きの帳簿は出さない） | `DocsJA/ui.md` の `UI.PersonPanel`（人物面板）の行 |
| 地図の重ね表示（任務の標識） | `DocsJA/ui.md` の `UI.MapOverlay`（地图叠加层）の行 |
