// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FXWCommand;
enum class ECommandVerb : uint8;

/**
 * ============================================================================
 * 听令（重做落地 1e-3；卡片 AGENT.Obedience）
 * ============================================================================
 *
 * 王给本国的人（主角除外）下「大事」指令（`Obedience.csv`）、派敕令的承办人时，他听不听（第一版落地 L3d-4 重写；L8c5 起别国的人一样，
 * 别国的王由规则兜底当场答讨价还价）：
 *
 *   意愿 = 恩 + 0.5 × 威 − 恨 + 0.3 ×（名分 − 50）+ 0.2 ×（对王忠诚 − 30）+ 0.2 ×（对本国主神信仰 − 50）+ 王握把柄 20 − 王欠人情 5 / 次
 *   正的部分乘性格「顺从」；城主再加 10 ×（集权 − 0.5）；减危险度；敕令的对象是他在乎的人又是坏事再减 40
 *   ≥ 0 照做 · ≥ −15 讨价还价 · ≥ −30 推脱（这回合不办）· 更低抗旨
 *
 * 主角城里的人直接指挥：只判危险度 ≥ 20 的，只有照做与推脱两档（推脱线 −15）。
 * 过审投票用同一个意愿（`GetWill`，不乘顺从）。数据全从关系网络来（`C0-13`）。
 * 指令层 `XWCommand::Issue` 在检查通过后、执行前问 `Judge`。
 * ============================================================================
 */

/** 听令的数值（`Params.csv` 的 Obedience 段） */
struct FObedienceParams
{
	/** 意愿的各项在 Authority 段（`XWAuthority::GetWill`）；四档的线：照做、讨价还价、推脱，更低抗旨 */
	float ObeyLine = 0.0f;
	float BargainLine = -15.0f;
	float DelayLine = -30.0f;
	/** 敕令的对象是他在乎的人又是坏事：意愿 −；好感到这个算在乎 */
	float CherishedPenalty = 40.0f;
	float CherishedAffection = 40.0f;
	/** 城主：意愿 + 它 ×（集权 − 0.5） */
	float CentralizationWill = 10.0f;
	/** 个人目标（第一版落地 L8c6-7）：「往上爬」接敕令的意愿 +；「护家」敕令的危险度 + */
	float GoalRiseWill = 10.0f;
	float GoalFamilyDanger = 10.0f;
	/** 主角城里的人：危险度到这个才判、推脱线 */
	float HeroCityDanger = 20.0f;
	float HeroCityDelayLine = -15.0f;
	/** 抗旨的人几回合内没受罚，本国二级职位对王畏惧 −（威掉） */
	int32 DefianceTurns = 4;
	float DefianceFear = 3.0f;
	/** 讨价还价「保他」：答应几年内不对那个人下坏事敕令 */
	float SpareYears = 2.0f;
	/** 拖延、拒绝时主角对他的信任降多少 */
	float TrustLossOnDelay;
	float TrustLossOnRefuse;
	/** 讨价还价（1e-3b）：报酬每补 1 点服从度要几点神性 */
	float RewardDivinityPerPoint;
	/** 同伴一起去，危险度减掉这个比例 */
	float CompanionDangerShare;
	/** 同伴：对他的好感到这个、或是恋人 / 挚友 / 朋友 */
	float CompanionAffection;
	/** 人情、承诺各补几点 */
	float FavorCovers;
	float PromiseCovers;
	/** 要一件东西（补完 C3b-2）：他最爱的、或补上他需求的补几点；喜欢的补几点 */
	float GiftLoveCovers;
	float GiftLikeCovers;
};

/** 讨价还价的条件（`BargainTerms.csv` 一行一种，排序看性格） */
enum class EBargainTerm : uint8
{
	Reward = 0,   // 报酬：神性，犹格国库出
	Companion,    // 同伴：他在乎的人一起去，危险度降
	Favor,        // 人情：代行者欠他一次（关系网络计数 FavorOwed）
	Promise,      // 承诺：事后让他回城休养（关系网络计数 PromiseRest）
	Gift,         // 要一件东西：王送他一件他喜欢的奇珍、或补上他需求的安抚物与装备（补完 C3b-2）
	Spare,        // 保他：敕令的对象是他在乎的人，答应几年内不对那个人下坏事敕令（第一版落地 L3d-4）
	Num
};

XWCORE_API const TCHAR* GetBargainTermId(EBargainTerm Term);

struct FBargainTerm
{
	EBargainTerm Kind = EBargainTerm::Num;
	/** 补了几点服从度 */
	float Covers = 0.0f;
	/** 报酬要的神性 */
	float Divinity = 0.0f;
	/** 同伴是谁 */
	FPersonHandle Companion;
	/** 要的东西：奇珍 Id 或安抚物、装备，二选一（补完 C3b-2） */
	FName Luxury;
	FItemHandle Item;
	/** 保谁（L3d-4） */
	FPersonHandle Spared;

	friend FArchive& operator<<(FArchive& Ar, FBargainTerm& T)
	{
		uint8 Kind = (uint8)T.Kind;
		Ar << Kind << T.Covers << T.Divinity << T.Companion << T.Luxury << T.Item << T.Spared;
		T.Kind = (EBargainTerm)Kind;
		return Ar;
	}
};

/** 待答复的条件：这一回合内有效（`FXWWorld::PendingBargains`，进存档） */
struct FPendingBargain
{
	int32 Turn = 0;
	/** 原指令（`XWCommand::ToJson`） */
	FString Command;
	TArray<FBargainTerm> Terms;
	/** 他开条件的那句话 */
	FString Text;

	friend FArchive& operator<<(FArchive& Ar, FPendingBargain& B)
	{
		Ar << B.Turn << B.Command << B.Terms << B.Text;
		return Ar;
	}
};

enum class EObedience : uint8
{
	Obey = 0,
	Bargain,   // 讨价还价：开条件，等玩家「答复条件」（1e-3b）
	Delay,     // 推脱：这回合不办，下回合可以再下
	Refuse,    // 抗旨
};

/** 一次判定的结果 */
struct FObedienceVerdict
{
	EObedience Answer = EObedience::Obey;
	/** 意愿（已减危险度、在乎的人） */
	float Score = 0.0f;
	float Danger = 0.0f;
	/** 敕令的对象是他在乎的人又是坏事（L3d-4）：对象是谁 */
	FPersonHandle Cherished;
	/** 理由的 Id：Cherished / TooDangerous / Resentful / Illegitimate / Disloyal / NoFaith / Ungrateful */
	FName Reason;
	/** 给人看的一句话（文字表 Obedience.*） */
	FString Text;
};

namespace XWObedience
{
	/** 这种指令的危险度；不在 `Obedience.csv` 里的返回负数（不管） */
	XWCORE_API float GetDanger(ECommandVerb Verb);

	/** 别的系统登记「这个人现在一律抗旨」（派系反扑，L3d-5）：返回理由 Id（文字表 `Obedience.Reason.<Id>`），NAME_None = 不管；听令不回头调它们 */
	using FObedienceVeto = FName (*)(const FXWWorld& World, FPersonHandle Actor);
	XWCORE_API void AddVeto(FObedienceVeto Veto);

	/**
	 * 他听不听这道指令（只读）。DangerOverride ≥ 0：用它代替表里的危险度（敕令按敕令表，L3b）；
	 * HarmTarget：敕令是对这个人的坏事（敕令表 `Harms`，L3d-4），他在乎那个人就更不肯
	 */
	XWCORE_API FObedienceVerdict Judge(const FXWWorld& World, FPersonHandle Actor, ECommandVerb Verb, float DangerOverride = -1.0f, FPersonHandle HarmTarget = FPersonHandle());

	/** 这个人的王（犹格文明是主角，别国是那一国的王；人情、承诺、信任都记在他身上，L8c5） */
	XWCORE_API FPersonHandle GetLordOf(const FXWWorld& World, FPersonHandle Actor);
	/** 这道令要不要判听令：玩家下的；别国的王（规则兜底或大模型）派本国别的人的（L8c5） */
	XWCORE_API bool IsJudged(const FXWWorld& World, const FXWCommand& Command);
	/** 规则兜底的王答讨价还价（`King.Bargain`，由规则兜底登记；听令不回头调它）：答应返回 true */
	using FBargainAnswerer = bool (*)(const FXWWorld& World, FPersonHandle King, FPersonHandle Actor, const FXWCommand& Command, const TArray<FBargainTerm>& Terms);
	XWCORE_API void SetBargainAnswerer(FBargainAnswerer Answerer);
	XWCORE_API bool AnswerByRule(const FXWWorld& World, FPersonHandle Actor, const FXWCommand& Command, const TArray<FBargainTerm>& Terms);
	/** 没照做的后果：他的王对他的信任下降（事由 Disobeyed）；抗旨发「抗旨」（为了在乎的人再发「为情抗旨」），敕令据此记「抗旨没受罚」 */
	XWCORE_API void NoteDisobeyed(FXWWorld& World, FPersonHandle Actor, const FObedienceVerdict& Verdict);

	/**
	 * 讨价还价（1e-3b，照外交「估价与还价」）：差 ObeyLine − 服从度，按性格排好的条件依次补，补够了返回 true 与开价那句话；
	 * 补不够（国库不够、没有同伴可带）返回 false，按拖延处理
	 */
	XWCORE_API bool MakeBargain(const FXWWorld& World, FPersonHandle Actor, const FObedienceVerdict& Verdict, TArray<FBargainTerm>& OutTerms, FString& OutText);

	/** 条件付得起吗（报酬的神性够不够） */
	XWCORE_API bool CanPay(const FXWWorld& World, FPersonHandle Actor, const TArray<FBargainTerm>& Terms);

	/** 要的那件东西王还送得出吗（补完 C3b-2；没有这一条返回 true） */
	XWCORE_API bool CanStillGive(const FXWWorld& World, FPersonHandle Actor, const TArray<FBargainTerm>& Terms);

	/** 要的那件东西叫什么（奇珍的名字、物品的描述） */
	XWCORE_API FString GetGiftName(const FXWWorld& World, const FBargainTerm& Term);

	/** 答应了：付出（神性；要的东西由王送他，走赠礼）或记下（人情、承诺、同伴同行的计数，都在关系网络） */
	XWCORE_API void ApplyTerms(FXWWorld& World, FPersonHandle Actor, const TArray<FBargainTerm>& Terms);
}

/** 在 .cpp 里用：`static FXWObedienceVetoRegistrar GReg(&Veto);` */
struct XWCORE_API FXWObedienceVetoRegistrar
{
	explicit FXWObedienceVetoRegistrar(XWObedience::FObedienceVeto Veto) { XWObedience::AddVeto(Veto); }
};
