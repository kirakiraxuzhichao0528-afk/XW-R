// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/SXWCityPanel.h"
#include "UI/XWLens.h"
#include "World/ProtagonistAbilities.h"
#include "World/ProtagonistTruth.h"

#include "UI/XWStyle.h"
#include "UI/XWWidgets.h"

#include "Entity/BuildingTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/CityRegistry.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/DistrictTypes.h"
#include "World/CityGrowth.h"
#include "World/DistrictAdjacency.h"
#include "World/Family.h"
#include "World/AppeasementTypes.h"
#include "World/EquipmentTypes.h"
#include "World/ItemTypes.h"
#include "World/Items.h"
#include "World/Rules.h"
#include "World/Treasure.h"
#include "World/WorldMap.h"
#include "World/BattleZones.h"
#include "World/CityDefense.h"
#include "World/Combat.h"
#include "World/Equipping.h"
#include "World/Missionary.h"
#include "Entity/GodRegistry.h"
#include "World/Diplomacy.h"
#include "World/Loyalty.h"
#include "World/DoctrineSites.h"
#include "World/Serenity.h"
#include "World/NeutralSkillPool.h"
#include "World/ProjectTypes.h"
#include "World/Projects.h"
#include "Entity/PersonTypes.h"
#include "Entity/SequenceTable.h"
#include "World/Improving.h"
#include "World/Observation.h"
#include "World/ProductionQueue.h"
#include "World/Wonders.h"
#include "World/Church.h"
#include "World/Sequence.h"
#include "World/Modifiers.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

#include "Widgets/Layout/SBorder.h"
#include "Core/XWText.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"


namespace
{
	/** 固定分组：Id 给代码比较、开发转储用，标题从文字表取（CityPanel.Group.<Id>） */
	void SetGroup(FXWCityPanelEntry& E, const TCHAR* Id)
	{
		E.GroupId = Id;
		E.Group = XWText::Str(*(FString(TEXT("CityPanel.Group.")) + Id));
	}
}

FString FXWCityPanelData::EntrySignature() const
{
	FString S = City.ToString();
	for (const FXWCityPanelEntry& E : Entries) { S += FString::Printf(TEXT("|%s:%s:%d:%s"), *E.Group, *E.Label, E.bEnabled ? 1 : 0, *E.Reason); }
	for (const FString& N : Notes) { S += TEXT("|") + N; }
	return S;
}

// ---------------------------------------------------------------------------
// 现算面板
// ---------------------------------------------------------------------------

void XWCityPanel::Build(const FXWWorld& World, FCityHandle Handle, FCivilizationHandle Viewer, FXWCityPanelData& Out, FItemHandle LibraryOpen)
{
	Out = FXWCityPanelData();
	const FCity* City = World.GetCities().Find(Handle);
	if (!City || !Viewer.IsSet() || City->Civilization != Viewer) { return; }   // 别国城不出面板（用户 2026-10-09 定甲）
	const FCityObservation Obs = XWObserve::ObserveCity(World, Handle);
	Out.bValid = true;
	Out.City = Handle;
	Out.Name = City->Name;
	Out.Population = Obs.Population;
	Out.bCapital = City->bIsCapital;
	for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y)
	{
		Out.Yields += FString::Printf(TEXT("%s%s %.0f"), Out.Yields.IsEmpty() ? TEXT("") : TEXT(" · "), GetYieldName((EYieldType)Y), Obs.Yields.Get((EYieldType)Y));
	}
	const float Production = Obs.Yields.Get(EYieldType::Production);

	// 长人：余粮 = 食物 − 人口 × 每人吃的，有余粮再乘住房倍率（安宁度、忠诚度的倍率不算，所以写「约」）
	float Surplus = Obs.Yields.Get(EYieldType::Food) - Obs.Population * World.GrowthParams.FoodPerCitizen;
	if (Surplus > 0.0f) { Surplus *= XWCityGrowth::GetHousingGrowthMultiplier(Obs.Population, Obs.Housing, World.GrowthParams); }
	Out.Growth = XWText::Fmt(TEXT("CityPanel.Growth"), TEXT("Food"), XWText::Num(Obs.Food), TEXT("Needed"), XWText::Num(Obs.FoodNeeded), TEXT("Surplus"), XWText::Signed(Surplus, 1));
	Out.Growth += Surplus > 0.0f ? (TEXT(" · ") + XWText::Fmt(TEXT("CityPanel.GrowthTurns"), TEXT("Turns"), XWText::Int(FMath::Max(1, FMath::CeilToInt(FMath::Max(0.0f, Obs.FoodNeeded - Obs.Food) / Surplus)))))
		: Surplus < 0.0f ? (TEXT(" · ") + XWText::Str(TEXT("CityPanel.Starving"))) : (TEXT(" · ") + XWText::Str(TEXT("CityPanel.NoGrowth")));
	Out.Housing = XWText::Fmt(TEXT("CityPanel.Housing"), TEXT("Housing"), XWText::Num(Obs.Housing), TEXT("Population"), XWText::Int(Obs.Population));

	auto TurnsText = [Production](float Remaining)
	{
		return Production > 0.0f ? XWText::Fmt(TEXT("CityPanel.Turns"), TEXT("Turns"), XWText::Int(FMath::Max(1, FMath::CeilToInt(Remaining / Production)))) : XWText::Str(TEXT("CityPanel.NoProduction"));
	};

	// 在建（队首）与撤下
	if (Obs.Queue.Num() > 0)
	{
		const FProductionItem& Item = Obs.Queue[0];
		Out.Current = XWText::Fmt(TEXT("CityPanel.Current"), TEXT("Item"), FText::FromString(Item.Describe()), TEXT("Done"), XWText::Num(Item.AccumulatedProduction), TEXT("Cost"), XWText::Num(Item.ProductionCost), TEXT("Turns"), FText::FromString(TurnsText(Item.GetRemaining())));
		Out.CurrentProgress = Item.ProductionCost > 0.0f ? FMath::Clamp(Item.AccumulatedProduction / Item.ProductionCost, 0.0f, 1.0f) : 0.0f;
		FXWCityPanelEntry& Dequeue = Out.Entries.AddDefaulted_GetRef();
		SetGroup(Dequeue, TEXT("Queue"));
		Dequeue.Label = XWText::Str(TEXT("CityPanel.Dequeue"));
		Dequeue.bHasCommand = true;
		Dequeue.Command.Verb = ECommandVerb::Dequeue;
		Dequeue.Command.Issuer = Obs.Issuer;
		Dequeue.Command.City = Handle;
		Dequeue.Command.Slot = 0;
		const FCommandResult Check = XWCommand::Check(World, Dequeue.Command);
		Dequeue.bEnabled = Check.bOk;
		Dequeue.Reason = Check.bOk ? FString() : Check.Text;
	}
	else { Out.Current = XWText::Str(TEXT("CityPanel.NothingBuilding")); }

	// 可建列表：区域（放置在 A-8b）
	for (const FPlacementParts& Parts : Obs.DistrictSites)
	{
		if (Parts.Tiles.Num() == 0) { continue; }
		const FProductionItem Item = XWProduction::MakeDistrictItem(Parts.DistrictType, Parts.Tiles[0]);
		FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
		SetGroup(E, TEXT("District"));
		E.Label = FString::Printf(TEXT("%s · %.0f · %s"), GetDistrictTypeName(Parts.DistrictType), Item.ProductionCost, *TurnsText(Item.ProductionCost));
		E.bEnabled = true;
		E.bPlace = true;   // 点了进入放置模式（A-8b）
		E.PlaceDistrict = Parts.DistrictType;
		E.PlaceTiles = Parts.Tiles;
		E.Command.Verb = ECommandVerb::EnqueueDistrict;
		E.Command.Issuer = Obs.Issuer;
		E.Command.City = Handle;
		E.Command.Id = FName(GetDistrictTypeId(Parts.DistrictType));
		E.Hint = XWText::Fmt(TEXT("CityPanel.PlaceableTiles"), TEXT("Count"), XWText::Int(Parts.Tiles.Num()));
	}
	// 建筑、修复：直接排
	for (const FXWCommand& C : Obs.Actions)
	{
		if (C.Verb == ECommandVerb::EnqueueBuilding)
		{
			const FBuildingDef* Def = XWBuilding::Find(C.Id);
			const FProductionItem Item = XWProduction::MakeBuildingItem(C.Id, World.GetDistricts().GetDistrictAt(C.Tile));
			const float Saved = XWProduction::GetShelvedProgress(*City, Item);
			FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
			SetGroup(E, TEXT("Building"));
			E.Label = FString::Printf(TEXT("%s · %.0f · %s%s"), Def ? *Def->DisplayName : *C.Id.ToString(), Item.ProductionCost, *TurnsText(Item.ProductionCost - Saved),
				Saved > 0.0f ? *XWText::Fmt(TEXT("CityPanel.Saved"), TEXT("Saved"), XWText::Num(Saved)) : TEXT(""));
			E.bEnabled = true;
			E.bHasCommand = true;
			E.Command = C;
		}
		else if (C.Verb == ECommandVerb::EnqueueRepair)
		{
			const float Cost = XWImprove::GetRepairCost(World, Handle);
			const FHexOffset O = World.GetGrid().ToOffset(C.Tile);
			FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
			SetGroup(E, TEXT("Repair"));
			E.Label = XWText::Fmt(TEXT("CityPanel.Repair"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row), TEXT("Cost"), XWText::Num(Cost), TEXT("Turns"), FText::FromString(TurnsText(Cost)));
			E.bEnabled = true;
			E.bHasCommand = true;
			E.Command = C;
		}
	}
	// 构筑神迹（放置在 A-8b）
	for (const FPlacementParts& Parts : Obs.WonderSites)
	{
		const FWonderDef* Def = XWWonder::Find(Parts.Wonder);
		if (!Def || Parts.Tiles.Num() == 0) { continue; }
		FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
		SetGroup(E, TEXT("Wonder"));
		E.Label = FString::Printf(TEXT("%s · %.0f · %s"), *Def->DisplayName, Def->ProductionCost, *TurnsText(Def->ProductionCost));
		E.bEnabled = true;
		E.bPlace = true;   // 点了进入放置模式（A-8b）
		E.PlaceWonder = Parts.Wonder;
		E.PlaceTiles = Parts.Tiles;
		E.Command.Verb = ECommandVerb::EnqueueWonder;
		E.Command.Issuer = Obs.Issuer;
		E.Command.City = Handle;
		E.Command.Id = Parts.Wonder;
		E.Hint = XWText::Fmt(TEXT("CityPanel.PlaceableTiles"), TEXT("Count"), XWText::Int(Parts.Tiles.Num()));
	}
	// 本途径别的构筑神迹（第 6 步 6e）：建不了的灰着写原因——时代没到、已经建在哪、本城周围没合适的格（附位置要求）、已经在排
	for (const FWonderDef& W : XWWonder::GetAll())
	{
		if (Obs.WonderSites.ContainsByPredicate([&W](const FPlacementParts& P) { return P.Wonder == W.Id; })) { continue; }
		const int32 Tile = XWWonder::FindPlaceableTile(World, Handle, W.Id);
		const EWonderResult Why = XWWonder::CanEnqueue(World, Handle, W.Id, Tile != INDEX_NONE ? Tile : City->CenterTile);
		if (Why == EWonderResult::WrongPathway || Why == EWonderResult::UnknownWonder || Why == EWonderResult::InvalidCity) { continue; }
		FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
		SetGroup(E, TEXT("Wonder"));
		E.Label = FString::Printf(TEXT("%s · %.0f"), *W.DisplayName, W.ProductionCost);
		E.bEnabled = false;
		const FCity* Owner = World.GetCities().Find(XWWonder::GetOwnerCity(World, W.Id));
		E.Reason = Why == EWonderResult::AlreadyBuilt && Owner ? XWText::Fmt(TEXT("CityPanel.WonderBuiltAt"), TEXT("City"), FText::FromString(Owner->Name))
			: Tile == INDEX_NONE && Why != EWonderResult::EraNotReached && Why != EWonderResult::AlreadyBuilt ? XWText::Fmt(TEXT("CityPanel.WonderNoSite"), TEXT("Placement"), FText::FromString(W.PlacementText))
			: FString(XWWonder::GetResultName(Why));
	}
	// 购买页（A-8c）：本城每个区域上的建筑 + 队列里排着的构筑神迹，× 购买域里的货币；买得起的亮，买不起的灰着写差多少（用户定甲），
	// 别的原因（已建、缺前置）不列。价格同指令层：建筑按整项，排着的构筑神迹按剩余
	{
		const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
		Out.Treasury = Civ ? XWText::Fmt(TEXT("CityPanel.Treasury"), TEXT("Gold"), XWText::Num(Civ->GetTreasury(EYieldType::Gold)), TEXT("Faith"), XWText::Num(Civ->GetTreasury(EYieldType::Faith))) : FString();
		struct FBuyRef { FName Id; int32 Tile; FProductionItem Item; FString Name; };
		TArray<FBuyRef> Refs;
		TArray<FDistrictHandle> Districts;
		World.GetDistricts().GetDistrictsOf(Handle, Districts);
		for (FDistrictHandle DH : Districts)
		{
			const FDistrict* D = World.GetDistricts().Find(DH);
			if (!D) { continue; }
			for (const FBuildingDef& Def : XWBuilding::GetAll())
			{
				if (Def.RequiredDistrict == D->Type) { Refs.Add({ Def.Id, D->TileIndex, XWProduction::MakeBuildingItem(Def.Id, DH), Def.DisplayName }); }
			}
		}
		for (const FProductionItem& Q : City->ProductionQueue)
		{
			if (Q.Type != EProductionItemType::Wonder) { continue; }
			const FWonderDef* Def = XWWonder::Find(Q.BuildingId);
			Refs.Add({ Q.BuildingId, Q.TargetTile, Q, Def ? Def->DisplayName : Q.BuildingId.ToString() });
		}
		for (const EPurchaseCurrency Currency : { EPurchaseCurrency::Gold, EPurchaseCurrency::Faith })
		{
			for (const FBuyRef& R : Refs)
			{
				if (!XWProduction::IsPurchasableWith(R.Item, Currency)) { continue; }
				FXWCommand C;
				C.Verb = ECommandVerb::Purchase;
				C.Issuer = Obs.Issuer;
				C.City = Handle;
				C.Id = R.Id;
				C.Tile = R.Tile;
				C.Slot = (int32)Currency;
				const FCommandResult Check = XWCommand::Check(World, C);
				if (!Check.bOk && Check.Code != TEXT("NotEnoughCurrency")) { continue; }
				const float Price = XWProduction::GetPurchasePrice(R.Item, Currency, World.DistrictParams);
				const EYieldType Yield = Currency == EPurchaseCurrency::Gold ? EYieldType::Gold : EYieldType::Faith;
				FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
				E.Page = 1;
				E.GroupId = FString(TEXT("Buy.")) + GetYieldId(Yield);
				E.Group = GetYieldName(Yield);
				E.Label = FString::Printf(TEXT("%s · %s %.0f"), *R.Name, GetYieldName(Yield), Price);
				E.bEnabled = Check.bOk;
				E.Reason = Check.bOk ? FString() : XWText::Fmt(TEXT("CityPanel.Short"), TEXT("Amount"), XWText::Num(Price - (Civ ? Civ->GetTreasury(Yield) : 0.0f)), TEXT("Yield"), FText::FromString(GetYieldName(Yield)));
				E.bHasCommand = true;
				E.Command = C;
			}
		}
	}

	// 项目（A-8d，产出页）：正在挂的可以停；可以挂的挂；打造要配单，灰着（用户定甲）
	{
		for (const FActiveProject& A : City->Projects)
		{
			const FProjectDef* Def = XWProject::Find(A.ProjectId);
			if (!Def) { continue; }
			FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
			SetGroup(E, TEXT("Project"));
			E.Label = Def->Kind == EProjectKind::Continuous
				? XWText::Fmt(TEXT("CityPanel.StopContinuous"), TEXT("Project"), FText::FromString(Def->DisplayName),
					TEXT("CostYield"), FText::FromString(Def->CostYield == EYieldType::Num ? TEXT("—") : GetYieldName(Def->CostYield)), TEXT("Cost"), XWText::Num(XWProject::GetCostAmount(World, City->Civilization, *Def)),
					TEXT("GainYield"), FText::FromString(Def->GainYield == EYieldType::Num ? TEXT("—") : GetYieldName(Def->GainYield)), TEXT("Gain"), XWText::Num(Def->GainAmount))
				: XWText::Fmt(TEXT("CityPanel.StopTimed"), TEXT("Project"), FText::FromString(Def->DisplayName),
					TEXT("Target"), FText::FromString(XWEquipment::Find(A.Target) ? TEXT(" ") + XWEquipment::Find(A.Target)->Name : FString()), TEXT("Done"), XWText::Int(A.TurnsDone), TEXT("Turns"), XWText::Int(Def->Turns));   // 打造写打的是哪件（E-7f）
			E.bHasCommand = true;
			E.Command.Verb = ECommandVerb::StopProject;
			E.Command.Issuer = Obs.Issuer;
			E.Command.City = Handle;
			E.Command.Id = A.ProjectId;
			const FCommandResult Check = XWCommand::Check(World, E.Command);
			E.bEnabled = Check.bOk;
			E.Reason = Check.bOk ? FString() : Check.Text;
		}
		for (const FProjectDef& Def : XWProject::GetAll())
		{
			if (City->Projects.ContainsByPredicate([&Def](const FActiveProject& A) { return A.ProjectId == Def.Id; })) { continue; }
			const bool bCraft = Def.ResultId == FName(TEXT("Equipment"));
			FXWCommand C;
			C.Verb = ECommandVerb::StartProject;
			C.Issuer = Obs.Issuer;
			C.City = Handle;
			C.Id = Def.Id;
			const bool bCan = bCraft ? XWProject::CanStart(World, Handle, Def.Id) == EProjectResult::Ok : XWCommand::Check(World, C).bOk;
			if (!bCan) { continue; }   // 前置不满足的不列
			FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
			SetGroup(E, TEXT("Project"));
			E.Label = Def.Kind == EProjectKind::Continuous ? XWText::Fmt(TEXT("CityPanel.StartContinuous"), TEXT("Project"), FText::FromString(Def.DisplayName)) : XWText::Fmt(TEXT("CityPanel.StartTimed"), TEXT("Project"), FText::FromString(Def.DisplayName), TEXT("More"), FText::FromString(bCraft ? TEXT("…") : TEXT("")), TEXT("Turns"), XWText::Int(Def.Turns));
			E.bEnabled = true;
			E.bCraft = bCraft;   // 打造：点了打开打造弹窗选单子（E-7f）
			E.bHasCommand = !bCraft;
			E.Command = C;
		}
		// 术式研究挂着：列图纸队列（没解开的，排在第一的先解开），可「提前」（用户定乙）
		const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
		const bool bResearching = City->Projects.ContainsByPredicate([](const FActiveProject& A) { return A.ProjectId == FName(TEXT("SkillResearch")); });
		if (Civ && bResearching)
		{
			const FPersonHandle King = World.GetKingOf(City->Civilization);
			bool bFirst = true;
			for (const FSkillBlueprint& B : Civ->SkillBlueprints)
			{
				if (B.bUnlocked) { continue; }
				const FNeutralSkillDef* Skill = XWNeutralSkills::FindAny(B.Skill);
				const FString Name = Skill ? Skill->Name : B.Skill.ToString();
				FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
				SetGroup(E, TEXT("Blueprints"));
				E.Label = bFirst ? XWText::Fmt(TEXT("CityPanel.BlueprintCurrent"), TEXT("Skill"), FText::FromString(Name)) : XWText::Fmt(TEXT("CityPanel.BlueprintFirst"), TEXT("Skill"), FText::FromString(Name));
				E.bHasCommand = true;
				E.Command.Verb = ECommandVerb::PrioritizeBlueprint;
				E.Command.Issuer = King;
				E.Command.Id = B.Skill;
				E.bEnabled = !bFirst;
				E.Reason = bFirst ? XWText::Str(TEXT("CityPanel.AlreadyFirst")) : FString();
				bFirst = false;
			}
		}
	}

	// 信仰构成（E-1）：人页最上面一行，只读
	{
		FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
		E.Page = 2;
		SetGroup(E, TEXT("Faith"));
		E.Label = XWLens::DescribeCityFaith(World, Handle);
		E.bEnabled = false;
	}

	// 饿肚子（B-d）：选一个人饿死（王不在候选里），先确认
	if (City->bStarving)
	{
		for (const FObservedCitizen& Cz : Obs.Citizens)
		{
			FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
			E.Page = 2;
			SetGroup(E, TEXT("Starve"));
			E.Label = XWText::Fmt(TEXT("CityPanel.StarveRow"), TEXT("Name"), FText::FromString(XWFamily::GetDisplayName(World, Cz.Handle)), TEXT("Rank"), FText::FromString(GetSequenceRankName(Cz.Rank)), TEXT("Divinity"), XWText::Num(Cz.Divinity));
			E.bHasCommand = true;
			E.Command.Verb = ECommandVerb::Starve;
			E.Command.Issuer = Obs.Issuer;
			E.Command.City = Handle;
			E.Command.Target = Cz.Handle;
			E.Confirm = XWText::Fmt(TEXT("CityPanel.StarveConfirm"), TEXT("Name"), FText::FromString(XWFamily::GetDisplayName(World, Cz.Handle)));
			const FCommandResult Check = XWCommand::Check(World, E.Command);
			E.bEnabled = Check.bOk;
			E.Reason = Check.bOk ? FString() : Check.Text;
		}
	}

	// 门之钥的能力（阶段三验收补）：主角在这座城里时，人物面板选不到他，能力从这里用
	if (const FPersonHandle Hero = XWProtagonist::FindProtagonist(World); Hero.IsSet() && City->Citizens.Contains(Hero))
	{
		for (const FProtagonistAbilityDef& A : XWProtagonist::GetAbilities())
		{
			if (A.Kind != EAbilityKind::Active || !A.Step.IsEmpty()) { continue; }
			const FString Why = XWProtagonist::GetNotReadyReason(World, A.Id);
			auto Add = [&](const FString& Label, FName Question)
			{
				FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
				E.Page = 2;
				SetGroup(E, TEXT("Abilities"));
				E.Label = Label;
				E.Ability = A.Id;
				E.Question = Question;
				E.bEnabled = Why.IsEmpty();
				E.Reason = Why;
			};
			if (A.Id == TEXT("Ability.Truth"))
			{
				for (const FTruthQuestionDef& Q : XWTruth::GetQuestions()) { Add(XWText::Fmt(TEXT("CityPanel.TruthQuestion"), TEXT("Question"), FText::FromString(Q.Question)), Q.Id); }
			}
			else { Add(A.GetFullName(), NAME_None); }
		}
	}

	// 请亚当孕育（C-4）：首都才有，开局那一个生过之后
	if (City->bIsCapital && World.AdamChildrenBorn > 0)
	{
		FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
		E.Page = 2;
		SetGroup(E, TEXT("Adam"));
		E.Label = XWText::Fmt(TEXT("CityPanel.AdamOffer"), TEXT("Count"), XWText::Int(World.AdamOffers));
		E.bAdamPicker = true;
		E.bEnabled = World.AdamOffers > 0;
		E.Reason = E.bEnabled ? FString() : XWText::Str(TEXT("CityPanel.AdamUnavailable"));
	}

	// 人（A-8d）：城里每人一行；「出城」选一格出去（这一步只做出城，用户定甲）
	{
		const FPersonHandle King = World.GetKingOf(City->Civilization);
		TArray<int32> Around;
		World.GetGrid().GetNeighbors(City->CenterTile, Around);
		Around.Sort();
		TArray<FDistrictHandle> SpecialistDistricts;   // 有专家位的区域（E-7b）：没有专家位的不列，免得一排灰按钮
		{
			TArray<FDistrictHandle> All;
			World.GetDistricts().GetDistrictsOf(Handle, All);
			for (FDistrictHandle DH : All) { if (World.GetDistricts().GetSpecialistSlots(DH) > 0) { SpecialistDistricts.Add(DH); } }
		}
		for (const FObservedCitizen& Cz : Obs.Citizens)
		{
			FString Doing = XWText::Str(TEXT("CityPanel.Idle"));
			if (Cz.SpecialistAt.IsSet())
			{
				const FDistrict* D = World.GetDistricts().Find(Cz.SpecialistAt);
				Doing = XWText::Fmt(TEXT("CityPanel.SpecialistAt"), TEXT("District"), FText::FromString(D ? FString(GetDistrictTypeName(D->Type)) : XWText::Str(TEXT("CityPanel.Group.District"))));
			}
			else if (Cz.WorkTile != INDEX_NONE)
			{
				const FHexOffset O = World.GetGrid().ToOffset(Cz.WorkTile);
				Doing = XWText::Fmt(TEXT("CityPanel.Working"), TEXT("Col"), XWText::Int(O.Col), TEXT("Row"), XWText::Int(O.Row));
			}
			const FPerson* CzP = World.GetEntities().FindPerson(Cz.Handle);
			{
				FXWCityPanelEntry& View = Out.Entries.AddDefaulted_GetRef();   // 点名字：选中他、打开人物面板（E-6a）
				View.Page = 2;
				SetGroup(View, TEXT("Citizens"));
				View.Label = XWText::Fmt(TEXT("CityPanel.CitizenRow"), TEXT("Name"), FText::FromString(XWFamily::GetDisplayName(World, Cz.Handle)), TEXT("Tag"), FText::FromString(CzP && CzP->bProtagonist ? XWText::Str(TEXT("CityPanel.TagProtagonist")) : CzP && CzP->bAdamChild ? XWText::Str(TEXT("CityPanel.TagAdamChild")) : FString()),
					TEXT("Rank"), FText::FromString(GetSequenceRankName(Cz.Rank)), TEXT("Divinity"), XWText::Num(Cz.Divinity), TEXT("Doing"), FText::FromString(Doing));
				View.ViewPerson = Cz.Handle;
				View.bEnabled = true;
			}
			FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
			E.Page = 2;
			SetGroup(E, TEXT("Citizens"));
			E.Label = XWText::Fmt(TEXT("CityPanel.Leave"), TEXT("Name"), FText::FromString(Cz.Name));
			E.Command.Verb = ECommandVerb::LeaveCity;
			E.Command.Issuer = Cz.Handle;
			const FCommandResult Check = XWCommand::Check(World, E.Command);
			E.bEnabled = Check.bOk;
			E.Reason = Check.bOk ? FString() : Check.Text;
			E.bPlace = true;
			E.bLeave = true;
			for (int32 T : Around)
			{
				int32 Got = INDEX_NONE;
				if (World.CanLeaveCity(Cz.Handle, T, &Got) == ECityPassResult::Ok && Got == T) { E.PlaceTiles.Add(T); }
			}
			if (E.bEnabled && E.PlaceTiles.Num() == 0) { E.bEnabled = false; E.Reason = XWText::Str(TEXT("CityPanel.NoStandTile")); }

			// 当专家 / 离岗（E-7b）：亮灰取指令层的检查
			auto AddPost = [&](const FString& Label, FXWCommand Command)
			{
				FXWCityPanelEntry& Post = Out.Entries.AddDefaulted_GetRef();
				Post.Page = 2;
				SetGroup(Post, TEXT("Citizens"));
				Post.Label = Label;
				Post.bHasCommand = true;
				Post.Command = MoveTemp(Command);
				const FCommandResult PostCheck = XWCommand::Check(World, Post.Command);
				Post.bEnabled = PostCheck.bOk;
				Post.Reason = PostCheck.bOk ? FString() : PostCheck.Text;
			};
			for (FDistrictHandle DH : SpecialistDistricts)
			{
				const FDistrict* D = World.GetDistricts().Find(DH);
				if (!D || DH == Cz.SpecialistAt) { continue; }
				FXWCommand C;
				C.Verb = ECommandVerb::Specialist;
				C.Issuer = Cz.Handle;
				C.City = Handle;
				C.Tile = D->TileIndex;
				AddPost(XWText::Fmt(TEXT("CityPanel.PostSpecialist"), TEXT("Name"), FText::FromString(Cz.Name), TEXT("District"), FText::FromString(GetDistrictTypeName(D->Type))), C);
			}
			if (Cz.SpecialistAt.IsSet())
			{
				FXWCommand C;
				C.Verb = ECommandVerb::LeaveSpecialist;
				C.Issuer = Cz.Handle;
				AddPost(XWText::Fmt(TEXT("CityPanel.LeavePost"), TEXT("Name"), FText::FromString(Cz.Name)), C);
			}

			// 耕…（E-7e）：进选格模式，能耕的格（指令层检查过的，有人在耕的也算——两人对调）亮起
			{
				FXWCityPanelEntry& Work = Out.Entries.AddDefaulted_GetRef();
				Work.Page = 2;
				SetGroup(Work, TEXT("Citizens"));
				Work.Label = XWText::Fmt(TEXT("CityPanel.Work"), TEXT("Name"), FText::FromString(Cz.Name));
				Work.Command.Verb = ECommandVerb::WorkTile;
				Work.Command.Issuer = Cz.Handle;
				Work.bPlace = true;
				Work.bWork = true;
				const FCommandResult First = XWCommand::Check(World, Work.Command);   // 不带格：人这一头的原因（在当专家、罢工）先出来
				if (!First.bOk && First.Code != TEXT("CannotWork")) { Work.bEnabled = false; Work.Reason = First.Text; }
				else
				{
					TArray<int32> Workable;
					World.GetCities().GetWorkableTiles(Handle, World.GetGrid(), World.CityParams, Workable);
					Workable.Sort();
					for (int32 T : Workable)
					{
						FXWCommand C = Work.Command;
						C.Tile = T;
						if (XWCommand::Check(World, C).bOk) { Work.PlaceTiles.Add(T); }
					}
					Work.bEnabled = Work.PlaceTiles.Num() > 0;
					Work.Reason = Work.bEnabled ? FString() : XWText::Str(TEXT("CityPanel.NoWorkTile"));
				}
			}

			// 门·万界之门·咫尺天涯（C-1g）：把城里的人直接传到主角去过或看得见的格
			const FPersonHandle Hero = XWProtagonist::FindProtagonist(World);
			if (Hero.IsSet() && Cz.Handle != Hero)
			{
				FXWCityPanelEntry& G = Out.Entries.AddDefaulted_GetRef();
				G.Page = 2;
				SetGroup(G, TEXT("Teleport"));
				G.Label = XWText::Fmt(TEXT("CityPanel.Teleport"), TEXT("Name"), FText::FromString(Cz.Name));
				G.bHasCommand = true;
				G.bPlace = true;
				G.Ability = TEXT("Ability.Gate");
				G.Command.Verb = ECommandVerb::UseAbility;
				G.Command.Issuer = Hero;
				G.Command.Id = TEXT("Ability.Gate");
				G.Command.Target = Cz.Handle;
				G.Reason = XWProtagonist::GetNotReadyReason(World, G.Command.Id);
				G.bEnabled = G.Reason.IsEmpty();
				if (G.bEnabled) { XWProtagonist::GetGateDestinations(World, Cz.Handle, G.PlaceTiles); }
				if (G.bEnabled && G.PlaceTiles.Num() == 0) { G.bEnabled = false; G.Reason = XWText::Str(TEXT("CityPanel.NoLandTile")); }
			}
		}
	}

	// 城防（A-8e）：状态几行；出手（瞄准）、空过；信仰动荡杀光（先确认；犹格不能迁徙，B-b）
	{
		const FPersonHandle Defender = XWCityDefense::GetDefender(World, Handle);
		const FPersonHandle Shooter = XWCityDefense::GetShooter(World, Handle);
		const FPerson* Def = World.GetEntities().FindPerson(Defender);
		const FPerson* Sho = World.GetEntities().FindPerson(Shooter);
		Out.Defense.Add(Obs.bWalls ? XWText::Fmt(TEXT("CityPanel.Walls"), TEXT("Percent"), XWText::Num(XWCityDefense::GetWallReduction(World, Handle) * 100.0f)) : XWText::Str(TEXT("CityPanel.NoWalls")));
		// 守军候选全列（E-7d）：挨打按有效耐力 + 智力、出手按有效力量 + 智力从高到低（同分按候选序）；标记以规则选出的那个人为准
		TArray<FPersonHandle> Candidates;
		XWCityDefense::GetCandidates(World, Handle, Candidates);
		auto Ranked = [&World, &Candidates](EAttribute A, EAttribute B)
		{
			TArray<FPersonHandle> Sorted = Candidates;
			Sorted.StableSort([&World, A, B](const FPersonHandle& X, const FPersonHandle& Y)
			{
				const FPerson* PX = World.GetEntities().FindPerson(X);
				const FPerson* PY = World.GetEntities().FindPerson(Y);
				return PX && PY && PX->GetEffectiveAttribute(A) + PX->GetEffectiveAttribute(B) > PY->GetEffectiveAttribute(A) + PY->GetEffectiveAttribute(B);
			});
			return Sorted;
		};
		if (Candidates.Num() == 0) { Out.Defense.Add(XWText::Str(TEXT("CityPanel.NoDefenders"))); }
		else
		{
			Out.Defense.Add(XWText::Str(TEXT("CityPanel.DefendersHeader")));
			for (FPersonHandle H : Ranked(EAttribute::Endurance, EAttribute::Intelligence))
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				Out.Defense.Add(TEXT("  ") + XWText::Fmt(TEXT("CityPanel.DefenderRow"), TEXT("Name"), FText::FromString(P->Name), TEXT("Value"), XWText::Num(P->GetEffectiveAttribute(EAttribute::Endurance) + P->GetEffectiveAttribute(EAttribute::Intelligence)),
					TEXT("Divinity"), XWText::Num(XWCombat::GetHealth(*P, World.CombatParams)), TEXT("Tag"), FText::FromString(H == Defender ? XWText::Str(TEXT("CityPanel.TagNextHit")) : FString())));
			}
			Out.Defense.Add(Obs.bWalls ? XWText::Str(TEXT("CityPanel.ShootersHeader")) : XWText::Str(TEXT("CityPanel.ShootersHeaderNoWalls")));
			for (FPersonHandle H : Ranked(EAttribute::Strength, EAttribute::Intelligence))
			{
				const FPerson* P = World.GetEntities().FindPerson(H);
				Out.Defense.Add(TEXT("  ") + XWText::Fmt(TEXT("CityPanel.ShooterRow"), TEXT("Name"), FText::FromString(P->Name), TEXT("Value"), XWText::Num(P->GetEffectiveAttribute(EAttribute::Strength) + P->GetEffectiveAttribute(EAttribute::Intelligence)),
					TEXT("Range"), XWText::Int(XWEquip::GetWeaponRange(World, H)), TEXT("Tag"), FText::FromString(H == Shooter && Obs.bWalls ? XWText::Str(TEXT("CityPanel.TagShooting")) : FString())));
			}
		}
		const bool bTurn = World.BattleZones.ContainsByPredicate([Handle](const FBattleZone& Z) { return Z.CityAt(Z.Cursor) == Handle; });
		const bool bEngaged = XWCityDefense::IsEngaged(World, Handle);
		const bool bSurrounded = XWCityDefense::IsSurrounded(World, Handle);
		Out.Defense.Add(XWText::Str(bEngaged ? TEXT("CityPanel.Engaged") : TEXT("CityPanel.NotEngaged")) + (bSurrounded ? TEXT(" · ") + XWText::Str(TEXT("CityPanel.Surrounded")) : FString()) + (bTurn ? TEXT(" · ") + XWText::Str(TEXT("CityPanel.CityTurn")) : FString()));
		Out.Defense.Add(bSurrounded ? XWText::Str(TEXT("CityPanel.RecoverSurrounded"))
			: bEngaged ? XWText::Fmt(TEXT("CityPanel.RecoverEngaged"), TEXT("Amount"), XWText::Num(XWCombat::GetCityEngagedRecovery(World, Handle)))
			: XWText::Str(TEXT("CityPanel.RecoverNormal")));
		{
			TSet<int32> EnemyTiles;   // 城周围一格站着的敌人（能站人的格全被站满才算被围，以上面的判断为准）
			World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& O)
			{
				if (O.IsOnMap() && O.IsStanding() && World.GetGrid().GetDistance(O.TileIndex, City->CenterTile) == 1 && XWCityDefense::IsHostileTo(World, H, Handle)) { EnemyTiles.Add(O.TileIndex); }
			});
			Out.Defense.Add(XWText::Fmt(TEXT("CityPanel.EnemyTiles"), TEXT("Count"), XWText::Int(EnemyTiles.Num())));
		}

		// 出手：射程里站着的敌人，指令层检查过的才算目标
		FXWCityPanelEntry& Aim = Out.Entries.AddDefaulted_GetRef();
		Aim.Page = 3;
		SetGroup(Aim, TEXT("Strike"));
		Aim.Label = XWText::Str(TEXT("CityPanel.AimLabel"));
		Aim.bAim = true;
		Aim.bPlace = true;
		Aim.Command.Verb = ECommandVerb::CityAttack;
		Aim.Command.Issuer = Obs.Issuer;
		Aim.Command.City = Handle;
		FString FirstWhy;
		if (Sho)
		{
			const int32 Range = XWEquip::GetWeaponRange(World, Shooter);
			World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& O)
			{
				if (!O.IsOnMap() || !O.IsStanding() || World.GetGrid().GetDistance(O.TileIndex, City->CenterTile) > Range || Aim.PlaceTiles.Contains(O.TileIndex)) { return; }
				FXWCommand C = Aim.Command;
				C.Tile = O.TileIndex;
				const FCommandResult Check = XWCommand::Check(World, C);
				if (Check.bOk) { Aim.PlaceTiles.Add(O.TileIndex); }
				else if (FirstWhy.IsEmpty() && O.Civilization != City->Civilization) { FirstWhy = Check.Text; }
			});
			Aim.PlaceTiles.Sort();
		}
		Aim.bEnabled = Aim.PlaceTiles.Num() > 0;
		Aim.Reason = Aim.bEnabled ? FString() : !Obs.bWalls ? XWText::Str(TEXT("CityPanel.NoWallsShort")) : !Sho ? XWText::Str(TEXT("CityPanel.NoShooter")) : !FirstWhy.IsEmpty() ? FirstWhy : XWText::Str(TEXT("CityPanel.NoTargetInRange"));

		if (bTurn)
		{
			FXWCityPanelEntry& Pass = Out.Entries.AddDefaulted_GetRef();
			Pass.Page = 3;
			SetGroup(Pass, TEXT("Strike"));
			Pass.Label = XWText::Str(TEXT("CityPanel.PassLabel"));
			Pass.bHasCommand = true;
			Pass.Command.Verb = ECommandVerb::CityPass;
			Pass.Command.Issuer = Obs.Issuer;
			Pass.Command.City = Handle;
			const FCommandResult Check = XWCommand::Check(World, Pass.Command);
			Pass.bEnabled = Check.bOk;
			Pass.Reason = Check.bOk ? FString() : Check.Text;
		}

		if (City->UnrestTurn != INDEX_NONE)
		{
			const FGod* God = World.GetGods().Find(City->UnrestGod);
			Out.Defense.Add(XWText::Fmt(TEXT("CityPanel.Unrest"),
				TEXT("God"), FText::FromString(God ? God->Name : FString(TEXT("?"))), TEXT("Turn"), XWText::Int(World.GetCurrentTurn() - City->UnrestTurn + 1), TEXT("Multiplier"), XWText::Num(World.FaithParams.YogUnrestYieldMultiplier, 1), TEXT("Identity"), XWText::Num(World.FaithParams.YogUnrestIdentityPerYear)));
			FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();   // 犹格没有迁徙（迁徙等于交出唯一的城，B-b）
			E.Page = 3;
			SetGroup(E, TEXT("Unrest"));
			E.Label = XWText::Str(TEXT("CityPanel.PurgeLabel"));
			E.bHasCommand = true;
			E.Command.Verb = ECommandVerb::Purge;
			E.Command.Issuer = Obs.Issuer;
			E.Command.City = Handle;
			E.Confirm = XWText::Str(TEXT("CityPanel.PurgeConfirm"));
			const FCommandResult Check = XWCommand::Check(World, E.Command);
			E.bEnabled = Check.bOk;
			E.Reason = Check.bOk ? FString() : Check.Text;

			FXWCityPanelEntry& Wait = Out.Entries.AddDefaulted_GetRef();   // 先拖着 = 先不管（B-d）
			Wait.Page = 3;
			SetGroup(Wait, TEXT("Unrest"));
			Wait.Label = XWText::Str(TEXT("CityPanel.PutOffLabel"));
			Wait.bHasCommand = true;
			Wait.Command.Verb = ECommandVerb::PutOff;
			Wait.Command.Issuer = Obs.Issuer;
			Wait.Command.Id = FName(*FString::Printf(TEXT("FaithUnrest|%s|%d"), *Handle.ToString(), City->UnrestTurn));
			const FCommandResult WaitCheck = XWCommand::Check(World, Wait.Command);
			Wait.bEnabled = WaitCheck.bOk;
			Wait.Reason = WaitCheck.bOk ? FString() : XWText::Str(TEXT("CityPanel.AlreadyPutOff"));
		}
	}

	// 区域页（E-7a）：每个区域一块（市中心在前）——格与「看位置」、相邻加成与明细、建筑（已建 / 在建 / 能排）、专家位；本城的构筑神迹另列
	{
		TArray<FDistrictHandle> Districts;
		World.GetDistricts().GetDistrictsOf(Handle, Districts);
		Districts.StableSort([&World](const FDistrictHandle& A, const FDistrictHandle& B)
		{
			const FDistrict* DA = World.GetDistricts().Find(A);
			const FDistrict* DB = World.GetDistricts().Find(B);
			return DA && DB && DA->Type == EDistrictType::CityCenter && DB->Type != EDistrictType::CityCenter;
		});
		FString GroupId;   // 区域页的分组 Id：District.<区域 Id>、Wonder
		auto Info = [&Out, &GroupId](const FString& Group, const FString& Label)
		{
			FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
			E.Page = 4;
			E.Group = Group;
			E.GroupId = GroupId;
			E.Label = Label;
			E.bInfo = true;
			E.bEnabled = true;
		};
		auto Look = [&Out, &GroupId](const FString& Group, const FString& Label, int32 Tile)
		{
			FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
			E.Page = 4;
			E.Group = Group;
			E.GroupId = GroupId;
			E.Label = Label;
			E.FocusTile = Tile;
			E.bEnabled = true;
		};
		for (FDistrictHandle DH : Districts)
		{
			const FDistrict* D = World.GetDistricts().Find(DH);
			if (!D) { continue; }
			const FHexOffset O = World.GetGrid().ToOffset(D->TileIndex);
			GroupId = FString(TEXT("District.")) + GetDistrictTypeId(D->Type);
			const FString Group = FString::Printf(TEXT("%s · [%d, %d]%s"), GetDistrictTypeName(D->Type), O.Col, O.Row,
				D->IsUniqueDistrict() ? *(TEXT(" · ") + XWText::Fmt(TEXT("CityPanel.Pathway"), TEXT("Pathway"), FText::FromString(D->Pathway.ToString()))) : TEXT(""));
			Look(Group, XWText::Str(TEXT("CityPanel.Locate")), D->TileIndex);
			if (D->Type != EDistrictType::CityCenter)   // 相邻加成：与放置时的悬停卡同一套算法、同一种写法
			{
				TArray<FAdjacencyBreakdownEntry> Breakdown;
				const FYields Y = XWAdjacency::Compute(*D, World.GetMap(), World.GetGrid(), World.GetDistricts(), &Breakdown);
				FString Sum;
				for (int32 I = 0; I < (int32)EYieldType::Num; ++I)
				{
					if (Y.Get((EYieldType)I) != 0.0f) { Sum += FString::Printf(TEXT("%s%s %+.0f"), Sum.IsEmpty() ? TEXT("") : TEXT(" · "), GetYieldName((EYieldType)I), Y.Get((EYieldType)I)); }
				}
				Info(Group, Sum.IsEmpty() ? XWText::Str(TEXT("CityPanel.AdjacencyNone")) : XWText::Fmt(TEXT("CityPanel.Adjacency"), TEXT("Bonus"), FText::FromString(Sum)));
				for (const FAdjacencyBreakdownEntry& B : Breakdown)
				{
					if (B.Amount != 0.0f) { Info(Group, FString::Printf(TEXT("  %s × %d → %s %+.1f"), GetAdjacencySourceName(B.Source), B.Count, GetYieldName(B.Yield), B.Amount)); }
				}
			}
			TArray<FString> Built;
			for (const FDistrictBuilding& B : D->Buildings)
			{
				const FBuildingDef* Def = XWBuilding::Find(B.Id);
				Built.Add(Def ? Def->DisplayName : B.Id.ToString());
			}
			Info(Group, Built.Num() > 0 ? XWText::Fmt(TEXT("CityPanel.Built"), TEXT("Buildings"), FText::FromString(FString::Join(Built, *XWText::Str(TEXT("Common.ListSep"))))) : XWText::Str(TEXT("CityPanel.BuiltNone")));
			auto IsHere = [D](const FProductionItem& Item)
			{
				const FBuildingDef* Def = Item.Type == EProductionItemType::Building ? XWBuilding::Find(Item.BuildingId) : nullptr;
				return Def && Def->RequiredDistrict == D->Type;   // 每城每种区域一个，按区域种类对
			};
			for (int32 Q = 0; Q < City->ProductionQueue.Num(); ++Q)
			{
				const FProductionItem& Item = City->ProductionQueue[Q];
				if (!IsHere(Item)) { continue; }
				Info(Group, XWText::Fmt(Q == 0 ? TEXT("CityPanel.DistrictBuilding") : TEXT("CityPanel.DistrictQueued"), TEXT("Item"), FText::FromString(Item.Describe()), TEXT("Done"), XWText::Num(Item.AccumulatedProduction), TEXT("Cost"), XWText::Num(Item.ProductionCost)));
			}
			for (const FBuildingDef& Def : XWBuilding::GetAll())   // 能排的：检查过的亮；只差「一次只排一项」的灰着写原因；前置不满足的不列
			{
				if (Def.RequiredDistrict != D->Type || D->HasBuilding(Def.Id)) { continue; }
				if (City->ProductionQueue.ContainsByPredicate([&Def, &IsHere](const FProductionItem& I) { return IsHere(I) && I.BuildingId == Def.Id; })) { continue; }
				FXWCommand C;
				C.Verb = ECommandVerb::EnqueueBuilding;
				C.Issuer = Obs.Issuer;
				C.City = Handle;
				C.Id = Def.Id;
				C.Tile = D->TileIndex;
				const FCommandResult Check = XWCommand::Check(World, C);
				if (!Check.bOk && Check.Code != TEXT("OneAtATime")) { continue; }
				const FProductionItem Item = XWProduction::MakeBuildingItem(Def.Id, DH);
				if (!Check.bOk && XWProduction::CanEnqueue(Handle, Item, World.GetCities(), World.GetDistricts(), World.GetMap(), World.GetGrid(),
					World.DistrictParams, World.GetEntities(), World.GetTrees()) != EProductionResult::Ok) { continue; }   // 指令层先查「一次只排一项」：前置本来就不满足的别灰着冒出来
				const float Saved = XWProduction::GetShelvedProgress(*City, Item);
				FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
				E.Page = 4;
				E.Group = Group;
				E.GroupId = GroupId;
				E.Label = XWText::Fmt(TEXT("CityPanel.QueueBuilding"), TEXT("Building"), FText::FromString(Def.DisplayName), TEXT("Cost"), XWText::Num(Item.ProductionCost), TEXT("Turns"), FText::FromString(TurnsText(Item.ProductionCost - Saved)),
					TEXT("Saved"), FText::FromString(Saved > 0.0f ? XWText::Fmt(TEXT("CityPanel.Saved"), TEXT("Saved"), XWText::Num(Saved)) : FString()));
				E.bHasCommand = true;
				E.Command = C;
				E.bEnabled = Check.bOk;
				E.Reason = Check.bOk ? FString() : Check.Text;
			}
			const int32 Slots = World.GetDistricts().GetSpecialistSlots(DH);
			TArray<FString> Names;
			for (FPersonHandle S : D->Specialists) { if (const FPerson* P = World.GetEntities().FindPerson(S)) { Names.Add(P->Name); } }
			Info(Group, Slots > 0 ? XWText::Fmt(TEXT("CityPanel.Specialists"), TEXT("Count"), XWText::Int(D->Specialists.Num()), TEXT("Slots"), XWText::Int(Slots), TEXT("Names"), FText::FromString(Names.Num() > 0 ? XWText::Fmt(TEXT("CityPanel.SpecialistNames"), TEXT("Names"), FText::FromString(FString::Join(Names, *XWText::Str(TEXT("Common.ListSep"))))) : FString()))
				: XWText::Str(TEXT("CityPanel.SpecialistsNone")));
		}
		for (const FWonderDef& W : XWWonder::GetAll())
		{
			const int32 Tile = World.GetMap().FindConstructedWonder(W.Id);
			if (Tile == INDEX_NONE || World.GetCities().GetTileOwner(Tile) != Handle) { continue; }
			const FHexOffset O = World.GetGrid().ToOffset(Tile);
			GroupId = TEXT("Wonder");
			Look(XWText::Str(TEXT("CityPanel.Group.Wonder")), FString::Printf(TEXT("%s · [%d, %d]"), *W.DisplayName, O.Col, O.Row), Tile);
			// 作用（基本 + 按国教现在教义的那一份）与绑着它的天使（第 6 步 6e）
			TArray<FModifierEntry> Effects = W.Effects;
			if (const TArray<FModifierEntry>* ByDoctrine = W.DoctrineEffects.Find(XWChurch::GetStateDoctrine(World, City->Civilization))) { Effects.Append(*ByDoctrine); }
			const FPerson* Angel = World.GetEntities().FindPerson(XWSequence::GetWonderAngel(World, W.Id));
			Info(XWText::Str(TEXT("CityPanel.Group.Wonder")), XWText::Fmt(TEXT("CityPanel.WonderInfo"), TEXT("Effects"), FText::FromString(XWModifiers::DescribeEntries(Effects, XWText::Str(TEXT("Common.ListSep")))),
				TEXT("Angel"), FText::FromString(Angel ? XWText::Fmt(TEXT("CityPanel.WonderAngel"), TEXT("Name"), FText::FromString(Angel->Name)) : XWText::Str(TEXT("CityPanel.WonderNoAngel")))));
		}
	}

	// 库页（E-7c）：城库按类分组（犹格只有一座城，就是首都库）；装备、安抚物同种同品级合成一行
	{
		struct FLibRow { FItemHandle First; int32 Count = 0; int32 Order = 0; FString Group; };
		TArray<FLibRow> Rows;
		TMap<FString, int32> Merged;
		TArray<FItemHandle> Stored;
		XWItems::GetStoredIn(World, Handle, Stored);
		for (FItemHandle H : Stored)
		{
			const FItemInstance* It = World.Items.Find(H);
			if (!It) { continue; }
			const FItemDef* Def = XWItems::FindDef(It->DefId);
			const bool bMap = World.TreasureSites.ContainsByPredicate([H](const FTreasureSite& S) { return S.Map == H; });
			int32 Order = 4;
			FString Group = TEXT("Other");
			if (bMap) { Order = 2; Group = TEXT("Map"); }
			else if (Def && Def->Category == XWItems::GetEquipmentCategory()) { Order = 0; Group = TEXT("Equipment"); }
			else if (Def && Def->Category == XWItems::GetAppeasementCategory()) { Order = 1; Group = TEXT("Appeasement"); }
			else if (Def && Def->Category == XWItems::GetTraitCategory()) { Order = 3; Group = TEXT("Trait"); }
			const FString Key = Order <= 1 ? FString::Printf(TEXT("%d|%s|%d"), Order, *It->DefId.ToString(), (int32)It->Tier) : H.ToString();
			if (const int32* At = Merged.Find(Key)) { ++Rows[*At].Count; continue; }
			Merged.Add(Key, Rows.Num());
			Rows.Add({ H, 1, Order, Group });
		}
		Rows.StableSort([](const FLibRow& A, const FLibRow& B) { return A.Order < B.Order; });
		auto LibInfo = [&Out](const FString& Group, const FString& Label)
		{
			FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
			E.Page = 5;
			E.GroupId = TEXT("Vault.") + Group;
			E.Group = XWText::Str(*(TEXT("CityPanel.Group.Vault.") + Group));
			E.Label = Label;
			E.bInfo = true;
			E.bEnabled = true;
		};
		auto LibButton = [&Out](const FString& Group, const FString& Label) -> FXWCityPanelEntry&
		{
			FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
			E.Page = 5;
			E.GroupId = TEXT("Vault.") + Group;
			E.Group = XWText::Str(*(TEXT("CityPanel.Group.Vault.") + Group));
			E.Label = Label;
			E.bEnabled = true;
			return E;
		};
		auto LibCommand = [&World](FXWCityPanelEntry& E, FXWCommand C)
		{
			E.bHasCommand = true;
			E.Command = MoveTemp(C);
			const FCommandResult Check = XWCommand::Check(World, E.Command);
			E.bEnabled = Check.bOk;
			E.Reason = Check.bOk ? FString() : Check.Text;
		};
		if (Rows.Num() == 0) { LibInfo(TEXT("Empty"), XWText::Str(TEXT("CityPanel.VaultEmpty"))); }
		for (const FLibRow& Row : Rows)
		{
			const FItemInstance* It = World.Items.Find(Row.First);
			const FString Name = XWItems::Describe(World, Row.First) + (Row.Count > 1 ? FString::Printf(TEXT(" ×%d"), Row.Count) : FString());
			const bool bOpen = LibraryOpen == Row.First;
			if (Row.Group == TEXT("Equipment"))   // 给…穿上：本城的人，亮灰取指令层「穿装备」
			{
				const FEquipmentDef* Eq = XWEquipment::Find(It->DefId);
				LibInfo(Row.Group, Eq ? FString::Printf(TEXT("%s · %s"), *Name, GetEquipSlotName(Eq->Slot)) : Name);
				LibButton(Row.Group, XWText::Str(bOpen ? TEXT("CityPanel.Collapse") : TEXT("CityPanel.EquipTo"))).LibraryToggle = Row.First;
				if (!bOpen) { continue; }
				for (const FObservedCitizen& Cz : Obs.Citizens)
				{
					const FPerson* P = World.GetEntities().FindPerson(Cz.Handle);
					const FItemHandle Worn = P && Eq ? P->EquipSlots[(int32)Eq->Slot] : FItemHandle();
					FXWCommand C;
					C.Verb = ECommandVerb::Equip;
					C.Issuer = Cz.Handle;
					C.Item = Row.First;
					LibCommand(LibButton(Row.Group, XWText::Fmt(TEXT("CityPanel.EquipTarget"), TEXT("Name"), FText::FromString(Cz.Name), TEXT("Slot"), FText::FromString(Eq ? GetEquipSlotName(Eq->Slot) : TEXT("")),
						TEXT("Worn"), FText::FromString(Worn.IsSet() ? XWItems::Describe(World, Worn) : XWText::Str(TEXT("CityPanel.Empty"))))), C);
				}
				if (Obs.Citizens.Num() == 0) { LibInfo(Row.Group, TEXT("  ") + XWText::Str(TEXT("CityPanel.NoCitizens"))); }
			}
			else if (Row.Group == TEXT("Appeasement"))
			{
				LibInfo(Row.Group, XWText::Fmt(TEXT("CityPanel.AppeasementRow"), TEXT("Name"), FText::FromString(Name), TEXT("Tier"), FText::FromString(GetAppeasementTierName((EAppeasementTier)It->Tier)), TEXT("Reason"), XWText::Num(It->StoredReason)));
			}
			else if (Row.Group == TEXT("Map"))   // 看位置；交给…：地图上本国的人，托管去探这一卷
			{
				const FTreasureSite* Site = World.TreasureSites.FindByPredicate([&Row](const FTreasureSite& S) { return S.Map == Row.First; });
				const FHexOffset O = World.GetGrid().ToOffset(Site->Tile);
				const FPerson* Explorer = World.GetEntities().FindPerson(Site->Explorer);
				const FPerson* Sent = nullptr;   // 托管去探这一处、还没走到的人
				for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)
				{
					if (J.Value.Kind == EPersonJobKind::Explore && J.Value.TargetTile == Site->Tile) { Sent = World.GetEntities().FindPerson(J.Key); break; }
				}
				LibInfo(Row.Group, FString::Printf(TEXT("%s → %s · [%d, %d]%s"), *Name, GetTreasureKindName(Site->Kind), O.Col, O.Row,
					Explorer ? *XWText::Fmt(TEXT("CityPanel.Exploring"), TEXT("Name"), FText::FromString(Explorer->Name)) : Sent ? *XWText::Fmt(TEXT("CityPanel.SentTo"), TEXT("Name"), FText::FromString(Sent->Name)) : TEXT("")));
				LibButton(Row.Group, XWText::Str(TEXT("CityPanel.Locate"))).FocusTile = Site->Tile;
				LibButton(Row.Group, XWText::Str(bOpen ? TEXT("CityPanel.Collapse") : TEXT("CityPanel.HandTo"))).LibraryToggle = Row.First;
				if (!bOpen) { continue; }
				const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
				int32 Listed = 0;
				for (FPersonHandle H : Civ ? Civ->People : TArray<FPersonHandle>())
				{
					const FPerson* P = World.GetEntities().FindPerson(H);
					if (!P || !P->IsOnMap()) { continue; }
					FXWCommand C;
					C.Verb = ECommandVerb::Delegate;
					C.Issuer = H;
					C.Id = FName(GetPersonJobKindId(EPersonJobKind::Explore));
					C.Item = Row.First;
					LibCommand(LibButton(Row.Group, XWText::Fmt(TEXT("CityPanel.HandToRow"), TEXT("Name"), FText::FromString(P->Name), TEXT("Distance"), XWText::Int(World.GetGrid().GetDistance(P->TileIndex, Site->Tile)))), C);
					++Listed;
				}
				if (Listed == 0) { LibInfo(Row.Group, TEXT("  ") + XWText::Str(TEXT("CityPanel.NoneOnMap"))); }
			}
			else { LibInfo(Row.Group, Name); }
		}
	}

	// 民心页（重做落地 1f-2）：民心与档的效果、设施来源、本国的照料、倒戈、驻军与抵抗、心气最低的人
	if (const FCity* MCity = World.GetCities().Find(Handle))
	{
		const FCityMorale M = XWSerenity::ComputeCityMorale(Handle, World);
		const FSerenityEffect Fx = GetSerenityEffect(M.Level);
		Out.Morale.Add(XWText::Fmt(TEXT("CityPanel.MoraleHead"), TEXT("Morale"), XWText::Num(M.Value), TEXT("Level"), FText::FromString(GetSerenityLevelName(M.Level)),
			TEXT("Stances"), XWText::Signed(M.FromStances), TEXT("Moods"), XWText::Signed(M.FromMoods)));
		Out.Morale.Add(XWText::Fmt(TEXT("CityPanel.MoraleEffect"), TEXT("All"), XWText::Num(Fx.AllYieldMultiplier, 2), TEXT("NonFood"), XWText::Num(Fx.NonFoodMultiplier, 2), TEXT("Growth"), XWText::Num(Fx.GrowthMultiplier, 2),
			TEXT("Rogue"), XWText::Num(Fx.RogueChance * 100.0f), TEXT("Identity"), XWText::Signed(Fx.IdentityPerYear, 1)));
		const FCitySerenity Am = XWSerenity::ComputeCitySerenity(Handle, World);
		Out.Morale.Add(XWText::Str(TEXT("CityPanel.MoraleAmenitiesHead")));
		Out.Morale.Add(TEXT("  ") + XWText::Fmt(TEXT("CityPanel.MoraleAmenities"), TEXT("Luxuries"), XWText::Num(Am.FromLuxuries, 1), TEXT("Buildings"), XWText::Num(Am.FromBuildings, 1), TEXT("Ranged"), XWText::Num(Am.FromRanged, 1),
			TEXT("Landmarks"), XWText::Num(Am.FromLandmarks, 1), TEXT("Rituals"), XWText::Num(Am.FromRituals, 1)));
		Out.Morale.Add(TEXT("  ") + XWText::Fmt(TEXT("CityPanel.MoraleJoy"), TEXT("Total"), XWText::Num(Am.GetTotal(), 1), TEXT("Required"), XWText::Num(Am.Required, 1),
			TEXT("Joy"), XWText::Num(Am.GetShare() * World.SerenityParams.JoyPerAmenityShare, 1)));
		const FCityCare Care = XWLoyalty::GetCityCare(Handle, World);
		Out.Morale.Add(XWText::Fmt(TEXT("CityPanel.MoraleCare"), TEXT("Total"), XWText::Signed(Care.GetTotal(), 1), TEXT("Buildings"), XWText::Signed(Care.Buildings, 1), TEXT("Governance"), XWText::Signed(Care.Governance, 1),
			TEXT("Unrest"), XWText::Signed(Care.FaithUnrest, 1)));
		const FDefectionPoll Poll = XWLoyalty::Poll(Handle, World);
		const FCivilization* LeanTo = World.GetEntities().FindCivilization(Poll.LeaningTo);
		Out.Morale.Add(LeanTo
			? XWText::Fmt(TEXT("CityPanel.MoralePoll"), TEXT("Civ"), FText::FromString(LeanTo->Name), TEXT("Share"), XWText::Num(Poll.Share * 100.0f), TEXT("Line"), XWText::Num(World.LoyaltyParams.DefectThreshold * 100.0f))
			: XWText::Str(TEXT("CityPanel.MoraleNoPoll")));
		if (const int32 Open = XWLoyalty::GetPacifyTurnsLeft(World, Handle); Open > 0)   // 攻下的城（5k）
		{
			Out.Morale.Add(XWText::Fmt(TEXT("CityPanel.MoralePacifyOpen"), TEXT("Turns"), XWText::Int(Open)));
		}
		else if (!MCity->PacifyKind.IsNone())
		{
			const FString Kind = XWText::Str(*(TEXT("Pacify.") + MCity->PacifyKind.ToString()));
			const int32 Left = MCity->PacifyUntil - World.GetCurrentTurn();
			Out.Morale.Add(Left > 0 ? XWText::Fmt(TEXT("CityPanel.MoralePacifyActive"), TEXT("Kind"), FText::FromString(Kind), TEXT("Turns"), XWText::Int(Left))
				: XWText::Fmt(TEXT("CityPanel.MoralePacifyDone"), TEXT("Kind"), FText::FromString(Kind)));
		}
		if (Poll.Cities > 1) { Out.Morale.Add(XWText::Fmt(TEXT("CityPanel.MoralePollTerritory"), TEXT("Cities"), XWText::Int(Poll.Cities))); }   // 封建、贵族：领地合起来投（5k）
		const FCityGarrison G = XWLoyalty::GetGarrison(Handle, World);
		Out.Morale.Add(XWText::Fmt(TEXT("CityPanel.MoraleGarrison"), TEXT("People"), XWText::Int(G.People), TEXT("Leaning"), XWText::Int(G.Leaning), TEXT("Resisters"), XWText::Int(G.Resisters),
			TEXT("Strength"), XWText::Num(G.Strength, 1), TEXT("Yield"), XWText::Num(FMath::Max(0.0f, 1.0f - World.LoyaltyParams.ResistYieldPenalty * G.GetResistShare()) * 100.0f)));
		// 攻下的城下令（5k，5l 加按钮）：能下令的那几年列三条，点了先确认
		if (XWLoyalty::GetPacifyTurnsLeft(World, Handle) > 0)
		{
			const TPair<const TCHAR*, const TCHAR*> Kinds[] = { { TEXT("Conciliate"), TEXT("CityPanel.PacifyConciliate") }, { TEXT("Suppress"), TEXT("CityPanel.PacifySuppress") }, { TEXT("Edify"), TEXT("CityPanel.PacifyEdify") } };
			for (const TPair<const TCHAR*, const TCHAR*>& K : Kinds)
			{
				FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
				E.Page = 6;
				SetGroup(E, TEXT("Pacify"));
				E.Label = XWText::Str(K.Value);
				E.bHasCommand = true;
				E.Command.Verb = ECommandVerb::PacifyCity;
				E.Command.Issuer = Obs.Issuer;
				E.Command.City = Handle;
				E.Command.Id = K.Key;
				E.Confirm = XWText::Str(TEXT("CityPanel.PacifyConfirm"));
				const FCommandResult Check = XWCommand::Check(World, E.Command);
				E.bEnabled = Check.bOk;
				E.Reason = Check.bOk ? FString() : Check.Text;
			}
		}
		// 教义建筑改建（5j，5l 加按钮）：城里那栋是别种教义的才列；改建中写还要几回合
		if (!MCity->SiteConvertTo.IsNone())
		{
			Out.Morale.Add(XWText::Fmt(TEXT("CityPanel.ConvertingSite"), TEXT("Turns"), XWText::Int(FMath::Max(0, MCity->SiteConvertTurn - World.GetCurrentTurn()))));
		}
		else if (XWDoctrineSites::CanConvert(World, Handle) == EConvertSiteResult::Ok)
		{
			FXWCityPanelEntry& E = Out.Entries.AddDefaulted_GetRef();
			E.Page = 6;
			SetGroup(E, TEXT("DoctrineSite"));
			E.Label = XWText::Str(TEXT("CityPanel.ConvertSite"));
			E.bHasCommand = true;
			E.Command.Verb = ECommandVerb::ConvertSite;
			E.Command.Issuer = Obs.Issuer;
			E.Command.City = Handle;
			const FCommandResult Check = XWCommand::Check(World, E.Command);
			E.bEnabled = Check.bOk;
			E.Reason = Check.bOk ? FString() : Check.Text;
		}

		// 心气最低的 5 人（同分按市民名单顺序）：点名字打开人物面板
		TArray<TPair<float, FPersonHandle>> Low;
		for (FPersonHandle H : MCity->Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && !P->IsMonster()) { Low.Emplace(XWSerenity::GetPersonMorale(World, H), H); }
		}
		Low.StableSort([](const TPair<float, FPersonHandle>& A, const TPair<float, FPersonHandle>& B) { return A.Key < B.Key; });
		for (int32 I = 0; I < FMath::Min(5, Low.Num()); ++I)
		{
			const FPerson* P = World.GetEntities().FindPerson(Low[I].Value);
			FXWCityPanelEntry& View = Out.Entries.AddDefaulted_GetRef();
			View.Page = 6;
			SetGroup(View, TEXT("LowestMorale"));
			View.Label = XWText::Fmt(TEXT("CityPanel.MoraleLowRow"), TEXT("Name"), FText::FromString(P->Name), TEXT("Morale"), XWText::Num(Low[I].Key),
				TEXT("Level"), FText::FromString(GetSerenityLevelName(XWSerenity::GetMoraleLevel(Low[I].Key))));
			View.ViewPerson = Low[I].Value;
			View.bEnabled = true;
		}
	}

	// 排不了的原因（比如「一次只排一项」）
	for (const FObservedUnavailable& U : Obs.Unavailable)
	{
		if (U.Verb == ECommandVerb::EnqueueDistrict || U.Verb == ECommandVerb::EnqueueBuilding || U.Verb == ECommandVerb::EnqueueWonder || U.Verb == ECommandVerb::EnqueueRepair)
		{
			Out.Notes.AddUnique(U.Text);
		}
	}
}

FString XWCityPanel::Describe(const FXWCityPanelData& D)
{
	if (!D.bValid) { return TEXT("no own city selected"); }
	FString S = FString::Printf(TEXT("%s | population %d%s\n  %s\n  %s\n  %s\n  %s\n  %s"), *D.Name, D.Population, D.bCapital ? TEXT(" | capital") : TEXT(""), *D.Yields, *D.Growth, *D.Housing, *D.Current, *D.Treasury);
	for (int32 I = 0; I < D.Entries.Num(); ++I)
	{
		const FXWCityPanelEntry& E = D.Entries[I];
		S += FString::Printf(TEXT("\n  %d %s[%s][%s] %s%s%s"), I, E.Page == 1 ? TEXT("buy ") : E.Page == 2 ? TEXT("people ") : E.Page == 3 ? TEXT("defense ") : E.Page == 4 ? TEXT("districts ") : E.Page == 5 ? TEXT("vault ") : E.Page == 6 ? TEXT("morale ") : TEXT(""), E.GroupId.IsEmpty() ? *E.Group : *E.GroupId,
			E.bInfo ? TEXT("text") : E.bEnabled ? TEXT("on") : TEXT("off"), *E.Label, E.bEnabled ? TEXT("") : *(TEXT(": ") + E.Reason),
			E.bPlace ? *FString::Printf(TEXT(" (tiles: %s)"), *FString::JoinBy(E.PlaceTiles, TEXT(" "), [](int32 T) { return FString::FromInt(T); })) : TEXT(""));
	}
	for (const FString& N : D.Notes) { S += TEXT("\n  · ") + N; }
	for (const FString& N : D.Defense) { S += TEXT("\n  defense: ") + N; }
	for (const FString& N : D.Morale) { S += TEXT("\n  morale: ") + N; }   // 1f-2
	return S;
}

// ---------------------------------------------------------------------------
// 界面
// ---------------------------------------------------------------------------

namespace
{
	constexpr float CityPanelWidth = 640.0f;   // 7 个页签按文字宽排一行（重做落地 1f-2 加民心页，580 时民心页签被挤出一半，收尾时放到 640；6 个约 500，日语版 T-10c；原 400 时后两个挤出面板）

	TSharedRef<SWidget> CityPanelLine(TFunction<FString()> Text, EXWFontSize Size, const FLinearColor& Color)
	{
		return SNew(STextBlock)
			.Text_Lambda([Text]() { return FText::FromString(Text()); })
			.Font(FXWStyle::Font(Size))
			.ColorAndOpacity(Color)
			.AutoWrapText(true);
	}
}

void SXWCityPanel::Construct(const FArguments& InArgs)
{
	DataGetter = InArgs._DataGetter;
	OnEntry = InArgs._OnEntry;
	TFunction<const FXWCityPanelData*()> Get = DataGetter;
	auto Field = [Get](TFunction<FString(const FXWCityPanelData&)> F) { return [Get, F]() { const FXWCityPanelData* D = Get ? Get() : nullptr; return D && D->bValid ? F(*D) : FString(); }; };
	auto MakeTab = [this](const FText& Label, int32 Index, const FText& Why) -> TSharedRef<SWidget>
	{
		const bool bReady = Index >= 0;   // 还没做的页 Index = -1：灰着写在哪一步做
		return SNew(SXWButton)
			.Kind(EXWButtonKind::ListItem)
			.FontSize(EXWFontSize::Caption)
			.Text(Label)
			.bSelected_Lambda([this, Index]() { return Tab == Index; })
			.IsEnabled(bReady)
			.DisabledReason(Why)
			.OnClicked_Lambda([this, Index]() { if (Index >= 0 && Tab != Index) { Tab = Index; RebuildEntries(); } });
	};
	const FSlateBrush* White = FXWStyle::Get().GetBrush(FXWStyle::BrushWhite);

	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(CityPanelWidth)
		[
			SNew(SXWPanel)
			.Padding(FMargin(16.0f, 12.0f))
			[
				SNew(SVerticalBox)
				// 头部：城名 · 人口 · 首都
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
					[
						SNew(STextBlock)
						.Text_Lambda([F = Field([](const FXWCityPanelData& D) { return D.Name; })]() { return FText::FromString(F()); })
						.Font(FXWStyle::Font(EXWFontSize::Title, true))
						.ColorAndOpacity(XWColors::GoldHi)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(10.0f, 0.0f, 0.0f, 3.0f)
					[
						CityPanelLine(Field([](const FXWCityPanelData& D) { return XWText::Fmt(TEXT("CityPanel.Population"), TEXT("Population"), XWText::Int(D.Population)) + (D.bCapital ? TEXT(" · ") + XWText::Str(TEXT("CityPanel.Capital")) : FString()); }), EXWFontSize::Caption, XWColors::PaperDim)
					]
				]
				// 页签：产出 · 区域（E-7a）· 购买 · 人 · 城防
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeTab(XWText::Get(TEXT("CityPanel.TabYield")), 0, FText::GetEmpty()) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeTab(XWText::Get(TEXT("CityPanel.TabDistricts")), 4, FText::GetEmpty()) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeTab(XWText::Get(TEXT("CityPanel.TabBuy")), 1, FText::GetEmpty()) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeTab(XWText::Get(TEXT("CityPanel.TabPeople")), 2, FText::GetEmpty()) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeTab(XWText::Get(TEXT("CityPanel.TabLibrary")), 5, FText::GetEmpty()) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f) [ MakeTab(XWText::Get(TEXT("CityPanel.TabDefense")), 3, FText::GetEmpty()) ]
					+ SHorizontalBox::Slot().AutoWidth() [ MakeTab(XWText::Get(TEXT("CityPanel.TabMorale")), 6, FText::GetEmpty()) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f) [ XWMakeDivider() ]
				// 民心页：几行读数（重做落地 1f-2）；心气最低的人在下面的按钮区
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox)
					.Visibility_Lambda([this]() { return Tab == 6 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					[
						CityPanelLine(Field([](const FXWCityPanelData& D) { return FString::Join(D.Morale, TEXT("\n")); }), EXWFontSize::Caption, XWColors::Paper)
					]
				]
				// 城防页：状态几行（A-8e）
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox)
					.Visibility_Lambda([this]() { return Tab == 3 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					[
						CityPanelLine(Field([](const FXWCityPanelData& D) { return FString::Join(D.Defense, TEXT("\n")); }), EXWFontSize::Caption, XWColors::Paper)
					]
				]
				// 购买页：国库（A-8c）
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox)
					.Visibility_Lambda([this]() { return Tab == 1 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					[
						CityPanelLine(Field([](const FXWCityPanelData& D) { return D.Treasury; }), EXWFontSize::Body, XWColors::GoldHi)
					]
				]
				// 产出、长人、住房（产出页）
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SVerticalBox)
					.Visibility_Lambda([this]() { return Tab == 0 ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
					+ SVerticalBox::Slot().AutoHeight() [ CityPanelLine(Field([](const FXWCityPanelData& D) { return D.Yields; }), EXWFontSize::Caption, XWColors::Paper) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f) [ CityPanelLine(Field([](const FXWCityPanelData& D) { return D.Growth; }), EXWFontSize::Caption, XWColors::Paper) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f) [ CityPanelLine(Field([](const FXWCityPanelData& D) { return D.Housing; }), EXWFontSize::Caption, XWColors::PaperDim) ]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f) [ XWMakeDivider() ]
				]
				// 在建与进度条（两页都看得到：买东西时也要知道在造什么）
				+ SVerticalBox::Slot().AutoHeight() [ CityPanelLine(Field([](const FXWCityPanelData& D) { return D.Current; }), EXWFontSize::Body, XWColors::GoldHi) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f)
				[
					SNew(SBox)
					.HeightOverride(5.0f)
					.Visibility_Lambda([Get]() { const FXWCityPanelData* D = Get ? Get() : nullptr; return D && D->CurrentProgress >= 0.0f ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
					[
						SNew(SOverlay)
						+ SOverlay::Slot() [ SNew(SBorder).BorderImage(White).BorderBackgroundColor(XWColors::GoldFaint) ]
						+ SOverlay::Slot().HAlign(HAlign_Left)
						[
							SNew(SBox)
							.WidthOverride_Lambda([Get]() { const FXWCityPanelData* D = Get ? Get() : nullptr; return FOptionalSize(D ? FMath::Clamp(D->CurrentProgress, 0.0f, 1.0f) * (CityPanelWidth - 32.0f) : 0.0f); })
							[
								SNew(SBorder).BorderImage(White).BorderBackgroundColor(XWColors::Gold)
							]
						]
					]
				]
				// 撤下与可建列表（分组，换了才重建）
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
				[
					SNew(SBox)
					.MaxDesiredHeight(380.0f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(EntryBox, SVerticalBox)
						]
					]
				]
			]
		]
	];
	RebuildEntries();
}

void SXWCityPanel::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FXWCityPanelData* D = DataGetter ? DataGetter() : nullptr;
	if (D && D->bValid && D->OpenTabSerial != SeenTabSerial)   // 宿主要求换页（事件跳过来，A-8e）
	{
		SeenTabSerial = D->OpenTabSerial;
		if (D->OpenTab >= 0) { Tab = D->OpenTab; RebuildEntries(); }
	}
	const FString Signature = D && D->bValid ? D->EntrySignature() : FString();
	if (Signature != BuiltSignature) { RebuildEntries(); }
}

void SXWCityPanel::RebuildEntries()
{
	if (!EntryBox.IsValid()) { return; }
	EntryBox->ClearChildren();
	const FXWCityPanelData* D = DataGetter ? DataGetter() : nullptr;
	BuiltSignature = D && D->bValid ? D->EntrySignature() : FString();
	if (!D || !D->bValid) { return; }
	TSharedPtr<SWrapBox> Row;
	FString Group;
	bool bFirst = true;
	for (int32 I = 0; I < D->Entries.Num(); ++I)
	{
		const FXWCityPanelEntry& E = D->Entries[I];
		if (E.Page != Tab) { continue; }   // 只画当前页的项（A-8c / A-8d）
		if (bFirst || E.Group != Group)
		{
			bFirst = false;
			Group = E.Group;
			Row.Reset();
			if (E.GroupId != TEXT("Queue"))   // 撤下紧跟在在建那一行下面，不另起标题
			{
				EntryBox->AddSlot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 2.0f)
				[
					SNew(STextBlock).Text(FText::FromString(Group)).Font(FXWStyle::Font(EXWFontSize::Caption, true)).ColorAndOpacity(XWColors::Gold)
				];
			}
		}
		if (E.bInfo)   // 一行字（区域页，E-7a）：之后的按钮另起一排
		{
			EntryBox->AddSlot().AutoHeight().Padding(0.0f, 1.0f)
			[
				SNew(STextBlock).Text(FText::FromString(E.Label)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(E.Label.StartsWith(TEXT("  ")) ? XWColors::PaperDim : XWColors::Paper).AutoWrapText(true)
			];
			Row.Reset();
			continue;
		}
		if (!Row.IsValid())
		{
			EntryBox->AddSlot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f)
			[
				SAssignNew(Row, SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.0f, 6.0f))
			];
		}
		Row->AddSlot()
		[
			SNew(SXWButton)
			.Kind(EXWButtonKind::Secondary)
			.FontSize(EXWFontSize::Caption)
			.Text(FText::FromString(E.Label))
			.IsEnabled(E.bEnabled)
			.DisabledReason(FText::FromString(E.Reason))
			.OnClicked_Lambda([this, I]() { OnEntry.ExecuteIfBound(I); })
		];
	}
	if (Tab == 1 && !D->Entries.ContainsByPredicate([](const FXWCityPanelEntry& E) { return E.Page == 1; }))
	{
		EntryBox->AddSlot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock).Text(XWText::Get(TEXT("CityPanel.NothingToBuy"))).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim).AutoWrapText(true)
		];
	}
	for (const FString& N : (Tab == 0 ? D->Notes : TArray<FString>()))
	{
		EntryBox->AddSlot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock).Text(FText::FromString(N)).Font(FXWStyle::Font(EXWFontSize::Caption)).ColorAndOpacity(XWColors::PaperDim).AutoWrapText(true)
		];
	}
}

