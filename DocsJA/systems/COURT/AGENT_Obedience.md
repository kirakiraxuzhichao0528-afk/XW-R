# 聴令（听令）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `AGENT.Obedience` |
| 系統 | 教廷・朝政（`COURT`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/COURT/听令.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | — |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Obedience` | `Source/XWCore/Public/World/Obedience.h`<br>`Source/XWCore/Private/World/Obedience.cpp` |

### データ表（`Content/XW/Data/`）

- `Obedience.csv`
- `BargainTerms.csv`
- `Params.csv#Obedience`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Network` | 読み書き |
| `YOG.Reason` | 読み書き |
| `BASE.Chronicle` | 書き |
<!-- AUTO:END -->

## 概要

プレイヤー（ヨグの国の王）が国内の人物に「大事」の指令を出したとき、また勅令の担当者に任務を命じたとき、その人物が従うかどうかを判定する系統。結果は 従う（`Obey`）・条件交渉（`Bargain`）・先延ばし（`Delay`）・抗命（`Refuse`）の 4 段階で、断る場合は理由の一文が付く。
判定に使う数値はすべて関係ネットワークから現算し（`C0-13`）、独自の状態はほとんど持たない。条件交渉は勅令書の第 4 画面につながり、AI の王が自国の人物に命じる場合にも同じ判定を使う。

## 構成要素

| 区分 | 名前（コード上） | 役割 |
| --- | --- | --- |
| パラメータ | `FObedienceParams` | `Params.csv` の `Obedience` 段（判定ライン、条件の補正量など） |
| 判定結果 | `EObedience`（`Obey` / `Bargain` / `Delay` / `Refuse`）、`FObedienceVerdict` | `Answer`・`Score`・`Danger`・`Cherished`・`Reason`・`Text` を持つ |
| 条件交渉 | `EBargainTerm`（`Reward` / `Companion` / `Favor` / `Promise` / `Gift` / `Spare`）、`FBargainTerm`、`FPendingBargain` | 開く条件と、そのターン限りの返答待ち |
| 判定の入口 | `XWObedience::Judge`、`GetDanger`、`IsJudged`、`GetLordOf` | 判定（読み取り専用）、危険度、判定対象か、その人物の王 |
| 条件交渉の処理 | `MakeBargain`、`CanPay`、`CanStillGive`、`GetGiftName`、`ApplyTerms` | 条件の組み立て、支払い可否、受諾時の支払いと記録 |
| 結果の反映 | `NoteDisobeyed` | 先延ばし・抗命時の信頼低下と「抗命」の発行 |
| 拡張点 | `AddVeto` / `FXWObedienceVetoRegistrar`、`SetBargainAnswerer` / `AnswerByRule` | 派閥などが登録する「一律抗命」フック、規則 AI の王の返答 |

処理の流れ: 指令層 `XWCommand::Issue` が検査を通した後、実行前に `XWObedience::Judge` を呼ぶ。従わなければ失敗（Code は `Delayed` / `Refused`）を返し、指令ログには記録される。条件交渉の段階では `MakeBargain` で条件を組み立て、成立すれば指令を保留して `FXWWorld::PendingBargains` に記録し、Code `Bargain` を返す。意志の式は `XWAuthority::GetWill` / `GetWillParts`（[王の威望と権能](COURT_Authority.md)）。

## 主なルール

| 項目 | 現在のルール |
| --- | --- |
| 対象 | プレイヤーがヨグの国の人物に出す指令、および勅令の担当者。他国の王（規則 AI または LLM）が自国の別の人物に命じる場合も判定する。主人公・怪物、シナリオや開発コマンド、本人が自分に出す指令は対象外 |
| 対象の指令 | `Obedience.csv` の危険度: Attack 20、ExploreSite 20、ExecuteFallen 10、Sacrifice 10、Preach 5、GoTo 5、FoundCity 5、ArrangeMarriage 5。表にない指令はそのまま実行。勅令の危険度は勅令表 |
| 意志 | 恩 + 0.5 × 威 − 恨 + 0.3 ×（正統性 − 50）+ 0.2 ×（王への忠誠 − 30）+ 0.2 ×（自国の主神への信仰 − 50）+ 王が弱みを握る 20 − 王が負う人情 5 / 件 − 俸給の未払い（`WillArrears` 8 / ターン、上限 `WillArrearsMax` 10）+ 王が最も大切な人を押さえている 30。聴令時は正の部分に性格「従順」（Si、0.8 ～ 1.25）を掛け、城主なら `CentralizationWill`（10）×（政体の集権 − 0.5）を加え、危険度を引く |
| 回答の区分 | 意志 ≥ `ObeyLine`（0）で従う、`BargainLine`（−15）以上で条件交渉、`DelayLine`（−30）以上で先延ばし（そのターンは実行せず、次のターンに再度出せる）、それ未満は抗命 |
| 大切な人 | 勅令表の `Harms` が Yes（恩寵の撤回、降職、処刑、離間、流言、醜聞、監視、暗殺、色仕掛け、人質など）の対象が、好感 `CherishedAffection`（40）以上・恋人・親友・義兄弟・配偶者・実の親子などの場合、意志から `CherishedPenalty`（40）を引く。理由 `Cherished`。そのための抗命は `DefiedForLove` を発行 |
| 個人目標（勅令のみ） | 「出世」の人は意志 + `GoalRiseWill`（10）、「家を守る」人は危険度 + `GoalFamilyDanger`（10） |
| 主人公のみ直接指揮 | プレイヤーの個人指令で下令対象が主人公以外なら拒否（`UseDispatch`、「主人公以外は直接指揮できない。派遣を下す」）。戦闘中も同じで、主人公の城の人も交戦時は規則 AI が代わりに動かす。主人公の城の人も他の人と同じく判定する |
| 神授 | 主人公は本国の成人を何人でも神授できる（指令 `Grant`、いつでも撤回可。持ち場の固定 `LockPost` も神授の一種）。神授された人はプレイヤーが直接操作でき、主人公と同じく個人指令を下せる。勅令表の `Solo`（一人の仕事）を神授された人に下すときは聴令を判定しない |
| 日常の派遣 | 公開・即時・危険度 0 の派遣（土地整備・マスでの就労・駐屯・命令の変更）は従う。意志が抗命ライン（−30）未満のときだけ従わない |
| 一律抗命 | 所属派閥の連名請願が却下されて 2 年以内、血讐が未達（至親が他国の者に殺され、4 年以内に犯人が存命。理由 `Vengeance`）、色仕掛けが本物の恋になった（愛慕 60。理由 `Seduced`）などは `AddVeto` 登録のフックで一律抗命 |
| 理由 | 大切な人 →「それは大切な人だ」、危険度が足を引いた →「危険すぎる」、それ以外は最も足を引く項目（`Resentful` / `Illegitimate` / `Disloyal` / `NoFaith` / `Ungrateful`）、いずれもなければ王の待遇が薄いという理由 |
| 同行を拒む | 探索の隊に互いの憎悪が `Exploration.FeudLine`（50）以上、または恋敵がいる場合、危険度 + `Exploration.FeudDanger`（30）。本来は行くが、これだけが理由で断る場合は理由 `Feud` |
| 結果 | 先延ばし: 王（代行者）の本人への信頼 −`TrustLossOnDelay`（2）。抗命: 同じ信頼 −`TrustLossOnRefuse`（5）（事由 Disobeyed）、「抗命」`Defied` を発行。`DefianceTurns`（1）ターン以内に王が降職・処刑・恩寵撤回で罰さなければ、自国の二級職の者の王への畏怖が `DefianceFear`（3）下がる |

### 条件交渉

| 項目 | 現在のルール |
| --- | --- |
| 開く順 | 性格で並べる（`BargainTerms.csv`: 報酬と物品は恨みを抱く性格、同伴と人情は情に厚い性格、約束は協調性。同点は表順）。不足分（0 − 意志）を条件で順に埋める。埋まれば条件を開き、埋まらなければ先延ばしとして扱う |
| 条件ごとの補正 | `Spare`（保護）: 対象が大切な人のとき開き、`SpareYears`（2）年以内にその人へ害ある勅令を出さないと約束して 40 補う。`Reward`（報酬）: 1 点につき神性 `RewardDivinityPerPoint`（2）、国庫が足りなければ開かない。`Companion`（同伴）: 大切な人が同行すると危険度が `CompanionDangerShare`（0.5）の割合で減る。`Favor`（人情）: `FavorCovers`（10）。`Promise`（事後の静養）: `PromiseCovers`（8）。`Gift`（物品）: 最愛または需要を満たす物 `GiftLoveCovers`（15）、好物 `GiftLikeCovers`（10） |
| 回答 | 指令 `AnswerBargain`（プレイヤーのみ。Target = 条件を出した人、bFlag = 受諾か否か）。受諾: 神性を支払い、物品は王から贈り（`XWTastes::Give`）、人情 `FavorOwed`・約束 `RestPromised`・同伴 `WentTogether` を関係ネットワークに記録して元の指令を実行（再判定しない）。拒否: 抗命として扱う（王の本人への信頼 −5、「抗命」`Defied` を発行） |
| 静養の約束 | 任務の後 `Edicts.BargainRestTurns`（1）ターン静養（計数 `RestLeft`）。期間中に再び任務を命じれば違約（信頼 −`Edicts.BrokenTrust` 10、憎悪 +`Edicts.BrokenHatred` 5、正統性は減らない）、守れば感謝 +`Edicts.KeptGratitude` 5 |
| 「保護」の約束 | 受諾すると勅令が約束を 1 件記録する。期限まで対象に手を出さなければ履行（感謝 +5）、期間中に害ある勅令を下せば違約（信頼 −10、憎悪 +5、正統性 −1） |
| 人情 | 意志から 1 件につき −5 されるだけで、返す手段はない |
| 他国の王 | 条件は規則 AI の王が即答する（`AnswerByRule`、`King.Bargain`）。拒否は抗命として扱う |

### 勅令側の抵抗（聴令の関連規則）

| 項目 | 現在のルール |
| --- | --- |
| 抗命が罰されなかった | 抗命を記録し、`DefianceTurns` 内に罰がなければ畏怖低下（上表） |
| 手抜き | 任務の担当者の熱意 = 1 +（恩 − 恨）÷ `EagerDivisor`（100）、`EagerMin`（0.7）～ `EagerMax`（1.3）。任務進度に乗じる（効果 `ErrandProgress`）。1 未満なら「勅令歪曲」を一度発行 |
| 差し戻し（封還） | 聖印院（`Inst.PrivySeal`）の掌印神官長 1 人が審査する。聖印院がない、掌印神官長がいない、または彼が王本人なら審査しない。密令は通さない。詳細は [勅令](COURT_Edicts.md) |
| 封還の判定 | 重み = その勅令の `Stake` + 彼自身の損 + 王への不満（意志 `XWAuthority::GetWill` の負の部分）。約束で −`Edicts.WillPromise`（20）、圧力で −`WillPressure`（10）。`Edicts.SealStakeLine`（20）以下なら通し、超えれば差し戻す |
| 強行 | 差し戻された勅令を王は強行できる。本国の人の王への尊敬 −`Edicts.ForceRespect`（5）、掌印神官長の王への憎悪 +`ForceHatred`（2.5）、`EdictForced` を発行 |
| 圧力 | 掌印神官長の王への尊敬 −`PressureRespect`（3）、憎悪 +`PressureHatred`（1） |
| 約束と引き換え | 褒美（`PromiseGold` 30 金貨）を約束する。計数 `PromiseRest` +1 と文書（ピン留め）を残す。`Edicts.PromiseTurns`（1）ターン以内に「褒美」で与えれば履行（計数 −1、感謝 +5）、期限切れは違約（計数 0、信頼 −10、憎悪 +5、正統性 −1） |
| 国策の段階的推進 | 国策の制定は毎ターン同じ判定で再審し（重みは「国策の制定」の 10）、通れば 1 段進み 3 段で成立。3 回阻まれれば失敗。審査する人がいなければその場で成立 |

開発コマンド: `XW.Obey.Check <人> <動詞>`（読み取り専用）、`XW.Obey.Order <人> <格 | near>`、`XW.Obey.Answer <人> <yes | no>`、`XW.Obey.Card <人>`。

## 状態とセーブ

| 状態 | 置き場所 | 備考 |
| --- | --- | --- |
| 意志 | 保存しない | 関係ネットワークから現算 |
| 返答待ちの条件 | `FXWWorld::PendingBargains`（`FPendingBargain`: `Turn`・`Command`・`Terms`・`Text`） | セーブに入る。そのターンのみ有効で、ターンの初めに消える。`FBargainTerm` は `Kind`・`Covers`・`Divinity`・`Companion`・`Luxury`・`Item`・`Spared` を持つ |
| 人情・約束・同伴 | 関係ネットワークの計数 `FavorOwed`・`RestPromised`・`WentTogether` | |
| 抗命の未罰記録、「保護」の約束 | [勅令](COURT_Edicts.md) の `FWorldEdicts::Defiances` / `Promises` | |

セーブ形式への影響: 条件に「誰を守るか」（`Spared`）を記録（セーブ版 146）。

## 文字表

| ファイル | キー接頭辞 |
| --- | --- |
| `Content/XW/Text/<言語>/Core.csv` | `Obedience.Reason.*`（理由）、`Obedience.Delay` / `Obedience.Refuse` / `Obedience.Bargain`（文）、`Obedience.Term.*`（条件の文言） |
| `Content/XW/Text/<言語>/Explore.csv` | `Obedience.Reason.Feud`（同行を拒む理由） |

## 画面

| 画面 | 参照 |
| --- | --- |
| 勅令書: 第 4 画面で条件の「受諾 / 拒否」を選び `AnswerBargain` を発行 | [ui.md](../../ui.md) の「勅令書（谕令单）」 |
