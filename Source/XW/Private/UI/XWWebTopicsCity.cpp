// Copyright Epic Games, Inc. All Rights Reserved.

// 城市面板的话题 `city`（第一版落地 L9a-7），说明见头文件

#include "UI/XWWebTopicsCity.h"

#include "UI/SXWCityPanel.h"
#include "Hex/HexGrid.h"
#include "World/SignatureSkills.h"
#include "World/SkillResearch.h"
#include "World/NeutralSkillPool.h"
#include "World/Rules.h"
#include "Entity/DistrictRegistry.h"
#include "World/Diplomacy.h"
#include "Entity/SequenceTable.h"
#include "Entity/LifeStage.h"
#include "World/Projects.h"
#include "World/Modifiers.h"
#include "World/CityGrowth.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/EntityRegistry.h"
#include "World/Captives.h"
#include "World/CityPlans.h"
#include "World/Disasters.h"
#include "World/Family.h"
#include "World/Items.h"
#include "World/Market.h"
#include "World/Revenue.h"
#include "World/XWWorld.h"
#include "World/YieldTypes.h"

namespace XWWebCityTopicImpl
{
	FString WebHandle(int32 Index, int32 Generation) { return FString::Printf(TEXT("%d.%d"), Index, Generation); }

	TArray<TSharedPtr<FJsonValue>> Strings(const TArray<FString>& In)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FString& S : In) { Out.Add(MakeShared<FJsonValueString>(S)); }
		return Out;
	}

	/** 一个按钮点了以后去哪：网页按它决定先不先关页（要回到地图上选格的、弹别的窗的先关） */
	const TCHAR* ModeOf(const FXWCityPanelEntry& E)
	{
		if (E.bInfo) { return TEXT("info"); }
		if (E.bPlace) { return TEXT("map"); }
		if (E.FocusTile != INDEX_NONE) { return TEXT("map"); }
		if (E.bCraft || E.bAdamPicker || E.ViewPerson.IsSet() || !E.Confirm.IsEmpty()) { return TEXT("popup"); }
		if (E.LibraryToggle.IsSet()) { return TEXT("toggle"); }
		return E.bHasCommand ? TEXT("cmd") : TEXT("hint");
	}

	TSharedRef<FJsonObject> YieldsJson(const FYields& Y)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		for (int32 K = 0; K < (int32)EYieldType::Num; ++K) { O->SetNumberField(GetYieldId((EYieldType)K), Y.Get((EYieldType)K)); }
		return O;
	}
}

TSharedPtr<FJsonObject> XWWebCityTopic::Build(const FXWWorld& World, FCivilizationHandle Civ, const FXWCityPanelData& Data)
{
	using namespace XWWebCityTopicImpl;
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetBoolField(TEXT("valid"), Data.bValid);
	if (!Data.bValid) { return O; }
	const FCity* City = World.GetCities().Find(Data.City);
	O->SetStringField(TEXT("h"), XWWebCityTopicImpl::WebHandle(Data.City.Index, Data.City.Generation));
	O->SetStringField(TEXT("name"), Data.Name);
	O->SetNumberField(TEXT("pop"), Data.Population);
	O->SetBoolField(TEXT("capital"), Data.bCapital);
	O->SetStringField(TEXT("yieldsText"), Data.Yields);
	O->SetStringField(TEXT("growth"), Data.Growth);
	O->SetStringField(TEXT("housing"), Data.Housing);
	O->SetStringField(TEXT("current"), Data.Current);
	O->SetNumberField(TEXT("progress"), Data.CurrentProgress);
	O->SetStringField(TEXT("treasury"), Data.Treasury);
	O->SetArrayField(TEXT("defense"), Strings(Data.Defense));
	O->SetArrayField(TEXT("morale"), Strings(Data.Morale));
	O->SetArrayField(TEXT("notes"), Strings(Data.Notes));
	O->SetNumberField(TEXT("openTab"), Data.OpenTab);
	O->SetNumberField(TEXT("openSerial"), Data.OpenTabSerial);

	// 七种产出（每回合）
	const FYields Y = World.ComputeCityYields(Data.City);
	TArray<TSharedPtr<FJsonValue>> Yields;
	for (int32 K = 0; K < (int32)EYieldType::Num; ++K)
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("id"), GetYieldId((EYieldType)K));
		E->SetStringField(TEXT("name"), GetYieldName((EYieldType)K));
		E->SetNumberField(TEXT("value"), Y.Get((EYieldType)K));
		Yields.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("yields"), Yields);

	// 按钮与各页的行（序号就是 `Data.Entries` 的下标）
	TArray<TSharedPtr<FJsonValue>> Entries;
	for (int32 I = 0; I < Data.Entries.Num(); ++I)
	{
		const FXWCityPanelEntry& En = Data.Entries[I];
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetNumberField(TEXT("i"), I);
		E->SetNumberField(TEXT("page"), En.Page);
		E->SetStringField(TEXT("group"), En.Group);
		E->SetStringField(TEXT("groupId"), En.GroupId);
		E->SetStringField(TEXT("label"), En.Label);
		E->SetBoolField(TEXT("enabled"), En.bEnabled);
		E->SetStringField(TEXT("reason"), En.Reason);
		E->SetStringField(TEXT("hint"), En.Hint);
		E->SetStringField(TEXT("mode"), ModeOf(En));
		Entries.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("entries"), Entries);

	// 关着的人（城防与囚页）：处置走敕令（释放、赎回、招降、处死囚犯）
	TArray<FPersonHandle> Captives;
	XWCaptives::GetCaptivesIn(World, Data.City, Captives);
	TArray<TSharedPtr<FJsonValue>> CapList;
	for (FPersonHandle H : Captives)
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("h"), XWWebCityTopicImpl::WebHandle(H.Index, H.Generation));
		E->SetStringField(TEXT("name"), XWFamily::GetDisplayName(World, H));
		E->SetNumberField(TEXT("ransom"), XWCaptives::GetRansom(World, H));
		CapList.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("captives"), CapList);

	// 灾害
	const int32 Turn = World.GetCurrentTurn();
	if (const FCityDisaster* D = XWDisasters::Find(World, Data.City))
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetNumberField(TEXT("plague"), D->PlagueLevel);
		E->SetNumberField(TEXT("plagueLeft"), D->PlagueLevel > 0 ? FMath::Max(0, D->PlagueUntil - Turn) : 0);
		E->SetNumberField(TEXT("droughtLeft"), D->DroughtUntil != INDEX_NONE ? FMath::Max(0, D->DroughtUntil - Turn) : 0);
		E->SetNumberField(TEXT("immuneLeft"), D->ImmuneUntil != INDEX_NONE ? FMath::Max(0, D->ImmuneUntil - Turn) : 0);
		E->SetNumberField(TEXT("fertileLeft"), D->FertileUntil != INDEX_NONE ? FMath::Max(0, D->FertileUntil - Turn) : 0);
		E->SetNumberField(TEXT("fertileTiles"), D->FertileTiles.Num());
		E->SetBoolField(TEXT("quarantined"), D->bQuarantined);
		O->SetObjectField(TEXT("disaster"), E);
	}

	// 建城规划与城主递的献策（排先后、增删走敕令「营建」「采纳建城规划」）
	TArray<TSharedPtr<FJsonValue>> Plan;
	if (const FCityPlan* P = XWCityPlans::Find(World, Data.City))
	{
		for (const FCityPlanItem& It : P->Items)
		{
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("name"), XWCityPlans::Describe(It));
			E->SetStringField(TEXT("kind"), GetCityPlanKindId(It.Kind));
			E->SetBoolField(TEXT("done"), XWCityPlans::IsDone(World, Data.City, It));
			Plan.Add(MakeShared<FJsonValueObject>(E));
		}
	}
	O->SetArrayField(TEXT("plan"), Plan);
	TArray<TSharedPtr<FJsonValue>> Proposed;
	if (const FCityPlan* P = XWCityPlans::FindProposed(World, Data.City))
	{
		for (const FCityPlanItem& It : P->Items) { Proposed.Add(MakeShared<FJsonValueString>(XWCityPlans::Describe(It))); }
	}
	O->SetArrayField(TEXT("proposed"), Proposed);

	// 集市挂着的（王买的价）
	TArray<FItemHandle> Listed;
	XWMarket::GetListed(World, Data.City, Listed);
	const FPersonHandle King = World.GetRulerOf(Civ);
	TArray<TSharedPtr<FJsonValue>> Market;
	for (FItemHandle H : Listed)
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("name"), XWItems::Describe(World, H));
		E->SetNumberField(TEXT("price"), XWMarket::GetPrice(World, Data.City, H, King));
		Market.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("market"), Market);

	// 年账（今年到现在、去年）：应交、实交、截留、贪
	if (const FCityRevenue* R = XWRevenue::Find(World, Data.City))
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetObjectField(TEXT("due"), YieldsJson(R->Due));
		E->SetObjectField(TEXT("paid"), YieldsJson(R->Paid));
		E->SetObjectField(TEXT("withheld"), YieldsJson(R->Withheld));
		E->SetObjectField(TEXT("graft"), YieldsJson(R->Graft));
		E->SetObjectField(TEXT("lastDue"), YieldsJson(R->LastDue));
		E->SetObjectField(TEXT("lastPaid"), YieldsJson(R->LastPaid));
		E->SetObjectField(TEXT("lastWithheld"), YieldsJson(R->LastWithheld));
		E->SetObjectField(TEXT("lastGraft"), YieldsJson(R->LastGraft));
		O->SetObjectField(TEXT("ledger"), E);
	}
	O->SetBoolField(TEXT("own"), City && City->Civilization == Civ);
	if (!City) { return O; }

	// 住房与粮（L9c 地图与人口，界面统一更新 B3）：住房的来源拆开；粮 = 产 − 吃，长下一人要多少、存了多少
	{
		const TSharedRef<FJsonObject> G = MakeShared<FJsonObject>();
		G->SetNumberField(TEXT("pop"), City->Citizens.Num());
		G->SetNumberField(TEXT("housing"), World.ComputeCityHousing(Data.City));   // 现算（存的那份每回合末才重算，开局第一回合还没算王座的）
		G->SetNumberField(TEXT("base"), City->BaseHousing);
		G->SetNumberField(TEXT("buildings"), XWModifiers::Apply(World, FModifierTarget::OfCity(Data.City), TEXT("Housing"), 0.0f));
		G->SetNumberField(TEXT("districts"), World.GetDistricts().GetCityDistrictHousing(Data.City, World.GetMap()));
		G->SetNumberField(TEXT("improvements"), World.GetCityImprovementHousing(Data.City));
		G->SetNumberField(TEXT("produce"), Y.Get(EYieldType::Food));
		G->SetNumberField(TEXT("eat"), City->Citizens.Num() * World.GrowthParams.FoodPerCitizen);
		G->SetNumberField(TEXT("need"), XWCityGrowth::GetFoodRequiredForNextPop(City->Citizens.Num(), World.GrowthParams));
		G->SetNumberField(TEXT("stock"), City->FoodStockpile);
		O->SetObjectField(TEXT("growthInfo"), G);
	}
	// 凝固理性（界面统一更新 B2）：按本国现在的算（星「林中秘语」「天穹之眼」改回合与件数）
	if (const FProjectDef* Condense = XWProject::Find(TEXT("CondenseReason")))
	{
		const TSharedRef<FJsonObject> C = MakeShared<FJsonObject>();
		C->SetNumberField(TEXT("turns"), XWProject::GetTurns(World, Data.City, *Condense));
		C->SetNumberField(TEXT("faith"), XWProject::GetCostAmount(World, City->Civilization, *Condense));
		C->SetNumberField(TEXT("pieces"), XWProject::GetCondensePieces(World, City->Civilization));
		O->SetObjectField(TEXT("condense"), C);
	}
	// 市民（界面统一更新 B4）：一人一行，按耕地 / 专家 / 外派分组；锁岗、神授标出来
	{
		TArray<TSharedPtr<FJsonValue>> People;
		auto Add = [&](FPersonHandle H, const TCHAR* Role, const FString& Where)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P) { return; }
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("h"), XWWebCityTopicImpl::WebHandle(H.Index, H.Generation));
			E->SetStringField(TEXT("name"), XWFamily::GetDisplayName(World, H));
			E->SetStringField(TEXT("role"), Role);
			E->SetStringField(TEXT("where"), Where);
			E->SetStringField(TEXT("rank"), GetSequenceRankName(P->Rank));
			E->SetBoolField(TEXT("locked"), P->bPostLocked);
			E->SetBoolField(TEXT("granted"), P->bGranted);
			People.Add(MakeShared<FJsonValueObject>(E));
		};
		for (FPersonHandle H : City->Citizens)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P) { continue; }
			const FDistrictHandle D = World.GetDistricts().GetSpecialistDistrict(H);
			const int32* Work = City->WorkAssignments.Find(H);
			if (D.IsSet()) { const FDistrict* Dist = World.GetDistricts().Find(D); Add(H, TEXT("specialist"), Dist ? GetDistrictTypeName(Dist->Type) : FString()); }
			else if (Work) { const FHexOffset Off = World.GetGrid().ToOffset(*Work); Add(H, TEXT("tile"), FString::Printf(TEXT("%d,%d"), Off.Col, Off.Row)); }
			else { Add(H, XWLifeStage::IsAdult(*P) ? TEXT("idle") : TEXT("minor"), FString()); }
		}
		for (const TPair<FPersonHandle, FPersonJob>& J : World.PersonJobs)
		{
			if (J.Value.Home == Data.City && !City->Citizens.Contains(J.Key)) { Add(J.Key, TEXT("out"), GetPersonJobKindName(J.Value.Kind)); }
		}
		O->SetArrayField(TEXT("people"), People);
	}
	// 抄录图纸（界面统一更新 C3）：本国解开了、能抄的那几张；写别国几国没有
	{
		TArray<TSharedPtr<FJsonValue>> Copy;
		TArray<FCivilizationHandle> Known;
		XWDiplomacy::GetKnownCivilizations(World, City->Civilization, Known);
		for (const FNeutralSkillDef& Def : XWNeutralSkills::GetAll())
		{
			if (XWProject::CheckCopy(World, Data.City, Def.Id) != EProjectResult::Ok) { continue; }
			int32 Lack = 0;
			for (FCivilizationHandle K : Known) { const FCivilization* KC = World.GetEntities().FindCivilization(K); if (K != City->Civilization && KC && !XWSkillResearch::Knows(*KC, Def.Id)) { ++Lack; } }
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("id"), Def.Id.ToString());
			E->SetStringField(TEXT("name"), Def.Name);
			E->SetStringField(TEXT("grade"), GetSkillGradeName(Def.Grade));
			E->SetNumberField(TEXT("lack"), Lack);
			Copy.Add(MakeShared<FJsonValueObject>(E));
		}
		O->SetArrayField(TEXT("copy"), Copy);
	}
	return O;
}
