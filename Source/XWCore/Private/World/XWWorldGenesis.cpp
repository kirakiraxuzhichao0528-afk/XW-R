// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/XWWorld.h"
#include "Core/XWLog.h"
#include "Core/XWParams.h"
#include "Core/XWText.h"
#include "Entity/GodTypes.h"
#include "Entity/PersonTemplate.h"
#include "World/Adam.h"
#include "World/OuterGods.h"
#include "World/Pantheon.h"
#include "World/ReasonPool.h"
#include "World/WorldMovement.h"

void XWAdam::SetBirthPool(FXWWorld& World, TArray<FAuthoredCharacter>&& Characters)
{
	World.BirthPool.Reset();
	World.BirthPool.Reserve(Characters.Num());
	World.BirthPoolCursor = 0;
	World.bBirthPoolExhaustedLogged = false;
	World.AuthoredAdam.Reset();

	// --- 把「亚当」从名单里**挑出来** ---
	//
	//   亚当是开局就有的，不是放进去的。不挑的话他会排在出生池里，被亚当自己**生出来** ——
	//      世界上就有两个亚当，而这件事**不报错**。
	//
	//   名字表里早就挡掉了「亚当」（生成脚本里有断言），
	//      但挡不住玩家在工坊里自己捏一个。
	int32 ExtraAdams = 0;

	for (FAuthoredCharacter& Character : Characters)
	{
		if (XWText::IsTextOf(FXWWorld::AdamNameKey, Character.Name))   // 出生池的名字是捏人时的语言，任一语言的「亚当」都认
		{
			if (!World.AuthoredAdam.IsSet())
			{
				World.AuthoredAdam = MoveTemp(Character);
			}
			else
			{
				// 捏了好几个亚当 —— 用第一个，其余丢掉并出声。
				++ExtraAdams;
			}
			continue;
		}

		World.BirthPool.Add(MoveTemp(Character));
	}

	UE_LOG(LogXWCore, Display,
		TEXT("[XW.World] Birth pool filled with %d people | authored Adam: %s"),
		World.BirthPool.Num(),
		World.AuthoredAdam.IsSet() ? TEXT("yes") : TEXT("no (rolled at start)"));

	if (ExtraAdams > 0)
	{
		UE_LOG(LogXWCore, Warning,
			TEXT("[XW.World] The list has %d extra \"%s\"; dropped, only the first is used."),
			ExtraAdams, *XWText::Str(FXWWorld::AdamNameKey));
	}
}

bool XWAdam::TakeFromBirthPool(FXWWorld& World, FPerson& OutPerson, FAppearance& OutAppearance)
{
	if (World.BirthPoolCursor >= World.BirthPool.Num())
	{
		// 只打一次 —— 每回合刷一行没有意义，
		//    但**这一行必须有**：从"设计好的人"切到"随机滚的人"
		//    是玩家看得出来的变化，日志里不说的话没人知道是什么时候切的。
		if (!World.bBirthPoolExhaustedLogged)
		{
			World.bBirthPoolExhaustedLogged = true;

			if (World.BirthPool.Num() > 0)
			{
				UE_LOG(LogXWCore, Display,
					TEXT("[XW.World] All %d people of the birth pool are born; random generation from now on."),
					World.BirthPool.Num());
			}
			else
			{
				UE_LOG(LogXWCore, Warning,
					TEXT("[XW.World] The birth pool is empty (no list loaded); everyone Adam places is rolled at random."));
			}
		}
		return false;
	}

	const FAuthoredCharacter& Authored = World.BirthPool[World.BirthPoolCursor++];

	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();
	OutPerson = Authored.ToPerson(Template.AttributeBase, Template.MortalMovement);
	OutPerson.BoundReason = XWPersonTemplates::RollMortalDivinity(World.GetRandom(EXWRandom::Birth));
	OutAppearance = Authored.Appearance;

	return true;
}

int32 XWAdam::GetBirthPoolRemaining(const FXWWorld& World)
{
	return FMath::Max(0, World.BirthPool.Num() - World.BirthPoolCursor);
}

/** 有作者版的亚当：出生参数照它覆盖 */
static void ApplyAuthoredAdam(const FXWWorld& World, FPerson& AdamPerson)
{
	if (World.AuthoredAdam.IsSet())
	{
		const FPersonTemplate& Template = XWPersonTemplates::GetDefault();
		const FPerson Authored = World.AuthoredAdam->ToPerson(
			Template.AttributeBase, Template.MortalMovement);

		AdamPerson.Gender = Authored.Gender;
		AdamPerson.Age = Authored.Age;
		AdamPerson.Height = Authored.Height;
		AdamPerson.Weight = Authored.Weight;
		AdamPerson.Personality = Authored.Personality;
		AdamPerson.Attributes = Authored.Attributes;

		// 容量只是**申请额** —— 之后 `DrawCapacityFromPool`
		//    会按池子实付回写，守恒不破。
		AdamPerson.ReasonCapacity = Authored.ReasonCapacity;

		UE_LOG(LogXWCore, Display,
			TEXT("[XW.World] Adam uses the authored entry: reason capacity %.0f | growth %.2f/%.2f/%.2f/%.2f"),
			AdamPerson.ReasonCapacity,
			AdamPerson.Attributes.Growth[0], AdamPerson.Attributes.Growth[1],
			AdamPerson.Attributes.Growth[2], AdamPerson.Attributes.Growth[3]);
	}
}

/** 造亚当（`InitializeNewGame` 与场景都调） */
void XWAdam::SpawnAdam(FXWWorld& World)
{
	if (World.GetEntities().FindPerson(World.Adam)) { return; }
	// --- 亚当 ---
	//
	//   世界观：犹格介入造物主与黑山羊的交合，促成了
	//   **准神·亚当（黑山羊特质）**的降生；人类是亚当分化理性生的。
	//
	//   他**不属于任何文明** —— 开局根本没有文明。
	//   途径用占位 `Path.Shub`（莎布本体之后再设计）。
	{
		// 囚笼 = 理性之树投影正中那一格
		const int32 Site = XWAdam::FindTreeRootTile(World);
		if (Site == INDEX_NONE)
		{
			// 用 Error：找不到树根格是生成器出了问题，
			//    而"亚当没落地"的症状是**一局里永远不会有人类**。
			UE_LOG(LogXWCore, Error,
				TEXT("[XW.World] World start: no tree root tile; Adam has no prison and was not born."));
		}
		else
		{
			// --- 有作者版就用作者版 ---
			//
			//   工坊里捏的那条「亚当」是**特意配过的**，
			//      不用它的话那份配置就只是个摆设。
			//   仍然要走 `RollDefault` 打底再覆盖 ——
			//      `ToPerson` 只填出生参数，而 `FPerson` 上还有一堆
			//      运行时字段（状态、神性、污染…），少填一个的后果
			//      是"亚当身上某个数是 0"，而那不报错。
			FPerson AdamPerson = XWPersonTemplates::RollDefault(World.GetRandom(EXWRandom::Birth));

			ApplyAuthoredAdam(World, AdamPerson);

			AdamPerson.Name = XWText::Str(FXWWorld::AdamNameKey);
			AdamPerson.Rank = ESequenceRank::QuasiGod;
			AdamPerson.BoundReason = GetDivinityThreshold(ESequenceRank::QuasiGod);   // 准神的神性（救主角时从这里出）
			AdamPerson.DivinityCap = AdamPerson.BoundReason;
			AdamPerson.AssignedPathway = World.CivBirthParams.AdamPathway;
			AdamPerson.State = EPersonState::OnMap;
			AdamPerson.TileIndex = Site;

			// --- 囚笼 = **移动力 0** ---
			//
			//   他被囚禁在那里，一直生孩子。
			//   不新造「囚禁」状态 —— 新造一个状态意味着每一处
			//      判断「这个人能不能动」的地方都要多认识一种情况，
			//      而移动力 0 是**现有系统本来就懂**的表达。
			AdamPerson.MaxMovement = 0.0f;
			AdamPerson.MovementLeft = 0.0f;

			// 无归属 —— 名额也不查：名额是按文明算的，他没有文明
			World.Adam = World.GetEntities().AddUnaffiliatedPerson(MoveTemp(AdamPerson));

			if (World.Adam.IsSet())
			{
				XWMovement::PlacePersonAt(World, World.Adam, Site);

				if (FPerson* Spawned = World.GetEntities().FindPerson(World.Adam))
				{
					XWReason::DrawCapacityFromPool(*Spawned, World.GetReasonPool());
				}

				// 外观也用作者版 —— 不写进去的话
				//    `GetOrRollAppearance` 会给他另滚一张脸。
				if (World.AuthoredAdam.IsSet())
				{
					World.Appearances.Add(World.Adam, World.AuthoredAdam->Appearance);
				}

				// 把坐标打出来：验证「他到底在不在」靠这一行
				UE_LOG(LogXWCore, Display,
					TEXT("[XW.World] Adam born in the prison at the tree root: tile %d (%d, %d), movement 0."),
					Site, Site % World.GetGrid().GetWidth(), Site / World.GetGrid().GetWidth());
			}
		}
	}

	XWAdam::SeedGuardians(World);
}

namespace
{
	/** 内容表里每条途径一位旧日（犹格与不生成神的途径除外）；理性从池子里取 */
	void CreatePathwayGods(FXWWorld& World, const TArray<FPathwayDef>& Pathways, TArray<FGodHandle>& All)
	{
		for (const FPathwayDef& Pathway : Pathways)
		{
			// --- 途径表里的 `Path.Yog`（犹格·索托斯）**跳过** ---
			//
			//   ⚠️ 犹格在下面单独造，而且故意 `Reason = 0`（他的理性**就是池子本身**）。
			//   不挡的话会多出**第二个犹格**，而且这一个会
			//      `ReasonPool.Withdraw(InitialGodReason)` 从池子里划走一份理性 ——
			//      **守恒当场就破**，而画面上只是「神谱里多了一位神」。
			//   途径表里真的有 `Path.Yog`，这个挡每局都会走到。
			if (Pathway.Id == TEXT("Path.Yog"))
			{
				continue;
			}
			if (Pathway.bNoGod) { continue; }   // 表里标了不生成神的途径

			FGod God;
			God.Name = Pathway.GodName;
			God.Pathway = Pathway.Id;
			God.State = EGodState::Outer;   // 开局都还是旧日

			// 旧日开局就在天上（两层屏障之间）；直开局也一样，下面绑定时才绑信仰
			God.Presence = EGodPresence::Star;

			// ⚠️ 神的理性**必须从池子里取**（神在守恒账本里），直接赋值就是凭空造理性。
			God.Reason = World.GetReasonPool().Withdraw(World.InitialGodReason);

			// **神性逐神取值**（内容表：弱 6000 / 中 6300 / 强 6600，极差 1.10，外神在差不多的区间），
			//    要高于准神的持有上限，神不能比准神还弱。
			God.Divinity = XWPantheonContent::GetGodDivinity(Pathway.Id);
			God.BaseCap = God.Divinity;   // 出生上限

			// 四维 ——
			//    外神**同预算、不同分配** —— 强弱在神性上，四维只管「擅长什么」。
			God.Attributes = XWPantheonContent::GetGodAttributes(
				Pathway.Id, GetOuterGodAttributeTier());

			All.Add(World.GetGods().AddGod(MoveTemp(God)));
		}
	}

	/** 犹格 —— **玩家自己**，钉在星图原点，与所有神都相邻 */
	void CreateYog(FXWWorld& World)
	{
		FGod Yog;
		Yog.Name = XWText::Str(TEXT("God.Yog.God"));
		Yog.Pathway = TEXT("Path.Yog");
		Yog.State = EGodState::Elder;   // 玩家的神是能对话的
		Yog.Presence = EGodPresence::Star;

		// **犹格是三柱神** —— 神性 9000，比外神中档 6300 高 **1.43 倍**：高一档，但**同一量级**。
		Yog.Divinity = XWPantheonContent::GetGodDivinity(Yog.Pathway);
		Yog.BaseCap = Yog.Divinity;
		Yog.Attributes = XWPantheonContent::GetGodAttributes(
			Yog.Pathway, GetPillarGodAttributeTier());

		// **犹格不另开一本理性账** —— 它的理性**就是池子本身**。
		//    给它一个 `Reason = 100` 是重复记账：
		//       那 100 点会同时出现在池子里和它身上，守恒当场就破。
		//
		//   但这一栏不能留在 0：犹格有没有理智看他的理性到没到理智线（`IsLucid`），
		//      犹格的理性要远超神性，否则很容易就疯了。
		//
		//   做法是让这一栏**真的等于池子** ——
		//      `SyncPlayerGodReason()` 每回合同步。
		//      不会双重记账：`FReasonPool::Audit` 本来就跳过犹格。
		Yog.bIsPlayerGod = true;
		World.GetGods().AddGod(MoveTemp(Yog));
	}

	/**
	 * 外层外的外神（`OuterGodsBeyond.csv`）：开局在场外，不挂途径、不给信徒、理性不从池子取（不进池子）；
	 * 神性 = 强度 × `OuterGods.DivinityPerStrength`；外层开口后按星空谱远近排队来
	 */
	void CreateBeyondOuterGods(FXWWorld& World, TArray<FGodHandle>& BeyondOuter)
	{
		for (const FOuterGodDef& Def : XWOuterGods::GetBeyondDefs())
		{
			FGod God;
			FString Short = Def.Id.ToString();
			Short.RemoveFromStart(TEXT("Outer."));
			God.Name = XWText::Str(*FString::Printf(TEXT("OuterGods.%s.Name"), *Short));
			God.State = EGodState::Outer;
			God.Presence = EGodPresence::Beyond;
			God.Divinity = Def.Strength * XWParams::Get<FOuterArrivalParams>().DivinityPerStrength;
			God.BaseCap = God.Divinity;
			God.OuterId = Def.Id;
			God.OuterRound = 1;
			BeyondOuter.Add(World.GetGods().AddGod(MoveTemp(God)));
		}
	}

	/**
	 * 把还在场外的神**推到星图之外**。
	 *
	 * 布局器把所有神都撒在半径 Radius 的球里 —— 对场外那批来说
	 *    那等于「一开局就快到了」。这里保留布局给的**方向**，只改**距离**。
	 *
	 * 距离每局随机 —— 全固定的话，每一局外神到达的顺序都一样，星图退化成背景图。
	 *
	 * 外层开口后外神按离原点由近到远排队来，近档那几位就是最先来的。
	 *    谁进近档是**随机抽**的，不是按内容表顺序：
	 *       按顺序的话每局最先来的都是同一位，星图又退化成背景图了。
	 */
	void PushOffstageGods(FXWWorld& World, const TArray<FGodHandle>& All, const TArray<FGodHandle>& BeyondOuter)
	{
		TArray<FGodHandle> Offstage;
		TArray<FGodHandle> Candidates = All;
		Candidates.Append(BeyondOuter);   // 外层外的外神也摆到星图之外（离得近的先来）
		for (FGodHandle Handle : Candidates)
		{
			const FGod* God = World.GetGods().Find(Handle);
			if (God && God->Presence == EGodPresence::Beyond)
			{
				Offstage.Add(Handle);
			}
		}

		// 用模拟流洗牌 —— 同种子必出同一局
		for (int32 Index = Offstage.Num() - 1; Index > 0; --Index)
		{
			const int32 Swap = World.GetRandom(EXWRandom::Setup).RandRange(0, Index);
			Offstage.Swap(Index, Swap);
		}

		const int32 NearCount = FMath::Min(
			World.OuterGodParams.NearBandCount, Offstage.Num());

		for (int32 Index = 0; Index < Offstage.Num(); ++Index)
		{
			FGod* God = World.GetGods().Find(Offstage[Index]);
			if (!God) { continue; }

			const bool bNear = (Index < NearCount);

			const float Target = bNear
				? World.GetRandom(EXWRandom::Setup).FRandRange(
					World.OuterGodParams.NearBandMinDistance,
					World.OuterGodParams.NearBandMaxDistance)
				: World.GetRandom(EXWRandom::Setup).FRandRange(
					World.OuterGodParams.OffstageMinStartDistance,
					World.OuterGodParams.OffstageMaxStartDistance);

			const float Current = God->GetPantheonDistance();
			if (Current > KINDA_SMALL_NUMBER)
			{
				God->PantheonPosition *= (Target / Current);
			}
			else
			{
				// ⚠️ 正好落在原点上 —— 给个确定的方向，别留零向量：
				//    零向量的距离恒为 0，它会**开局立刻降临**。
				God->PantheonPosition = FVector(Target, 0.0f, 0.0f);
			}
		}
	}
}

/**
 * 开局造出这一局的神谱。
 *
 * 神是**一等实体**：这里造的是神，不是「文明的一个属性」。
 *    文明灭亡后它们**还在**，只是变成无主 ——
 *       而那正是「后期始终有新变量入场」的来源。
 *
 * 用**模拟流**撒星图：同种子必出同一张星图。
 */
void XWPantheon::CreatePantheon(FXWWorld& World, bool bBindToCivilizations)
{
	const TArray<FPathwayDef>& Pathways = XWPantheonContent::GetPathways();

	TArray<FCivilizationHandle> Civs;
	World.GetEntities().GetAllCivilizations(Civs);

	// **所有内容表里的神都从宇宙来**：它们按顺序靠近地球、被阻挡在屏障外，**只有犹格在「地球上」**。
	//
	// `bBindToCivilizations` 是给**测试用的直开局**留的口子：
	//    真开局（`InitializeNewGame`）传 false，不绑信仰；
	//    直开局入口 `InitializeFromGeneration` 传 true，把前 N 位绑给已有的文明 ——
	//       否则大批测试会因为「文明没有神」变红。
	TArray<FGodHandle> All;
	CreatePathwayGods(World, Pathways, All);

	CreateYog(World);   // 它是**唯一**开局就在场的神

	TArray<FGodHandle> BeyondOuter;
	CreateBeyondOuterGods(World, BeyondOuter);

	// 直开局：把前 N 位拉到天上并绑给文明（只服务于测试与调试）
	int32 OnField = 0;
	if (bBindToCivilizations)
	{
		for (int32 Index = 0; Index < Civs.Num() && Index < All.Num(); ++Index)
		{
			if (FGod* God = World.GetGods().Find(All[Index]))
			{
				God->Presence = EGodPresence::Star;
			}
			World.GetGods().BindPrimaryFaith(All[Index], Civs[Index], World.GetEntities());
			++OnField;
		}
	}
	// 真开局：旧日开局就在天上（上面造的时候已是 Star），只摆位置、不绑信仰

	// 摆星图。用模拟流 —— 同种子必出同一张
	XWPantheon::Layout(World.GetGods(), World.GetRandom(EXWRandom::Setup), World.PantheonParams);

	PushOffstageGods(World, All, BeyondOuter);

	// 开局先同步一次 —— 不同步的话回合 0 的犹格理性是 0，
	//    落在理智线 `Reason.SanityLine` 以下，而他开局就该是清醒的。
	XWReason::SyncPlayerGodReason(World);

	UE_LOG(LogXWCore, Log,
		TEXT("[XW.World] Pantheon ready: %d gods, %d in play (+Yog), %d outside."),
		World.GetGods().Num(), OnField, All.Num() - OnField);
}

/**
 * 犹格的理性 = 理性池余额（见头文件里的长注释）。
 */
void XWReason::SyncPlayerGodReason(FXWWorld& World)
{
	TArray<FGodHandle> Handles;
	World.GetGods().GetAllGods(Handles);

	for (FGodHandle Handle : Handles)
	{
		FGod* God = World.GetGods().Find(Handle);
		if (!God || !God->bIsPlayerGod) { continue; }

		// 这不是「发一笔理性给他」—— 一个字都没从池子里划走，
		//    只是把**池子此刻还剩多少**照抄到他那一栏上。
		//    `Audit` 跳过犹格，所以照抄不会让账多出一份。
		God->Reason = World.GetReasonPool().GetAvailable();
	}
}
