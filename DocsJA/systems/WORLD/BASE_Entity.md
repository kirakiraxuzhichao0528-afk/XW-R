# 実体表（实体表）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Entity` |
| 系統 | 世界基盤（`WORLD`） |
| 層 | L1 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/WORLD/实体表.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: Entity/EntityRegistry` | `Source/XWCore/Public/Entity/EntityRegistry.h`<br>`Source/XWCore/Private/Entity/EntityRegistry.cpp` |
| `XWCore: Entity/EntityHandles` | `Source/XWCore/Public/Entity/EntityHandles.h` |
| `XWCore: Entity/UnitQuery` | `Source/XWCore/Public/Entity/UnitQuery.h`<br>`Source/XWCore/Private/Entity/UnitQuery.cpp` |
| `XWCore: Entity/XWHandle` | `Source/XWCore/Public/Entity/XWHandle.h` |
| `XWCore: Entity/CivilizationTypes` | `Source/XWCore/Public/Entity/CivilizationTypes.h` |

### データ表（`Content/XW/Data/`）

なし

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `AGENT.Sequence` | 読み |
<!-- AUTO:END -->

## 概要

人と文明の「台帳」。人と文明の追加・削除をすべてここで行い、「この人はどの国に属するか」と「この国には誰がいるか」の双方向の記録を常に一致させる。
あわせて、人・文明・都市・区域（楼格）・神・道具を指す世代番号付きハンドル（スロットを再利用しても古いハンドルが新しい人を指さない）と、「神の化身を除く」「地図上の人だけ」などの人の絞り込み遍歴を提供する。
文明そのもの（`FCivilization`）はデータの入れ物で、信仰・進度・体制・外交の規則はそれぞれの系統が読み書きする。プレイヤーが直接見ることはないが、人が生まれ・死に・国を移るたびに必ずここを通る。

## 構成要素

| 名前 | 種類 | 役割 |
| --- | --- | --- |
| `TXWHandle<TTag>` | テンプレート（`Entity/XWHandle`） | 世代番号付きハンドル（`Index` + `Generation`）。比較・ハッシュ・セーブ・`ToString`（`#3.1` 形式） |
| `TXWRegistry<TElement, TTag>` | テンプレート（`Entity/XWHandle`） | スロット再利用 + 世代番号の登録表。`Add`・`Find`・`Remove`・`IsValid`・`ForEach`（スロット順）・`GetAllHandles` |
| `FPersonHandle`・`FCivilizationHandle`・`FCityHandle`・`FDistrictHandle`・`FGodHandle`・`FItemHandle` | 型別名（`Entity/EntityHandles`） | 各実体のハンドル。ハンドルだけをここに集め、型ヘッダ同士の循環 include を避ける |
| `FEntityRegistry` | クラス（`Entity/EntityRegistry`） | 人と文明の所有権の中心（世界の `Entities`） |
| `FXWCivilizationInitRegistrar` | 登録 | 「文明が加わるとき」の聴き手を登録（現在は星位図の根を点灯する `ProgressContent` のみ） |
| `XWUnits::FUnitFilter` | 構造体（`Entity/UnitQuery`） | 人の絞り込み：`Civilization`・`bOnMapOnly`・`bExcludeAvatars`・`bAvatarsOnly`・`bExcludeIncapacitated`。既定は「全員」 |
| `XWUnits::Matches` / `ForEach` / `Collect` / `Count` | 関数 | 絞り込みに合う人の判定・遍歴・収集・数え上げ（順序は登録表のスロット順） |
| `FCivilization` | 構造体（`Entity/CivilizationTypes`） | 文明 1 つ（下表） |
| `FDiplomaticTie`・`FDealItem`・`FDealOffer`・`FDealAgreement`・`FSkillBlueprint` | 構造体 | 文明に付く外交関係、取引の品目・提案・協定、術式の図面 |

### `FEntityRegistry` の関数

| 区分 | 関数 | 内容 |
| --- | --- | --- |
| 文明 | `AddCivilization` | すべての文明はここから生まれる。表に入れる前に「文明が加わるとき」の聴き手を順に呼ぶ |
| 文明 | `RemoveCivilization` | 文明を消す。名簿が空でないと警告（その人たちも消え、理性はヨグに返らない。呼ぶ側が先に `KillPerson` か `ReassignPerson` を済ませる約束） |
| 文明 | `FindCivilization`・`GetCivilizationCount`・`GetAllCivilizations`・`ForEachCivilization` | 検索と遍歴 |
| 人 | `AddPerson` | 人を作り文明の名簿にも載せる。序列の枠が足りなければ失敗。出生時の神性上限が 0 なら出生時の神性（`BoundReason`）を入れる |
| 人 | `AddUnaffiliatedPerson` | どの文明にも属さない人を作る（枠を消費しない） |
| 人 | `ReassignPerson` | 別の文明へ移す（無効ハンドル = 無所属に）。双方の名簿をここで直す |
| 人 | `RemovePerson` | 死亡。文明の名簿から外し、古いハンドルは即座に無効 |
| 人 | `FindPerson`・`GetPersonCount`・`GetAllPeople`・`ForEachPerson`・`ForEachPersonMutable` | 検索と遍歴 |
| 序列と枠 | `CountRankInCivilization`・`CanPromoteTo`・`PromotePerson` | その文明の「その序列以上」の人数、昇格できるか、昇格（枠超過なら失敗） |

### `FCivilization` の主なフィールド

| フィールド | 内容 |
| --- | --- |
| `Name` | 文明名 |
| `PrimaryGod` / `Gods` | 主信仰の神 / 信じる神すべて（現在は副信仰が削除済みで、`Gods` は高々 1 つ、`PrimaryGod` と同じ） |
| `People` | 構成員のハンドル |
| `StartTile` / `bEverHadCity` | 起点のタイル / 一度でも都市を持ったか（持った後に全て失えば解散。一度立てば戻らない） |
| `Pathway` | その神の途径 |
| `Progress` / `Regimes` | 星位図の進度 / 体制と国策 |
| `Relations` | 外交関係（相手文明 → `FDiplomaticTie`、記録なし = 平和） |
| `ResourceStockpile` / `Points` / `SkillBlueprints` | 資源の蓄え / 汎用点数（術式研究点など）/ 術式の図面 |
| `PutOffEvents` | プレイヤーが「後回し」にした出来事 |
| `bAdamDone` | アダムがこの国に人を生み終えたか（`Adam.StopAtPeople` に達した） |
| `bInGoldDebt` | 借金中か（ログの重複防止だけ。セーブに入らない） |

国庫の残高・流れは持ち物の帳簿（`XWHoldings`）へ、使節・協定・取引提案は関係ネットワークや文書へ移っており、`FCivilization` には無い。

## 主なルール

| ルール | 内容 |
| --- | --- |
| 所有権の中心 | 人と文明の追加・削除は必ずこの台帳を通す。「人は誰に属するか」と「文明に誰がいるか」の両側をここが一致させる。`FPerson::Civilization` を直接書き換えると名簿がずれる（エラーは出ない） |
| ハンドル | スロット再利用 + 世代番号。消えた人のハンドルは無効になり、新しい人を誤って指さない |
| 遍歴の順序 | 常に登録表のスロット順（再現可能。ハッシュ順にしない） |
| 文明が加わるとき（疎結合化 J4） | 文明はすべて `AddCivilization` から生まれ、表に入れる前に `FXWCivilizationInitRegistrar` で登録された聴き手を呼ぶ。台帳は上位の系統を呼び返さない。cpp をまたぐ登録順は保証しない |
| 主神は 1 柱 | 文明には `PrimaryGod` が 1 柱。国教はこの神を中心にし、個人は別の神を信じてよい（`C1-02`）。主信仰は排他（1 柱の神を主信仰にできる文明は 1 つ） |
| 序列の枠 | 文明ごとに「その序列以上」の人数を数え、`Sequences.csv` の `Quota` を超える昇格を拒む。現在値：司祭 27・主教 9・天使 3・準神 1（凡人・信徒・神は無制限、神は数に入れない）。枠の出どころは序列表（骨格 `AGENT.Sequence`、読み）。これとは別に、昇格のルール側は道（パスウェイ）ごとに世界全体でも数える（`XWSequence::CountRankOnPathway`） |
| 無所属の人 | 文明が滅ぶと人は死なずに無所属になり、新しい文明が興ればそこへ編入される。無所属の人は枠を消費しない |
| 化身の除外 | 神格の人（`Rank == God`。現在は神の一時的な場外の身代わりだけ）を数えたくない場所は `bExcludeAvatars` を明示する。既定は「全員」で、漏れれば「多く数える」側に倒れる |

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 人と文明の 2 つの登録表（`TXWRegistry`、スロットと世代番号） | `FXWWorld` の `Entities`（`FEntityRegistry::Civilizations` / `People`） | 世界のセーブ `Entities` 区画（文明 → 人の順） |
| 文明のフィールド | `FCivilization` | 同区画。`Relations`・`ResourceStockpile`・`Points` はキー順に並べて書く（`XWArchive::SerializeSorted`）。`bInGoldDebt` は入らない |
| 「文明が加わるとき」の聴き手 | `FEntityRegistry` の静的リスト | 入らない |

## 文字表

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `zh-Hans/Enums.csv`・`ja/Enums.csv` | `Enum.ESequenceRank.*` | 序列の表示名（`EntityRegistry.cpp` の `GetSequenceRankName`。凡人・信徒・司祭・主教・天使・準神・神） |

台帳自身のログは英語のみ。文明名・人名そのものは生成時に名前表から作られ、世界に保存される。

## 画面

この系統の専用画面は無く、人や文明を表示する画面がすべて読む。カバレッジ上で直接読むとされているのは次の 2 つ。

| 画面 | 参照先 |
| --- | --- |
| 上部バー | `DocsJA/ui.md` の `UI.TopBar`（顶栏）の行 |
| 権能バーと右クリックメニュー | `DocsJA/ui.md` の `UI.Powers`（权能栏与右键菜单）の行 |

中国語原本（旧「文明」カード由来の節）は「文明画面・外交画面が読む」と書く。現行の画面カードに文明画面は無く、外交は `DocsJA/ui.md` の外交画面（外交面板）の行を参照。
