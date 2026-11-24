# 文書と案件（文书与案）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `BASE.Documents` |
| 系統 | 世界基盤（`WORLD`） |
| 層 | L2 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/WORLD/文书与案.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `COURT.CourtDay` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Documents` | `Source/XWCore/Public/World/Documents.h`<br>`Source/XWCore/Private/World/Documents.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Documents`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Network` | 読み |
<!-- AUTO:END -->

## 概要

「誰かが口に出した言葉と、心の中のもう半分」を記録する共有データ（骨格）。上奏（呈报）、謁見や評議の会話の一言、外交の取引提案、勅令の約束、巡察の報告書など、ゲーム内で人が発する文章はすべて 1 通の「文書」として残る。文書は規則が決めた**事実**（真・隠蔽・欺かれ・改竄）と、口に出した言葉・心の声という**2 層の言葉**を持つ。
プレイヤー（化身）は上奏の数字が本当かどうかを、心の声を聴くことや巡察で突き合わせて見抜く。これが「臣下は嘘をつく、心の声は嘘をつかない」という体験の土台になる。
また 1 件の出来事が上がってきてから処理されるまでの流れを「案件」（1 本のスレッド）として束ねる。案件の中身（案類、訴え、担当者、届いた上奏）は使う側（上奏系統の `XWCases`）が埋め、この骨格は保存するだけで他系統を見に行かない。

## 構成要素

### データ構造（`World/Documents.h`）

| 名前 | 種類 | 中身 |
| --- | --- | --- |
| `FDocumentParams` | 構造体 | `KeepYears`（保存年数） |
| `EFactStatus` | 列挙 | `True`（真）・`Concealed`（隠蔽：真相を知りながら偽りを言う）・`Deceived`（欺かれ：本人が偽りを信じている）・`Altered`（改竄：途中で誰かが書き換えた） |
| `EWordingSource` | 列挙 | 言葉の出どころ：`None`・`Prewritten`（書き下ろし）・`Template`（規則テンプレート）・`Model`（大規模言語モデル） |
| `FDocFact` | 構造体 | 事実 1 件：`Key`、対象 `About`（関係ネットワークの点）、`TrueValue` / `StatedValue`（数値）、`TrueId` / `StatedId`（数値でない事実は文字表キー）、`Status`、改竄者 `AlteredBy` |
| `FDocArg` | 構造体 | 言葉の引数：`EKind`（`Number`・`Node`・`TextKey`・`Raw`）と値。表示時に現在の言語で描画する |
| `FDocText` | 構造体 | 言葉 1 層：`Source`、文字表キー `Key` と `Args`、またはモデルの原文 `ModelText` |
| `FDocument` | 構造体 | 文書 1 通：`Id`・`Kind`（使う側の Id）・`Speaker`・`Audience`・`Turn`・`Parent`（改竄元）・`Facts`・`Said`・`Inner`・`Editor`・`EditorInner`・`SeenBy`・`bPinned` |
| `ECaseStatus` | 列挙 | `Open`（開いている）・`Decided`（処理済み）・`Defaulted`（既定の行方で結了） |
| `FDocCase` | 構造体 | 案件 1 件（下表） |
| `FXWDocuments` | 構造体 | 全文書 `List`、`NextId`、`NextThread`、案件 `Cases`。世界の `FXWWorld::Documents` |

### 案件 `FDocCase` のフィールド

| フィールド | 意味 |
| --- | --- |
| `Thread` | スレッド番号（＝案件の Id） |
| `Civ` / `Kind` | どの国か / 案類（`CaseKinds.csv`） |
| `Subject` / `SubjectRef` / `SubjectKey` | 主題：関係ネットワークの点、または網に無い主題（任務・謀略の Id）、または機関 Id |
| `Asks` | 訴え（`CaseAsks.csv`）。併合時は合わせる |
| `Owner` | 担当者（開案時に決め、臨世の奏上の冊の前にもう一度決める） |
| `Memorials` | 届いた上奏の Id（届いた順） |
| `bSudden` | 突発：臨世と臨世の間でも処理でき、処理しないとこの年を終えられない |
| `Court` / `OpenedTurn` | 開案した年の第何朝か / 開案ターン |
| `Status` / `Outcome` / `ClosedTurn` | 状態 / 行方（`CaseActions.csv` または訴えの既定の行方）/ 結了ターン |
| `Suggest` / `Brief` / `bWithheld` | 奏上の冊：担当者の提案、宮務大臣が書いた要約（文書 Id）、宮務大臣が握りつぶして冊に入れなかったか |
| `InspectedTurn` / `bFoundFalse` | 「一件の巡察」で調べたターン（1 件につき 1 回）/ 偽りの上奏が見つかったか |
| `DraftTurn` | 起案させたターン（1 件につき 1 回。未起案は `INDEX_NONE`） |
| `Dramas` | 付いた「劇」（`CaseDramas.csv`）。奏上の冊のときに判定し直す |

### 関数（`XWDocs`）

| 関数 | 読み／書き | 役割 |
| --- | --- | --- |
| `Write` | 書き | 下書きを 1 通として登録。`Id` と `Turn` はここで振る。書くついでに古い文書を整理する |
| `NewThread` | 書き | 新しいスレッド番号を出す（`OpenCase` が内部で使う。カード頭の書き入口には載っていない） |
| `Alter` | 書き | 改竄：原本を残したまま、原本へ鎖でつながる新しい 1 通を作る |
| `MarkSeen` / `SetPinned` / `SetModelText` | 書き | 読んだ人を記録 / 固定（期限が来ても消さない）/ モデルの返答を口に出した言葉か心の声に入れる |
| `OpenCase` / `FindCaseMutable` | 書き | 案件を開く（スレッド番号を新規発行、`Open` で開始）/ 案件を書き換え用に取る |
| `Find` / `FindCase` | 読み | Id で文書・案件を探す |
| `IsTruthful` | 読み | 事実が全部「真」か |
| `PickTemplateKey` | 読み | 規則テンプレートのキー：基本キー + 最も重い事実状態（`.Concealed` 等）。そのキーが無ければ基本キー |
| `RenderSaid` / `RenderInner` | 読み | 現在の言語で口に出した言葉・心の声を描画（改竄された文書の心の声は原本のもの） |
| `Serialize` | — | セーブ |
| `GetFactStatusId` / `GetWordingSourceId` | — | 列挙の英語 Id |

## 共有データとしての使い方

骨格の原則は `C0-17`（骨格先行）：上奏・神託・会話・心の声・物語の台詞はすべてこの 1 組を使い、各系統が独自の「言った言葉」記録を持たない。規則が事実を決め、言葉は言い方だけを担う。文字は規則に影響しない（`C0-04`）。

| 使う系統 | 読む／書く | 使う関数 | 何のため |
| --- | --- | --- | --- |
| 上奏（`World/Memorials`） | 書き・読み | `Write`・`Alter`・`MarkSeen`・`Find`・`IsTruthful`・`PickTemplateKey`・`RenderSaid`・`RenderInner`・`FindCase` | 上奏 1 本を 1 通（種類 `Memorial`）で書き、上へ渡るたびの書き換えを `Alter` で、王が心の声を読むと `SeenBy` に記録。巡察で原本と事実を突き合わせ、調査報告（`InspectReport`）を固定して残す |
| 案件（`World/Cases`、上奏系統の `XWCases`） | 書き・読み | `OpenCase`・`FindCase`・`FindCaseMutable`・`Write` | 案件の開設と中身の記入、奏上の冊の要約（`CaseBrief`）の作成 |
| 勅令の実行（`World/EdictActions`） | 書き・読み | `Write`・`SetPinned`・`World.Documents.Cases` を直接参照 | 勅令の約束（`EdictPromise`）を固定で残す。「一件の巡察」で案件の `InspectedTurn` を直接書く |
| 会話（`World/Dialogue`） | 書き・読み | `Write`・`Find`・`FindCase` | 謁見・評議の一言一言を `DialogueLine` で記録 |
| 外交（`World/Diplomacy`） | 書き・読み | `Write`・`SetPinned`・`World.Documents.List` を走査 | 取引提案を文書（`DealOffer`）として出し、固定で保持 |
| 大規模言語モデル（`World/ModelDesk`・`XW` の `LLM/XWModelDesk`） | 読み・書き | `Find`・`IsTruthful`・`RenderSaid`・`RenderInner`・`SetModelText` | 事実と描画済みの言葉をモデルに渡し、返ってきた文を書き戻す |
| 年報（`World/YearReport`）・規則 AI の朝廷（`World/AICourt`）・自動操作（`World/Autopilot`）・命令（`World/Commands`） | 読み | `FindCase`・`Cases` の走査 | 案件の状態を見て判断・集計 |
| 画面（`SXWDocsPage`・`SXWPetitionPaper`・`SXWTalkWindow`・`SXWTalkPages`・`SXWEdictSheet`・`SXWErrandsPanel`・`SXWCourtShell`・`SXWCourtDialogs`・`SXWYearReport`） | 読み | `Find`・`FindCase`・`RenderSaid`・`RenderInner` | 文書と案件の表示 |
| 開発コマンド `XW.Doc` | 書き・読み | `Write`・`Alter`・`Find` ほか | 見本の報告を書いて改竄を試す |

| 守ること | 内容 |
| --- | --- |
| 書くのは入口経由 | 新しい文書は必ず `Write`（`Id`・`Turn` を自分で振らない）、改竄は `Alter`。原本は書き換えない |
| 言葉は事実を変えない | 判定（偽りかどうか、罰するかどうか）は事実（`Facts`）だけを見る。描画された文字列で判定しない |
| 書き下ろし・テンプレートはキーと引数で | 人名や数字を文字列に焼き込まず `FDocArg` で渡す（言語切替で描画し直せるように）。モデルの文だけが原文で残る |
| 案件の中身は使う側が埋める | 骨格は保存するだけで、他系統を問い合わせない。行方や担当者は上奏系統・臨世が決めて書く |
| 進行中の物は固定する | 期限が来ても消えてほしい物以外（処理中の上奏、約束、取引提案）は `SetPinned(true)`、終わったら外す |

## 主なルール

| ルール | 内容 |
| --- | --- |
| 1 通の中身 | 種類（使う側の Id）、話し手（人・神・文明）、聞き手（1 人または複数）、ターン、改竄元、事実、口に出した言葉、心の声、改竄者とその心の声、読んだ人、固定 |
| 事実 | 規則が決める：誰について、どの項目（`Key`）、真の値、口に出した値（数でない物は文字表キー）、状態、改竄者。1 件でも「真」でなければ偽り（`IsTruthful` が偽） |
| 2 層の言葉 | 口に出した言葉と心の声を 1 つずつ。書き下ろしとテンプレートはキーと引数だけを持ち、表示時に現在の言語で描画。モデルが書いた物は原文を持つ |
| 描画 | 引数には自動で `{Speaker}`（話し手の名）と各事実の `Key` が入る。口に出した言葉では口に出した値、心の声では隠蔽・改竄なら真の値、欺かれなら本人が信じた（口に出した）値。他の引数は種類ごとに数・関係ネットワークの点の名・文字表キー・原文で描く |
| 規則テンプレート | `PickTemplateKey`：基本キー + 最も重い事実状態（隠蔽 > 欺かれ > 改竄 > 真）。モデルを使わないときもこれで世界は進む |
| 改竄 | `Alter`：原本へつながる新しい 1 通。変えた事実は口に出した値を新値にし、真の値に原本の口に出した値を入れ、状態を改竄、改竄者を記録。口に出した言葉は差し替え可、心の声は原作者のまま（描画時に原本を引く）、改竄者の心の声は別に持つ。読んだ人と固定は引き継がない |
| 保存期間 | 新しく書くときに、`Documents.KeepYears`（現在 5 年、仮値）より古く固定されていない文書を削除。結了した案件も結了からその年数を過ぎたら削除 |
| 案件 | 1 件 = 1 スレッド（`OpenCase` が新しいスレッドを開く）。フィールドは使う側が埋め、骨格は保存のみ |
| 誰が書くか | 上奏（1 本 1 通、上へ渡るたびの書き換えは `Alter`、王が心の声を読むと `SeenBy`、処理中と審査を通った約束は固定し、裁可・履行・違約で外す）、巡察（調査報告、固定、種類 `InspectReport`）、会話（一言ごとに 1 通）。神託と物語は文書を書かない（Q-226・Q-227） |
| 起案させる | 案件に起案ターン `DraftTurn` を記録（1 件 1 回）。起案された上奏はこの案件に直接入る |
| 劇 | 案件に付いた劇 `Dramas` は奏上の冊の時点で判定し直す |
| 任務は元の案件へ | 任務は出どころの案件を覚えていて、その報告はその案件に戻る（結了済みなら開き直す） |
| 一件の巡察 | 勅令「一件の巡察」が成ると、その案件の上奏を 1 通ずつ事実と突き合わせる。偽りがあれば王は真の数を見て `bFoundFalse` を立て、固定の調査報告（`Memo.InspectCaseReport.Said`）を書く。その場では処分せず、次の朝に断罪へ回す |
| 開発コマンド | `XW.Doc`：引数なしで直近 10 通。`demo <人> <真値> <口にした値> [True / Concealed / Deceived]` で見本の報告、`alter <Id> <改竄者> <新しい数>` で改竄 |

## 保留中の問題（挂起）

| 番号 | 内容 |
| --- | --- |
| Q-226 | 神託の書き下ろしの言葉が文書を通らない（`Oracles.cpp` は文書を書かない）。神託を文書にするか（種類・事実・2 層の言葉）を決める。設計待ち（循環ができた後） |
| Q-227 | 物語を上奏で届ける経路が無い（`Memorials.cpp` / `Cases.cpp` は物語を呼ばない）。物語は現在オフ。設計待ち（C4 物語を待つ） |

## 状態とセーブ

| 状態 | 場所 | セーブ |
| --- | --- | --- |
| 全文書・次の Id・次のスレッド番号 | `FXWWorld::Documents`（`FXWDocuments::List` / `NextId` / `NextThread`） | 世界のセーブ `Documents` 区画 |
| 案件 | `FXWDocuments::Cases` | 同区画 |

毎ターンの決算は無い。書くついでに古い物を整理するだけ。

## 文字表

| ファイル | キー接頭辞 | 用途 |
| --- | --- | --- |
| `zh-Hans/Core.csv`・`ja/Core.csv` | `Doc.Demo.Report.*` | 開発コマンドとシナリオ用の見本の報告（`.Said`、`.Inner.True` / `.Concealed` / `.Deceived`、`.EditorInner`） |
| 同上 | `Memo.*` | 上奏の言葉（`Memo.<事由>.Said`・`.Said.<状態>`・`.Inner.<状態>`、`Memo.InspectCaseReport.Said` など）。キーは上奏系統が持ち、この骨格が描画する |

骨格のコード自身は固定のキーを持たない。キーは使う側が文書に入れ、描画時に `XWText` で引く。

## 画面

文書と案件そのものは、それを使う画面を通して見える。

| 画面 | 参照先 |
| --- | --- |
| 文書の裁可 | `DocsJA/ui.md` の `UI.DocsPage`（批阅文书页）の行 |
| 奏上の冊 | `DocsJA/ui.md` の `UI.MemorialsPage`（呈册页）の行 |
| 勅令書 | `DocsJA/ui.md` の `UI.EdictSheet`（谕令单）の行 |
| 任務 | `DocsJA/ui.md` の `UI.Errands`（差事）の行 |
| 評議の作業台 | `DocsJA/ui.md` の `UI.TalkWorkbench`（群聊工作台）の行 |
| 年報 | `DocsJA/ui.md` の `UI.YearReport`（年报）の行 |

心の声の切替（右下の丸ボタンと `V` キー）は王の威光と権能の系統側の要件。
