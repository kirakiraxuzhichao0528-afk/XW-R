# データとツール（数据与工具）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Data` |
| 系統 | 世界基盤（`WORLD`） |
| 層 | L0 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/WORLD/数据与工具.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: Core/XWData` | `Source/XWCore/Public/Core/XWData.h`<br>`Source/XWCore/Private/Core/XWData.cpp` |
| `XWCore: Core/XWParams` | `Source/XWCore/Public/Core/XWParams.h`<br>`Source/XWCore/Private/Core/XWParams.cpp` |
| `XWCore: Core/XWId` | `Source/XWCore/Public/Core/XWId.h` |
| `XWCore: Core/XWArchive` | `Source/XWCore/Public/Core/XWArchive.h` |
| `XWCore: Core/XWText` | `Source/XWCore/Public/Core/XWText.h`<br>`Source/XWCore/Private/Core/XWText.cpp` |
| `XWCore: Core/XWRandom` | `Source/XWCore/Public/Core/XWRandom.h`<br>`Source/XWCore/Private/Core/XWRandom.cpp` |
| `XWCore: Core/XWDiag` | `Source/XWCore/Public/Core/XWDiag.h`<br>`Source/XWCore/Private/Core/XWDiag.cpp` |
| `XWCore: Core/XWLog` | `Source/XWCore/Public/Core/XWLog.h`<br>`Source/XWCore/Private/Core/XWLog.cpp` |
| `XWCore: XWCorePCH` | `Source/XWCore/Private/XWCorePCH.h` |
| `XW: Game/XWGameLog` | `Source/XW/Public/Game/XWGameLog.h`<br>`Source/XW/Private/Game/XWGameLog.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv`
- `Core.csv`
- `Enums.csv`
- `Content.csv`
- `zh-Hans/Data.csv`

### 骨格（共有データ）との関係

なし
<!-- AUTO:END -->

## 概要

ゲームの「中身」を外部ファイルから読み込み、どの系統からも使える足回りの道具をまとめた最下層（L0）の系統。CSV・JSON のデータ表の読み込みと表をまたぐ検査、ホットリロード、規則の数値パラメータ表 `Params.csv`、プレイヤーに見せる文字表（多言語）、用途別の乱数、長期シミュレーション用の計測、セーブ用の小道具を受け持つ。
ゲームの概念（人・都市・神など）は一切知らない。プレイヤーが直接触れることはないが、「内容は表に、規則はコードに」（`C0-09`）と「コードに中国語の文字列を書かない」（`C1-10`）を支える土台であり、日本語版が成り立つのもこの系統の文字表のおかげである。

## 構成要素

### データ表（`Core/XWData`）

| 名前 | 種類 | 役割 |
| --- | --- | --- |
| `FXWCsvTable` | 構造体 | 読み込んだ CSV 1 枚。`Header`・`Rows`・`RowLines`（行番号）、`FindColumn`・`Get`・`Where`（エラー位置の文字列） |
| `XWData::LoadCsv` / `LoadJson` | 関数 | `Content/XW/Data/` から読む。必須列が無いのもエラー |
| `ParseInt` / `ParseFloat` / `ParseChoice` / `ParseIntOrZero` / `ParseFloatOrZero` / `ParseBoolCell` / `ParseYieldsCell` / `ParseEnumCell` / `ParseEnumList` / `ParseIdList` / `ParseIdCell` / `SplitList` | 関数群 | セルの解析。失敗すると「ファイル:行 列」付きのエラーを積む |
| `XWData::RegisterTable` / `FXWDataTableRegistrar` | 登録 | 各表が自分の cpp で静的オブジェクトとして再読込関数を登録 |
| `XWData::RegisterCheck` | 登録 | 表をまたぐ検査（参照先 Id が別の表にあるか等）。全表を読んだ後に走る |
| `XWData::ReloadAll` / `CheckAll` | 関数 | 全表を登録名順（決定的）に読み直す／読み直してから全検査。エラーがあれば開局しない |
| `XWData::Text` | 関数 | データ表の表示文字列を文字表から取る。キーは `<表>.<Id>.<フィールド>` |
| `XWData::SetTextLookup` / `FXWTextLookupRegistrar` | 登録 | 文字の引き方は文字表側が登録する（疎結合化 J8：データは文字表を直接呼ばない） |
| `XWData::RegisterTextRefresh` / `FXWTextRefreshRegistrar` / `RefreshTexts` | 登録 | 言語切替時、各定義の表示文字列だけを詰め直す（配列は作り直さないのでポインタは有効のまま） |

### 規則パラメータ（`Core/XWParams`）

| 名前 | 種類 | 役割 |
| --- | --- | --- |
| `FXWParamVisitor` | クラス | パラメータ構造体をフィールドごとに訪問する。読込と書き出しが同じフィールド一覧を共有 |
| `XWParams::Get<T>()` | 関数 | 表から読んだ値（初回使用時に読む）。`XW_DECLARE_PARAMS` で宣言された約 60 種の `F*Params`（`FMovementCostParams`、`FErrandParams`、`FDocumentParams` など）が対象 |
| `XWParams::ReloadWithOverrides` | 関数 | 試算用：`Params.csv` を読み直し、「System.Field → 値」で数マスだけ上書き。空で呼べば表の値に戻る |

### 文字表（`Core/XWText`）

| 名前 | 役割 |
| --- | --- |
| `SetLanguage` / `GetLanguage` / `SourceLanguage` | 現在の言語（`zh-Hans` / `ja`）。切替で全表を読み直す |
| `GetRevision` | 改訂番号。読み直し・言語切替のたびに +1。文字をキャッシュしている側はこれを比べて作り直す |
| `Get` / `Str` / `Ptr` | キーから文字を取る（`Ptr` は旧来の `const TCHAR*` 用、表の再読込でも解放されない） |
| `Format` / `StrF` / `Fmt` | 名前付きプレースホルダ付き。数値は `Int` / `Num` / `Signed` で渡す（桁区切りなし） |
| `Has` / `IsTextOf` | キーの有無／ある文字列がどれかの言語でのそのキーの文字か（保存済みの名前の照合用） |
| `CountOf` / `GetMissing` / `Reload` | 件数・欠けキーの確認（`XW.Text.Status`）、再読込と検査 |

### その他の小道具

| 単位 | 名前 | 役割 |
| --- | --- | --- |
| `Core/XWId` | `TXWId<TTag>` | 型付きの内容 Id（`int16`、無効値 `INDEX_NONE`）。`FResourceId`・`FImprovementId`・`FLandmarkId`。配列の添字（タイル番号）は素の `int32` のまま |
| `Core/XWArchive` | `XWArchive::SerializeSorted` | `TMap` / `TSet` をキー順に並べてから書く。同じ内容なら同じバイト列になる（`FName` は辞書順比較） |
| `Core/XWRandom` | `EXWRandom`・`XWRandom::Mix` / `Seed` / `Child` | 用途別の乱数ストリーム（下記「主なルール」） |
| `Core/XWDiag` | `XWDiag::IsOn` / `SetOn` / `Count` / `GetCounts` / `DumpTimes`・`XW_DIAG_SCOPE` / `XW_TICK` | 長期シミュレーション専用の区間計時と出来事の計数 |
| `Core/XWLog` | `LogXWCore` | `XWCore` モジュールのログカテゴリ |
| `Game/XWGameLog`（`XW` モジュール） | `LogXW` | `XW` モジュールのログカテゴリ |
| `XWCorePCH` | `Private/XWCorePCH.h` | `XWCore` 専用のプリコンパイル済みヘッダ（中身は `CoreMinimal.h` のみ）。`XWCore.Build.cs` が浮動小数点を `FPSemantics = Precise`（精密）にしているため、エンジン共有 PCH が使えず、この私有 PCH を使う |

ログはこの 2 カテゴリだけを使い、本文の先頭に `[XW.<系統>]` のタグを付ける（`DevDocs/4-Engineering/代码规范.md`）。

### 処理の流れ

| 時点 | 何が起きるか |
| --- | --- |
| 開局前 | `XWData::CheckAll`：全表の再読込 → 全検査。エラーが 1 件でもあれば開局せず、画面にエラー一覧を出す |
| 開発中 | コンソール `XW.Data.Reload` で全表を読み直して検査（再コンパイル不要）。`XW.Text.Reload` / `XW.Text.Status` / `XW.Text.Lang <zh-Hans | ja>` で文字表を操作 |
| 世界の生成 | `FXWWorld` の構築時に各パラメータ構造体を表から 1 部コピーする（以後テストやコマンドはそのコピーを変える） |
| 毎ターン | 各用途の乱数ストリームを「世界シード + 用途 + ターン」で撒き直す |

## 主なルール

| ルール | 内容 |
| --- | --- |
| 表の形式 | 内容表（1 行 1 件）とパラメータ表の 2 種の CSV。入れ子のある内容（星位図、物語など）は JSON。先頭セルが `#` の行は注釈、空行は飛ばす。カンマ・改行・引用符を含むセルは二重引用符で囲む（Excel の「CSV UTF-8」と同じ） |
| 失敗は止める | 読込エラーは「ファイル・行・列」付きで 1 件ずつ報告し、コードの既定値で穴埋めしない |
| パラメータ | `Params.csv` は 1 行 1 パラメータ（`System · Field · Value · Note`）。表が唯一の出どころで、行の不足・余分・書式誤りはすべて開局前に止める。配列は `1 | 2 | 3`、真偽は `Yes` / `No`。各段（System）はそれを使う系統カードが受け持つ |
| パラメータの反映 | `XW.Data.Reload` 後に変えた値が効くのは**次の局**から |
| 表に入らないもの | 実行時の切替（人ごとの水上・飛行など）、「本番開局」フラグはコードの既定値。マップ生成パラメータは生成画面で調整 |
| 表示文字 | データ表には Id と数値だけを置き、名前や説明は文字表へ（キー `<表>.<Id>.<フィールド>`）。表のキーにする値は英語 Id（`C2-02`） |
| 文字表の場所 | `Content/XW/Text/<言語>/*.csv`、2 列 `Key,Text`。コードはキーだけを書く（`C1-10`） |
| 言語と代替 | 中国語（`zh-Hans`）が原文で常に読み込まれる。現在の言語 → 中国語 → `{キー}` 表示（警告は 1 回）の順で探す。現行は中国語と日本語 |
| プレースホルダ | 名前付き（表に `{Turns}`、コードは `Format` / `Fmt` で渡す） |
| 言語切替 | `SetLanguage` で再読込し改訂番号 +1。すでに世界に入った名前（人名・都市名・文明名）は切り替えても変わらない |
| 文字表の検査 | データ表の検査に含まれる：キー重複、キーに使えない文字（英数字・`.`・`_` 以外。`zh-Hans` は `zh_Hans` と書く）、他言語にあって中国語に無いキー、両言語でプレースホルダが食い違うもの |
| 物語の上書き層 | 物語表は別の言語上書き層 `Text/<言語>/Story/` を持つ |
| 保存された名前 | 出生池（`Saved/XW/Characters.json`）の名前は作成時の言語のまま。投入時や工房での表示時に、名前表やアダム・イヴの別言語表記なら現在の言語へ置き換える。プレイヤーが自分で付けた名前はそのまま |
| フォントの欠字 | UI フォント（霞鹜文楷）には ⭐（U+2B50）と異体字セレクタ U+FE0F が無いので、文字表で使わない |
| 乱数は用途で分ける | `EXWRandom` の用途（開局、出生、戦闘、効果、怪物、探索、交易路、研究、打造、昇格、信仰、規則 AI、外神、寝返り、任務、星位図、災害、神託、ナイアーラトテップ、人物詞条など）ごとに 1 本。ある系統が乱数を多く／少なく引いても、影響はその系統のそのターンだけに留まる |
| 退役した用途も残す | ストリームは添字で撒くため、使わなくなった用途（`RetiredWandering`、`RetiredSerenity`、`RetiredPersona`）も枠を残す。新しい用途は末尾に足す（セーブ版も +1） |
| 子ストリーム | 何度も続けて引く処理は `XWRandom::Child` で親から 1 個だけ取って子ストリームを開く。新しいコードは乱数を使う前に用途を決める |
| 計測は副作用なし | `XWDiag` は長期シミュ（`XW.Sim.Run`）の間だけオン。記録するだけで世界を書き換えず乱数も引かないので、オンでもオフでも結果は同じ。`DumpTimes` が `[XW.Perf]` を出力 |

## 状態とセーブ

| 状態 | 持ち主 | セーブ |
| --- | --- | --- |
| 登録済みデータ表（名前 → 再読込関数・検査関数） | `XWData` 内部 | 入らない |
| `Params.csv` の内容 | `XWParams`（世界は構築時にコピーを持つ） | 入らない |
| 現在の言語、中国語と現在の言語の 2 組の文字表、改訂番号 | `XWText` 内部 | 入らない（言語はユーザー設定側） |
| 計時・計数 | `XWDiag` 内部 | 入らない |
| 乱数ストリームの現在状態 | 世界（`EXWRandom` の順） | 世界のセーブの `RandomStreams` 区画 |

表そのものはセーブに入らない。セーブ内の添字は表の行順に依存するので、そういう表は末尾にしか追加できない（`C0-10`）。世界に保存した名前は生成時の言語のスナップショットで、言語を切り替えても変わらない。

## 文字表

| ファイル | 中身 |
| --- | --- |
| `Content/XW/Text/zh-Hans/*.csv`・`Content/XW/Text/ja/*.csv` | この系統は文字表の「仕組み」の持ち主で、全ファイル（`Core.csv`・`Enums.csv`・`Content.csv`・`Data.csv`・`UI*.csv` など）を読む。`Prompt.csv`（大規模言語モデル向けの指示文）は `zh-Hans` のみ |
| `Data.csv` | データ表の表示名・説明（キー `<表>.<Id>.<フィールド>`、例 `ModifierEffects.<Id>.Name`、`ErrandKinds.<Id>.Name`） |
| `Enums.csv` | 列挙値の表示名（キー `Enum.<列挙型>.<値>`） |
| `Content/XW/Text/<言語>/Story/` | 物語の言語上書き層（CSV ではない） |

この系統自身のコードが出す文字はログ・エラーのみで、すべて英語（文字表キーは持たない）。

## 画面

この系統を直接見せる画面はない。言語の切替は設定画面から行う：`DocsJA/ui.md` の `UI.Settings`（設定）の行を参照（「インターフェース（界面）」タブの言語）。
