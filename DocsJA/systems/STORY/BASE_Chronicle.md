# 年代記と世界イベント（编年史与世界事件）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Chronicle` |
| 系統 | 物語（`STORY`） |
| 層 | L2 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/STORY/编年史与世界事件.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `BASE.Story` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Chronicle` | `Source/XWCore/Public/World/Chronicle.h`<br>`Source/XWCore/Private/World/Chronicle.cpp` |
| `XWCore: World/WorldEvents` | `Source/XWCore/Public/World/WorldEvents.h`<br>`Source/XWCore/Private/World/WorldEvents.cpp` |

### データ表（`Content/XW/Data/`）

- `ChronicleKinds.csv`
- `Chronicle.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Network` | 読み |
<!-- AUTO:END -->

## 概要

ゲーム内で起きた出来事を、種類・文明・神・都市・人物などの構造化パラメータとして記録する系統である。完成した文ではなくパラメータを保存し、名前は記録の瞬間に写し取るため、神が堕ちても人が死んでも履歴は読める。
出来事は二層に分かれる。世界イベント（`FWorldEvent`）は系統間の通知口で、各系統が「聞く」ことで反応する（`C1-14`）。年代記（`FChronicleEntry`）はその中から重要なものを残す、読み物としての歴史である。
年代記は本朝史と布告の素材になり、AI には「最近起きたこと」としても渡される。プレイヤーには、ヨグの国から見える範囲だけが表示される。

## 構成要素

| 種類 | 名前 | 役割 |
| --- | --- | --- |
| 列挙 | `EChronicleKind` | 年代記の種類（`CityFounded`、`CityCaptured`、`WarDeclared`、`PeaceMade`、`KingChanged`、`EraChanged`、`Promoted`、`Disaster`、`Married`、`Auction`、`OuterLanded` など）。保存されるのは数値なので、順序を変えるとセーブ版が上がる |
| 構造体 | `FChronicleEntry` | 1 件の記録。`Turn`、`Kind`、`Civ` / `OtherCiv` / `God` / `City` / `Person`、名前の写し（`SubjectName` / `OtherName` / `CivName`）、`Amount`、`Count`、`Id`、`Tile` |
| クラス | `FChronicle` | 1 局分の年代記（全件保持、セーブに入る） |
| 構造体 | `XWChronicle::FKindInfo` | 種類表の 1 行（`Group` / `Importance` / `bWorldWide` / `bNotice` / `bDigest` / `Threshold`） |
| 構造体 | `XWChronicle::FUrgentEvent` | 重大事カード 1 枚（`Card` と対応する記録） |
| 列挙 | `EWorldEventKind` | 世界イベントの種類 |
| 構造体 | `FWorldEvent` | 世界イベント 1 件（`Kind`、`Civ`、`OtherCiv`、`Person`、`Other`、`City`、`OtherCity`、`God`、`Id`、`Detail`、`Count` など） |
| 構造体 | `FXWEventListenerRegistrar` | 各系統が自分の cpp で聞き手を登録する仕組み |

| 関数群 | 主な関数 |
| --- | --- |
| 記録 | `XWChronicle::Note`、`XWChronicle::NotePersonDied`、`XWEvents::Note`、`XWEvents::Signal`、`XWEvents::NoteDeath` |
| 購読 | `XWEvents::AddListener`、`AddSignalListener`、`AddDeathListener`、`AddRawListener` |
| 読み取り | `XWChronicle::GetKindInfo`、`GetImportance`、`GetAbout`（人物の生涯）、`GetUrgentFor`（重大事の弾出し）、`IsVisibleTo`、`ShouldNotice`、`IsNotable`、`IsWar`、`FindPlayerCiv`、`FChronicle::GetEntries` |
| 文章化 | `XWChronicle::Describe`、`DescribeParts`、`DescribeId` |
| 保守 | `XWEvents::Prune`（回合開始時に最近の出来事を刈り込む） |

処理の流れ: 各系統が出来事の発生地点で `XWEvents::Note` を呼ぶ → 登録済みの聞き手（物語・関係規則・外交・領域・時代・家族・注視・親族・序列・ヨグ開局など）が同期的に呼ばれる → 重要なものは `XWChronicle::Note` で年代記に残り、同時に AI 用の「最近起きたこと」にも写される（`bToEvents`）。

## 主なルール

| 規則 | 内容 |
| --- | --- |
| パラメータ保存 | 文ではなくパラメータを保存する。画面が文を組み立て、大モデルは自分の口調で語れる |
| 名前の写し | 神・文明・人は消えるので、名前は記録の時点で保存する |
| 二つの記録 | 年代記（長期保持）と、AI 向けの最近の出来事（`AI.EventKeepTurns` = 2 回合のみ保持、セーブには入らない） |
| 種類表 | `ChronicleKinds.csv`: 種類、分組（Civ / Person / World / God）、重要度 1～3、誰が知るか（`Audience`）、布告を出すか（`Notice`）、大事記に入れるか（`Digest`）、閾値（晋升のみ）。種類の過不足や誤りは行番号付きで報告される |
| 購読（`C1-14`） | 系統間の反応は世界イベントを聞いて行い、直接呼び合わない。`Note` は聞き手を同期で呼ぶ（既存の記録に合流した分は呼ばない）。`Signal` はリストに入らない信号（`Born`、`FirstOut`）。`NoteDeath` は死者がまだ登録簿にいる間に呼ばれ、リストには入らない |
| 物語エンジンへの通知 | ゲーム内の出来事は必ず `XWEvents::Note` か `Signal` を通す。物語エンジンを直接呼ばない（開発コマンドのみ例外） |
| 重要人物 | 王・城主・信徒以上（`XWChronicle::IsNotable`）。結婚・離婚・結義・出生は重要人物がいる場合のみ記録 |
| 衆人の哀悼 `Cherished` | 気にかける（`XWBonds::GetCare` が `Story.CherishedCareLine` = 40 以上）生者が `Story.CherishedCount` = 3 人以上いる人物が死ぬと記録。物語エンジンが死亡通知を聞いて記録する |
| プレイヤー視点 | プレイヤーはヨグの国（`XWChronicle::FindPlayerCiv`）。画面と布告には `IsVisibleTo` を満たすもの（全世界が知る、または当事国）だけを出す。ヨグの国がない局では全部表示 |
| 布告 | 毎回合の終わりに、新規でプレイヤーに見える「出すべき」記録を順に弾く。物語表に「編年史.<種類>」の布告があればそれを、なければ `Notice.Chronicle` を使う。開局準備中の記録とロード時の既存分は弾かない |
| 文章 | 文字表 `Chronicle.csv` の `ChronicleText.<種類 Id>` で 1 種類 1 文。個数で分ける文は `ChronicleText.<種類 Id>.<Count>`。プレースホルダ: {Turn} {Civ} {Subject} {Other} {Count} {Id} {Rank} {Era} {OldEra} {Killer}。現在の言語に無ければ中国語に戻る |
| 重大事の弾出し | `GetUrgentFor` が、その国に見える関係ある出来事を、都市喪失・外神降臨・宣戦・都市の寝返り・障壁撤去・究極権能・神託の反動・封印解除・準神の登臨などのカードに分けて返す |
| 戦事の判定 | `IsWar`: 宣戦・議和・都市の主交代・都市破壊・都市防衛・文明滅亡・強いられた譲歩 |
| 拍売会 `Auction` | 1 回 1 件、全世界が知る、重要度 1、布告なし、大事記に入る。成約 1 件ごとに世界イベント `ItemAuctioned` も記録 |
| 領域 | 世界イベント `DomainDeployed` / `DomainRetracted` は飛び文字のためだけ。規則と観察層は読まない |
| 将来方針 | 年代記と世界イベントを 1 本の線に統合する予定（年代記は事象表の「大事記に入るか」の 1 列になる）。回合報告はここから組み立てる。この統合のコード変更は未着手 |

## 状態とセーブ

| 項目 | 内容 |
| --- | --- |
| 持つ状態 | 年代記の記録（`FChronicle`）、AI 向けの最近の出来事（世界イベント列、回合で刈り込み） |
| セーブ | 世界状態の `Chronicle` 区画（`Ar << Chronicle`）。1 件は `Turn`、`Kind`、`Civ`、`OtherCiv`、`God`、`City`、`Person`、`SubjectName`、`OtherName`、`Amount`、`Count`、`Id`、`Tile`、`CivName` の順（`FChronicleEntry::operator<<`） |
| セーブに入らない | 最近の出来事（リスト）、聞き手の登録情報 |
| 回合時序 | 回合開始に最近の出来事を刈り込む。その他は随時記録 |

## 文字表

| ファイル | キー接頭辞 |
| --- | --- |
| `Content/XW/Text/<言語>/Chronicle.csv` | `ChronicleText.<種類 Id>`（種類ごとの文、`.Plain` と個数別の派生あり）、`Chronicle.Group.<Id>`（分組名）、`Chronicle.Id.<Id>` / `Chronicle.Id.Desire.*`（身分・伝道中断の原因・欲望の表示名） |
| `Content/XW/Text/<言語>/UI_Chronicle.csv` | `UI.Chronicle.*`（年代記画面の文言） |

言語は `zh-Hans` と `ja`。

## 画面

| 画面 | 参照 |
| --- | --- |
| 年代記画面。`DescribeParts` で国名をリンクにし、戦事の絞り込みに `IsWar` を使う | [ui.md](../../ui.md) の「年代記（编年史）」 |
| 重大事ポップアップ（`GetUrgentFor`） | [ui.md](../../ui.md) の「大事カード（大事弹卡）」 |
| 布告 | [ui.md](../../ui.md) の「告示・時代横断幕（布告）」 |
