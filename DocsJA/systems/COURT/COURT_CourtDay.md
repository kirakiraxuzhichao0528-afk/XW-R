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

2.0 のゲームループの骨格。王が世界に関われる入口は「臨世」と「謁見」の 2 つだけで、年の間は世界がプレイヤーを止めない。5 年に 1 度の臨世では、神託 → 内殿執事長の奏上の冊 → 評議会 → 密室小議 → 謁見 → 文書の批閲 → 密令、という段を順に進め、勅令・謁見・案の処理を行う。
謁見と評議会などは 1 つの「群チャット作業台」（`World/Dialogue`）で行い、発言する人は規則が決め、LLM は台詞だけを書く。臨世の外では年報を読み、突発の祈願に対応する。

## 構成要素

| 区分 | 名前（コード上） | 役割 |
| --- | --- | --- |
| 臨世の段 | `FCourtSegmentDef`（`Id`・`Order`・`Requires`・`Tutorial`・`bFixed`）、`CourtSegments.csv` | 段の定義。必要な機関が立っていれば有効 |
| 臨世の進行 | `FCourtSession`、`XWCourtDay::Begin` / `Open` / `Next` / `GoTo` / `Finish`、`CanNext` / `CanGoTo`、`IsCourtDue` / `IsInCourt` / `IsTutorial`、`GetAllSegments` / `GetSegments` / `GetCurrentSegment`、`CountUnhandled`、`GetCalendarOfTurn`、`GetYearBeforeCourt` | 臨世の開始・進行・終了、暦 |
| 群チャット | `FDialogue`、`FDialogueLine`、`FTalkSeat`、`FTalkFile`、`FTalkMark`、`FWorldDialogues`、`ETalkStance`（`Oppose` / `Watch` / `Support`）、`ETalkTrust`、`ETalkVerdict`、`FTalkKindDef`、`FTalkFaceDef`、`FTalkWritebackDef` | 場・発言・立場・証拠ファイルと写し戻しの定義 |
| 群チャットの処理 | `XWDialogue::Talk` / `CheckTalk`、`Speak` / `CheckSpeak`、`Reply` / `CheckReply`、`GetStance`、`GetCouncilMembers`、`CanDecide`、`Judge`、`MarkDecided`、`TickTurn`、`SetTendencyReader` | 場の開閉、王の発言、立場、決定、提示の判定 |
| 年報 | `EYearReportColumn`（`Urgent` / `News` / `Orders` / `Inform` / `Header`）、`FYearReportLine`、`XWYearReport::Build` | 年報を毎回組み立てる（保存しない） |
| 画面（UE 側） | `XWC3Court`、`SXWCourtShell`、`SXWCourtHub`、`SXWCourtDialogs`、`SXWMemorialsPage`、`SXWPetitionPaper`、`SXWDocsPage`、`SXWTalkWindow`、`SXWTalkPages`（`Source/XW/Private/UI/C3/`） | 臨世の外殻と各段のページ |

## 主なルール

### 臨世

| 項目 | 現在のルール |
| --- | --- |
| 時計 | 1 ターン = 1 年（`Aging.TurnsPerYear` 1）。`Aging.TurnsPerCourt`（5）年ごとに臨世。第 1、6、11 … ターンの初め（決算の前）に開く。暦の `FCalendar::bCourtBefore` がこれを読み、`IsCourtDue` は「このターンに開くべきで、まだ開いていない」 |
| 段 | `CourtSegments.csv`: `Seg.Oracle`、`Seg.Memorials`、`Seg.Council` は固定の順（`Fixed`）。`Seg.SmallCouncil`、`Seg.Summons`、`Seg.Docs`、`Seg.SecretOrder` は任意で順不同。`Requires` に機関が書かれていれば、その国がその機関を立てた場合のみ有効。`Tutorial` は最初の臨世でのその段の教学文字キー。「用印」の段は省略（押印は処理の場で行い、「先に起草して後で署名」はない） |
| 進め方 | 指令 `CourtBegin`（主人公、`IsCourtDue`）で開始（`XWCourtDay::Begin`。最初の段から、勅令・謁見の回数を 0 に戻す）、`CourtNext`（`CanNext`）で次の段、固定の三段を終えた後は `CourtGoTo <段>`（`CanGoTo`：段が存在し、任意段で、必要な機関があり、固定段を終えていること。行けないときは理由つき）で任意段へ、`EndCourt`（`Finish`）で終了。終了前に未処理の巻数を表示（`CountUnhandled`）。代行は順に最後まで進めて終える。最初の臨世は教学（`IsTutorial`） |
| 回数 | 勅令は 1 回の臨世で `Edicts.CourtUses`（3）道、謁見は `Edicts.SummonsPerCourt`（2）回、評議会は 1 場。臨世の外の謁見は `Edicts.SummonsPerYear`（3）人 / 年（突発の案に関わる人のみ、小空間） |
| 年報 | `XWYearReport::Build` がターンごとに組み立て（保存しない）、4 欄: 今年の緊急（開いている突発案。火山監視塔 `VolcanoWarningTurns` のある本国の城から 3 格以内の活火山。主人公の全知の範囲で活動中かつ監視塔が報じていない火山も `Report.VolcanoSeen` で一行）、天下の見聞（年代記のうち本国から見え、布告する項目）、勅令の進捗（この年の任務の報告。機関の仕事は、この年に終わった経手人つきの任務を経手人ごとに一行「某が命を受けて経手：成功 N 件、失敗 M 件」、副行は種類別。途中・継続中・取りやめは数えない）、了知（了知のみの奏上）。神託札（第何回の臨世まで）は見出し。各行は全文 `Text` のほか、画面用の見出し・副行・アイコン種別・タイル・上奏 Id・緊急かを持つ。開発命令 `XW.Report [ターン]` で表示 |
| 臨世は年を占めない | `GetYearBeforeCourt`：このターンの臨世がどの年の後か（開局の第 1 ターンは 0 =「第 1 年の前」、第 6 ターンは 5 =「第 5 年と第 6 年の間」）。画面の文言用のみ |
| ターンを止めるもの | 首都選びを終えた後は、次のターンボタンが他の事情で止まらない。ターンを止める側のプレイヤー事件表は残しており、ルール委任はそれを見てプレイヤーの代わりに何をするかを知る（[上奏](DRIVE_PlayerEvents.md)） |
| 手動操作の制限 | 年頭の代理批閲（`XWAutopilot::DelegateRescripts`：例行・表・任務の三組の上奏を内殿執事院の主事が代批）は機関の職務として臨世の外でも自動で行う。正式ゲーム（`xw.game.autopilot 0`、既定）は毎回 `XWAutopilot::RunChores`（物語の選択、年頭の代批、飢え死にの人選などターンを止める事件）のみ。臨世の外では、他国からの講和・交易に答えない（来書は文書の批閲へ）、星位図の空きを埋めない、講和・使節派遣・贈り物の勅令を試みない、朝廷 AI を走らせない（上奏を代わりに批閲せず、心の声も読まない）。年の間の突発の祈願は祈願欄に残り、開いていれば「この年を終える」を止める。談判の返答は勅令書の第四段でその場で答え、文書の批閲の「調査」は条件つきで勅令書の簡易版を開いて答える。答えなかったものは次のターンに消え、その令は下されず、年を止めない。王一級の件（襲爵・総督・王一級の聖職の補欠）は案にして臨世を待つ。主人公の寿命を削る能力は代わりに使わない |
| 主人公の代行 | `bRulesRunPlayerCiv`（ヨグの国の人も規則で動かす。正式ゲームと代行長期ランの両方で有効）、`bPlayerStandIn`（主人公を代行者が務め、王一級の件は規則がその場で決め、`XWAutopilot::RunTurn` が臨世と突発を代わりに進める。代行長期ランと `xw.game.autopilot 1` のみ）。どちらもセーブしない |
| 開発命令 | `XW.Court`：臨世を表示（段・回数・神託札・案巻の冊と推奨）。`open`、`next`、`goto <段>`、`handle <線号> <処理>`、`swap`、`card <札> <花色>…`、`power <権能>`、`end` |

### 群チャット作業台

| 項目 | 現在のルール |
| --- | --- |
| 場の種類 | `TalkKinds.csv`: `Council`（評議会、7 人、全員が聞ける、決定できる、`Seg.Council` 段でのみ開く）、`SmallCouncil`（密室小議、3 人、`Inst.Chancery`（律典廷）が立っていれば決定可、`Seg.SmallCouncil` 段でのみ開く）、`Summons`（謁見、3 人、決定可）、`Space`（小空間、臨世の間の宮中、3 人、`Inst.Chancery` で決定可）。一句ごとに一つの文書を作り、その場の `Lines` に記録。議題は一巻の案（線号、空も可）。王は同時に 1 つの場のみ開き、新しい場を開くと前の場は閉じる（その案が未決なら案は開いたまま） |
| 開き方 | 謁見：勅令「謁見」（対象 + People。Slot に開いている案を書けばそれが議題。回数は勅令「謁見」の二通り）。臨世の間の謁見は小空間（宮中）を開く：毎年最大 3 人、人数で数え、一緒に召した者は同じ場。各人が開いている突発案に関わっていること。議題を書かなければその人が関わる突発案を取る。主人公が遍在で現れて国外（本国首都の外）にいるときは、`Open` した小空間にその周辺（`YogAbilities.PresenceRadius`）の人を加え、枠を使わず突発案にも限らない（`XWYogAbilities::IsInAppearance`）。評議会・密室小議：指令 `Talk` の `Open`（Ids[0] 種類、Slot 議題）。評議会は一議題一場で、担当者 → 主題の人 → 上奏を出した人 → 担当者と同じ機関の神官 → 他の神官を位階順、本国の者・王を除き最大 7 人。密室小議は王が自分で選ぶ（People、本国の者） |
| 立場 | 開場時・入殿時に決まる（`GetStance`）。議題と担当者があれば担当者は賛同。他の人は担当者への 好感 + 信頼 + 感謝 − 恨み − 嫌悪 − 対抗心に、同じ派閥なら `Dialogue.FactionLean`（20）加算、対立派閥なら減算し、`Dialogue.StanceLine`（15）以上で賛同、−15 以下で反対、その他は静観。議題の巻に劇が付いていれば `XWCases::DramaLean`（±`Memorials.DramaLean` 20）を加える（襲爵の争いでは有能な子の側は反対・長子の側は賛同、尾大不掉ではその派閥は庇い恨む者は王に迫る、俸禄滞納の怨みでは未払いの者が同調し奉納署の主事が弁明）。議題がなければ王への 恩 − 恨 |
| 発言の順 | 王の行動ごと（開場、発言、顔色、提示、入殿の呼び出しなど）に規則が最大 `Dialogue.FollowUps`（3）人を選ぶ。指名 → 引用 → 対立側（直前に話す人と立場が逆）→ 目立ちたがり（外向 + 胆力、直近三句で一度話していれば −30）。同点は席次が前の者。禁言された人は話さない。開場時は担当者が先に話す |
| 話す内容 | 直前の神僕の一句に続け、同じ立場なら「同調」、逆なら「反論」（その句を引用）、それ以外は「表明」（同調・反対・静観の三つのテンプレート）。議題を話すときは上奏の事実を添える：出した人はそのまま、同調者は口に出た数、反対者は真の数、静観者は添えない |
| 冷え込み | 一つの議題について神僕が `Dialogue.TopicLines`（12）句話すと「群臣は息を潜め、王の示しを待つ」の一句を書き、その後は指名・引用された人だけが口を開く |
| 王の発言 | 指令 `Speak`：在席で禁言されていない一人に意図を選ぶ（`DialogueIntents.csv`: `Persuade` / `Promise` / `Threaten` / `Probe` / `Soothe` / `ExploitCrush`（片思い中の人にのみ。会話窓はそういう人を選んだときだけこのボタンを出す））。Reason に自分の一言（空ならテンプレート）、Quote でこの場の一句を引用できる。句数の制限はない |
| 顔色 | `Talk` の `Face`（Quote どの句、Ids[0] どの顔色、`TalkFaces.csv`）：賞賛・頷きはその句の立場へ、眉をひそめる・陰鬱・冷笑は逆へ風を吹かせる。風向き頼みの人（従順 − 胆力 ≥ `Dialogue.FollowLine`（10））は風向きの側へ立場を変え、硬骨の人は動かない。その句の本人は、賞賛・頷きならもう一句続け、眉をひそめるなら余地を残し、陰鬱・冷笑なら言い直して謝罪する（いずれも静観へ）。顔色はその句に記録され、全員に見える |
| ポーカーフェイス | `Talk` の `PokerFace`（bFlag で切替）：有効な間は顔色を出せない。風向き頼みの人は一律静観で「すべて陛下の御聖断に」と言い、心の声は「王の意が読めない」 |
| 禁言・退出・入殿・公告 | `Mute`：この場ではもう話さない（指名されても話さない）。`Dismiss`：退席。`Invite`：本国の者を入殿させる（満員なら不可）、立場を決めてから一句話す。`Notice`：王が定めた調子（原文を保存し、地の文を一句書く） |
| 群ファイル | 開場時に、この案に上がった上奏と奏上の冊の該当一節を入れる（信頼度は「未確認」）。`File` で王が見た他の文書（王が話した・聞いた・読んだもの）を加える。`Save` でこの場の神僕の一句を「某が自ら言った」として保存（確認済み）。信頼度は 未確認・確認済み・偽と判明 |
| 証拠の提示 | `Show`（Quote その人の一句、Doc 群ファイルの一つ）を規則が判定（`Judge`）：二つの文書の同一項目（同じ Key・同じ対象）の口に出た数が合わないときだけ成立。ファイル自体が偽で、在席の知る人（隠した本人以外。真の数を言った本人を含む）の胆力が `Dialogue.ExposeLine`（50）以上なら**王が反撃を受け**、ファイルは偽と判明に変わる。ファイルが本人の言葉なら動かぬ証拠。ファイルが密報（`Dialogue.SecretKind`）なら打撃成立で「誰かが彼らを見張っている」と一句書く。それ以外は矛盾成立。矛盾・証拠・密報はファイルを確認済みにする。本人の応じ方：胆力 `Dialogue.QuibbleLine`（60）以上ならごまかし、王への恨みが恩より多ければ逆に噛みつく（動かぬ証拠はごまかせない）。従順 `Dialogue.PleadLine`（55）以上なら謝罪、それ以外は言い直す。謝罪・言い直しは静観へ。数が合うか同一項目がなければ全員沈黙 |
| 締め | `AskAll` で皆に方策を問う：担当者が在席なら奏上の冊の推奨を出し、反対者のうち品が最も高い人が別の一つ（`CaseActions.csv` で前にあり、この巻で使えるもの。一括承認は除く。候補は `XWDialogue::GetProposalCandidates`）を出す。LLM が有効ならこの二句を LLM が書き直す：話し手として候補から主張する一つを選び、理由と心の声を書き、`Talk` の `Repropose`（出所 LLM、Quote = その句、Ids[0] = 処理方式、Reason = 口に出す言葉 `---` 心の声）を返す。変わるのはその句の提案と文言だけで、世界はプレイヤーが `Decide` したときにだけ動く。LLM が無効・失敗なら規則の句のまま。`Decide`（Ids[0] 処理方式）：場が決定可能（`TalkKinds.csv` の `Decide` が Yes か、その機関が立っている）、議題があり、その処理が可能なとき、指令層が「案の処理」としてこの巻を処理し、場を閉じて結果を記録。`Next` で次の場へ（決めなければ閉じ、案は残る） |
| 写し戻し | `TalkWritebacks.csv` 一行が一種の出来事：主体 → 相手を Self、在席の他者 → 主体を Peers、主体 → 相手の計数を一つ。顔色 `Face.<顔色>`（本人 → 王：賞賛は喜び +10、眉をひそめるは恐れ +5、陰鬱は恐れ +10、冷笑は恐れ +15 かつ同僚の軽蔑 +1。一人一議題一回）。評議会のように全員が聞ける場では、陰鬱・冷笑は**公の叱責** `Rebuke`（恨み +3、同僚の軽蔑 +1）、賞賛は**公の称賛** `Praise`（感謝 +3、同僚の嫌悪 +1）を別に数える（`TalkFaces.csv` の `Public`）。打撃 `Slapped`（王への恐れ +15、同僚の軽蔑 +3）と証拠の出所への恨み +5（`SlappedSource`）。動かぬ証拠 `OwnWords`（恐れ +20、軽蔑 +5）。反撃 `Backfire`（在席者の王への恐れ −2）。密報の露見：在席者の密告者への恨み +3（`LeakSource`）、全員の王への恐れ +2（`LeakFear`）。反論 `Rebut`（反論された人 → した人の嫌悪 +2）、同調 `Agree`（同調された人 → した人の好感 +1。一組一議題一回）。決定時に方策を採られた人は `Adopted`（王への信頼 +3）、別の方策を出した人は彼への嫌悪 +1（`AdoptedRival`）。次の場で保留になったとき、その巻に上奏を出した人の王への信頼 −2（`Shelved`）。約束は従来どおり人情を記録。量は仮置き |
| 人格の偏りの事件 | 関係ネットワークの計数（`RelationCounters.csv`）に記録のみ：`TalkRebuked`（公の屈辱・打撃。本人 → 王）、`TalkPraised`（公の称賛）、`TalkAdopted`（方策採用）、`TalkRebutted`（反論された。本人 → 反論者）。八維の偏りへの反映は数値の一括調整で扱う |
| 改旨 | 謁見・小空間で `Amend`（Target は在席者）：勅令「命令の変更」（`Recall`）と同じく相手の任務を取り下げ（これはもともと勅令の回数を使わない）、「王が直接、預けた任務を取り戻した」と一句書く。担当者の交代 = 命令の変更の後に改めて派遣 |
| 規則が範囲を決める | 本人の王への 恩 − 恨 + 意図が見る傾向（規則委任の八維傾向の 50 からのずれ）× 0.4：20 以上は良、−20 以下は悪、その他は中。その段の効果を関係ネットワークに書き（本人 → 王）、約束の良・中は人情 `FavorOwed` を一つ記録 |
| LLM が演じる | 評議会・謁見・密室小議で LLM が有効かつ鍵がある（`XWLLM::IsEnabled` と `IsAvailable`）とき、`Speak` に bFlag を付け、LLM の「返答」`DialogueReply`（割り込み。出所 LLM、Amount 段、Reason 口に出す言葉と心の声）を待つ。LLM は規則の段の上下 1 段以内しか選べない。失敗・無効ならその場で規則の段とテンプレート文 `Dialogue.Reply.<意図>.<段>.Said / .Inner` |
| 本人の記憶 | LLM に渡す人物設定の後ろに、その人の一生記録の短文（旧・人物記録。[経歴](../SOCIETY/BASE_Experience.md)、L8b-6）を付ける |
| 終了 | ターンの終わりにすべて閉じ（待っているものは規則の段で）、閉じた場は最近 `Dialogue.KeepClosed`（20）場を残す |
| 開発命令 | `XW.Talk`：引数なしで開いている場（在席・立場・各句・群ファイル）。`open <種類> <線号か -> [人…]`、`say <人> <意図> [引用]`、`face <句> <顔色>`、`mute / dismiss / invite / amend <人>`、`notice <言葉>`、`poker [on/off]`、`file <文書>`、`save <句>`、`show <句> <文書>`、`ask`、`decide <処理>`、`next` |

### ターンの流れ

| 場面 | 流れ |
| --- | --- |
| 正式ゲーム | 開局の二段を終えるとそのまま最初の臨世へ。年の間は「この年を終える」（開いている突発があれば押せず、臨世を開くターンは「第 N 回の臨世へ」に替わる）→ `RunChores` → 推進 → 決算後に大事カード（あれば）→ その年の年報 → 年報を閉じて臨世を開くターンなら入場の知らせ、「臨世へ入る」で `CourtBegin`。臨世を終えると年のバナーを出して年の間へ戻り、年報は出さない |
| 代行長期ランと `xw.game.autopilot 1` | 代行が主人公の国を一通り進めてから推進。臨世を開くターンは最初に臨世を開き、段を順に最後まで進める |
| ターンの終わり | そのターンに開いていた場を閉じる（`XWDialogue::TickTurn`） |

## 状態とセーブ

| 状態 | 置き場所 | 備考 |
| --- | --- | --- |
| 臨世の進行 | `FXWWorld::Court`（`FCourtSession`: `CourtNo`・`Segment`・`EdictsUsed`・`SummonsUsed`・`SummonYear`・`SummonsThisYear`） | セーブに入る（セーブ版 195）。最近開いた臨世が第何回か、どの段にいるか、今回使った勅令と謁見の回数 |
| 群チャット | `FXWWorld::Dialogues`（`FWorldDialogues`: `List`・`NextId`） | セーブに入る（セーブ版 164、198 で再編、209 で場の結果欄 `Outcome` を削除）。開いている場と最近閉じた `Dialogue.KeepClosed`（20）場：種類、議題の案の線号、主宰の王、在席者とそれぞれの立場・禁言、各句（話し手・文書・何句目の引用・立場・動作・王の顔色・出した方策）、群ファイルと信頼度、写し戻し済みの出来事（顔色は一人一回、反論・同調は一組一回）、この議題で神僕が話した句数、ポーカーフェイス、公告、一問一答の待ち相手と規則の段 |
| 暦 | 保存しない | ターン数から現算 |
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
