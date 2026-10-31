// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"
#include "Entity/CivilizationTypes.h"

class FJsonObject;

class FXWWorld;

/**
 * 指令层（AI 第 a 步，2026-10-03，计划 `docs/基地/3-计划/AI.md`，规格 `14-AI与指令`）。
 *
 * 玩家、大模型、规则兜底都从这里下令：`XWCommand::Check` 只查不做，`XWCommand::Issue` 查过就执行并记进指令日志。
 * 权限：个人的指令只有本人能下；城的指令归城主，城主空缺时王代下；文明的指令归王，王空缺时这回合下不了。
 * 日志在 `FXWWorld::CommandLog`（内存，不进存档）；游戏层每回合把新的几条追加写进文件。
 */

/** 指令归谁管 */
enum class ECommandRole : uint8
{
	Person = 0,     // 个人
	City,           // 城
	Civilization,   // 文明

	Num
};

XWCORE_API const TCHAR* GetCommandRoleName(ECommandRole Role);
XWCORE_API const TCHAR* GetCommandRoleId(ECommandRole Role);   // 英文 Id（日语版 T-1e）

/** 指令从哪来——只记录，不影响权限 */
enum class ECommandSource : uint8
{
	Rule = 0,   // 规则兜底
	Model,      // 大模型
	Player,     // 玩家
	Scenario,   // 场景测试
	Dev,        // 开发命令

	Num
};

XWCORE_API const TCHAR* GetCommandSourceName(ECommandSource Source);
XWCORE_API const TCHAR* GetCommandSourceId(ECommandSource Source);   // 英文 Id（日语版 T-1a）

/** 动词：行动清单（`3-计划/AI-行动清单.md`）里的每一条。⚠️ 只往末尾加，日志里记的是中文名，不是数值 */
enum class ECommandVerb : uint8
{
	// --- 个人 ---
	Move = 0,        // 移动：Tile
	LeaveCity,       // 出城：Tile（可不填）
	EnterCity,       // 进城（敌城城防空了就是占城）
	Attack,          // 攻击：Tile（普攻格，市中心 = 打城；可不填 = 只放主动）· Tiles（术式目标）
	Pass,            // 空过（交战中轮到自己）
	ExecuteFallen,   // 处决：Target
	RescueFallen,    // 救助：Target
	Improve,         // 建改良：Id（改良种类，脚下这一格）
	TileAction,      // 地块动作：Id（砍伐森林 / 收获…）
	Explore,         // 探查落叶之地：Item（秘藏神启）（第一版落地 L5d：挖宝并进落叶之地）
	ExploreSite,     // 探索：Tile（探索点；神迹可以写 Id = 神迹）· People（同伴）；开一桩「探索」差事，全队走过去（L5d，原神迹闯关）
	Specialist,      // 当专家：City · Tile（区域所在格）
	Preach,          // 传教：City
	StopPreach,      // 中止传教
	Promote,         // 晋升：City · Items（安抚物）· Id（神赐术式）
	Equip,           // 穿装备：Item
	Unequip,         // 脱装备：Slot（0 武器 / 1 防具）
	SlotSkill,       // 装术式：Slot · Id
	UnslotSkill,     // 卸术式：Slot
	FoundCity,       // 建城（脚下这一格）
	LeaveSpecialist, // 离岗：不当专家了，回去当普通市民（AI d4 加）

	// --- 城（City 必填）---
	EnqueueDistrict, // 排区域：Id（区域种类，HolySite 或「圣地」）· Tile
	EnqueueBuilding, // 排建筑：Id（建筑）· Tile（区域所在格）
	EnqueueWonder,   // 排构筑神迹：Id · Tile
	EnqueueRepair,   // 排修复：Tile
	Purchase,        // 直接买：Id（建筑或区域种类）· Tile（建筑写区域所在格，区域写目标格）· Slot（0 金币 / 1 信仰 / 2 神性）
	StartProject,    // 挂区域项目：Id（项目）；打造另带 Ids（装备、奇珍、战略资源…）· Items（安抚物）
	StopProject,     // 停区域项目：Id（项目）
	BuyTile,         // 买地：Tile
	CityAttack,      // 城出手：Tile · Tiles
	Raze,            // 摧毁刚占下的城
	Liberate,        // 解放刚占下的城：还给建城的文明（只有犹格文明能用，玩家介入 A-1）
	Purge,           // 信仰动荡：杀光
	Migrate,         // 信仰动荡：迁徙
	OpenTradeRoute,  // 开商路：TargetCity · bFlag（要不要渗透）

	// --- 文明 ---
	SetResearch,     // 选研究：Id（星；只能是这片星河这一手里的，L2a-4）
	ChooseMethod,    // 选方略 / 教义：Id（`RegimeMethods.csv`；5c 取代选信条）
	PrioritizeBlueprint, // 先解开哪张术式图纸：Id
	Guard,           // 宣布戒备：TargetCiv
	LiftGuard,       // 解除戒备：TargetCiv
	FormalWar,       // 正式宣战：TargetCiv
	SurpriseWar,     // 突袭宣战：TargetCiv
	HolyWar,         // 圣战：TargetCiv
	ProposePeace,    // 提议议和：TargetCiv
	AcceptPeace,     // 同意议和：TargetCiv（提议的一方）
	RejectPeace,     // 拒绝议和：TargetCiv（提议的一方）
	SendDelegation,  // 派代表团：TargetCiv
	ProposeDeal,     // 提交易 / 索要：TargetCiv · Gives · Wants · bFlag（true = 索要）
	AnswerDeal,      // 答复交易：TargetCiv（提议的一方）· bFlag（true = 同意）
	SetDirection,    // 定方针：Ids（方针，`AI/Directions.csv`，最多「方针最多几条」条；空 = 不要方针）（AI g5d）
	ChooseStory,     // 剧情选择：Id（剧情 Id）· Ids（选择路径：每次抉择选了那一页的第几个选项，从 1 数，写成 "1" "2"）（玩家介入 A-3f2；只有玩家下）
	GoTo,            // 前往：Tile（跨回合目的地，这回合先走一段，之后每回合开头接着走；个人的指令，玩家介入 A-6a；只有玩家下）
	Standby,         // 待命：原地待着，看见敌人才回到待办（个人的指令，玩家介入 A-7c；只有玩家下）
	Delegate,        // 托管：Id（工作种类中文名，如「自动探索」；空 = 取消托管）· Item（探查藏宝点指定哪一卷宝图，可不填，E-7c）（个人的指令，玩家介入 A-7d；只有玩家下）
	CityPass,        // 城空过：City（交战中正轮到这座城出手时不打，队列往下走；城的指令，玩家介入 A-8e；只有玩家下）
	Dequeue,         // 撤下：City · Slot（队列第几项，从 0 数；不写 = 队首）；进度存起来，以后再排同一项接着造（城的指令，玩家介入 A-8a；只有玩家下）
	Starve,          // 饿肚子选谁死：City · Target（城里的人，不能是王）（城的指令，玩家介入 B-d；只有玩家下）
	PutOff,          // 先不管：Id（事件的 PutOffKey）——这件事从挡回合降成提醒（文明的指令，玩家介入 B-d；只有玩家下）
	Sacrifice,       // 献上（献祭）：Target（本国有圣堂区的城里的人，或倒下的敌人、怪物，本国的人在旁边）或 Item（首都库里的安抚物、装备）· Id（献给哪位神：途径 Id，空 = 本国的神）· bFlag（求情驳回了，不再求情）；当场完成（文明的指令，王下；第一版落地 L5b，`XWOracles::Offer`）
	SetRegime,       // 换体制：Id（政体或宗教体制，`Regimes.csv`）；不收费，换完冷却、这一种体制的加成停掉（文明的指令，第 5 步 5b；只有玩家下，AI 由系统自动换）
	WorkTile,        // 耕这一格：Tile（城里的人；那一格有人在耕就两人对调，他原来闲着则那人当场重新自动派地）（个人的指令，玩家介入 E-7e；只有玩家下）
	AnswerBargain,   // 答复条件：Target（开条件的人）· bFlag（true = 答应：付出或记下条件、照原指令执行；false = 不答应，按拒绝算）（文明的指令，重做落地 1e-3b；只有玩家下）
	ArrangeMarriage, // 赐婚：Target 与 People[0] 两个本国的人结婚（算政治联姻；文明的指令，王下；玩家下时走听令，按 Actor = 被赐婚的第一个人判；第 2 步 2b）
	ReplaceOfficer,  // 换人当职位：Target（换上的人）· People[0]（被换下的二、三级职位的人）（文明的指令，王下；第 5 步 5l）
	PacifyCity,      // 攻下的城下令：City · Id（Conciliate 怀柔 / Suppress 镇压 / Edify 教化；攻下后 `Loyalty.PacifyWindowYears` 年内、三选一一次；城的指令，第 5 步 5k）
	ConvertSite,     // 改建教义建筑：City（城里那栋别种教义的建筑改成国教现在教义的那一种，不花金币，`Church.SiteConvertTurns` 回合；城的指令，第 5 步 5j）
	Gift,            // 送礼：Target（收礼的人）· Id（奇珍 Id，从国库扣一份，只有王）或 Item（自己身上带的；首都国库里的只有王）（个人的指令：送礼的人就是下令的人；补完 C3b-1）
	SetStarDirection, // 定志向：Id（星座 Id）· Slot（星河，EProgressTree 的下标）；Id 空 = 取消这片星河的志向（文明的指令，王下；第一版落地 L2a-4）
	Acclaim,         // 传颂：Target（王自己或本国的人）；花本国 `Authority.AcclaimCost` 点传颂点数，传颂王名分 +，传颂别人本国人对他尊敬 +（文明的指令，王下；第一版落地 L3a-3）
	SetOverdraft,    // 允许透支：bFlag（true = 精力用完能硬撑，每类最多 `Authority.OverdraftMax` 点）；只有主角下（文明的指令；第一版落地 L3a-1，走指令层是为了进指令日志、重放一致）
	IssueEdict,      // 下敕令：Id（敕令，`Edicts.csv` 里 Verb 空的那些）· Target / City / TargetCiv / People（小队）/ Amount / bFlag 按敕令取（揭发或压下丑闻：true = 揭发；赏赐、收买：true = 从内帑出，L4-3） · Actor（差事的承办人）· Review（施压 / 强行颁布）· Promises（许诺换票的人）· Scheme（挂在哪个谋划下）（文明的指令，王下，只有玩家下；第一版落地 L3b）
	OpenScheme,      // 开谋划：Id（目标种类，`SchemeGoals.csv`）· Target 或 TargetCiv（文明的指令，王下，不花精力；L3b-7）
	CloseScheme,     // 放弃谋划：Slot（谋划 Id）（L3b-7）
	Rescript,        // 朱批：Slot（奏章 Id）· Id（Approve 准 / Reject 驳 / Amend 改 / Hold 留中 / Read 阅）· 改的时候 Target / Amount 换掉提议里的（文明的指令，王下；第一版落地 L3c）
	ReadInner,       // 读心声：Slot（奏章 Id）（文明的指令，王下；L3c 不花精力）
	DelegateRescript, // 代批：Id（奏章的一组，事由表的 Group）· Target（交给谁；空 = 收回）（文明的指令，王下；L3c-7）
	AppointOffice,   // 王点名：Id（王点名的职位，近臣 Intimate / 监察 Censor）· Target（点谁）（文明的指令，王下；第一版落地 L3d-3）
	EnactPolicy,     // 立国策：Id（`Policies.csv`）；规则兜底、大模型当场立，主角下的分阶段推（文明的指令，王下；L3d-2）
	RevokePolicy,    // 撤国策：Id（立满最短年限；在推的就是不推了）（文明的指令，王下；L3d-2）
	NameHeir,        // 立储：Target（本国成年人；一国一位）（文明的指令，王下；派系联名上书的要求，L3d-5）
	ExploreChoose,   // 探索这一章选哪一项：Amount（探索点 Id）· Id（选择；Withdraw = 撤回）（文明的指令；主角在队里亲自选、关键处朱批照办，第一版落地 L5d）
	ChooseOracle,    // 领受神谕：Slot（摆着的三条里第几条，从 0 数；−1 = 支线都不接，主线不能不接）（文明的指令，王下；第一版落地 L5b）
	SetInnerVoice,   // 心声开关：bFlag（true = 开）；免费，只有主角下（文明的指令；第一版落地 L5f，走指令层是为了进指令日志、重放一致）
	YogPanel,        // 看面板：Target（这一回合他的面板全开，不受情报层限制）（犹格·索托斯的能力，只有主角下；L5f）
	YogPresence,     // 亲临：Tile（这一回合那一片全开视野与情报，正在那里探索的队伍由玩家亲自选）（L5f）
	YogFate,         // 拨动命运：Slot（差事 Id；神谕、探索的差事也是）——下一次判定往好的一边推一档（L5f）
	CaptureFallen,   // 俘获：Target（同一格倒下的敌人、身边投降的敌人或本国的逃犯）；押进本国离那一格最近的城，成了囚（个人的指令；第一版落地 L7b）
	MarketBuy,       // 在集市买：Item（挂在集市上的：城库里的、寄卖的；L9c 交易第二轮起本国、同盟、开放边界的集市不用走过去）；或 Id（奇珍、战略资源）+ City + Amount（份数）；用自己的金币，Slot = 1 用他管的那座城的库（只有王与城主，买到的进国库；L9c 货物流通收拢 G4）（个人的指令；第一版落地 L8c6b，`XWMarket`）
	MarketSell,      // 卖给城：Item（身上带着的）；卖给本国他所在或身边那座城，城库出钱（个人的指令；L8c6b）
	Speak,           // 说（对话，第一版落地 L8b-5）：Slot（对话 Id）· Target（对谁说，在场的人）· Id（意图：Persuade 劝 / Promise 许诺 / Threaten 威胁 / Probe 试探 / Soothe 安抚）· Reason（自己补的一句，可空）· bFlag（等大模型回答）；只有主角下
	DialogueReply,   // 回答（对话，L8b-5）：Slot · Target（回答的人）· Amount（档 0 坏 · 1 中 · 2 好，只能在规则那一档上下一档）· Reason（说出口的话与心声，用「\n---\n」隔开）；大模型的回答走这一条（来源大模型），进指令日志、重放照它
	AuctionSubmit,   // 交拍品（拍卖会，第一版落地 L9c T5，`XWCommerce`）：Slot（拿什么卖：0 自己身上的 · 1 他管的那座城的库）· Item（道具），或 Id（奇珍 + Amount 份数 / 全局唯一那几级的图纸原件，只有王）；只有王与城主（个人的指令）
	MarketConsign,   // 寄卖（L9c 交易第二轮）：Item（身上带着的）· City（本国的一座城）；bFlag = 撤回；卖出后卖方拿九成（个人的指令）
	AuctionBid,      // 出价（拍卖会，L9c T5）：Slot（拍品 Id）· Amount（出价，0 = 撤回）· Tile（拿什么付：0 自己的钱 · 1 他管的那座城的库）· Target（拍到了送给谁，可空，只能用自己的钱）；开拍时第二高价成交（个人的指令）
	Grant,           // 神授（L9c，只有主角下）：Target（本国成年人）· bFlag（true 神授 / false 撤回，撤回连锁岗一起解）
	LockPost,        // 锁岗（L9c，神授的一种，只有主角下）：Target（本国城里有地块或专家岗的人）· bFlag（true 锁 / false 解）

	Num
};

XWCORE_API const TCHAR* GetCommandVerbName(ECommandVerb Verb);
XWCORE_API const TCHAR* GetCommandVerbId(ECommandVerb Verb);   // 英文 Id（日语版 T-1a）
XWCORE_API ECommandRole GetCommandVerbRole(ECommandVerb Verb);

/** 一条指令。参数按动词取用（见上面每个动词的注释），用不到的留空 */
struct FXWCommand
{
	ECommandVerb Verb = ECommandVerb::Num;

	/** 下令的人 */
	FPersonHandle Issuer;
	/** 个人指令由谁去做（不填 = 下令的人）；只能是下令的人自己 */
	FPersonHandle Actor;
	ECommandSource Source = ECommandSource::Rule;

	int32 Tile = INDEX_NONE;
	TArray<int32> Tiles;
	FPersonHandle Target;
	TArray<FPersonHandle> People;
	FCityHandle City;
	FCityHandle TargetCity;
	FCivilizationHandle TargetCiv;
	FItemHandle Item;
	TArray<FItemHandle> Items;
	FName Id;
	/** 多个 Id（打造项目：装备、奇珍、战略资源…） */
	TArray<FName> Ids;
	int32 Slot = INDEX_NONE;
	float Amount = 0.0f;
	bool bFlag = false;
	TArray<FDealItem> Gives;
	TArray<FDealItem> Wants;
	/** 过审的做法（`EEdictReviewMode`：0 照常 · 1 施压 · 2 强行颁布；第一版落地 L3b-2） */
	uint8 Review = 0;
	/** 过审时许诺换票的人（每人许 `Edicts.PromiseGold` 金币，L3b-2） */
	TArray<FPersonHandle> Promises;
	/** 挂在哪个谋划下（谋划 Id；INDEX_NONE = 不挂，L3b-7） */
	int32 Scheme = INDEX_NONE;
	/** 派遣挑的做法（L9c 第 11 行界面：规划网 `AI/ErrandPlans.json` 的方法 Id）：派成了、差事开起来就用这一种走第一段，后面各段照旧由领头的人挑；空 = 领头的人自己挑 */
	FName Method;
	/** 朱批准了奏章附带的提议（第一版落地 L3c）：精力只算批这一本的，这道令自己不再花 */
	bool bRescripted = false;
	/** 为什么下这条（可选；规则兜底、大模型写一句，进指令日志） */
	FString Reason;
};

/** 指令结果：Code 沿用各系统自己的原因名（`NotAdjacent`、`NoKing`…）；指令层自己的几个见 `XWCommand::Check` */
struct FCommandResult
{
	bool bOk = false;
	FString Code;
	FString Text;
};

namespace XWCommand
{
	/**
	 * 指令的关卡（第一版落地 L3a-1）：别的系统登记两个钩子，指令层不回头调它们。
	 * Check 在权限与动词都查过之后跑，返回 false 就拦下（填 OutFail）；Paid 在执行成功之后跑（王的精力从这里扣）
	 */
	using FCommandGateCheck = bool (*)(const FXWWorld& World, const FXWCommand& Command, FCommandResult& OutFail);
	using FCommandGatePaid = void (*)(FXWWorld& World, const FXWCommand& Command);
	XWCORE_API void AddGate(FCommandGateCheck Check, FCommandGatePaid Paid);
}

/** 在 .cpp 里用：`static FXWCommandGateRegistrar GReg(&Check, &Paid);` */
struct XWCORE_API FXWCommandGateRegistrar
{
	FXWCommandGateRegistrar(XWCommand::FCommandGateCheck Check, XWCommand::FCommandGatePaid Paid) { XWCommand::AddGate(Check, Paid); }
};

/** 指令日志的一条 */
struct FCommandLogEntry
{
	int32 Turn = 0;
	int32 Seq = 0;
	FPersonHandle Issuer;
	FString IssuerName;
	ECommandRole Role = ECommandRole::Person;
	ECommandSource Source = ECommandSource::Rule;
	ECommandVerb Verb = ECommandVerb::Num;
	/** 指令本身（JSON，和 `XWCommand::ToJson` 一样） */
	FString Command;
	/** 下令的理由（指令的 `Reason`；只在内存里，不进存档、不写进指令日志文件。主角读心列近来的决定用，解耦 J1） */
	FString Reason;
	FCommandResult Result;
};

namespace XWCommand
{
	/**
	 * 只检查，不改任何东西、不记日志。指令层自己的原因：
	 *   BadVerb（不认识的动词）· NoIssuer（下令的人不在了）· NotYours（不归你管）· NoKing（王空缺）
	 *   · NoCity（城不存在）· NotImplemented（这个动词还没接进来）
	 */
	XWCORE_API FCommandResult Check(const FXWWorld& World, const FXWCommand& Command);

	/** 检查过就执行；不管成没成都记一条日志 */
	XWCORE_API FCommandResult Issue(FXWWorld& World, const FXWCommand& Command);

	/** 指令 ↔ JSON。句柄写成 "下标.代数"；读的时候也认名字（人名、城名、文明名）。格子写成 [列, 行] */
	XWCORE_API FString ToJson(const FXWWorld& World, const FXWCommand& Command);
	/** 神授了的人（L9c）：玩家直接操控；托管长跑里照规则兜底 */
	XWCORE_API bool IsGranted(const FXWWorld& World, FPersonHandle Person);
	/** 玩家给神授的人下的「一个人的事」（敕令表 Solo）：不花精力、不判听令（L9c 神授） */
	XWCORE_API bool IsGrantedSolo(const FXWWorld& World, const FXWCommand& Command);
	/** 同上，给 JSON 对象（观察层把候选指令嵌进局面用） */
	XWCORE_API TSharedRef<FJsonObject> ToJsonObject(const FXWWorld& World, const FXWCommand& Command);
	XWCORE_API bool FromJson(const FXWWorld& World, const FString& Json, FXWCommand& Out, FString& OutError);

	/** 日志一条 → 一行 JSON（写文件用） */
	XWCORE_API FString LogEntryToJson(const FCommandLogEntry& Entry);
}
