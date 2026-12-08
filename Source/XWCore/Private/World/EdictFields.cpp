// Copyright Epic Games, Inc. All Rights Reserved.

// 谕令单的对象与栏：每道敕令除了对象、承办人还要填哪几栏（Edicts.csv 的 Fields），各栏的候选从哪来、挑了写进指令哪一格；
// 「现在有没有能下的」挨个对象试一遍检查。玩家的谕令单、神谕发牌、开发命令 XW.Edict.Probe 共用，只读。

#include "World/Edicts.h"
#include "World/EdictActionsShared.h"

#include "Algo/StableSort.h"
#include "Core/XWText.h"
#include "Entity/BuildingTypes.h"
#include "Entity/LifeStage.h"
#include "Progress/ProgressTree.h"
#include "Progress/CivilizationProgress.h"
#include "World/Bonds.h"
#include "World/Captives.h"
#include "World/CityPlans.h"
#include "World/Documents.h"
#include "World/Family.h"
#include "World/Holdings.h"
#include "World/Institutions.h"
#include "World/Items.h"
#include "World/Network.h"
#include "World/Offices.h"
#include "World/Pacts.h"
#include "World/Policies.h"
#include "World/ResourceTypes.h"
#include "World/XWWorld.h"

namespace XWEdicts
{
namespace FieldsImpl   // 合并编译不和别的 .cpp 的匿名命名空间撞名
{
	using namespace Shared;

	const FName FOffice(TEXT("Office"));
	const FName FDuty(TEXT("Duty"));
	const FName FPolicy(TEXT("Policy"));
	const FName FLuxury(TEXT("Luxury"));
	const FName FItem(TEXT("Item"));
	const FName FPartner(TEXT("Partner"));
	const FName FMode(TEXT("Mode"));
	const FName FFief(TEXT("Fief"));
	const FName FDeceased(TEXT("Deceased"));
	const FName FRank(TEXT("Rank"));
	const FName FGoods(TEXT("Goods"));
	const FName FStar(TEXT("Star"));
	const FName FCase(TEXT("Case"));
	const FName FAmount(TEXT("Amount"));
	const FName FForeign(TEXT("Foreign"));
	const FName FOfficials(TEXT("Officials"));
	const FName FPlan(TEXT("Plan"));
	const FName FOfficer(TEXT("Officer"));
	const FName FOtherCiv(TEXT("OtherCiv"));
	const FName FWarGoal(TEXT("WarGoal"));

	/** 挨个试的上限：对象几个、每栏几样、承办人几位（一道敕令最多试 128 × 3 × 3 次检查；对象原来只试 24 个，本国人一多拆散、调解、收回恩宠有对象也被灰掉） */
	constexpr int32 TryTargets = 128;
	constexpr int32 TryChoices = 3;
	constexpr int32 TryActors = 3;

	FText TextOr(const FString& Key, const FString& Fallback)
	{
		return XWText::Has(*Key) ? XWText::Get(*Key) : FText::FromString(Fallback);
	}

	FText PersonName(const FXWWorld& World, FPersonHandle H)
	{
		return FText::FromString(XWFamily::GetDisplayName(World, H));
	}

	FText OfficeName(FName Office) { return TextOr(TEXT("Offices.") + Office.ToString() + TEXT(".Name"), Office.ToString()); }

	FText OfficeOf(const FXWWorld& World, FPersonHandle H)
	{
		const FOfficeDef* O = XWOffices::GetOffice(World, H);
		return O ? OfficeName(O->Id) : FText::GetEmpty();
	}

	FText CityName(const FXWWorld& World, FCityHandle H)
	{
		const FCity* C = World.GetCities().Find(H);
		return C ? FText::FromString(C->Name) : FText::GetEmpty();
	}

	FText CivName(const FXWWorld& World, FCivilizationHandle H)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(H);
		return C ? FText::FromString(C->Name) : FText::GetEmpty();
	}

	bool Has(const FEdictDef& Def, FName Field) { return Def.Fields.Contains(Field); }

	bool Met(const FXWWorld& World, FCivilizationHandle A, FCivilizationHandle B)
	{
		return XWNetwork::HasLabel(World, FNetNode::Of(A), TEXT("Met"), FNetNode::Of(B));
	}

	void AddPerson(const FXWWorld& World, FPersonHandle H, TArray<FEdictChoice>& Out, const FText& Sub)
	{
		FEdictChoice C;
		C.Person = H;
		C.Name = PersonName(World, H);
		C.Sub = Sub;
		Out.Add(MoveTemp(C));
	}

	/** 本国站得住的成年人（不是主角），有官的在前 */
	void OwnAdults(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Except, TArray<FEdictChoice>& Out)
	{
		TArray<FEdictChoice> Officers, Others;
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
		{
			if (H == Except || P.Civilization != Civ || P.bProtagonist || P.IsMonster() || !XWLifeStage::IsAdult(P)) { return; }
			const bool bOfficer = XWOffices::GetOffice(World, H) != nullptr;
			AddPerson(World, H, bOfficer ? Officers : Others, OfficeOf(World, H));
		});
		Out.Append(Officers);
		Out.Append(Others);
	}

	// --- 各栏的候选 ---

	void OfficeChoices(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& Draft, TArray<FEdictChoice>& Out)
	{
		for (const FOfficeDef& O : XWOffices::GetAll())
		{
			if (O.Seats == 0 || !XWOffices::IsOfficeOpen(World, Civ, O)) { continue; }
			TArray<FPersonHandle> Holders;
			XWOffices::GetHolders(World, Civ, O.Id, Holders);
			const int32 Limit = XWOffices::GetSeatLimit(World, Civ, O);
			if (Holders.Num() >= Limit) { continue; }
			if (Draft.Target.IsSet() && XWOffices::CanAppointOffice(World, Civ, Draft.Target, O.Id) != EAppointOfficeResult::Ok) { continue; }
			FEdictChoice C;
			C.Id = O.Id;
			C.Name = OfficeName(O.Id);
			C.Sub = FText::FromString(XWText::Fmt(TEXT("Edict.Field.Seats"), TEXT("N"), XWText::Int(Holders.Num()), TEXT("Max"), XWText::Int(Limit)));
			Out.Add(MoveTemp(C));
		}
	}

	void DutyChoices(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& Draft, TArray<FEdictChoice>& Out)
	{
		for (FName Duty : GetDutyKinds())
		{
			if (XWInstitutions::IsDutyTakenOver(World, Civ, Duty)) { continue; }
			FEdictChoice C;
			C.Id = Duty;
			C.Name = TextOr(TEXT("InstitutionDuties.") + Duty.ToString() + TEXT(".Name"), Duty.ToString());
			const FPersonHandle Now = XWInstitutions::GetAssignee(World, Civ, Duty);
			C.Sub = Now.IsSet() ? FText::FromString(XWText::Fmt(TEXT("Edict.Field.DutyNow"), TEXT("Who"), PersonName(World, Now))) : XWText::Get(TEXT("Edict.Field.DutyEmpty"));
			if (Draft.Target.IsSet())   // 挑了人：这件职守他担不担得了（首都的事要人在首都、武官常年在外……）
			{
				FXWCommand Try = Draft;
				Try.Ids.Reset();
				Try.Ids.Add(Duty);
				const FCommandResult R = CheckAssignDuty(World, Civ, Try);
				if (!R.bOk) { C.Blocked = FText::FromString(R.Text); }
			}
			Out.Add(MoveTemp(C));
		}
	}

	void PolicyChoices(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, TArray<FEdictChoice>& Out)
	{
		const bool bRevoke = Def.Verb == ECommandVerb::RevokePolicy;
		for (const FPolicyDef& P : XWPolicies::GetAll())
		{
			const EPolicyResult R = bRevoke ? XWPolicies::CanRevoke(World, Civ, P.Id) : XWPolicies::CanEnact(World, Civ, P.Id);
			if (R != EPolicyResult::Ok) { continue; }
			FEdictChoice C;
			C.Id = P.Id;
			C.Name = TextOr(TEXT("Policies.") + P.Id.ToString() + TEXT(".Name"), P.Id.ToString());
			Out.Add(MoveTemp(C));
		}
	}

	void LuxuryChoices(const FXWWorld& World, FCivilizationHandle Civ, TArray<FEdictChoice>& Out)
	{
		const FCivilization* C = World.GetEntities().FindCivilization(Civ);
		if (!C) { return; }
		TArray<FName> Keys;
		C->ResourceStockpile.GetKeys(Keys);
		Keys.Sort(FNameLexicalLess());
		for (FName Id : Keys)
		{
			const FResourceDefinition* Res = XWResources::Find(Id);
			if (!Res || Res->Class != EResourceClass::Luxury || C->ResourceStockpile.FindRef(Id) < 1.0f) { continue; }
			FEdictChoice X;
			X.Id = Id;
			X.Name = TextOr(TEXT("Resources.") + Id.ToString() + TEXT(".Name"), Id.ToString());
			X.Sub = XWText::Int(FMath::FloorToInt(C->ResourceStockpile.FindRef(Id)));
			Out.Add(MoveTemp(X));
		}
	}

	void ItemChoices(const FXWWorld& World, FCivilizationHandle Civ, TArray<FEdictChoice>& Out)
	{
		const FCityHandle Capital = World.GetCities().GetCapitalOf(Civ);
		TArray<FItemHandle> Here;
		XWItems::GetAt(World, FItemLocation::InCity(Capital), Here);
		for (FItemHandle H : Here)
		{
			const FItemInstance* It = World.Items.Find(H);
			const FItemDef* D = It ? XWItems::FindDef(It->DefId) : nullptr;
			if (!D || !(D->Category == XWItems::GetAppeasementCategory() || D->Category == XWItems::GetEquipmentCategory() || D->Tags.Contains(FName(TEXT("Giftable"))))) { continue; }
			FEdictChoice C;
			C.Item = H;
			C.Name = FText::FromString(D->DisplayName);
			Out.Add(MoveTemp(C));
		}
	}

	/** 另一个人：本国成年人；成全、拆散把对象的恋人排前，调解把和对象有仇怨到线的排前（试栏只试前几位，不排会把有对象的判成没有） */
	void PartnerChoices(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, const FXWCommand& Draft, TArray<FEdictChoice>& Out)
	{
		OwnAdults(World, Civ, Draft.Target, Out);
		const FPersonHandle T = Draft.Target;
		if (!T.IsSet()) { return; }
		TFunction<bool(FPersonHandle)> First;
		if (Def.Id == FName(TEXT("PermitMarriage")) || Def.Id == FName(TEXT("Separate"))) { First = [&World, T](FPersonHandle B) { return XWNetwork::HasLabel(World, FNetNode::Of(T), TEXT("Lover"), FNetNode::Of(B)); }; }
		else if (Def.Id == FName(TEXT("Mediate"))) { const float Line = Params().MediateFeud; First = [&World, T, Line](FPersonHandle B) { return FMath::Max(XWBonds::GetHate(World, T, B), XWBonds::GetHate(World, B, T)) >= Line; }; }
		if (First) { Algo::StableSortBy(Out, [&First](const FEdictChoice& C) { return First(C.Person) ? 0 : 1; }); }
	}

	/** 被换下的人：本国有官的（不是对象本人） */
	void OfficerChoices(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& Draft, TArray<FEdictChoice>& Out)
	{
		World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
		{
			if (H == Draft.Target || P.Civilization != Civ || P.IsMonster()) { return; }
			if (const FOfficeDef* O = XWOffices::GetOffice(World, H)) { AddPerson(World, H, Out, OfficeName(O->Id)); }
		});
	}

	/** 对方那一国：见过的别国 */
	/** 宣战、突袭的战争目标：每种目标照规则兜底的挑法挑一个能提的（城、人、圣地是哪一个，钱是多少金币）；规则会挑的那一种排第一 */
	/**
	 * 战争目标：规则挑的那一种排第一（默认）；再列能提的全部——夺城列对方每座非首都城（不要求本国见过，离我首都近的在前），
	 * 交出一人列对方每个能交的人（有官职的在前），索要钱财、夺取圣地、迫其称臣照规则挑
	 */
	void WarGoalChoices(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& Draft, TArray<FEdictChoice>& Out)
	{
		if (!Draft.TargetCiv.IsSet()) { return; }
		TArray<FWarRecord> Goals;
		auto AddGoal = [&Goals](const FWarRecord& R)
		{
			const bool bDup = Goals.ContainsByPredicate([&R](const FWarRecord& G) { return G.Kind == R.Kind && G.City == R.City && G.Person == R.Person && G.Tile == R.Tile; });
			if (!bDup) { Goals.Add(R); }
		};
		FWarRecord Best;
		if (XWPacts::PickGoal(World, Civ, Draft.TargetCiv, TArray<EWarGoalKind>(), Best)) { AddGoal(Best); }
		FWarRecord Probe;
		Probe.By = Civ;
		Probe.Target = Draft.TargetCiv;
		for (int32 K = 0; K < static_cast<int32>(EWarGoalKind::Num); ++K)
		{
			const EWarGoalKind Kind = static_cast<EWarGoalKind>(K);
			Probe.Kind = static_cast<uint8>(Kind);
			if (Kind == EWarGoalKind::City)
			{
				const FCity* Home = World.GetCities().Find(World.GetCities().GetCapitalOf(Civ));
				TArray<FCityHandle> Theirs;
				World.GetCities().GetCitiesOf(Draft.TargetCiv, Theirs);
				auto DistOf = [&World, Home](FCityHandle H) { const FCity* C = World.GetCities().Find(H); return C && Home ? World.GetGrid().GetDistance(C->CenterTile, Home->CenterTile) : MAX_int32; };
				Algo::StableSortBy(Theirs, DistOf);
				for (FCityHandle H : Theirs)
				{
					FWarRecord R = Probe;
					R.City = H;
					if (XWPacts::IsGoalValid(World, R)) { AddGoal(R); }
				}
			}
			else if (Kind == EWarGoalKind::Person)
			{
				const FCivilization* Them = World.GetEntities().FindCivilization(Draft.TargetCiv);
				if (!Them) { continue; }
				TArray<FPersonHandle> People = Them->People;
				Algo::StableSortBy(People, [&World](FPersonHandle H) { return XWOffices::GetOffice(World, H) ? 0 : 1; });
				for (FPersonHandle H : People)
				{
					FWarRecord R = Probe;
					R.Person = H;
					if (XWPacts::IsGoalValid(World, R)) { AddGoal(R); }
				}
			}
			else
			{
				FWarRecord R;
				if (XWPacts::PickGoal(World, Civ, Draft.TargetCiv, TArray<EWarGoalKind>{ Kind }, R)) { AddGoal(R); }
			}
		}
		for (const FWarRecord& R : Goals)
		{
			const EWarGoalKind Kind = static_cast<EWarGoalKind>(R.Kind);
			const FString Id = GetWarGoalKindId(Kind);
			FEdictChoice C;
			C.Id = FName(*Id);
			C.City = R.City;
			C.Person = R.Person;
			C.Tile = R.Tile;
			const FText Goal = XWText::Get(*(TEXT("WarGoals.") + Id + TEXT(".Name")));
			FText What;
			if (Kind == EWarGoalKind::Gold) { What = FText::FromString(XWText::Fmt(TEXT("Edict.WarGoal.Gold"), TEXT("N"), XWText::Int(FMath::RoundToInt(R.Amount)))); }   // 钱写明金币
			else if (Kind == EWarGoalKind::City && R.City.IsSet()) { What = CityName(World, R.City); }
			else if (Kind == EWarGoalKind::Person && R.Person.IsSet()) { What = PersonName(World, R.Person); }
			C.Name = What.IsEmpty() ? Goal : FText::FromString(XWText::Fmt(TEXT("Edict.WarGoal.Detail"), TEXT("Goal"), Goal, TEXT("What"), What));
			Out.Add(MoveTemp(C));
		}
	}

	void OtherCivChoices(const FXWWorld& World, FCivilizationHandle Civ, TArray<FEdictChoice>& Out)
	{
		World.GetEntities().ForEachCivilization([&](FCivilizationHandle O, const FCivilization&)
		{
			if (O == Civ || !Met(World, Civ, O)) { return; }
			FEdictChoice C; C.Civ = O; C.Name = CivName(World, O); Out.Add(MoveTemp(C));
		});
	}

	void ModeChoices(TArray<FEdictChoice>& Out)
	{
		for (int32 I = 0; I < 2; ++I)
		{
			FEdictChoice C;
			C.Slot = I;
			C.Name = XWText::Get(I == 0 ? TEXT("Edict.Field.ModeExile") : TEXT("Edict.Field.ModeDemote"));
			Out.Add(MoveTemp(C));
		}
	}

	void FiefChoices(const FXWWorld& World, FCivilizationHandle Civ, TArray<FEdictChoice>& Out)
	{
		TArray<FCityHandle> Own;
		World.GetCities().GetCitiesOf(Civ, Own);
		for (FCityHandle H : Own)
		{
			const FCity* City = World.GetCities().Find(H);
			if (!City || City->bIsCapital) { continue; }
			FEdictChoice C;
			C.City = H;
			C.Name = CityName(World, H);
			Out.Add(MoveTemp(C));
		}
	}

	void DeceasedChoices(const FXWWorld& World, FCivilizationHandle Civ, TArray<FEdictChoice>& Out)
	{
		TArray<FPersonHandle> Keys;
		World.Deceased.GetKeys(Keys);
		Keys.Sort([&World](FPersonHandle A, FPersonHandle B) { return World.Deceased[A].DiedTurn > World.Deceased[B].DiedTurn; });   // 新死的在前
		for (FPersonHandle H : Keys)
		{
			const FDeceasedRecord* R = OwnDeceased(World, Civ, H);
			if (!R) { continue; }
			FEdictChoice C;
			C.Person = H;
			C.Name = FText::FromString(R->Name);
			C.Sub = FText::FromString(XWText::Fmt(TEXT("Edict.Field.DiedYear"), TEXT("N"), XWText::Int(R->DiedTurn)));
			Out.Add(MoveTemp(C));
		}
	}

	void RankChoices(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& Draft, TArray<FEdictChoice>& Out)
	{
		const FDeceasedRecord* R = OwnDeceased(World, Civ, Draft.Target);
		const int32 From = R ? static_cast<int32>(R->PosthumousRank) + 1 : 1;
		for (int32 I = From; I <= 5; ++I)
		{
			FEdictChoice C;
			C.Slot = I;
			C.Name = XWText::Get(*FString::Printf(TEXT("UI.Person.Peer%d"), I));
			Out.Add(MoveTemp(C));
		}
	}

	void GoodsChoices(const FXWWorld& World, FCivilizationHandle Civ, TArray<FEdictChoice>& Out)
	{
		for (const TCHAR* Cat : { TEXT("Appeasement"), TEXT("Equipment") })
		{
			FEdictChoice C;
			C.Id = Cat;
			C.Name = XWText::Get(*(FString(TEXT("Edict.Field.Goods.")) + Cat));
			Out.Add(MoveTemp(C));
		}
		for (const FResourceDefinition& Res : XWResources::GetAll())
		{
			if (Res.Class != EResourceClass::Luxury && Res.Class != EResourceClass::Strategic) { continue; }
			FEdictChoice C;
			C.Id = Res.Name;
			C.Name = TextOr(TEXT("Resources.") + Res.Name.ToString() + TEXT(".Name"), Res.DisplayName);
			Out.Add(MoveTemp(C));
		}
	}

	void StarChoices(const FXWWorld& World, FCivilizationHandle Civ, const FXWCommand& Draft, TArray<FEdictChoice>& Out)
	{
		const FCivilization* Mine = World.GetEntities().FindCivilization(Civ);
		const FCivilization* Theirs = World.GetEntities().FindCivilization(Draft.TargetCiv);
		if (!Mine) { return; }
		for (const FProgressNode& N : World.GetTrees().GetAllNodes())
		{
			if (!Mine->Progress.HasResearched(N.Id) || (Theirs && Theirs->Progress.HasResearched(N.Id))) { continue; }
			bool bReady = true;
			if (Theirs) { for (FName Pre : N.Prerequisites) { if (!Theirs->Progress.HasResearched(Pre)) { bReady = false; break; } } }
			if (!bReady) { continue; }
			FEdictChoice C;
			C.Id = N.Id;
			C.Name = FText::FromString(N.DisplayName);
			Out.Add(MoveTemp(C));
		}
	}

	void CaseChoices(const FXWWorld& World, FCivilizationHandle Civ, TArray<FEdictChoice>& Out)
	{
		for (const FDocCase& Case : World.Documents.Cases)
		{
			if (Case.Civ != Civ || !Case.IsOpen() || Case.InspectedTurn != INDEX_NONE) { continue; }
			FEdictChoice C;
			C.Slot = Case.Thread;
			C.Name = FText::FromString(XWText::Fmt(TEXT("Edict.Field.CaseNo"), TEXT("N"), XWText::Int(Case.Thread)));
			Out.Add(MoveTemp(C));
		}
	}

	/** 营建：这座分城里各栋楼的下一级（原地升级） */
	FText PlanName(const FCityPlanItem& I) { return FText::FromString(XWCityPlans::Describe(I)); }

	/** 营建能插的项：先列城主献策那一份（新区域、神迹带格，和营建祈愿同一套挑法），再补已有楼的升级 */
	void PlanChoices(const FXWWorld& World, const FXWCommand& Draft, TArray<FEdictChoice>& Out)
	{
		if (!Draft.TargetCity.IsSet()) { return; }
		TArray<FCityPlanItem> Suggested;
		XWCityPlans::Suggest(World, Draft.TargetCity, Suggested);
		for (const FCityPlanItem& I : Suggested)
		{
			if (XWCityPlans::IsDone(World, Draft.TargetCity, I)) { continue; }
			FEdictChoice C;
			C.Slot = static_cast<int32>(I.Kind);
			C.Id = I.Id;
			C.Tile = I.Tile;
			C.Name = PlanName(I);
			Out.Add(MoveTemp(C));
		}
		const FCity* City = World.GetCities().Find(Draft.TargetCity);
		const FCivilization* Owner = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
		TArray<FDistrictHandle> Ds;
		World.GetDistricts().GetDistrictsOf(Draft.TargetCity, Ds);
		for (FDistrictHandle H : Ds)
		{
			const FDistrict* D = World.GetDistricts().Find(H);
			const FBuildingDef* Next = D ? XWBuilding::FindNext(D->Building) : nullptr;
			if (!Next || !Owner || !XWProgress::IsUnlocked(EUnlockType::Building, Next->Id, Owner->Progress, World.GetTrees())) { continue; }   // 下一级还没解锁（星位图没点亮）不列
			if (Out.ContainsByPredicate([Next](const FEdictChoice& X) { return X.Slot == static_cast<int32>(ECityPlanKind::Building) && X.Id == Next->Id; })) { continue; }   // 献策里已列
			FEdictChoice C;
			C.Slot = static_cast<int32>(ECityPlanKind::Building);
			C.Id = Next->Id;
			C.Name = TextOr(TEXT("Buildings.") + Next->Id.ToString() + TEXT(".Name"), Next->Id.ToString());
			Out.Add(MoveTemp(C));
		}
	}

	FCommandChecker& CommandChecker() { static FCommandChecker F = nullptr; return F; }
	FListChecker& ListChecker() { static FListChecker F = nullptr; return F; }

	/** 试金额：国库有多少拿多少，至多 50（预算类、借贷、援助、收买的「有没有能下的」） */
	float TryAmount(const FXWWorld& World, FCivilizationHandle Civ)
	{
		return FMath::Min(50.0f, FMath::FloorToFloat(XWHoldings::Get(World, FHolder::Treasury(Civ), EYieldType::Gold)));
	}

	bool IsExpand(FName Id)
	{
		return Id == FName(TEXT("SendExplore")) || Id == FName(TEXT("Explore")) || Id == FName(TEXT("SendFoundCity")) || Id == FName(TEXT("SendExpedition")) || Id == FName(TEXT("SendTrial"));
	}

	/** 对象之外要试的栏（金额、全体官员不用挑） */
	void PickableFields(const FEdictDef& Def, TArray<FName>& Out)
	{
		for (FName F : Def.Fields) { if (F != FAmount && F != FForeign && F != FOfficials && F != FDeceased) { Out.Add(F); } }
	}

	/** 一层一层试栏：每栏至多 TryChoices 样，最后试承办人；过了返回 true */
	bool TryFields(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, const TArray<FName>& Fields, int32 Index, FXWCommand& Draft, FXWCommand* OutDraft, FString& FirstWhy)
	{
		if (Index < Fields.Num())
		{
			TArray<FEdictChoice> Cs;
			ListFieldChoices(World, Civ, Def, Fields[Index], Draft, Cs);
			if (Cs.Num() == 0 && FirstWhy.IsEmpty() && Fields[Index] == FPolicy)   // 国策一样都选不了：照第一个不是「没解锁」的原因写（位满、同组已立……），都没解锁写没解锁
			{
				EPolicyResult Why = EPolicyResult::Locked;
				for (const FPolicyDef& P : XWPolicies::GetAll())
				{
					const EPolicyResult R = Def.Verb == ECommandVerb::RevokePolicy ? XWPolicies::CanRevoke(World, Civ, P.Id) : XWPolicies::CanEnact(World, Civ, P.Id);
					if (R != EPolicyResult::Ok && R != EPolicyResult::Locked) { Why = R; break; }
				}
				FirstWhy = GetPolicyResultName(Why);
				if (Why == EPolicyResult::Locked)   // 都没解锁：写出解锁国策最便宜的那颗星（规范 3.5：灰着写缺什么）
				{
					const FProgressNode* Best = nullptr;
					for (const FPolicyDef& P : XWPolicies::GetAll())
					{
						const FName Node = World.GetTrees().FindUnlockingNode(EUnlockType::Policy, P.Id);
						const FProgressNode* N = Node.IsNone() ? nullptr : World.GetTrees().FindNode(Node);
						if (N && (!Best || N->Cost < Best->Cost)) { Best = N; }
					}
					if (Best) { FirstWhy = XWText::Fmt(TEXT("Command.PolicyNeedStar"), TEXT("Star"), FText::FromString(Best->DisplayName)); }
				}
			}
			if (Cs.Num() == 0 && FirstWhy.IsEmpty()) { FirstWhy = XWText::Fmt(TEXT("Edict.Field.NoChoice"), TEXT("Field"), XWText::Get(*(TEXT("Edict.Field.Name.") + Fields[Index].ToString()))); }
			int32 Tried = 0;
			for (int32 I = 0; I < Cs.Num() && Tried < TryChoices; ++I)
			{
				if (!Cs[I].Blocked.IsEmpty()) { if (FirstWhy.IsEmpty()) { FirstWhy = Cs[I].Blocked.ToString(); } continue; }   // 照对象已判挑不了的不占试的次数
				++Tried;
				FXWCommand Next = Draft;
				ApplyField(Def, Fields[Index], Cs[I], Next);
				if (TryFields(World, Civ, Def, Fields, Index + 1, Next, OutDraft, FirstWhy)) { return true; }
			}
			return false;
		}
		TArray<FPersonHandle> Actors;
		if (NeedsActor(Def))
		{
			TArray<FEdictCandidate> Cands;
			GetCandidates(World, Civ, Def, Cands);
			for (int32 I = 0; I < Cands.Num() && I < TryActors; ++I) { Actors.Add(Cands[I].Person); }
			if (Actors.Num() == 0) { if (FirstWhy.IsEmpty()) { FirstWhy = XWText::Str(TEXT("Edict.Field.NoActor")); } return false; }
		}
		else { Actors.Add(FPersonHandle()); }
		for (FPersonHandle A : Actors)
		{
			FXWCommand Try = Draft;
			if (A.IsSet()) { Try.Actor = A; }
			if (!CommandChecker()) { return true; }   // 指令层没登记（只在单元里）：当能下
			const FCommandResult R = CommandChecker()(World, MakeCommand(World, Def, Try));
			if (R.bOk) { if (OutDraft) { *OutDraft = Try; } return true; }
			if (FirstWhy.IsEmpty()) { FirstWhy = R.Text; }
		}
		return false;
	}
}

using namespace FieldsImpl;

const TArray<FName>& GetFieldIds()
{
	static const TArray<FName> Ids = { FOffice, FDuty, FPolicy, FLuxury, FItem, FPartner, FMode, FFief, FDeceased, FRank, FGoods, FStar, FCase, FAmount, FForeign, FOfficials, FPlan, FOfficer, FOtherCiv, FWarGoal };
	return Ids;
}

bool NeedsActor(const FEdictDef& Def)
{
	return Def.Settle == EEdictSettle::Errand || (Def.Class == EEdictClass::Dispatch && !Def.bSolo);
}

void ListTargets(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, TArray<FEdictChoice>& Out)
{
	Out.Reset();
	if (Has(Def, FDeceased)) { DeceasedChoices(World, Civ, Out); return; }   // 故人：对象就是故人
	if (Def.Target == EEdictTarget::Person || Def.Target == EEdictTarget::PersonOrCiv)
	{
		OwnAdults(World, Civ, FPersonHandle(), Out);
		if (Has(Def, FForeign))   // 别国的人（见过的那几国）：王与有官的在前
		{
			TArray<FEdictChoice> Rulers, Others;
			World.GetEntities().ForEachPerson([&](FPersonHandle H, const FPerson& P)
			{
				if (!P.Civilization.IsSet() || P.Civilization == Civ || P.IsMonster() || !XWLifeStage::IsAdult(P) || !Met(World, Civ, P.Civilization) || XWCaptives::IsCaptive(World, H)) { return; }
				const bool bTop = World.GetRulerOf(P.Civilization) == H || XWOffices::GetOffice(World, H) != nullptr;
				AddPerson(World, H, bTop ? Rulers : Others, CivName(World, P.Civilization));
			});
			Out.Append(Rulers);
			Out.Append(Others);
		}
	}
	if (Def.Target == EEdictTarget::City)
	{
		TArray<FCityHandle> Own;
		World.GetCities().GetCitiesOf(Civ, Own);
		const bool bConstruct = Def.Id == FName(TEXT("Construct"));   // 营建只给本国分城（首都的营建走职守「首都营建」；检查同一条线：EdictChecks）
		for (FCityHandle H : Own)
		{
			if (bConstruct) { const FCity* City = World.GetCities().Find(H); if (!City || City->bIsCapital) { continue; } }
			FEdictChoice C; C.City = H; C.Name = CityName(World, H); Out.Add(MoveTemp(C));
		}
		const bool bOwnOnly = Def.Id == FName(TEXT("Relief")) || bConstruct;   // 赈灾、营建只能给本国的城（检查同一条线：EdictChecks）
		World.GetEntities().ForEachCivilization([&](FCivilizationHandle O, const FCivilization&)
		{
			if (O == Civ || bOwnOnly || !Met(World, Civ, O)) { return; }   // 别国的城只列接触过的国
			TArray<FCityHandle> Theirs;
			World.GetCities().GetCitiesOf(O, Theirs);
			for (FCityHandle H : Theirs) { FEdictChoice C; C.City = H; C.Name = CityName(World, H); C.Sub = CivName(World, O); Out.Add(MoveTemp(C)); }
		});
	}
	if (Def.Target == EEdictTarget::Civ || Def.Target == EEdictTarget::PersonOrCiv)
	{
		const bool bMetOnly = Def.Id == FName(TEXT("DeclareWar")) || Def.Id == FName(TEXT("SurpriseWar")) || Def.Id == FName(TEXT("HolyWar")) || Def.Id == FName(TEXT("Guard")) || Def.Id == FName(TEXT("LiftGuard"));   // 宣战类、戒备只列接触过的国
		World.GetEntities().ForEachCivilization([&](FCivilizationHandle O, const FCivilization&)
		{
			if (O == Civ || (bMetOnly && !Met(World, Civ, O))) { return; }
			FEdictChoice C; C.Civ = O; C.Name = CivName(World, O); Out.Insert(MoveTemp(C), 0);
		});
	}
}

void ListFieldChoices(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, FName Field, const FXWCommand& Draft, TArray<FEdictChoice>& Out)
{
	Out.Reset();
	if (Field == FOffice) { OfficeChoices(World, Civ, Draft, Out); }
	else if (Field == FDuty) { DutyChoices(World, Civ, Draft, Out); }
	else if (Field == FPolicy) { PolicyChoices(World, Civ, Def, Out); }
	else if (Field == FLuxury) { LuxuryChoices(World, Civ, Out); }
	else if (Field == FItem) { ItemChoices(World, Civ, Out); }
	else if (Field == FPartner) { PartnerChoices(World, Civ, Def, Draft, Out); }
	else if (Field == FMode) { ModeChoices(Out); }
	else if (Field == FFief) { FiefChoices(World, Civ, Out); }
	else if (Field == FRank) { RankChoices(World, Civ, Draft, Out); }
	else if (Field == FGoods) { GoodsChoices(World, Civ, Out); }
	else if (Field == FStar) { StarChoices(World, Civ, Draft, Out); }
	else if (Field == FCase) { CaseChoices(World, Civ, Out); }
	else if (Field == FPlan) { PlanChoices(World, Draft, Out); }
	else if (Field == FOfficer) { OfficerChoices(World, Civ, Draft, Out); }
	else if (Field == FOtherCiv) { OtherCivChoices(World, Civ, Out); }
	else if (Field == FWarGoal) { WarGoalChoices(World, Civ, Draft, Out); }
}

void ApplyTarget(const FEdictDef& Def, const FEdictChoice& Choice, FXWCommand& Draft)
{
	if (Has(Def, FWarGoal))   // 宣战、突袭：对象是国，战争目标的城、人、格不让它冲掉；换了国就清掉目标重挑
	{
		if (Draft.TargetCiv != Choice.Civ) { Draft.Ids.Reset(); Draft.TargetCity = FCityHandle(); Draft.Target = FPersonHandle(); Draft.Tile = INDEX_NONE; }
		Draft.TargetCiv = Choice.Civ;
		return;
	}
	Draft.Target = Choice.Person;
	Draft.TargetCity = Has(Def, FFief) ? Draft.TargetCity : Choice.City;   // 封地一栏的城不让对象冲掉
	Draft.TargetCiv = Has(Def, FOtherCiv) ? Draft.TargetCiv : Choice.Civ;   // 联姻：对方那一国在栏里
}

void ApplyField(const FEdictDef& Def, FName Field, const FEdictChoice& Choice, FXWCommand& Draft)
{
	if (Field == FOffice || Field == FPolicy || Field == FLuxury) { Draft.Id = Choice.Id; }   // 包旧指令的：Id 是官职、国策、奇珍
	else if (Field == FDuty || Field == FGoods || Field == FStar) { Draft.Ids.Reset(); Draft.Ids.Add(Choice.Id); }
	else if (Field == FItem) { Draft.Item = Choice.Item; }
	else if (Field == FPartner || Field == FOfficer) { Draft.People.Reset(); Draft.People.Add(Choice.Person); }
	else if (Field == FOtherCiv) { Draft.TargetCiv = Choice.Civ; }
	else if (Field == FWarGoal) { Draft.Ids.Reset(); Draft.Ids.Add(Choice.Id); Draft.TargetCity = Choice.City; Draft.Target = Choice.Person; Draft.Tile = Choice.Tile; }   // 指令照 `XWPacts::ReadGoal` 读
	else if (Field == FMode || Field == FRank || Field == FCase) { Draft.Slot = Choice.Slot; }
	else if (Field == FFief) { Draft.TargetCity = Choice.City; }
	else if (Field == FPlan) { Draft.Slot = Choice.Slot; Draft.Ids.Reset(); Draft.Ids.Add(Choice.Id); Draft.Tile = Choice.Tile; }
}

bool IsFieldSet(const FEdictDef& Def, FName Field, const FXWCommand& Draft)
{
	if (Field == FOffice || Field == FPolicy || Field == FLuxury) { return !Draft.Id.IsNone(); }
	if (Field == FDuty || Field == FGoods || Field == FStar || Field == FPlan) { return Draft.Ids.Num() > 0 && !Draft.Ids[0].IsNone(); }
	if (Field == FItem) { return Draft.Item.IsSet(); }
	if (Field == FPartner || Field == FOfficer) { return Draft.People.Num() > 0 && Draft.People[0].IsSet(); }
	if (Field == FOtherCiv) { return Draft.TargetCiv.IsSet(); }
	if (Field == FWarGoal) { return Draft.Ids.Num() > 0 && !Draft.Ids[0].IsNone(); }
	if (Field == FMode || Field == FRank || Field == FCase) { return Draft.Slot != INDEX_NONE; }
	if (Field == FFief) { return Draft.TargetCity.IsSet(); }
	if (Field == FDeceased) { return Draft.Target.IsSet(); }
	if (Field == FAmount) { return Draft.Amount > 0.0f; }
	return true;   // Foreign、Officials 不用挑
}

bool IsPicked(const FEdictDef& Def, FName Field, const FEdictChoice& Choice, const FXWCommand& Draft)
{
	if (Field == FOffice || Field == FPolicy || Field == FLuxury) { return Draft.Id == Choice.Id; }
	if (Field == FDuty || Field == FGoods || Field == FStar) { return Draft.Ids.Num() > 0 && Draft.Ids[0] == Choice.Id; }
	if (Field == FPlan) { return Draft.Ids.Num() > 0 && Draft.Ids[0] == Choice.Id && Draft.Slot == Choice.Slot && Draft.Tile == Choice.Tile; }
	if (Field == FItem) { return Draft.Item == Choice.Item; }
	if (Field == FPartner || Field == FOfficer) { return Draft.People.Num() > 0 && Draft.People[0] == Choice.Person; }
	if (Field == FOtherCiv) { return Draft.TargetCiv == Choice.Civ; }
	if (Field == FWarGoal) { return Draft.Ids.Num() > 0 && Draft.Ids[0] == Choice.Id && Draft.TargetCity == Choice.City && Draft.Target == Choice.Person && Draft.Tile == Choice.Tile; }
	if (Field == FMode || Field == FRank || Field == FCase) { return Draft.Slot == Choice.Slot; }
	if (Field == FFief) { return Draft.TargetCity == Choice.City; }
	return false;
}

FXWCommand MakeCommand(const FXWWorld& World, const FEdictDef& Def, const FXWCommand& Draft)
{
	FXWCommand C = Draft;
	C.Verb = Def.Verb != ECommandVerb::Num ? Def.Verb : ECommandVerb::IssueEdict;
	C.Id = Def.Verb != ECommandVerb::Num ? Draft.Id : Def.Id;   // 包旧指令的：Id 是栏里挑的（官职、国策、奇珍），没有这一栏就空
	C.Issuer = World.GetProtagonist();
	C.Source = ECommandSource::Player;
	if (Has(Def, FOfficials) && C.People.Num() == 0)   // 考绩：全体有官的
	{
		const FPerson* Me = World.GetEntities().FindPerson(C.Issuer);
		if (Me) { Officials(World, Me->Civilization, FPersonHandle(), C.People); }
	}
	return C;
}

void SetCommandChecker(FCommandChecker Checker) { CommandChecker() = Checker; }
void SetListChecker(FListChecker Checker) { ListChecker() = Checker; }

bool FindLegalDraft(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, FXWCommand* OutDraft, FString* OutWhy)
{
	if (IsExpand(Def.Id) || Def.Id == FName(TEXT("GodWar")) || Def.Id == FName(TEXT("ShubExpedition")))   // 各自的清单判（指令层登记）；草稿由谕令单照候选填
	{
		return !ListChecker() || ListChecker()(World, Civ, Def.Id, OutWhy);
	}
	TArray<FName> Fields;
	PickableFields(Def, Fields);
	FString FirstWhy;
	FXWCommand Base;
	if (Has(Def, FAmount) || Def.Gold > 0.0f || Def.Kind == FName(TEXT("Kind.Grant")) || Def.Kind == FName(TEXT("Kind.Purchase"))) { Base.Amount = TryAmount(World, Civ); }
	const bool bNeedsTarget = Def.Target != EEdictTarget::None || Has(Def, FDeceased);
	if (!bNeedsTarget)
	{
		const bool bOk = TryFields(World, Civ, Def, Fields, 0, Base, OutDraft, FirstWhy);
		if (!bOk && OutWhy) { *OutWhy = FirstWhy; }
		return bOk;
	}
	TArray<FEdictChoice> Targets;
	ListTargets(World, Civ, Def, Targets);
	if (Targets.Num() == 0) { if (OutWhy) { *OutWhy = XWText::Str(TEXT("Edict.Field.NoTarget")); } return false; }
	const bool bEntry = Def.Route == FName(TEXT("Entry"));   // 召见、召回：没有要挑的栏，对象挨个试完（召回要找到正在外头的那一个，不能只试前几个）
	const int32 Tried = bEntry ? Targets.Num() : FMath::Min(Targets.Num(), TryTargets);
	TArray<FString> Whys;   // 每个对象自己的那条原因
	Whys.SetNum(Tried);
	for (int32 I = 0; I < Tried; ++I)
	{
		FXWCommand Draft = Base;
		ApplyTarget(Def, Targets[I], Draft);
		if (TryFields(World, Civ, Def, Fields, 0, Draft, OutDraft, Whys[I])) { return true; }
	}
	// 原因照最多对象报的那一条写，举例的人取报这一条的第一位（原来写第一个对象的：宠臣满了时第一位恰是宠臣本人，写成「已是宠臣」，别人其实是「宠臣已满」）
	int32 Best = INDEX_NONE, BestCount = 0;
	for (int32 I = 0; I < Tried; ++I)
	{
		if (Whys[I].IsEmpty()) { continue; }
		int32 Count = 0;
		for (const FString& W : Whys) { if (W == Whys[I]) { ++Count; } }
		if (Count > BestCount) { Best = I; BestCount = Count; }   // 同票取先出现的：确定
	}
	if (OutWhy && Best != INDEX_NONE)   // 写上是谁（「此人没有可撤的职位」不知道说的是谁）
	{
		const FCommandResult Global = Shared::CheckGlobal(World, Def, MakeCommand(World, Def, Base));   // 卡在和对象无关的那几关（仅限临世期间、次数用完、冷却……）：只写原因，不举人
		if (!Global.bOk && Global.Text == Whys[Best]) { *OutWhy = Global.Text; return false; }
		*OutWhy = Tried > 1
			? XWText::Fmt(TEXT("Edict.Field.WhyOfMany"), TEXT("Who"), Targets[Best].Name, TEXT("N"), XWText::Int(Tried), TEXT("Why"), FText::FromString(Whys[Best]))
			: XWText::Fmt(TEXT("Edict.Field.WhyOfOne"), TEXT("Who"), Targets[Best].Name, TEXT("Why"), FText::FromString(Whys[Best]));
	}
	return false;
}

void MarkBlockedTargets(const FXWWorld& World, FCivilizationHandle Civ, const FEdictDef& Def, TArray<FEdictChoice>& Targets)
{
	if (IsExpand(Def.Id) || Def.Id == FName(TEXT("GodWar")) || Def.Id == FName(TEXT("ShubExpedition"))) { return; }   // 这几道的候选是清单，不是对象
	TArray<FName> Fields;
	PickableFields(Def, Fields);
	FXWCommand Base;
	if (Has(Def, FAmount) || Def.Gold > 0.0f || Def.Kind == FName(TEXT("Kind.Grant")) || Def.Kind == FName(TEXT("Kind.Purchase"))) { Base.Amount = TryAmount(World, Civ); }
	if (!Shared::CheckGlobal(World, Def, MakeCommand(World, Def, Base)).bOk) { return; }   // 整道下不了（临世外、次数用完、冷却）：卡上已写，不逐个标
	for (FEdictChoice& T : Targets)
	{
		if (!T.Blocked.IsEmpty()) { continue; }
		FXWCommand Draft = Base;
		ApplyTarget(Def, T, Draft);
		FString Why;
		if (!TryFields(World, Civ, Def, Fields, 0, Draft, nullptr, Why) && !Why.IsEmpty()) { T.Blocked = FText::FromString(Why); }
	}
}

}
