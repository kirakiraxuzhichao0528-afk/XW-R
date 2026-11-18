# 臨世と謁見（御前日与召见）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `COURT.CourtDay` |
| 系統 | 教廷・朝政（`COURT`） |
| 層 | L5 |
| 実装状況 | 一部実装 |
| 中国語の原本 | `DevDocs/2-Systems/COURT/御前日与召见.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | `COURT.Edicts`、`BASE.Documents`、`COURT.Authority` |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/CourtDay` | `Source/XWCore/Public/World/CourtDay.h`<br>`Source/XWCore/Private/World/CourtDay.cpp` |
| `XWCore: World/Dialogue` | `Source/XWCore/Public/World/Dialogue.h`<br>`Source/XWCore/Private/World/Dialogue.cpp` |
| `XWCore: World/YearReport` | `Source/XWCore/Public/World/YearReport.h`<br>`Source/XWCore/Private/World/YearReport.cpp` |
| `XW: UI/C3/XWC3Court` | `Source/XW/Private/UI/C3/XWC3Court.h`<br>`Source/XW/Private/UI/C3/XWC3Court.cpp` |
| `XW: UI/C3/SXWCourtShell` | `Source/XW/Private/UI/C3/SXWCourtShell.h`<br>`Source/XW/Private/UI/C3/SXWCourtShell.cpp` |
| `XW: UI/C3/SXWCourtHub` | `Source/XW/Private/UI/C3/SXWCourtHub.h`<br>`Source/XW/Private/UI/C3/SXWCourtHub.cpp` |
| `XW: UI/C3/SXWCourtDialogs` | `Source/XW/Private/UI/C3/SXWCourtDialogs.h`<br>`Source/XW/Private/UI/C3/SXWCourtDialogs.cpp` |
| `XW: UI/C3/SXWMemorialsPage` | `Source/XW/Private/UI/C3/SXWMemorialsPage.h`<br>`Source/XW/Private/UI/C3/SXWMemorialsPage.cpp` |
| `XW: UI/C3/SXWPetitionPaper` | `Source/XW/Private/UI/C3/SXWPetitionPaper.h`<br>`Source/XW/Private/UI/C3/SXWPetitionPaper.cpp` |
| `XW: UI/C3/SXWDocsPage` | `Source/XW/Private/UI/C3/SXWDocsPage.h`<br>`Source/XW/Private/UI/C3/SXWDocsPage.cpp` |
| `XW: UI/C3/SXWTalkWindow` | `Source/XW/Private/UI/C3/SXWTalkWindow.h`<br>`Source/XW/Private/UI/C3/SXWTalkWindow.cpp` |
| `XW: UI/C3/SXWTalkPages` | `Source/XW/Private/UI/C3/SXWTalkPages.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Aging`
- `CourtSegments.csv`
- `DialogueIntents.csv`
- `TalkKinds.csv`
- `TalkFaces.csv`
- `TalkWritebacks.csv`
- `Params.csv#Dialogue`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `DRIVE.Commands` | 読み書き |
| `BASE.Effects` | 読み |
| `BASE.Chronicle` | 読み |
| `BASE.Documents` | 読み書き |
| `BASE.Network` | 読み書き |
| `BASE.Errands` | 読み |
<!-- AUTO:END -->

## 概要

2.0 のゲームループの骨格。王が世界に関われる入口は「臨世」と「謁見」の 2 つだけで、年の間は世界が玩家を止めない。5 年に 1 度の臨世では、神託 → 内殿執事長の奏上の冊 → 評議会 → 密室小議 → 謁見 → 文書の批閲 → 密令、という段を順に進め、勅令・謁見・案の処理を行う。
謁見と評議会などは 1 つの「群チャット作業台」（`World/Dialogue`）で行い、発言する人は規則が決め、LLM は台詞だけを書く。臨世の外では年報を読み、突発の祈願に対応する。

## 構成要素

| 区分 | 名前（コード上） | 役割 |
| --- | --- | --- |
| 臨世の段 | `FCourtSegmentDef`（`Id`・`Order`・`Requires`・`Limit`・`Tutorial`・`bFixed`）、`CourtSegments.csv` | 段の定義。必要な機関が立っていれば有効 |
| 臨世の進行 | `FCourtSession`、`XWCourtDay::Begin` / `Open` / `Next` / `GoTo` / `Finish`、`CanNext` / `CanGoTo`、`IsCourtDue` / `IsInCourt` / `IsTutorial`、`GetSegments` / `GetCurrentSegment`、`CountUnhandled`、`GetYearBeforeCourt` | 臨世の開始・進行・終了、暦 |
| 群チャット | `FDialogue`、`FDialogueLine`、`FTalkSeat`、`FTalkFile`、`FTalkMark`、`FWorldDialogues`、`ETalkStance`（`Oppose` / `Watch` / `Support`）、`ETalkTrust`、`ETalkVerdict`、`FTalkKindDef`、`FTalkFaceDef`、`FTalkWritebackDef` | 場・発言・立場・証拠ファイルと写し戻しの定義 |
| 群チャットの処理 | `XWDialogue::Talk` / `CheckTalk`、`Speak` / `CheckSpeak`、`Reply` / `CheckReply`、`GetStance`、`GetCouncilMembers`、`CanDecide`、`Judge`、`MarkDecided`、`TickTurn`、`SetTendencyReader` | 場の開閉、王の発言、立場、決定、提示の判定 |
| 年報 | `EYearReportColumn`（`Urgent` / `News` / `Orders` / `Inform` / `Header`）、`FYearReportLine`、`XWYearReport::Build` | 年報を毎回組み立てる（保存しない） |
| 画面（UE 側） | `XWC3Court`、`SXWCourtShell`、`SXWCourtHub`、`SXWCourtDialogs`、`SXWMemorialsPage`、`SXWPetitionPaper`、`SXWDocsPage`、`SXWTalkWindow`、`SXWTalkPages`（`Source/XW/Private/UI/C3/`） | 臨世の外殻と各段のページ |

## 主なルール

### 臨世

| 項目 | 現在のルール |
| --- | --- |
| 時計 | 1 回合 = 1 年（`Aging.TurnsPerYear` 1）。`Aging.TurnsPerCourt`（5）年ごとに臨世。第 1、6、11 … 回合の初めに開く |
| 段 | `CourtSegments.csv`: `Seg.Oracle`、`Seg.Memorials`、`Seg.Council` は固定の順（`Fixed`）。`Seg.SmallCouncil`、`Seg.Summons`、`Seg.Docs`、`Seg.SecretOrder` は任意で順不同。`Requires` に機関が書かれていれば、その国がその機関を立てた場合のみ有効。「用印」の段は省略（押印は処理の場で行う） |
| 進め方 | 指令 `CourtBegin`（主人公、`IsCourtDue`）で開始、`CourtNext`（`CanNext`）で次の段、`CourtGoTo <段>`（`CanGoTo`）で任意段へ、`EndCourt`（`Finish`）で終了。終了前に未処理の巻数を表示（`CountUnhandled`）。最初の臨世は教学（`IsTutorial`） |
| 回数 | 勅令は 1 回の臨世で `Edicts.CourtUses`（3）道、謁見は `Edicts.SummonsPerCourt`（2）回、評議会は 1 場。臨世の外の謁見は `Edicts.SummonsPerYear`（3）人 / 年（突発の案に関わる人のみ、小空間） |
| 年報 | `XWYearReport::Build` が回合ごとに組み立て（保存しない）、4 欄: 緊急（突発案・火山警戒）、天下の見聞（年代記）、勅令の進捗（任務の報告）、了知（了知のみの奏上）。神託札は見出し |
| 手動操作の制限 | 年頭の代理批閲（`XWAutopilot::DelegateRescripts`）は機構の職務として臨世の外でも自動で行う。正式ゲーム（`xw.game.autopilot 0`）は毎回 `XWAutopilot::RunChores` のみ。談判の返答は勅令書側で当場に答える |
| 主人公の代行 | `bRulesRunPlayerCiv`（ヨグの国の人も規則で動かす）、`bPlayerStandIn`（主人公を代行者が務める。長期ランと `xw.game.autopilot 1` のみ）。どちらもセーブしない |

### 群チャット作業台

| 項目 | 現在のルール |
| --- | --- |
| 場の種類 | `TalkKinds.csv`: `Council`（評議会、7 人、全員が聞ける、決定できる）、`SmallCouncil`（密室小議、3 人、`Inst.Chancery` が立っていれば決定可）、`Summons`（謁見、3 人、決定可）、`Space`（小空間、臨世の間の宮中、3 人、`Inst.Chancery` で決定可）。王は同時に 1 つの場のみ開く |
| 立場 | 開場時に決まる（`GetStance`）。議題があれば担当者は賛同。他の人は担当者への 好感 + 信頼 + 感謝 − 恨み − 嫌悪 − 対抗心が `Dialogue.StanceLine`（15）以上で賛同、−15 以下で反対、その他は静観。同じ派閥は `Dialogue.FactionLean`（20）加算、対立派閥は減算。議題がなければ王への 恩 − 恨 |
| 発言の順 | 王の行動ごとに規則が最大 `Dialogue.FollowUps`（3）人を選ぶ。指名 → 引用 → 対立側 → 目立ちたがり。禁言された人は話さない。議題について臣下が `Dialogue.TopicLines`（12）句話すと冷え込み |
| 王の発言 | 指令 `Speak` の意図（`DialogueIntents.csv`）: `Persuade` / `Promise` / `Threaten` / `Probe` / `Soothe`。LLM 使用時は `DialogueReply` で、規則が決めた段階の前後 1 段以内で返す。使わないときはテンプレート文 |
| 顔色・ポーカーフェイス | `TalkFaces.csv` の顔色（賞賛・頷き・眉をひそめる・陰鬱・冷笑）が立場を動かす。`PokerFace` を使うと顔色を出せず、風向き頼みの人は静観 |
| 証拠の提示 | `Show`: 2 つの文書の同一項目の数が合わなければ矛盾成立。偽の文書は知る人が胆力 `Dialogue.ExposeLine`（50）以上なら王が反撃を受ける。反論は胆力 `Dialogue.QuibbleLine`（60）以上でごまかし、従順 `Dialogue.PleadLine`（55）以上で謝罪、それ以外は発言を撤回 |
| 決定 | `AskAll` で意見を募り、`Decide` で処理方式を決める。場が決定可能、議題があり、その処理が可能なときのみ。`Next` で次の場へ（決めなければ閉じ、案は残る） |
| 写し戻し | `TalkWritebacks.csv` が顔色・被反論・賛同・採用・保留などの出来事を関係ネットワークに書く。人格の偏りは事件の計数（`TalkRebuked` / `TalkPraised` / `TalkAdopted` / `TalkRebutted`）の記録のみ |
| 改旨 | 謁見・小空間で `Amend`: 勅令「召還」で相手の任務を取り下げる |

## 状態とセーブ

| 状態 | 置き場所 | 備考 |
| --- | --- | --- |
| 臨世の進行 | `FXWWorld::Court`（`FCourtSession`: `CourtNo`・`Segment`・`EdictsUsed`・`SummonsUsed`・`SummonYear`・`SummonsThisYear`） | セーブに入る（セーブ版 195） |
| 群チャット | `FXWWorld::Dialogues`（`FWorldDialogues`: `List`・`NextId`） | セーブに入る（セーブ版 164、198 で再編）。開いている場と最近閉じた `Dialogue.KeepClosed`（20）場 |
| 暦 | 保存しない | 回合数から現算 |
| 年報 | 保存しない | 毎回組み立て |

## 文字表

| ファイル | キー接頭辞 |
| --- | --- |
| `Content/XW/Text/<言語>/Data.csv` | `CourtSegments.<Id>.Name` |
| `Content/XW/Text/<言語>/Core.csv` | `Talk.*`、`Dialogue.*`（テンプレート発言）、`Report.*`（年報）、`Command.Court*` / `Command.Talk*`（拒否理由） |

## 画面

| 画面 | 参照 |
| --- | --- |
| 臨世の外殻: 上部バー、祈願欄、入口ページ、終了確認、年次バナー | [ui.md](../../ui.md) の「臨世の外殻（临世外壳）」 |
| 年報 | [ui.md](../../ui.md) の「年報（年报）」 |
| 神託ページ | [ui.md](../../ui.md) の「神託ページ（神谕页）」 |
| 奏上の冊ページ | [ui.md](../../ui.md) の「奏上の冊（呈册页）」 |
| 文書の批閲ページ | [ui.md](../../ui.md) の「文書の裁可（批阅文书页）」 |
| 群チャット作業台: 評議会・謁見・密室小議 | [ui.md](../../ui.md) の「評議の卓（群聊工作台）」 |
| 勅令書 | [ui.md](../../ui.md) の「勅令書（谕令单）」 |
