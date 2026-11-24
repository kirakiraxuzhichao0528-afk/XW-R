# 神託（神谕）

<!-- AUTO:BEGIN（scripts/gen_docs_ja.py が生成。手で直さない） -->
| 項目 | 内容 |
| --- | --- |
| ID | `YOG.Oracles` |
| 系統 | 神々（`GODS`） |
| 層 | L3 |
| 実装状況 | 稼働中 |
| 中国語の原本 | `DevDocs/2-Systems/GODS/神谕.md` |

### 依存関係

| 方向 | 系統 ID |
| --- | --- |
| 上流（これが呼ぶ・読む） | — |
| 下流（これを呼ぶ・読む） | `BASE.Story` |

### コードの場所

| 単位 | ファイル |
| --- | --- |
| `XWCore: World/Oracles` | `Source/XWCore/Public/World/Oracles.h`<br>`Source/XWCore/Private/World/Oracles.cpp` |
| `XW: UI/C3/SXWOraclePage` | `Source/XW/Private/UI/C3/SXWOraclePage.h`<br>`Source/XW/Private/UI/C3/SXWOraclePage.cpp` |
| `XW: UI/C3/SXWOracleReveal` | `Source/XW/Private/UI/C3/SXWOracleReveal.h`<br>`Source/XW/Private/UI/C3/SXWOracleReveal.cpp` |

### データ表（`Content/XW/Data/`）

- `Params.csv#Oracle`
- `OracleArcana.csv`
- `OracleItems.csv`
- `OracleRewards.csv`

### 骨格（共有データ）との関係

| 骨格 | 読み書き |
| --- | --- |
| `BASE.Chronicle` | 読み書き |
| `BASE.Network` | 読み書き |
| `YOG.Reason` | 読み書き |
| `BASE.Effects` | 書き |
<!-- AUTO:END -->

## 概要

ヨグが主人公だけに渡す「神託の札」（サルタンの札式）の系統。臨世のたびに大アルカナを 1 枚引き、札に点灯したスート（ワンド・カップ・ソード・ペンタクル）の行いをどれか 1 つ果たせば、その場で達成となり恩寵が下る。次の臨世の冒頭で前の札を清算し、未達成なら罰としてヨグの不興が積もる。不興が満ちると年頭に「報い」（首都の減産と凶兆）が落ちる。献上（供犠）もこの系統が扱う。
プレイヤーにとっては、臨世ごとに「いま何をすればヨグが喜ぶか」を示す短期目標の役割を持つ。

神託は主人公だけのもので、他国には札がない。逆位の札（同じ札の暗い面）、ナイアーラトテップの偽神託やアダムの願いは原本カードの懸案に残っており、未実装。

## 構成要素

### データ構造（`Source/XWCore/Public/World/Oracles.h`）

| 名前 | 内容 |
| --- | --- |
| `FOracleItemDef` | `OracleItems.csv` の 1 行。`Id`・`Card`（大アルカナ）・`Suit`（`Wands` / `Cups` / `Swords` / `Pentacles`）・`Done`（何をすれば達成か、複数可：`Edict:<手法>[@限定]`・`Case:<事由または Any>@<処理>`・`Segment:<段>`・`Power:<権能>`・`World:<事>`・`Event:<事>`）・`DisplayName` |
| `FOracleCard` | 主人公の手札 1 枚。`Arcana`・`Suits`（点灯したスート 1～4）・`Court`（何回目の臨世で引いたか）・`bSwapped`・`Status`・`DoneItem` / `DoneTurn`・`bSettled`・`Gift`・`GivenDivinity`・`GiftItem` |
| `EOracleCardStatus` | `Active`（未達成）・`Done`（達成）・`Failed`（清算時に未達成） |
| `FOracleCardFace` | 札面の 1 スート（`Suit`・`Item`・`bLit`）。画面が 4 スートすべてを描くのに使う |
| `FOracleSettlement` | 前の札の清算結果（読み取り専用）。神性・尊敬の増減・奨池の 1 品・不興の増分・`bBacklash` |
| `FOracleBlight` | 報いの減産（`Until` ターンまで・`Percent`） |
| `FXWOracleState` | 世界状態 `FXWWorld::Oracles`。`Blights`（都市 → 減産）と `Cards`（引いた札すべて） |
| `FOracleParams` | `Params.csv` の `Oracle` 節 |

### 関数群（名前空間 `XWOracles`）

| 群 | 関数 | 役割 |
| --- | --- | --- |
| 札の進行 | `OnCourtOpened` | 臨世の神託段に入ったとき（`XWCourtDay` から）。前の札を清算してから新しい札を引く |
| 札の進行 | `CanSwap` / `Swap` | 引き直し（指令 `SwapOracle`）。1 枚につき 1 回 |
| 達成の通知 | `OnPowerUsed` / `OnCaseHandled` / `OnSegmentDone` | 権能の使用、案件の処理、臨世の段での決定を受けて札を達成にする |
| 達成の通知 | （内部）`OnOracleEvent` | 世界事件 `EdictIssued`・`AdamFreed`・`CityPacified`・`DutyTakenOver` を受ける。主人公の大技は `XWUltimates::SetCastListener` 経由で `GateOfAll` 権能として通知 |
| 判定 | `IsDoable` / `WantsEdict` / `WouldCompleteCase` / `WouldCompleteEdict` | 項目が実行可能か、勅令・案件の処理が札を達成させるか（画面と代行用。代行の臨世は札に合う勅令の重みを `Oracle.AutopilotEdictBoost`（3）倍にする） |
| 年頭 | `TickYear` | 不興の自然減衰、満ちていれば報い |
| 献上 | `CheckOffer` / `Offer` | 指令「献祭」（`Sacrifice`） |
| 読み取り | `GetCurrentCard` / `GetActiveCards` / `GetCardItems` / `GetCardFaces` / `GetLastSettlement` / `GetGrace` / `GetDispleasure` / `GetDispleasureFull` / `WillBacklash` / `GetArcanaNumber` / `GetBlightPercent` / `GetItems` / `FindItem` | 画面・他系統用 |
| 拡張点 | `SetSegmentChecker` | 「段」項目が実行可能かの判定を臨世側から登録（神託は臨世を上向きに呼ばない） |

内部の流れ：`DrawCard`（抽選）→ `TryFulfil` / `MarkDone`（達成）→ `Grant`（恩寵）／清算時 `Punish`（罰）→ 年頭 `Backlash`（報い）。

## 主なルール

| ルール | 内容 |
| --- | --- |
| 札の構成 | 大アルカナ 22 枚（`OracleArcana.csv`）× 4 スート。項目は `OracleItems.csv` に 87 項（「世界・カップ」の項はない）。同時に開いている札は 1 枚だけ |
| 引く | 臨世の神託段で、前の札を清算してから 1 枚引く。点灯スートが 1・2・3・4 個になる重みは `Oracle.SuitWeight1`～`SuitWeight4`（4 : 3 : 2 : 1）。点灯させるのは**実行可能な**項目のスートだけで、1 つもなければ別の大アルカナで引き直す。どの札も不可ならその回は神託なし |
| 実行可能の判定 | `Done` の種類ごとに引く時点で判定：勅令（経路 Edict・Entry・Free いずれも可。謁見・命令の変更・専任の指派・考課も含む。保留されていず解禁済み）、案件 `Act.*`、権能（人心洞察 `LookPerson`・遍在 `Appear` は開局から可、万門帰一 `GateOfAll` は封印解除が必要）、段（その国にその段があるか。臨世側の登録で判定）、アダム救出（アダムが囚われていて蒸気時代）、`Order:PacifyCity`（攻略直後で未命令の都市がある）、機関への委託（指派中の事がある） |
| 引き直し | `SwapOracle`：未達成で、今回の臨世で引いた札に限り 1 回。期限は変わらず次の臨世で清算 |
| 期限 | 一律で臨世 1 回分。次の臨世の冒頭で清算 |
| 達成 | 点灯スートの項目のどれかを行うと即達成し、その場で恩寵（引いた後は実行可能性を再判定しない）。達成後、清算までの行いは数えない。勅令は細目つきで照合（`@細目`、`@Extort` = 金・人の引き渡し・臣従） |
| 恩寵 | 自国民の王への尊敬 +`Oracle.RespectDone`（3。実装は名分 +3）。神性 `Oracle.DivinityPerTier`（40）× 時代段階（1～4）をヨグから差し引いて国庫へ（ヨグの年間贈与枠が上限）。さらに奨池 `OracleRewards.csv` から 1 品を首都庫へ |
| 奨池 | 時代 4 列の重みで抽選：理性の葉（ヨグの池から理性を割り当て、品級は時代で難度 1～4）、装備（自国で解禁済みの図面、理性は同段の葉 2 枚分、詞条なし）、術式図面の写本（未研究で品級解禁済みの中立術式）、新道具 3 種（詞条の振り直し `Oracle.Reroll`、不凋の葉 `Oracle.StableLeaf`、成長の露 `Oracle.Growth`）。理性池が足りない・写せる術式がなければ与えない |
| 新道具 | 勅令「理性の葉を賜う」（`GrantAppeasement`、`Giftable` タグ付き）で即効。振り直しは出身と随機詞条を再抽選、成長の露はその一維の成長 +`Oracle.GrowthGift`（0.1）、不凋の葉は携帯で理性容量に算入され昇格時に消費されない |
| 罰（未達成） | 尊敬 −`Oracle.RespectExpired`（4）、ヨグの不興 +`Oracle.DispleasureExpired`（75、仮置き） |
| 不興と報い | 年頭に不興 −`Oracle.DispleasureDecayPerYear`（10）。`Oracle.DispleasureFull`（100）に達していればその年頭に報い：首都の食料・生産 −`Oracle.BlightPercentPerLevel`（15）% を 1 年、凶兆（名分 −`Authority.LegitimacyOmen` = 3）、ヨグの国の各都市でヨグを主に信じる人のヨグへの恐れ +`Faith.BacklashDread`（10）、編年史「神託の報い」。不興は 0 に戻る。2 枚続けて放置すると 2 枚目清算後の年頭に報い |
| 達成と信仰 | 札が達成された瞬間（`MarkDone`）、ヨグの国の各都市でヨグを主に信じる人のヨグへの信仰度 +`Faith.OracleDoneFaith`（3）、畏れ +`Faith.OracleDoneDread`（5）。未達成の罰は尊敬と不興だけで、信仰と恐れは動かさない |
| 編年史 | 達成（`MarkDone`）で `OracleFulfilled`、次の臨世の清算で未達成（`Punish`）なら `OracleExpired` を記録（文明 = ヨグの国、神 = ヨグ、相手名 = 札名、Id = 札）。読むのは関係事件 `OracleRespectKing`（`RelationEvents.csv`、達成時に自国民の王への尊敬 +10）、物語の条件 `World.OracleFulfilled.<札>`、長時間シミュレーション末尾の `[XW.Sim] Oracles` の行。臨世のない通常の長時間シミュレーションでは札を引かないので両方 0 |
| 献上（`Sacrifice`） | 王のみ。手札の点灯項目に「献祭」（`Edict:Sacrifice`）があるときだけ可能。対象：首都庫の理性の葉・装備、自国の聖堂区のある都市に囚われた者・その都市の自国民、倒れた他国人や怪物（自国の立っている者が隣にいること）。司祭（自国でその神を主に信じる者）を主宰に指名できる |
| 献人の反応 | 死因「献祭」で関係事件表（気にかける人の憎悪・悲嘆）。同じ都市の人は主宰者（未指名なら王）に畏怖 +`Oracle.OfferCityFear`（5）、その神を信じる自国民は尊敬 +`OfferBelieverRespect`（3）、他神を信じる自国民は憎悪 `Hatred` +`OfferOtherHatred`（2.5）。信仰 ≥ `WillingFaith`（80）なら自ら望む献身（求情しない）で、気にかける人（`Oracle.CareLine` 40 以上）の憎悪 +`OfferWillingHatred`（5）。望まない自国民はプレイヤー指令なら先に「求情」上奏、却下されると一定確率で逃走。目撃者はその神への恐怖 +`Faith.OfferDread`（5） |
| 献上の理性 | 人は理性を全額その神へ（ヨグなら池へ戻る）、神性は消散。物は凝固した理性をその神へ。関係ネットワークに「献上」（`Offered`）を加算（神の注視が読む） |

## 状態とセーブ

| 状態 | 場所 | 説明 |
| --- | --- | --- |
| 神託の札 | `FXWWorld::Oracles.Cards`（`FOracleCard`） | 大アルカナ、点灯スート、引いた臨世、引き直し済みか、状態、達成項目とターン、清算済みか、恩寵の 1 品（種類 `Gift`）、達成時に実際に国庫へ入った神性 `GivenDivinity`、奨池の 1 品のハンドル `GiftItem`（後の 2 つは記録のみで清算は変えない） |
| 報いの減産 | `FXWWorld::Oracles.Blights` | 都市 → 何ターンまで・何割（効果骨格 `BASE.Effects` の提供元） |
| ヨグの不興 | 関係ネットワーク ヨグ → 主人公 `Displeasure` | 0～100。セーブは関係ネットワーク側 |

セーブは `XWOracles::Serialize`（世界セーブの版は 210、`FXWWorld::SaveStateVersion`）。

## 文字表

| ファイル（`Content/XW/Text/<zh-Hans｜ja>/`） | キー |
| --- | --- |
| `Data.csv` | `OracleArcana.<Id>.Name` / `.Theme` / `.Voice`（ヨグの一言）、`OracleItems.<Id>.Name` / `.How`（やり方の一句）、`OracleRewards.Leaf.Name`（恩寵の開示で理性の葉を「ヨグが手ずから落とす一枚」と書く）。読表時に `.How`・`.Voice` の存在を検査 |
| `UI.csv` | `UI.Oracle.*`（神託ページ）、`UI.Oracle.Suit.<Wands…>`、`UI.Oracle.Gift.*`、`UI.OracleReveal.*`（恩寵の開示）、`UI.Court.OracleNone`、`UI.Court.Seg.Seg.Oracle`、`UI.Edict.GoDo`、`UI.Hud.Alert.OracleBacklash` |
| `Content.csv` | `Item.OracleReroll` / `Item.OracleStableLeaf` / `Item.OracleGrowth`（新道具名） |
| `Core.csv` | `Oracle.Blight`・`Oracle.BlightSource`・`Oracle.God` |
| `Chronicle.csv` / `Enums.csv` | `ChronicleText.OracleFulfilled` / `OracleExpired` / `OracleBacklash`（`.0` を含む）、`Enum.EChronicleKind.OracleFulfilled` / `OracleExpired` / `OracleBacklash`、`Enum.ECommandVerb.SwapOracle` / `Sacrifice` |

指令の拒否理由は `Command.OfferNoOracle`（Core.csv）・`Command.OracleNoSwap`（Data.csv）。神託の措辞などの占位文は中国語のみ先行（AGENTS 第五節の例外）。

## 画面

| 画面 | 参照 |
| --- | --- |
| 神託ページ（臨世の第一段）：前の札の清算（達成なら封蠟と恩寵、未達成なら暗い封蠟・罰・不興バーの増分・年末の報い予告）→ 新しい札（大札 + 4 スート、点灯 = 許可）。ホバーは `How`・`Voice` のみで報酬は書かない。「引き直す」「確認」（`CourtNext`）。上部バーの神託入口から浮層でも開く | [ui.md](../../ui.md) の「神託ページ（神谕页）」 |
| 恩寵の開示（`SXWOracleReveal`）：達成の瞬間に縦長カード、伏せた小札 3 枚（尊敬・神性実数・奨池の 1 品）を順にめくる。`GetGrace` を読む | 同上（神谕页「恩赐揭晓」） |
| 「赴く」：点灯・未達成で `Done` に `Edict:<手法>` がある項目から勅令書の簡易版を開く。勅令書第四画面の「神託」欄は `WouldCompleteEdict` を読む | [ui.md](../../ui.md) の「勅令書（谕令单）」 |
| 臨世の流れの中での位置 | [ui.md](../../ui.md) の「臨世の外殻（临世外壳）」 |
| 文書の裁可の「どうなるか」欄（`WouldCompleteCase`） | [ui.md](../../ui.md) の「文書の裁可（批阅文书页）」 |

呼び方は「恩寵」（「応験」とは言わない）。他国には札がなく、代行（托管）中も札は引き直さない。
