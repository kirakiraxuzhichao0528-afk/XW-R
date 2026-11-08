// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Projects.h"
#include "World/Stances.h"
#include "World/WorldEvents.h"

#include "Core/XWData.h"
#include "Entity/BuildingTypes.h"

#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/BuildingPosts.h"
#include "World/Crafting.h"
#include "World/Interests.h"
#include "World/Modifiers.h"
#include "Core/XWParams.h"
#include "World/SkillResearch.h"
#include "World/Exploration.h"
#include "World/Wonders.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetProjectKindName(EProjectKind Kind)
{
	switch (Kind)
	{
	case EProjectKind::Continuous: return XWText::Ptr(TEXT("Enum.EProjectKind.Continuous"));
	case EProjectKind::Timed:      return XWText::Ptr(TEXT("Enum.EProjectKind.Timed"));
	default:                       return TEXT("?");
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetProjectKindName */
const TCHAR* GetProjectKindId(EProjectKind Value)
{
	switch (Value)
	{
	case EProjectKind::Continuous: return TEXT("Continuous");
	case EProjectKind::Timed: return TEXT("Timed");
	default: return TEXT("?");
	}
}

namespace XWProject
{

namespace
{
	const TCHAR* ProjectFile = TEXT("Projects.csv");

	TArray<FProjectDef>& ProjectStorage() { static TArray<FProjectDef> T; return T; }
	bool& ProjectLoaded() { static bool b = false; return b; }

	/** 读 `Projects.csv`（2026-09-27 起数据驱动，ER-6-10D D-5；原来写死在这个文件里，靠 Git 兜底） */
	void LoadProjects(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("RequiredBuilding"),
			TEXT("Kind"), TEXT("Turns"), TEXT("CostYield"), TEXT("CostAmount"), TEXT("GainYield"), TEXT("GainAmount"), TEXT("ResultId"), TEXT("PostCraft") };

		TArray<FProjectDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(ProjectFile, Required, T, OutErrors);
		auto C = [&T](const TCHAR* Name) { return T.FindColumn(Name); };

		TSet<FName> Ids;
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FProjectDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			if (D.Id.IsNone() || Ids.Contains(D.Id)) { OutErrors.Add(FString::Printf(TEXT("%s empty or duplicate \"%s\""), *T.Where(Row, TEXT("Id")), *D.Id.ToString())); }
			D.DisplayName = XWData::Text(TEXT("Projects"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			D.RequiredBuilding = XWData::ParseIdCell(T, Row, TEXT("RequiredBuilding"));
			XWData::ParseEnumCell(T, Row, TEXT("Kind"), &GetProjectKindId, D.Kind, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("Turns")), D.Turns, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("CostYield"), &GetYieldId, D.CostYield, OutErrors, true);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("CostAmount")), D.CostAmount, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("GainYield"), &GetYieldId, D.GainYield, OutErrors, true);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("GainAmount")), D.GainAmount, OutErrors);
			D.ResultId = XWData::ParseIdCell(T, Row, TEXT("ResultId"));
			D.PostCraft = XWData::ParseIdCell(T, Row, TEXT("PostCraft"));
			if (!D.PostCraft.IsNone() && D.Kind != EProjectKind::Timed) { OutErrors.Add(T.Where(Row, TEXT("PostCraft")) + TEXT(" only Timed projects are shortened by adepts")); }
			if (D.Kind == EProjectKind::Timed && D.Turns <= 0) { OutErrors.Add(T.Where(Row, TEXT("Turns")) + TEXT(" Timed projects need Turns")); }
			if (OutErrors.Num() == Before) { Ids.Add(D.Id); Out.Add(MoveTemp(D)); }
		}

		ProjectStorage() = MoveTemp(Out);
		ProjectLoaded() = true;
	}

	FXWDataTableRegistrar GProjectTable(TEXT("Projects"), [](TArray<FString>& OutErrors) { LoadProjects(OutErrors); });
	FXWTextRefreshRegistrar GProjectText([]() { for (FProjectDef& D : ProjectStorage()) { D.DisplayName = XWData::Text(TEXT("Projects"), D.Id.ToString(), TEXT("Name")); } });   // 切语言时重填显示文字（日语版 T-7）

	/** 跨表：前置建筑要在建筑表里 */
	struct FProjectCheckRegistrar
	{
		FProjectCheckRegistrar()
		{
			XWData::RegisterCheck(TEXT("Projects references"), [](TArray<FString>& OutErrors)
			{
				for (const FProjectDef& D : ProjectStorage())
				{
					if (!D.RequiredBuilding.IsNone() && !XWBuilding::Find(D.RequiredBuilding))
					{
						OutErrors.Add(FString::Printf(TEXT("%s project %s required building \"%s\" is not in the building table"), ProjectFile, *D.Id.ToString(), *D.RequiredBuilding.ToString()));
					}
					if (!D.ResultId.IsNone() && D.ResultId != XWExploration::GetMapDefId() && D.ResultId != XWExploration::GetLeafCallResultId() && D.ResultId != XWSkillResearch::BlueprintResultId
						&& D.ResultId != XWCrafting::EquipmentResultId && D.ResultId != XWSkillResearch::CopyResultId)
					{
						OutErrors.Add(FString::Printf(TEXT("%s project %s result \"%s\" is not handled by any system"), ProjectFile, *D.Id.ToString(), *D.ResultId.ToString()));
					}
				}
			});
		}
	} GProjectCheck;
}

const TArray<FProjectDef>& GetAll()
{
	if (!ProjectLoaded())
	{
		TArray<FString> Errors;
		LoadProjects(Errors);
		XWData::LogErrors(TEXT("Projects"), Errors);
	}
	return ProjectStorage();
}

const FProjectDef* Find(FName Id)
{
	for (const FProjectDef& Def : GetAll())
	{
		if (Def.Id == Id) { return &Def; }
	}
	return nullptr;
}

const TCHAR* GetResultName(EProjectResult Result)
{
	switch (Result)
	{
	case EProjectResult::Ok:              return XWText::Ptr(TEXT("Enum.EProjectResult.Ok"));
	case EProjectResult::InvalidCity:     return XWText::Ptr(TEXT("Enum.EProjectResult.InvalidCity"));
	case EProjectResult::UnknownProject:  return XWText::Ptr(TEXT("Enum.EProjectResult.UnknownProject"));
	case EProjectResult::NotUnlocked:     return XWText::Ptr(TEXT("Enum.EProjectResult.NotUnlocked"));
	case EProjectResult::NoDistrict:      return XWText::Ptr(TEXT("Enum.EProjectResult.NoDistrict"));
	case EProjectResult::MissingBuilding: return XWText::Ptr(TEXT("Enum.EProjectResult.MissingBuilding"));
	case EProjectResult::DistrictBusy:    return XWText::Ptr(TEXT("Enum.EProjectResult.DistrictBusy"));
	case EProjectResult::PoolExhausted:   return XWText::Ptr(TEXT("Enum.EProjectResult.PoolExhausted"));
	case EProjectResult::BadCraftOrder:   return XWText::Ptr(TEXT("Enum.EProjectResult.BadCraftOrder"));
	case EProjectResult::BadCopyOrder:    return XWText::Ptr(TEXT("Enum.EProjectResult.BadCopyOrder"));
	case EProjectResult::NoHost:          return XWText::Ptr(TEXT("Enum.EProjectResult.NoHost"));
	default:                              return XWText::Ptr(TEXT("Enum.EProjectResult.Default"));
	}
}

namespace
{
	/** 城里这个项目挂的那格楼：`RequiredBuilding` 那条线（每城一格） */
	FDistrictHandle FindDistrictOf(const FXWWorld& World, FCityHandle City, const FProjectDef& Def)
	{
		const FBuildingDef* Need = XWBuilding::Find(Def.RequiredBuilding);
		return Need ? World.GetDistricts().FindLine(City, Need->Line) : FDistrictHandle();
	}

	/** 术式研究：这个学院还有没有能抽的（别的项目一律算有） */
	bool HasSomethingToDraw(const FXWWorld& World, FCivilizationHandle Civ, const FProjectDef& Def, FDistrictHandle District)
	{
		if (Def.ResultId != XWSkillResearch::BlueprintResultId) { return true; }
		TArray<FName> Candidates;
		XWSkillResearch::GetDrawCandidates(World, Civ, District, Candidates);
		return Candidates.Num() > 0;
	}

	/** 这个项目挂着的前提还在不在（区域还在、前置建筑还在） */
	bool StillValid(const FXWWorld& World, const FProjectDef& Def, FDistrictHandle Handle)
	{
		const FDistrict* District = World.GetDistricts().Find(Handle);
		return District && District->HasBuilding(Def.RequiredBuilding);
	}

	/** 招叶的主持（2.0 落地 B6-12）：这格楼里在工作的主教及以上（名单序第一个） */
	FPersonHandle FindLeafHost(const FXWWorld& World, FDistrictHandle District)
	{
		const FDistrict* D = World.GetDistricts().Find(District);
		if (!D) { return FPersonHandle(); }
		for (FPersonHandle H : D->Workers)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && !P->IsMonster() && P->Rank >= ESequenceRank::Bishop && P->Rank < ESequenceRank::God) { return H; }
		}
		return FPersonHandle();
	}

	/**
	 * 有结果型结算出的东西交给对应系统。
	 * @return 交出去了没有；没交出去（例如首都库满了）这一回合不扣钱，下回合再试
	 */
	bool ApplyResult(FXWWorld& World, FCityHandle City, const FProjectDef& Def, FDistrictHandle District, const FActiveProject* Active)
	{
		if (Def.ResultId == XWExploration::GetMapDefId())
		{
			return XWExploration::CreateMap(World, City).IsSet();
		}
		if (Def.ResultId == XWExploration::GetLeafCallResultId())   // 招叶（2.0 落地 B6-12）：主教主持，树在本国领土落几处、各给一张宝图；没有主持的人等着
		{
			const FPersonHandle Host = FindLeafHost(World, District);
			return Host.IsSet() && XWExploration::CallLeaves(World, City, Host) > 0;
		}
		if (Def.ResultId == XWCrafting::EquipmentResultId)
		{
			FItemHandle Made;
			return XWCrafting::Settle(World, City, *Active, Made);
		}
		if (Def.ResultId == XWSkillResearch::BlueprintResultId)
		{
			const FCity* CityData = World.GetCities().Find(City);
			return CityData && !XWSkillResearch::DrawBlueprint(World, CityData->Civilization, District).IsNone();
		}
		if (Def.ResultId == XWSkillResearch::CopyResultId)   // 抄录图纸（L9c T1）：抄本进这座城的库
		{
			return Active && XWSkillResearch::MakeCopy(World, City, Active->Target).IsSet();
		}

		UE_LOG(LogTemp, Warning, TEXT("[XW] Project %s produced \"%s\" but no system handles it yet"),
			*Def.DisplayName, *Def.ResultId.ToString());
		return true;
	}
}

EProjectResult CanStart(const FXWWorld& World, FCityHandle CityHandle, FName ProjectId,
	FDistrictHandle* OutDistrict)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return EProjectResult::InvalidCity; }

	const FProjectDef* Def = Find(ProjectId);
	if (!Def) { return EProjectResult::UnknownProject; }

	const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
	if (!Civ || !XWProgress::IsUnlocked(EUnlockType::Project, ProjectId, Civ->Progress, World.GetTrees()))
	{
		return EProjectResult::NotUnlocked;
	}

	const FDistrictHandle Handle = FindDistrictOf(World, CityHandle, *Def);
	if (!Handle.IsSet()) { return EProjectResult::NoDistrict; }

	if (!StillValid(World, *Def, Handle)) { return EProjectResult::MissingBuilding; }

	if (!HasSomethingToDraw(World, City->Civilization, *Def, Handle)) { return EProjectResult::PoolExhausted; }

	if (Def->ResultId == XWExploration::GetLeafCallResultId() && !FindLeafHost(World, Handle).IsSet()) { return EProjectResult::NoHost; }   // 招叶要主教主持（B6-12）

	for (const FActiveProject& Active : City->Projects)
	{
		if (Active.District == Handle) { return EProjectResult::DistrictBusy; }
	}

	if (OutDistrict) { *OutDistrict = Handle; }
	return EProjectResult::Ok;
}

EProjectResult Start(FXWWorld& World, FCityHandle CityHandle, FName ProjectId, const FCraftOrder* Order)
{
	FDistrictHandle Handle;
	const EProjectResult Result = CanStart(World, CityHandle, ProjectId, &Handle);
	if (Result != EProjectResult::Ok) { return Result; }

	// 打造要带单子，单子挂上时就查一遍（结算时再查一遍，不锁材料）
	const FProjectDef* Def = Find(ProjectId);
	const bool bCraft = Def->ResultId == XWCrafting::EquipmentResultId;
	if (bCraft && (!Order || XWCrafting::Check(World, CityHandle, Handle, *Order) != ECraftCheck::Ok))
	{
		return EProjectResult::BadCraftOrder;
	}
	const bool bCopy = Def->ResultId == XWSkillResearch::CopyResultId;   // 抄录图纸：单子的 Equipment 栏写抄哪一张（L9c T1）
	if (bCopy && (!Order || CheckCopy(World, CityHandle, Order->Equipment) != EProjectResult::Ok))
	{
		return EProjectResult::BadCopyOrder;
	}

	FCity* City = World.GetCities().Find(CityHandle);
	FActiveProject Active;
	Active.ProjectId = ProjectId;
	Active.District = Handle;
	if (bCraft)
	{
		Active.Target = Order->Equipment;
		Active.Items = Order->Appeasements;
		Active.Luxury = Order->Luxury;
		Active.Strategics = Order->Strategics;
		Active.Patron = Order->Patron;
	}
	if (bCopy) { Active.Target = Order->Equipment; }
	City->Projects.Add(Active);
	return EProjectResult::Ok;
}

bool Stop(FXWWorld& World, FCityHandle CityHandle, FName ProjectId)
{
	FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return false; }
	return City->Projects.RemoveAll(
		[ProjectId](const FActiveProject& P) { return P.ProjectId == ProjectId; }) > 0;
}

void TickProjects(FXWWorld& World)
{
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);

	for (FCityHandle CityHandle : Cities)   // ⚠️ 注册表序 —— 确定性
	{
		FCity* City = World.GetCities().Find(CityHandle);
		if (!City || City->Projects.Num() == 0) { continue; }

		FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
		if (!Civ) { continue; }

		for (int32 Index = City->Projects.Num() - 1; Index >= 0; --Index)
		{
			FActiveProject& Active = City->Projects[Index];
			const FProjectDef* Def = Find(Active.ProjectId);

			// 区域被拆、前置楼没了 —— 自动撤下（没扣过钱，不用退）
			if (!Def || !StillValid(World, *Def, Active.District))
			{
				City->Projects.RemoveAt(Index);
				continue;
			}

			const FPerson* Patron = World.GetEntities().FindPerson(Active.Patron);
			const FHolder Treasury = Patron && Patron->Civilization == City->Civilization ? FHolder::OfPerson(Active.Patron) : FHolder::OfCity(CityHandle);   // 本城的库（首都 = 国库，L4-1）；个人出钱的打造扣他自己的（L8c6-6）
			const float Stock = XWHoldings::Get(World, Treasury, Def->CostYield);

			if (Def->Kind == EProjectKind::Continuous)
			{
				// 换得回多少：神性从本文明的神身上扣（与神性收入同一条规则），神散空了就换不到
				float Gain = Def->GainAmount;
				// 换来的神性直接来自阿撒托斯，不扣神（第一版落地 L5a-2，同城的神性产出）
				if (Gain <= 0.0f || Def->GainAmount <= 0.0f) { continue; }

				// 按实际换到的比例付；国库不够这一回合就不换
				const float Cost = Def->CostAmount * (Gain / Def->GainAmount);
				if (Stock < Cost) { continue; }

				XWHoldings::Spend(World, Treasury, Def->CostYield, Cost, TEXT("Project"));
				XWHoldings::Earn(World, Treasury, Def->GainYield, Gain, TEXT("Project"));
			}
			else
			{
				const int32 Turns = GetTurns(World, CityHandle, *Def);   // 熟手在岗少挂几回合（L2a-5c）
				if (Active.TurnsDone < Turns) { ++Active.TurnsDone; }
				if (Active.TurnsDone < Turns) { continue; }

				// 术式研究：挂着的时候池子被抽空了（别的文明抢走了最后一张全局唯一的）—— 撤下，不扣钱
				if (!HasSomethingToDraw(World, City->Civilization, *Def, Active.District))
				{
					UE_LOG(LogTemp, Log, TEXT("[XW] %s project %s has nothing left to draw; removed (no cost)"), *City->Name, *Def->DisplayName);
					City->Projects.RemoveAt(Index);
					continue;
				}

				// 打造：挂着的时候料被用掉了（安抚物赐给要晋升的人、卖掉了）—— 撤下，不扣钱，城主下回合照现有的料重挑（L9c 货物流通收拢 G7：原来一直挂着等，整座城再也打不了别的）
				if (Def->ResultId == XWCrafting::EquipmentResultId && !XWCrafting::CanSettle(World, CityHandle, Active))
				{
					City->Projects.RemoveAt(Index);
					continue;
				}

				// 抄录图纸：挂着的时候这张不能抄了（原件交出去了）—— 撤下，不扣钱（L9c T1）
				if (Def->ResultId == XWSkillResearch::CopyResultId && CheckCopy(World, CityHandle, Active.Target) != EProjectResult::Ok)
				{
					City->Projects.RemoveAt(Index);
					continue;
				}

				// 挂满了：做完才结算，国库不够或结果交不出去就等着
				const float CostAmount = Def->ResultId == XWCrafting::EquipmentResultId ? XWCrafting::GetGoldCost(Active.Target)
					: Def->ResultId == XWSkillResearch::CopyResultId ? XWSkillResearch::GetCopyCost(World, Active.Target) : GetCostAmount(World, City->Civilization, *Def);
				if (CostAmount > 0.0f && Stock < CostAmount) { continue; }
				if (!ApplyResult(World, CityHandle, *Def, Active.District, &Active)) { continue; }
				{
					FWorldEvent E;   // 最近发生的事（AI b5）
					E.Kind = EWorldEventKind::ProjectDelivered;
					E.City = CityHandle;
					E.Id = Def->Id;
					XWEvents::Note(World, MoveTemp(E));
				}
				XWHoldings::Spend(World, Treasury, Def->CostYield, CostAmount, TEXT("Project"));   // ApplyResult 只动道具与藏宝点，城与文明的引用仍然有效
				City->Projects.RemoveAt(Index);
			}
		}
	}
}

int32 GetTurns(const FXWWorld& World, FCityHandle City, const FProjectDef& Def)
{
	// 招叶：这座城的楼少挂几年（`CondenseTurns`：招叶坛、隐修院，2.0 落地 B6-12；原来是星），最少 1 年
	int32 Base = Def.Turns;
	if (Def.ResultId == XWExploration::GetLeafCallResultId())
	{
		Base = FMath::Max(1, Base + FMath::RoundToInt(XWModifiers::Get(World, FModifierTarget::OfCity(City), TEXT("CondenseTurns")).Flat));
	}
	if (Def.Kind != EProjectKind::Timed || Def.PostCraft.IsNone()) { return Base; }
	TArray<FPersonHandle> Holders;
	XWBuildingPosts::GetPostHolders(World, City, Def.PostCraft, Holders);
	int32 Adepts = 0;
	for (FPersonHandle H : Holders) { if (XWInterests::IsAdept(World, H, Def.PostCraft)) { ++Adepts; } }
	const FPostsParams& P = XWParams::Get<FPostsParams>();
	const int32 Floor = FMath::Min(Base, FMath::Max(1, P.ProjectMinTurns));
	return FMath::Max(Floor, Base - Adepts * FMath::Max(0, P.ProjectTurnsPerAdept));
}

float GetCostAmount(const FXWWorld& World, FCivilizationHandle Civ, const FProjectDef& Def)
{
	return Def.CostAmount;   // 招叶一次一个价（原凝固理性按件数付，2.0 落地 B6-12 删）
}

int32 GetCondensePieces(const FXWWorld& World, FCivilizationHandle Civ)
{
	const FCivilization* C = World.GetEntities().FindCivilization(Civ);
	const FExplorationParams& P = XWParams::Get<FExplorationParams>();
	const bool bPlus = C && XWProgress::IsUnlocked(EUnlockType::Other, TEXT("LeafCallingPlus"), C->Progress, World.GetTrees());
	return FMath::Max(1, P.CondensePieces) + (bPlus ? P.LeafCallBonusSites : 0);
}

EProjectResult CheckCopy(const FXWWorld& World, FCityHandle CityHandle, FName Skill)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return EProjectResult::InvalidCity; }
	return XWSkillResearch::CanCopy(World, City->Civilization, Skill) ? EProjectResult::Ok : EProjectResult::BadCopyOrder;
}

} // namespace XWProject

// 登记给星位图的跨表校验（解耦 J5）：星位图不回头调区域项目
namespace
{
	bool ProjectExistsForProgress(FName Id) { return XWProject::Find(Id) != nullptr; }

	FXWUnlockTargetRegistrar GProjectUnlockTarget(EUnlockType::Project, &ProjectExistsForProgress);
}
