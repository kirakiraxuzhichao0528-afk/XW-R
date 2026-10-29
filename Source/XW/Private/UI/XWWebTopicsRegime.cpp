// Copyright Epic Games, Inc. All Rights Reserved.

// 体制与朝廷页的话题 `regime`（第一版落地 L9a-8），说明见头文件

#include "UI/XWWebTopicsRegime.h"

#include "UI/SXWPolicyPanel.h"
#include "Core/XWText.h"
#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/EntityRegistry.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "World/Factions.h"
#include "World/Family.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "World/Policies.h"
#include "World/Regime.h"
#include "World/Revenue.h"
#include "World/XWWorld.h"

namespace XWWebRegimeTopicImpl
{
	TArray<TSharedPtr<FJsonValue>> Strings(const TArray<FString>& In)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FString& S : In) { Out.Add(MakeShared<FJsonValueString>(S)); }
		return Out;
	}

	TArray<TSharedPtr<FJsonValue>> Choices(const TArray<FXWPolicyChoice>& In)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FXWPolicyChoice& C : In)
		{
			const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
			E->SetStringField(TEXT("id"), C.Id.ToString());
			E->SetStringField(TEXT("title"), C.Title);
			E->SetArrayField(TEXT("lines"), Strings(C.Lines));
			E->SetStringField(TEXT("button"), C.Button);
			E->SetBoolField(TEXT("enabled"), C.bEnabled);
			E->SetStringField(TEXT("why"), C.Why);
			E->SetBoolField(TEXT("confirm"), C.bConfirm);
			E->SetBoolField(TEXT("current"), C.bCurrent);
			Out.Add(MakeShared<FJsonValueObject>(E));
		}
		return Out;
	}

	/** 派系实力的线（`Params.csv` Factions.PowerLine）：规则层没公开参数结构，界面读一次表，只用来画线 */
	float PowerLine()
	{
		static float Line = -1.0f;
		if (Line < 0.0f)
		{
			Line = 0.8f;
			TArray<FString> Lines;
			FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectContentDir() / TEXT("XW/Data/Params.csv")));
			for (const FString& L : Lines) { if (L.StartsWith(TEXT("Factions,PowerLine,"))) { TArray<FString> C; L.ParseIntoArray(C, TEXT(","), false); if (C.Num() >= 3) { Line = FCString::Atof(*C[2]); } } }
		}
		return Line;
	}

	FString PolicyName(const FPolicyDef* D, FName Id) { return D ? D->DisplayName : Id.ToString(); }
}

TSharedPtr<FJsonObject> XWWebRegimeTopic::Build(const FXWWorld& World, FCivilizationHandle Civ, const FXWPolicySelection& Sel)
{
	using namespace XWWebRegimeTopicImpl;
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	FXWPolicySelection S0 = Sel, S1 = Sel, S2 = Sel;
	S0.Page = 0;
	S1.Page = 1;
	S2.Page = 2;
	S1.ReplaceHolder = FPersonHandle();
	S2.ReplaceHolder = FPersonHandle();
	FXWPolicyPanelData P0, P1, P2;
	XWPolicyPanel::Build(World, Civ, S0, P0);
	O->SetBoolField(TEXT("valid"), P0.bValid);
	if (!P0.bValid) { return O; }
	XWPolicyPanel::Build(World, Civ, S1, P1);
	XWPolicyPanel::Build(World, Civ, S2, P2);
	const int32 Turn = World.GetCurrentTurn();

	// 政体与职位（第 0 页）
	O->SetStringField(TEXT("header"), P0.Header);
	O->SetStringField(TEXT("priceLine"), P0.PriceLine);
	O->SetStringField(TEXT("notice"), P0.Notice);
	O->SetArrayField(TEXT("regimes"), Choices(P0.Regimes));
	O->SetArrayField(TEXT("officers"), Choices(P0.Officers));
	O->SetStringField(TEXT("replaceTitle"), P0.ReplaceTitle);
	O->SetArrayField(TEXT("candidates"), Choices(P0.Candidates));
	// 方略与圣训（第 1 页）
	TArray<TSharedPtr<FJsonValue>> Methods;
	for (const FXWMethodGroupView& G : P1.Methods)
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("title"), G.Title);
		E->SetBoolField(TEXT("unlocked"), G.bUnlocked);
		E->SetArrayField(TEXT("choices"), Choices(G.Choices));
		Methods.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("methods"), Methods);
	// 教会（第 2 页）
	const TSharedRef<FJsonObject> Church = MakeShared<FJsonObject>();
	Church->SetStringField(TEXT("notice"), P2.Notice);
	Church->SetArrayField(TEXT("lines"), Strings(P2.ChurchLines));
	Church->SetArrayField(TEXT("regimes"), Choices(P2.Regimes));
	TArray<TSharedPtr<FJsonValue>> Sects;
	for (const FXWChurchSectView& V : P2.Sects)
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("title"), V.Title);
		E->SetArrayField(TEXT("lines"), Strings(V.Lines));
		E->SetBoolField(TEXT("strongest"), V.bStrongest);
		Sects.Add(MakeShared<FJsonValueObject>(E));
	}
	Church->SetArrayField(TEXT("sects"), Sects);
	O->SetObjectField(TEXT("church"), Church);

	// 国策：槽、立着的、在推的、能立的（立、撤走指令 EnactPolicy / RevokePolicy）
	const TSharedRef<FJsonObject> Pol = MakeShared<FJsonObject>();
	Pol->SetNumberField(TEXT("slots"), XWRegime::GetPolicySlots(World, Civ));
	Pol->SetNumberField(TEXT("used"), XWPolicies::CountUsed(World, Civ));
	TArray<const FPolicyDef*> Enacted;
	XWPolicies::GetEnacted(World, Civ, Enacted);
	TArray<TSharedPtr<FJsonValue>> EnList;
	for (const FPolicyDef* D : Enacted)
	{
		if (!D || D->bDirection) { continue; }
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("id"), D->Id.ToString());
		E->SetStringField(TEXT("name"), D->DisplayName);
		E->SetStringField(TEXT("desc"), D->Description);
		const EPolicyResult R = XWPolicies::CanRevoke(World, Civ, D->Id);
		E->SetBoolField(TEXT("canRevoke"), R == EPolicyResult::Ok);
		E->SetStringField(TEXT("why"), R == EPolicyResult::Ok ? FString() : GetPolicyResultName(R));
		EnList.Add(MakeShared<FJsonValueObject>(E));
	}
	Pol->SetArrayField(TEXT("enacted"), EnList);
	int32 Stage = 0, Blocked = 0;
	const FName Pushing = XWPolicies::GetPushing(World, Civ, &Stage, &Blocked);
	if (!Pushing.IsNone())
	{
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("id"), Pushing.ToString());
		E->SetStringField(TEXT("name"), PolicyName(XWPolicies::Find(Pushing), Pushing));
		E->SetNumberField(TEXT("stage"), Stage);
		E->SetNumberField(TEXT("blocked"), Blocked);
		Pol->SetObjectField(TEXT("pushing"), E);
	}
	TArray<TSharedPtr<FJsonValue>> Avail;
	for (const FPolicyDef& D : XWPolicies::GetAll())
	{
		if (D.bDirection || D.Id == Pushing || Enacted.Contains(&D) || !XWPolicies::IsUnlocked(World, Civ, D)) { continue; }
		const EPolicyResult R = XWPolicies::CanEnact(World, Civ, D.Id);
		if (R == EPolicyResult::WrongRegime || R == EPolicyResult::Locked || R == EPolicyResult::Unknown) { continue; }   // 别的政体的、没解锁的不列
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("id"), D.Id.ToString());
		E->SetStringField(TEXT("name"), D.DisplayName);
		E->SetStringField(TEXT("desc"), D.Description);
		E->SetBoolField(TEXT("ok"), R == EPolicyResult::Ok);
		E->SetStringField(TEXT("why"), R == EPolicyResult::Ok ? FString() : GetPolicyResultName(R));
		Avail.Add(MakeShared<FJsonValueObject>(E));
	}
	Pol->SetArrayField(TEXT("available"), Avail);
	O->SetObjectField(TEXT("policies"), Pol);

	// 派系（本国的）
	TArray<TSharedPtr<FJsonValue>> Facs;
	for (const FFactionState& F : World.Factions.List)
	{
		if (F.Civ != Civ) { continue; }
		const FPersonHandle Head = XWFactions::GetHead(World, F.Org);
		TArray<FPersonHandle> Members;
		XWFactions::GetMembers(World, F.Org, Members);
		if (!Head.IsSet() && Members.Num() == 0) { continue; }
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("head"), Head.IsSet() ? XWFamily::GetDisplayName(World, Head) : FString());
		TArray<FString> Names;
		for (FPersonHandle M : Members) { if (M != Head) { Names.Add(XWFamily::GetDisplayName(World, M)); } }
		E->SetArrayField(TEXT("members"), Strings(Names));
		E->SetNumberField(TEXT("power"), XWFactions::GetPower(World, F.Org));
		E->SetNumberField(TEXT("discontent"), XWFactions::GetDiscontent(World, F.Org));
		E->SetNumberField(TEXT("backlash"), F.BacklashUntil != INDEX_NONE ? FMath::Max(0, F.BacklashUntil - Turn) : 0);
		E->SetBoolField(TEXT("petition"), F.Petition != INDEX_NONE);
		E->SetStringField(TEXT("claimant"), F.Claimant.IsSet() ? XWFamily::GetDisplayName(World, F.Claimant) : FString());
		Facs.Add(MakeShared<FJsonValueObject>(E));
	}
	O->SetArrayField(TEXT("factions"), Facs);
	O->SetNumberField(TEXT("powerLine"), PowerLine());

	// 三级持有：王个人、国库、各城的城库与城主的截留 / 贪 / 查出
	const TSharedRef<FJsonObject> Hold = MakeShared<FJsonObject>();
	const FPersonHandle King = World.GetRulerOf(Civ);
	Hold->SetNumberField(TEXT("king"), XWHoldings::Get(World, FHolder::OfPerson(King), EYieldType::Gold));
	Hold->SetNumberField(TEXT("treasury"), XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold));
	TArray<FCityHandle> Cities;
	World.GetCities().GetCitiesOf(Civ, Cities);
	TArray<TSharedPtr<FJsonValue>> CityList;
	for (FCityHandle H : Cities)
	{
		const FCity* C = World.GetCities().Find(H);
		if (!C || C->bIsCapital) { continue; }
		const FPersonHandle Gov = XWGovernor::GetGovernor(World, H);
		const TSharedRef<FJsonObject> E = MakeShared<FJsonObject>();
		E->SetStringField(TEXT("name"), C->Name);
		E->SetNumberField(TEXT("gold"), XWHoldings::Get(World, XWHoldings::OfCity(World, H), EYieldType::Gold));
		E->SetStringField(TEXT("governor"), Gov.IsSet() ? XWFamily::GetDisplayName(World, Gov) : FString());
		E->SetNumberField(TEXT("withhold"), Gov.IsSet() ? XWRevenue::GetWithholdRate(World, Gov) : 0.0f);
		E->SetNumberField(TEXT("graft"), Gov.IsSet() ? XWRevenue::GetGraftRate(World, Gov) : 0.0f);
		E->SetNumberField(TEXT("exposed"), Gov.IsSet() ? XWRevenue::GetExposed(World, Gov) : 0.0f);
		CityList.Add(MakeShared<FJsonValueObject>(E));
	}
	Hold->SetArrayField(TEXT("cities"), CityList);
	O->SetObjectField(TEXT("holdings"), Hold);
	return O;
}
