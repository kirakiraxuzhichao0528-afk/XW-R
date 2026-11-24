# 王の威望と権能（王的威望与权能）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `COURT.Authority` |
| 系統 | 教廷・朝政（`COURT`） |
| 層 | L3 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/COURT/王的威望与权能.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `COURT.CourtDay` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Authority` | `Source/XWCore/Public/World/Authority.h`<br>`Source/XWCore/Private/World/Authority.cpp` |
| `XWCore: World/AuthorityScratch` | `Source/XWCore/Public/World/AuthorityScratch.h` |
| `XWCore: World/YogAbilities` | `Source/XWCore/Public/World/YogAbilities.h`<br>`Source/XWCore/Private/World/YogAbilities.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Authority`
- `Sequences.csv`
- `YogAbilities.csv`
- `Params.csv#YogAbilities`
- `zh-Hans/YogAbilities.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `AGENT.Sequence` | 読み |
| `BASE.Network` | 読み書き |
| `DRIVE.Commands` | 読み書き |
| `BASE.Chronicle` | 読み書き |
| `YOG.Reason` | 読み書き |
| `BASE.Effects` | 読み |
| `BASE.Errands` | 読み書き |
| `BASE.Documents` | 読み |
| `BASE.Spatial` | 読み |
<!-- AUTO:END -->

## 概要

ヨグの国の王（主人公）の威望と、王が座に就く根拠である正統性、および主人公（ヨグの国の王）が門の鍵の準神として持つ権能を扱う系統。威望は「恩・威・恨」の 3 値で、すべて関係ネットワークから現算する。国民の意志（王のために働く気持ち）の式をここで一本だけ定義し、聴令・封還・奏上・派閥がそれを読む。
権能は本国の国庫の神性を消費して使い、「全知」「遍在」「人心洞察」などで、盤面を見渡し人の心の声を聞くための手段となる。

## 構成要素

| 区分 | 名前（コード上） | 役割 |
| --- | --- | --- |
| 威望 | `FAuthorityParams`、`FKingRegard`（`Grace` / `Dread` / `Hate`）、`XWAuthority::GetRegard`、`GetAverageRegard` | 個人ごとの恩威恨と、自国平均（トップバー表示） |
| 意志 | `FWillParts`、`XWAuthority::GetWillParts`、`GetWill` | 意志を項目別に分解（聴令の理由は最も足を引く項を取る）、合計 |
| 正統性 | `XWAuthority::GetLegitimacy`、`AddLegitimacy` | 現算、加減は国民の王への尊敬の加減 |
| ターン処理 | `XWAuthority::TickTurn`、`TickYear` | ターン末、年次（吟遊詩人の館・大歌劇場による尊敬加算） |
| 権能 | `EYogAbility`、`EYogAbilityOwner`、`FYogAbilityDef`、`FYogAbilityParams`、`FWorldYogAbilities` | 権能の定義と状態 |
| 権能の処理 | `XWYogAbilities::Check` / `Execute`、`GetCost`、`PurseOf`、`GetCooldownLeft`、`IsUnlocked` | 指令の検査・実行、費用（国庫の神性）、冷却 |
| 心の声・視界 | `FInnerView`、`FInnerSecret`、`GetInnerView`、`GetSecrets`、`IsPanelOpen`、`IsRevealed`、`IsPresentAt`、`IsInAppearance`、`AddPresenceSight`、`HasSubjectAt` | 今年見た人、全知の視野、遍在の範囲 |
| 年処理 | `XWYogAbilities::TickTurn`、`TickUnseal` | 年末の消去、禁制解除の判定 |

## 主なルール

### 威望と意志

| 項目 | 現在のルール |
| --- | --- |
| 恩 | 0.4 × 尊敬 + 0.3 × 好感 + 0.3 × 感謝（`GraceRespect` / `GraceAffection` / `GraceGratitude`）と、愛慕の大きい方 |
| 威 | 畏怖 − `DreadContempt`（0.5）× 軽蔑、最小 0 |
| 恨 | 王への憎悪（`XWBonds::GetHate`、0 ～ 100） |
| 総読数 | 自国の全員（王を除く）の平均。トップバーに表示 |
| 意志の式 | 恩（爵位を持つ人は効果 `PeerObedience` を加算）+ `WillDread`（0.5）× 威 − 恨 + `WillLegitimacy`（0.3）×（正統性 − 50）+ `WillLoyalty`（0.2）×（忠誠 − `WillLoyaltyBase` 30）+ `WillFaith`（0.2）×（主神信仰 − `WillFaithBase` 50）+ `WillLeverage`（20）− `WillFavorOwed`（5）/ 件 − `WillArrears`（8）/ ターン（上限 `WillArrearsMax` 10）+ `WillHostage`（30）。本人が王（または王がいない）なら 0。聴令（従順を掛け危険度を引く）・封還（掌印神官長の不満）・奏上（途中の段で負なら握りつぶす、異象の奏上を信じるか）・派閥（低すぎれば不満）・城主の留保・規則 AI が読む |
| 威望の源 | 城の奪取（勝った国の民の王への尊敬・畏怖 +5、失った国は −5）、供犠、贈り物、鎮圧など |

### 正統性

| 項目 | 現在のルール |
| --- | --- |
| 定義 | 保存せず現算（`XWAuthority::GetLegitimacy`）: 自国の人（王を除く、生存、怪物でない）の王への尊敬（`XWBonds::GetEffective` の `Respect`）の平均、0 ～ 100。王だけの国は 50 |
| キャッシュ | 国ごとにターン 1 回計算し、世界の一時領域 `World.Scratch.Authority`（`FAuthorityScratch`、`World/AuthorityScratch.h`）に置く。セーブに入らず、ロードで空になり、世界ごとに別。`AddLegitimacy` と年次処理（`TickYear`）で無効にする |
| 即位 | 初期値なし。新王の正統性は国民の尊敬そのもの |
| 加減 | `AddLegitimacy` は自国の全員の王への尊敬を同量加減する。凶兆（神託の反動）−`LegitimacyOmen`（3）、神託の達成 +`Oracle.RespectDone`（3）、神託の期限切れ −`Oracle.RespectExpired`（4）。ほかに災害、勅令の強行、約束の違反、改元、慶功、陰謀の成功がこれを使う |
| 毎年 | 吟遊詩人の館・大歌劇場が本都市の人の王への尊敬を毎年 +1、+2（建物の効果 `KingRespectPerYear`） |

### 門の鍵の権能（国庫の神性を消費）

| 権能（`YogAbilities.csv`） | 持ち主 | 費用 | 内容 |
| --- | --- | --- | --- |
| `Omniscience`（全知） | 主人公 | 0 | 自国の神僕のいる地点を選ぶと、その年はその一帯（半径 `PresenceRadius` 3）が自国に全開視界になり、人物パネルと心の声を見られる。1 年に 1 か所 |
| `Omnipresence`（遍在） | 主人公 | 20、加算あり | 神僕のいる地点に主人公が瞬間移動。その地域の主流信仰の神（本国の神以外）の主人公への注視 +`PresenceGaze`（10）。その一帯の人は主人公と知り、王に心が向く者は畏敬 +`AppearAwe`（5）、向かない者は恐怖 +`AppearFear`（5）。戦闘中は使えず、暗殺される恐れがある |
| `LookPerson`（人心洞察） | 主人公 | 5、加算あり | 1 人を選び、その年パネル全開・心の声を見る |
| `AllGates`（万門帰一） | 主人公 | 0 | 権能バーの枠（表では `Later`、費用 0。列挙は添字でセーブするため行は残す）。実体は準神の大技（究極権能。`Ultimates.csv`、指令 `Ultimate`、[外神](../GODS/YOG_OuterGods.md)の「準神の大技」）。権能バーで 2 地域を選び、入れ替えをプレビューする（`XWUltimates::CheckReady`、`PreviewSwap`） |
| `KinSense`（万子同感） | アダム（囚われ中に借りる） | 0 | 1 人を選び、その年パネル全開・心の声を見る |
| `BloodPull`（血脈牽引） | アダム（囚われ中に借りる） | 30、冷却 3 年 | 自国の人が進行中の任務の次の判定を 1 段階良い側へ（`XWErrands::Nudge`）。主人公の心境「恐怖」+20 |
| （空き枠） | — | — | 権能表にはない。アダムの究極権能「千子帰巣」は大技表（`Ultimate.ThousandYoung`）。列挙のその枠は空けておく（`Unused5`） |

| 項目 | 現在のルール |
| --- | --- |
| 加算 | `Escalate` が Yes の権能（人心洞察・遍在）は共通カウンタ。同じターンの 1 回目は無料、n 回目は費用 × n（上限 `EscalateCap` 4） |
| 費用 | 本国の国庫（首都の庫）の神性を消費（`PurseOf`）。足りなければ使えず、封印中も同じ。開始時に国庫へ `StartDivinity`（300）を加算し、アダムが囚われている間は毎年 `Adam.LeakDivinity`（20）が国庫へ漏れる。シュブ＝ニグラス遠征（4000）と準神の大技（各 2000、他国の準神は自国の国庫）も国庫から払う。主人公の神性はこの国庫そのもの（神国） |
| 指令 | 主人公のみ: `YogPresence`（Tile）、`YogOmnipresence`（Tile）、`YogPanel`（Target）、`YogFate`（Slot = 任務 Id）、`YogLook`（Target）。アダムが囚われでなければ借りる 2 種は `YogNotLent` で却下。心の声の全体スイッチはない |
| 心の声 | 絶対に真実。全知・万子同感・人心洞察で見た人のみ（`GetInnerView`） |
| 禁制 | 主人公は開始時に術式が封じられ（`FPerson::bSkillsSealed`）、装備できない（`ESkillSlotResult::Sealed`）。神賜も選ばない |
| 解封 | 毎年（`XWYogAbilities::TickUnseal`）、主人公が封印中でアダムが救出済みで他国に生存の準神がいれば解除。封じられた術式と大技だけが解け、神性は引き続き国庫そのもの。ヨグの神賜から規則 AI の選び方で 1 つを神賜枠に入れる。世界イベント `Unsealed`、年代記「禁制解除」 |
| 年末 | その年に見た人と全知の地点を消去（`XWYogAbilities::TickTurn`） |

## 状態とセーブ

| 状態 | 置き場所 | 備考 |
| --- | --- | --- |
| 寿命の喪失（年） | `FPerson::LifespanLost` | 人物側の状態。現在書き込む処理はない |
| 権能の冷却・見た人・全知の地点・加算カウンタ・準神の神性の同期値 | `FXWWorld::YogAbilities`（`FWorldYogAbilities`: `ReadyTurn`・`Panels`・`PresenceTile`・`EscalateTurn`・`EscalateUses`・`GodSynced`） | セーブに入る。読み書きは `XWYogAbilities` 経由 |
| 運命を動かされた任務 | `FXWErrands::Nudged` | 任務側の状態。次の判定で消費 |
| 恩・威・恨 | 保存しない | 現算 |
| 正統性 | 保存しない | 現算。ターンごとのキャッシュは `World.Scratch.Authority`（セーブに入らない） |

## 文字表

| ファイル | キー接頭辞 |
| --- | --- |
| `Content/XW/Text/<言語>/YogAbilities.csv` | `Enum.EYogAbility.<Id>`、`Enum.ECommandVerb.Yog*`（権能名）、`Yog.*`（権能使用時の拒否理由） |
| `Content/XW/Text/<言語>/Core.csv` | `Command.*`（指令の拒否理由） |

## 画面

| 画面 | 参照 |
| --- | --- |
| 権能バーと右クリックメニュー: 右下に常設の枠、地図上の右クリックで人・都市・地点に使う | [ui.md](../../ui.md) の「権能欄・右クリックメニュー（权能栏与右键菜单）」 |
| 人物パネル「人心」ページ: 心の声、王への好意 | [ui.md](../../ui.md) の「人物パネル（人物面板）」 |
| 任務: 進行中の任務を右クリックして「血脈牽引」 | [ui.md](../../ui.md) の「任務（差事）」 |
| マップオーバーレイ: 全知の範囲を淡紫の点線枠で表示 | [ui.md](../../ui.md) の「地図ラベル層（地图叠加层）」 |
| トップバー: 威望の総読数 | [ui.md](../../ui.md) の「ヘッダ・警報行（顶栏）」 |
