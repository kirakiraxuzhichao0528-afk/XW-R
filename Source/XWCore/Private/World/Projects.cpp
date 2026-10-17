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
#include "World/Crafting.h"
#include "World/SkillResearch.h"
#include "World/Treasure.h"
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
		static const TArray<FString> Required = { TEXT("Id"), TEXT("District"), TEXT("RequiredBuilding"),
			TEXT("Kind"), TEXT("Turns"), TEXT("CostYield"), TEXT("CostAmount"), TEXT("GainYield"), TEXT("GainAmount"), TEXT("ResultId") };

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
			XWData::ParseEnumCell(T, Row, TEXT("District"), &GetDistrictTypeId, D.District, OutErrors);
			D.RequiredBuilding = XWData::ParseIdCell(T, Row, TEXT("RequiredBuilding"));
			XWData::ParseEnumCell(T, Row, TEXT("Kind"), &GetProjectKindId, D.Kind, OutErrors);
			XWData::ParseIntOrZero(T, Row, C(TEXT("Turns")), D.Turns, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("CostYield"), &GetYieldId, D.CostYield, OutErrors, true);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("CostAmount")), D.CostAmount, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("GainYield"), &GetYieldId, D.GainYield, OutErrors, true);
			XWData::ParseFloatOrZero(T, Row, C(TEXT("GainAmount")), D.GainAmount, OutErrors);
			D.ResultId = XWData::ParseIdCell(T, Row, TEXT("ResultId"));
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
					if (!D.ResultId.IsNone() && D.ResultId != XWTreasure::GetMapDefId() && D.ResultId != XWSkillResearch::BlueprintResultId
						&& D.ResultId != XWCrafting::EquipmentResultId)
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
	default:                              return XWText::Ptr(TEXT("Enum.EProjectResult.Default"));
	}
}

namespace
{
	/** 城里这种区域的那一个（每城一个） */
	FDistrictHandle FindDistrictOf(const FXWWorld& World, FCityHandle City, EDistrictType Type)
	{
		TArray<FDistrictHandle> Handles;
		World.GetDistricts().GetDistrictsOf(City, Handles);
		for (FDistrictHandle Handle : Handles)
		{
			const FDistrict* District = World.GetDistricts().Find(Handle);
			if (District && District->Type == Type) { return Handle; }
		}
		return FDistrictHandle();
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
		if (!District || District->Type != Def.District) { return false; }
		return Def.RequiredBuilding.IsNone() || District->HasBuilding(Def.RequiredBuilding);
	}

	/**
	 * 有结果型结算出的东西交给对应系统。
	 * @return 交出去了没有；没交出去（例如首都库满了）这一回合不扣钱，下回合再试
	 */
	bool ApplyResult(FXWWorld& World, FCityHandle City, const FProjectDef& Def, FDistrictHandle District, const FActiveProject* Active)
	{
		if (Def.ResultId == XWTreasure::GetMapDefId())
		{
			return XWTreasure::CreateMap(World, City).IsSet();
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

	const FDistrictHandle Handle = FindDistrictOf(World, CityHandle, Def->District);
	if (!Handle.IsSet()) { return EProjectResult::NoDistrict; }

	if (!StillValid(World, *Def, Handle)) { return EProjectResult::MissingBuilding; }

	if (!HasSomethingToDraw(World, City->Civilization, *Def, Handle)) { return EProjectResult::PoolExhausted; }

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
	}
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

			float& Stock = Civ->Treasury.Values[(int32)Def->CostYield];

			if (Def->Kind == EProjectKind::Continuous)
			{
				// 换得回多少：神性从本文明的神身上扣（与神性收入同一条规则），神散空了就换不到
				float Gain = Def->GainAmount;
				FGod* God = nullptr;
				if (Def->GainYield == EYieldType::Divinity)
				{
					God = World.GetGods().Find(World.FindGodOf(City->Civilization));
					Gain = God ? FMath::Min(Gain, God->Divinity) : 0.0f;
				}
				if (Gain <= 0.0f || Def->GainAmount <= 0.0f) { continue; }

				// 按实际换到的比例付；国库不够这一回合就不换
				const float Cost = Def->CostAmount * (Gain / Def->GainAmount);
				if (Stock < Cost) { continue; }

				Stock -= Cost;
				if (God) { God->Divinity -= Gain; }
				Civ->Treasury.Values[(int32)Def->GainYield] += Gain;
			}
			else
			{
				if (Active.TurnsDone < Def->Turns) { ++Active.TurnsDone; }
				if (Active.TurnsDone < Def->Turns) { continue; }

				// 术式研究：挂着的时候池子被抽空了（别的文明抢走了最后一张全局唯一的）—— 撤下，不扣钱
				if (!HasSomethingToDraw(World, City->Civilization, *Def, Active.District))
				{
					UE_LOG(LogTemp, Log, TEXT("[XW] %s project %s has nothing left to draw; removed (no cost)"), *City->Name, *Def->DisplayName);
					City->Projects.RemoveAt(Index);
					continue;
				}

				// 挂满了：做完才结算，国库不够或结果交不出去就等着
				const float CostAmount = Def->ResultId == XWCrafting::EquipmentResultId
					? XWCrafting::GetGoldCost(Active.Target) : GetCostAmount(World, City->Civilization, *Def);
				if (CostAmount > 0.0f && Stock < CostAmount) { continue; }
				if (!ApplyResult(World, CityHandle, *Def, Active.District, &Active)) { continue; }
				{
					FWorldEvent E;   // 最近发生的事（AI b5）
					E.Kind = EWorldEventKind::ProjectDelivered;
					E.City = CityHandle;
					E.Id = Def->Id;
					XWEvents::Note(World, MoveTemp(E));
				}
				Stock -= CostAmount;   // ApplyResult 只动道具与藏宝点，城与文明的引用仍然有效
				City->Projects.RemoveAt(Index);
			}
		}
	}
}

int32 GetConversionTurnsNeeded(const FXWWorld& World, FCivilizationHandle Civ)
{
	// 巨石阵（9-c 重写）：文明6 送大预言家去传信仰，本作对应的就是皈依
	return XWWonder::CivHas(World, Civ, TEXT("Stonehenge")) ? World.WonderParams.StonehengeConversionTurns : World.ProjectParams.ConversionTurnsNeeded;
}

float GetCostAmount(const FXWWorld& World, FCivilizationHandle Civ, const FProjectDef& Def)
{
	// 占星台（9-c 重写）：文明6 神谕让招募伟人便宜 25%，本作换成秘藏神启便宜 25%
	if (Def.Id == TEXT("HiddenOracle") && XWWonder::CivHas(World, Civ, TEXT("Oracle")))
	{
		return Def.CostAmount * World.WonderParams.OracleProjectCostMultiplier;
	}
	return Def.CostAmount;
}

int32 TickConversion(FXWWorld& World)
{
	int32 Converted = 0;

	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);

	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { continue; }

		const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
		if (!Civ || !Civ->PrimaryGod.IsSet()) { continue; }
		if (!XWProgress::IsUnlocked(EUnlockType::Other, TEXT("ConvertFaithless"),
			Civ->Progress, World.GetTrees()))
		{
			continue;
		}

		const FDistrictHandle HolySite = FindDistrictOf(World, CityHandle, EDistrictType::HolySite);
		const FDistrict* District = World.GetDistricts().Find(HolySite);
		if (!District) { continue; }

		for (FPersonHandle Specialist : District->Specialists)   // 名单序 —— 确定性
		{
			FPerson* Person = World.GetEntities().FindPerson(Specialist);
			if (!Person || Person->BelievedGod.IsSet()) { continue; }

			const int32 Needed = GetConversionTurnsNeeded(World, City->Civilization);
			if (++Person->ConversionTurns < Needed) { continue; }

			XWStances::SetBelief(World, Specialist, Civ->PrimaryGod, TEXT("Converted"));   // 立场入口（重做落地 1c）
			Person->ConversionTurns = 0;
			++Converted;

			const FGod* God = World.GetGods().Find(Civ->PrimaryGod);
			UE_LOG(LogTemp, Log, TEXT("[XW] %s served %d turns as a specialist at the altar and converted to %s."),
				*Person->Name, Needed, God ? *God->Name : TEXT("?"));
		}
	}

	return Converted;
}

} // namespace XWProject

// 登记给星位图的跨表校验（解耦 J5）：星位图不回头调区域项目
namespace
{
	bool ProjectExistsForProgress(FName Id) { return XWProject::Find(Id) != nullptr; }

	FXWUnlockTargetRegistrar GProjectUnlockTarget(EUnlockType::Project, &ProjectExistsForProgress);
}
