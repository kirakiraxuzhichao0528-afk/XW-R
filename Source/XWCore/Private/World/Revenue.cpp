// Copyright Epic Games, Inc. All Rights Reserved.

// 上交、俸禄与截留（规则见 Revenue.h）

#include "World/Revenue.h"

#include "Core/XWParams.h"
#include "Entity/CityRegistry.h"
#include "Entity/EntityRegistry.h"
#include "Entity/LifeStage.h"
#include "Entity/Personality.h"
#include "World/Authority.h"
#include "World/CombatStats.h"
#include "World/Errands.h"
#include "World/Governor.h"
#include "World/Holdings.h"
#include "World/Kin.h"
#include "World/Modifiers.h"
#include "World/Network.h"
#include "World/Obedience.h"
#include "World/Offices.h"
#include "World/Policies.h"
#include "World/Regime.h"
#include "World/Relations.h"
#include "World/WorldEvents.h"
#include "World/XWWorld.h"

namespace XWRevenue
{
namespace
{
	const FRevenueParams& Params() { return XWParams::Get<FRevenueParams>(); }
	int32 TurnsPerYear(const FXWWorld& World) { return FMath::Max(1, World.AgingParams.TurnsPerYear); }

	const FName ArrearsCounter(TEXT("Arrears"));
	const FName RemissionCounter(TEXT("Remission"));
	const FName LightPolicy(TEXT("Policy.Tax.Light"));
	const FName HeavyPolicy(TEXT("Policy.Tax.Heavy"));
	const EYieldType TaxYields[] = { EYieldType::Gold, EYieldType::Divinity };

	/** 这个人住哪座城（在城里 = 那座城，在地图上 = 出发的城） */
	FCityHandle HomeOf(const FXWWorld& World, FPersonHandle H)
	{
		const FCityHandle In = World.GetCities().GetCityOf(H);
		if (In.IsSet()) { return In; }
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P ? P->FromCity : FCityHandle();
	}

	/** 三档：0 轻 · 1 中 · 2 重（国策），减免降一档 */
	int32 TierOf(const FXWWorld& World, FCityHandle City)
	{
		const FCity* C = World.GetCities().Find(City);
		if (!C) { return 1; }
		TArray<const FPolicyDef*> Enacted;
		XWPolicies::GetEnacted(World, C->Civilization, Enacted);
		int32 Tier = 1;
		for (const FPolicyDef* D : Enacted)
		{
			if (D->Id == LightPolicy) { Tier = 0; }
			if (D->Id == HeavyPolicy) { Tier = 2; }
		}
		if (XWNetwork::GetCount(World, FNetNode::Of(City), FNetNode::Of(C->Civilization), RemissionCounter) > 0) { Tier = FMath::Max(0, Tier - 1); }
		return Tier;
	}

	/** 路通不通：本国、盟国、无主的格能走；别国的格、交战国的人站的格不能走（宽度优先，只读） */
	bool Reachable(const FXWWorld& World, FCivilizationHandle Civ, int32 From, int32 To)
	{
		if (From == INDEX_NONE || To == INDEX_NONE) { return false; }
		if (From == To) { return true; }
		const FHexGrid& Grid = World.GetGrid();
		TSet<int32> Blocked;
		World.GetEntities().ForEachPerson([&World, Civ, &Blocked](FPersonHandle, const FPerson& P)
		{
			if (P.IsOnMap() && P.IsStanding() && P.Civilization.IsSet() && P.Civilization != Civ && XWRelations::IsAtWar(World.GetEntities(), Civ, P.Civilization)) { Blocked.Add(P.TileIndex); }
		});
		auto Passable = [&World, Civ, &Blocked](int32 T)
		{
			if (Blocked.Contains(T)) { return false; }
			const FCity* Owner = World.GetCities().Find(World.GetCities().GetTileOwner(T));
			if (!Owner || !Owner->Civilization.IsSet() || Owner->Civilization == Civ) { return true; }
			return XWNetwork::HasLabel(World, FNetNode::Of(Civ), TEXT("Ally"), FNetNode::Of(Owner->Civilization));
		};
		TSet<int32> Seen;
		TArray<int32> Queue = { From };
		Seen.Add(From);
		for (int32 I = 0; I < Queue.Num(); ++I)
		{
			TArray<int32> Next;
			Grid.GetNeighbors(Queue[I], Next);
			for (int32 N : Next)
			{
				if (N == To) { return true; }
				if (Seen.Contains(N) || !Passable(N)) { continue; }
				Seen.Add(N);
				Queue.Add(N);
			}
		}
		return false;
	}

	/** 他要养的人：配偶、未成年子女、情人 */
	int32 Dependents(const FXWWorld& World, FPersonHandle H)
	{
		int32 N = XWKin::GetSpouse(World, H).IsSet() ? 1 : 0;
		TArray<FPersonHandle> Kids;
		XWKin::GetChildren(World, H, Kids);
		for (FPersonHandle K : Kids) { const FPerson* P = World.GetEntities().FindPerson(K); if (P && !XWLifeStage::IsAdult(*P)) { ++N; } }
		if (const FRelationBook* Book = XWNetwork::FindBook(World, FNetNode::Of(H)))
		{
			for (const FRelationTie& T : Book->Ties) { if (T.HasLabel(TEXT("Lover")) && World.GetEntities().FindPerson(T.Target.AsPerson())) { ++N; } }
		}
		return N;
	}

	FCityRevenue& Ledger(FXWWorld& World, FCityHandle City) { return World.Revenue.Cities.FindOrAdd(City); }

	void Note(FXWWorld& World, EWorldEventKind Kind, FCivilizationHandle Civ, FCityHandle City, FPersonHandle Person, FPersonHandle Other = FPersonHandle(), float Amount = 0.0f, int32 Count = 0, FName Id = NAME_None)
	{
		FWorldEvent E;
		E.Kind = Kind;
		E.Civ = Civ;
		E.City = City;
		E.Person = Person;
		E.Other = Other;
		E.Amount = Amount;
		E.Count = Count;
		E.Id = Id;
		XWEvents::Note(World, MoveTemp(E));
	}

	/**
	 * 攻下城：城库 70% 进攻方国库、30% 先归第一个进城的人；首都被攻下，国库的一半照这样分。
	 * 他那一份：意愿 ≥ 0 献一半给王（王的个人持有），意愿 < 0 全留、记成他的贪（暗中的一笔，年账、巡查查得到）
	 */
	void OnRevenueEvent(FXWWorld& World, const FWorldEvent& Event)
	{
		if (Event.Kind != EWorldEventKind::CityChangedHands || Event.Count != 1 || !Event.Civ.IsSet()) { return; }
		const FRevenueParams& P = Params();
		const FPerson* Conqueror = World.GetEntities().FindPerson(Event.Person);
		const FHolder ToTreasury = FHolder::Treasury(Event.Civ);
		const FHolder ToPerson = Conqueror && Conqueror->Civilization == Event.Civ ? FHolder::OfPerson(Event.Person) : ToTreasury;
		auto Split = [&](FHolder From, float Share)
		{
			for (EYieldType Y : TaxYields)
			{
				const float Have = XWHoldings::Get(World, From, Y) * Share;
				if (Have <= 0.0f) { continue; }
				XWHoldings::Transfer(World, From, ToTreasury, Y, Have * P.LootTreasuryShare, TEXT("Loot"), Event.Person);
				XWHoldings::Transfer(World, From, Y == EYieldType::Divinity ? ToTreasury : ToPerson, Y, Have * (1.0f - P.LootTreasuryShare), TEXT("Loot"), Event.Person);
			}
		};
		const float Before = Conqueror ? XWHoldings::Get(World, ToPerson, EYieldType::Gold) : 0.0f;
		Split(FHolder::OfCity(Event.City), 1.0f);
		if (Event.Id == TEXT("Capital") && Event.OtherCiv.IsSet()) { Split(FHolder::Treasury(Event.OtherCiv), P.CapitalLootShare); }
		const FPersonHandle King = World.GetRulerOf(Event.Civ);
		if (!Conqueror || ToPerson == ToTreasury || !King.IsSet() || King == Event.Person) { return; }
		const float Will = XWAuthority::GetWill(World, Event.Person, Event.Civ);
		for (const TPair<EYieldType, float>& Got : { TPair<EYieldType, float>(EYieldType::Gold, XWHoldings::Get(World, ToPerson, EYieldType::Gold) - Before) })
		{
			if (Got.Value <= 0.0f) { continue; }
			if (Will >= 0.0f) { XWHoldings::Transfer(World, ToPerson, FHolder::OfPerson(King), Got.Key, Got.Value * P.LootGiftShare, TEXT("LootGift"), Event.Person); }
			else   // 全留：账上记成他从国库暗中拿走的一笔（年账、巡查按贪查）
			{
				XWHoldings::Transfer(World, ToPerson, ToTreasury, Got.Key, Got.Value, TEXT("Loot"), Event.Person);
				XWHoldings::Transfer(World, ToTreasury, ToPerson, Got.Key, Got.Value, TEXT("Graft"), Event.Person, /*bSecret*/ true);
			}
		}
	}

	/** 人死了：个人持有的金币由家人继承——配偶一半、其余成年子女平分；都没有归他住的城 */
	void OnRevenueDeath(FXWWorld& World, FPersonHandle Dead, FPersonHandle, FName)
	{
		const FPerson* D = World.GetEntities().FindPerson(Dead);
		if (!D || D->IsMonster()) { return; }
		const FHolder From = FHolder::OfPerson(Dead);
		const FPersonHandle Spouse = XWKin::GetSpouse(World, Dead);
		TArray<FPersonHandle> Heirs;
		TArray<FPersonHandle> Kids;
		XWKin::GetChildren(World, Dead, Kids);
		for (FPersonHandle K : Kids) { const FPerson* P = World.GetEntities().FindPerson(K); if (P && XWLifeStage::IsAdult(*P)) { Heirs.Add(K); } }
		const FCityHandle Home = HomeOf(World, Dead);
		const FCity* HomeCity = World.GetCities().Find(Home);
		const FHolder Fallback = HomeCity ? FHolder::OfCity(Home) : (D->Civilization.IsSet() ? FHolder::Treasury(D->Civilization) : FHolder::OfWorld());
		for (EYieldType Y : { EYieldType::Gold })
		{
			const float Have = XWHoldings::Get(World, From, Y);
			if (Have <= 0.0f) { continue; }
			float Left = Have;
			if (Spouse.IsSet() && World.GetEntities().FindPerson(Spouse))
			{
				const float Share = Heirs.Num() > 0 ? Have * Params().InheritSpouseShare : Have;
				XWHoldings::Transfer(World, From, FHolder::OfPerson(Spouse), Y, Share, TEXT("Inherit"));
				Left -= Share;
			}
			for (FPersonHandle H : Heirs) { XWHoldings::Transfer(World, From, FHolder::OfPerson(H), Y, Left / Heirs.Num(), TEXT("Inherit")); }
			if (Heirs.Num() == 0 && Left > 0.0f) { XWHoldings::Transfer(World, From, Fallback, Y, Left, TEXT("Inherit")); }
		}
	}

	FXWEventListenerRegistrar GRevenueListener(&OnRevenueEvent, nullptr, &OnRevenueDeath);
	struct FSkimHook { FSkimHook() { XWErrands::SetSkimRate(&GetGraftRate); } } GSkimHook;   // 差事队长退回授权时按贪率私吞
}

const FCityRevenue* Find(const FXWWorld& World, FCityHandle City)
{
	return World.Revenue.Cities.Find(City);
}

float GetTaxRate(const FXWWorld& World, FCityHandle City)
{
	const FRevenueParams& P = Params();
	const int32 Tier = TierOf(World, City);
	return Tier == 0 ? P.TaxLight : Tier == 2 ? P.TaxHeavy : P.TaxMedium;
}

bool IsCutOff(const FXWWorld& World, FCityHandle City)
{
	const FCity* C = World.GetCities().Find(City);
	if (!C || C->bIsCapital) { return false; }
	if (C->SiegeStartTurn != INDEX_NONE) { return true; }
	const FCity* Capital = World.GetCities().Find(World.GetCities().GetCapitalOf(C->Civilization));
	return !Capital || !Reachable(World, C->Civilization, Capital->CenterTile, C->CenterTile);
}

float GetWithholdRate(const FXWWorld& World, FPersonHandle Governor)
{
	const FPerson* G = World.GetEntities().FindPerson(Governor);
	if (!G || !G->Civilization.IsSet() || Governor == World.GetRulerOf(G->Civilization)) { return 0.0f; }
	const FRevenueParams& P = Params();
	const float Will = XWAuthority::GetWill(World, Governor, G->Civilization)
		+ XWParams::Get<FObedienceParams>().CentralizationWill * (XWRegime::GetCentralization(World, G->Civilization) - 0.5f)   // 城主的意愿含集权项（同听令）
		- (XWNetwork::HasLabelAny(World, FNetNode::Of(Governor), TEXT("AimWealth")) ? P.GoalWealthWill : 0.0f);   // 敛财
	return Will >= 0.0f ? 0.0f : FMath::Min(P.WithholdMax, -Will / FMath::Max(1.0f, P.WithholdDivisor));
}

float GetGraftRate(const FXWWorld& World, FPersonHandle Governor)
{
	const FPerson* G = World.GetEntities().FindPerson(Governor);
	if (!G || !G->Civilization.IsSet()) { return 0.0f; }
	const FCivilizationHandle Civ = G->Civilization;
	const FPersonHandle King = World.GetRulerOf(Civ);
	if (Governor == King) { return 0.0f; }
	const FRevenueParams& P = Params();
	bool bCensor = false;
	if (const FCivilization* C = World.GetEntities().FindCivilization(Civ))
	{
		const FPersonHandle Auditor = XWOffices::GetHead(World, Civ, TEXT("Inst.Audit"));   // 本国审计院有人办事
		bCensor = C != nullptr && Auditor.IsSet() && Auditor != Governor;
	}
	const bool bLeverage = King.IsSet() && XWNetwork::HasLabel(World, FNetNode::Of(King), TEXT("Leverage"), FNetNode::Of(Governor));
	const float Grace = King.IsSet() ? XWAuthority::GetRegard(World, Governor, King).Grace : 0.0f;
	const float Greed = XWPersonality::GetTrait(G->Personality, ETendency::Greed) * FMath::Max(0.0f, 1.0f - Grace / 100.0f)
		* (XWNetwork::HasLabelAny(World, FNetNode::Of(Governor), TEXT("AimWealth")) ? 1.0f + P.GoalWealthGreed : 1.0f)   // 敛财
		* (1.0f - (bCensor ? P.GraftCensor : 0.0f)) * (1.0f - (bLeverage ? P.GraftLeverage : 0.0f)) * (1.0f + P.GraftDependents * Dependents(World, Governor));
	const float Pct = XWModifiers::Get(World, FModifierTarget::OfCiv(Civ), TEXT("GraftPct")).Percent;   // 养廉 −50%
	const float Rate = P.GraftBase * Greed * (P.GraftCentralizationBase - XWRegime::GetCentralization(World, Civ)) * FMath::Max(0.0f, 1.0f + Pct / 100.0f);
	return FMath::Clamp(Rate, 0.0f, P.GraftMax);
}

float GetSalary(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || P->IsMonster() || !P->Civilization.IsSet() || Person == World.GetRulerOf(P->Civilization)) { return 0.0f; }
	if (const int32* Until = World.Revenue.DockedUntil.Find(Person); Until && World.GetCurrentTurn() < *Until) { return 0.0f; }   // 罚俸中
	const FRevenueParams& Pa = Params();
	float Base = 0.0f;   // 官俸按品（`OfficeGrades.csv`）：兼几个官领几份
	TArray<const FOfficeDef*> Offices;
	XWOffices::GetOffices(World, Person, Offices);
	for (const FOfficeDef* O : Offices) { if (const FOfficeGradeDef* G = O ? XWOffices::FindGrade(O->Grade) : nullptr) { Base += G->Gold; } }
	if (Base <= 0.0f && XWGovernor::GetGovernor(World, HomeOf(World, Person)) == Person) { Base = Pa.SalaryOfficial; }   // 不是官的城主（封君）照旧领一份
	if (Base <= 0.0f) { return 0.0f; }
	return Base * FMath::Max(0.0f, 1.0f + XWModifiers::Get(World, FModifierTarget::OfCiv(P->Civilization), TEXT("SalaryPct")).Percent / 100.0f);   // 养廉 ×2
}

float GetSalaryDivinity(const FXWWorld& World, FPersonHandle Person)
{
	if (GetSalary(World, Person) <= 0.0f) { return 0.0f; }   // 罚俸、王、不是官：都没有
	const FPerson* P = World.GetEntities().FindPerson(Person);
	float Div = 0.0f;
	TArray<const FOfficeDef*> Offices;
	XWOffices::GetOffices(World, Person, Offices);
	for (const FOfficeDef* O : Offices) { if (const FOfficeGradeDef* G = O ? XWOffices::FindGrade(O->Grade) : nullptr) { Div += G->Divinity; } }
	return Div * FMath::Max(0.0f, 1.0f + XWModifiers::Get(World, FModifierTarget::OfCiv(P->Civilization), TEXT("SalaryPct")).Percent / 100.0f);
}

namespace
{
	/** ① 俸禄：住在这座城的官，从国库领（按品；神性进本人的个人账）；发不出就欠饷，超凡者的维护费在城库负了时也算欠着 */
	void PaySalaries(FXWWorld& World, FCityHandle CityHandle, const FCity* City, const FRevenueParams& P, FCivilizationHandle Civ, const FHolder& Purse, FPersonHandle King, FPersonHandle Governor)
	{
		const FHolder SalaryPurse = FHolder::Treasury(Civ);
		if (const FCivilization* C = World.GetEntities().FindCivilization(Civ))
		{
			const TArray<FPersonHandle> People = C->People;
			for (FPersonHandle H : People)   // 名单序：确定
			{
				const FPerson* Person = World.GetEntities().FindPerson(H);
				if (!Person || HomeOf(World, H) != CityHandle) { continue; }
				const FNetNode Me = FNetNode::Of(H);
				const float Salary = GetSalary(World, H);
				bool bOwed = false;
				if (Salary > 0.0f)
				{
					if (XWHoldings::Get(World, SalaryPurse, EYieldType::Gold) >= Salary) { XWHoldings::Transfer(World, SalaryPurse, FHolder::OfPerson(H), EYieldType::Gold, Salary, TEXT("Salary")); }
					else { bOwed = true; }
					const float Div = GetSalaryDivinity(World, H);   // 神性俸 = 金币 × 0.4，国库有就发，没有不算欠
					if (Div > 0.0f && XWHoldings::Get(World, SalaryPurse, EYieldType::Divinity) >= Div) { XWHoldings::Transfer(World, SalaryPurse, FHolder::AccountOf(H), EYieldType::Divinity, Div, TEXT("Salary")); }
				}
				if (XWHoldings::Get(World, Purse, EYieldType::Gold) < 0.0f && XWCombatStats::GetUpkeepFor(*Person, World.CombatParams) >= P.ArrearsUpkeepMin) { bOwed = true; }
				if (!bOwed)
				{
					if (const int32 Owed = XWNetwork::GetCount(World, Me, FNetNode::Of(CityHandle), ArrearsCounter))   // 补发了清零；欠着时加的愤怒退回去
					{
						XWNetwork::AddCount(World, Me, FNetNode::Of(CityHandle), ArrearsCounter, -Owed);
						XWNetwork::Add(World, Me, TEXT("Anger"), FNetNode::MakeSelf(), -P.ArrearsAnger * Owed, TEXT("ArrearsPaid"));
					}
					continue;
				}
				XWNetwork::AddCount(World, Me, FNetNode::Of(CityHandle), ArrearsCounter);
				XWNetwork::Add(World, Me, TEXT("Anger"), FNetNode::MakeSelf(), P.ArrearsAnger, TEXT("Arrears"));   // 欠饷让心气下降
				const FPersonHandle Blame = City->bIsCapital || H == Governor || !Governor.IsSet() ? King : Governor;
				if (Blame.IsSet() && Blame != H && XWNetwork::GetCount(World, Me, FNetNode::Of(CityHandle), ArrearsCounter) <= P.ArrearsResentmentTurns)
				{
					XWNetwork::Add(World, Me, TEXT("Hatred"), FNetNode::Of(Blame), P.ArrearsResentment, TEXT("Arrears"));
				}
			}
		}
	}

	/** ①b 工钱：城里每个成年市民拿 `CitizenWage`，凭空进个人持有（新钱） */
	void PayCitizenWages(FXWWorld& World, const FCity* City, const FRevenueParams& P)
	{
		for (FPersonHandle H : City->Citizens)   // 市民名单序：确定
		{
			const FPerson* Person = World.GetEntities().FindPerson(H);
			if (!Person || Person->IsMonster() || !XWLifeStage::IsAdult(*Person)) { continue; }
			if (P.CitizenWage > 0.0f) { XWHoldings::Earn(World, FHolder::OfPerson(H), EYieldType::Gold, P.CitizenWage, TEXT("Wage")); }
		}
	}

	/** ①c 封地分成：封君从这座城的产出拿爵表那几成（金币进本人持有、神性进他的个人账），走城库、不碰国库；王自己的不算 */
	void PayFiefShare(FXWWorld& World, FCityHandle CityHandle, const FYields& Earned, const FHolder& Purse, FPersonHandle King)
	{
		if (const FPersonHandle Lord = XWOffices::GetFiefLord(World, CityHandle); Lord.IsSet() && Lord != King)
		{
			if (const FPeerageDef* Peer = XWOffices::FindPeerage(XWOffices::GetPeerRank(World, Lord)))
			{
				// 多抽：照现有贪的公式多拿一份金币，记进这座城今年年账的「贪」（贪的人另记成他）；神性不贪
				const float Skim = Peer->SharePct / 100.0f * FMath::Max(0.0f, Earned.Get(EYieldType::Gold)) * FMath::Clamp(GetGraftRate(World, Lord), 0.0f, 1.0f) * FMath::Max(0.0f, 1.0f + XWModifiers::Get(World, FModifierTarget::OfCity(CityHandle), TEXT("FiefSkimPct")).Percent / 100.0f);   // 土地均分令减半、土地自由令加倍
				if (Skim > 0.0f && XWHoldings::Get(World, Purse, EYieldType::Gold) >= Skim)
				{
					XWHoldings::Transfer(World, Purse, FHolder::OfPerson(Lord), EYieldType::Gold, Skim, TEXT("FiefSkim"));
					FCityRevenue& Skimmed = Ledger(World, CityHandle);
					Skimmed.Graft.Add(EYieldType::Gold, Skim);
					Skimmed.FiefSkim += Skim;
					Skimmed.FiefSkimmer = Lord;
				}
				for (const EYieldType Y : { EYieldType::Gold, EYieldType::Divinity })
				{
					const float SharePct = Peer->SharePct + XWModifiers::Apply(World, FModifierTarget::OfCity(CityHandle), TEXT("FiefSharePct"), 0.0f);   // 土地自由令
					const float Share = SharePct / 100.0f * FMath::Max(0.0f, Earned.Get(Y));
					if (Share > 0.0f && XWHoldings::Get(World, Purse, Y) >= Share) { XWHoldings::Transfer(World, Purse, Y == EYieldType::Gold ? FHolder::OfPerson(Lord) : FHolder::AccountOf(Lord), Y, Share, TEXT("FiefShare")); }
				}
			}
		}
	}
}

void SettleCity(FXWWorld& World, FCityHandle CityHandle, const FYields& Earned)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || !City->Civilization.IsSet()) { return; }
	const FRevenueParams& P = Params();
	const FCivilizationHandle Civ = City->Civilization;
	const FHolder Purse = FHolder::OfCity(CityHandle);   // 首都 = 国库
	const FPersonHandle King = World.GetRulerOf(Civ);
	const FPersonHandle Governor = XWGovernor::GetGovernor(World, *City);

	PaySalaries(World, CityHandle, City, P, Civ, Purse, King, Governor);
	PayCitizenWages(World, City, P);
	PayFiefShare(World, CityHandle, Earned, Purse, King);

	// ② 上交（首都以外，交得上的时候）：比例 × 本回合产出；城主截留一份、贪一份
	FCityRevenue& R = Ledger(World, CityHandle);
	if (!City->bIsCapital && !IsCutOff(World, CityHandle))
	{
		const float Rate = GetTaxRate(World, CityHandle);
		const float Withhold = Governor.IsSet() ? GetWithholdRate(World, Governor) : 0.0f;
		const float Graft = Governor.IsSet() ? GetGraftRate(World, Governor) : 0.0f;
		for (EYieldType Y : TaxYields)
		{
			const float Due = Rate * FMath::Max(0.0f, Earned.Get(Y));
			if (Due <= 0.0f) { continue; }
			const float Kept = Due * Withhold;
			const float Taken = Y == EYieldType::Divinity ? 0.0f : (Due - Kept) * Graft;   // 神性不是钱，不贪
			const float Paid = Due - Kept - Taken;
			XWHoldings::Transfer(World, Purse, FHolder::Treasury(Civ), Y, Paid, TEXT("Tax"), Governor);
			if (Taken > 0.0f) { XWHoldings::Transfer(World, Purse, FHolder::OfPerson(Governor), Y, Taken, TEXT("Graft"), Governor, /*bSecret*/ true); R.Grafter = Governor; }
			R.Due.Add(Y, Due);
			R.Paid.Add(Y, Paid);
			R.Withheld.Add(Y, Kept);
			R.Graft.Add(Y, Taken);
		}
	}

	// ③ 城库连着负几个回合：满了请示少交（每一国的城主都递奏章，别国的王也朱批）
	if (City->bIsCapital) { return; }
	R.NegativeTurns = XWHoldings::Get(World, Purse, EYieldType::Gold) < 0.0f ? R.NegativeTurns + 1 : 0;
	if (R.NegativeTurns == P.RemissionNegativeTurns && CanGrantRemission(World, Civ, CityHandle))
	{
		Note(World, EWorldEventKind::RemissionRequested, Civ, CityHandle, Governor);
	}
}

void TickTurn(FXWWorld& World)
{
	const FRevenueParams& P = Params();
	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);   // 注册表序：确定
	for (FCityHandle H : All)
	{
		const FCity* City = World.GetCities().Find(H);
		if (!City || !City->Civilization.IsSet()) { continue; }
		const FNetNode CityNode = FNetNode::Of(H), CivNode = FNetNode::Of(City->Civilization);
		if (XWNetwork::GetCount(World, CityNode, CivNode, RemissionCounter) > 0) { XWNetwork::AddCount(World, CityNode, CivNode, RemissionCounter, -1); }   // 减免倒数
		// 城库负了：别国的王下敕令「拨款」（规则兜底 King.Edict），这里不替他补平
	}
}

void TickYear(FXWWorld& World)
{
	const FRevenueParams& P = Params();
	TArray<FCityHandle> All;
	World.GetCities().GetAllCities(All);
	for (FCityHandle H : All)
	{
		const FCity* City = World.GetCities().Find(H);
		if (!City || !City->Civilization.IsSet()) { continue; }
		const FPersonHandle King = World.GetRulerOf(City->Civilization);
		const FPersonHandle Governor = XWGovernor::GetGovernor(World, *City);
		// 上交档的人心（CK3 契约档的好感代价）：重 → 城主、城里的人好感降；轻 → 升
		if (!City->bIsCapital && King.IsSet())
		{
			const int32 Tier = TierOf(World, H);
			const float ToGovernor = Tier == 2 ? -P.HeavyGovernorAffection : Tier == 0 ? P.LightGovernorAffection : 0.0f;
			const float ToPeople = Tier == 2 ? -P.HeavyPeopleAffection : Tier == 0 ? P.LightPeopleAffection : 0.0f;
			if (ToGovernor != 0.0f && Governor.IsSet() && Governor != King) { XWNetwork::Add(World, FNetNode::Of(Governor), TEXT("Affection"), FNetNode::Of(King), ToGovernor, TEXT("TaxTier")); }
			if (ToPeople != 0.0f) { for (FPersonHandle C : City->Citizens) { if (C != Governor && C != King) { XWNetwork::Add(World, FNetNode::Of(C), TEXT("Affection"), FNetNode::Of(King), ToPeople, TEXT("TaxTier")); } } }
		}
		// 年账翻页：首都以外有城主的城发「年账」（奏章的年终奏报听它；贪了、截留了 Id = Short）
		FCityRevenue& R = Ledger(World, H);
		if (!City->bIsCapital && Governor.IsSet() && R.Due.Get(EYieldType::Gold) > 0.0f)
		{
			const bool bShort = R.Withheld.Get(EYieldType::Gold) + R.Graft.Get(EYieldType::Gold) > 0.01f;
			Note(World, EWorldEventKind::TaxYear, City->Civilization, H, Governor, R.Grafter, R.Paid.Get(EYieldType::Gold), FMath::RoundToInt(R.Due.Get(EYieldType::Gold)), bShort ? FName(TEXT("Short")) : NAME_None);
		}
		R.LastDue = R.Due; R.LastPaid = R.Paid; R.LastWithheld = R.Withheld; R.LastGraft = R.Graft; R.LastGrafter = R.Grafter;
		R.LastFiefSkim = R.FiefSkim; R.LastFiefSkimmer = R.FiefSkimmer; R.FiefSkim = 0.0f; R.FiefSkimmer = FPersonHandle();
		R.Due = FYields(); R.Paid = FYields(); R.Withheld = FYields(); R.Graft = FYields(); R.Grafter = FPersonHandle();
	}
}

bool CanGrantRemission(const FXWWorld& World, FCivilizationHandle Civ, FCityHandle City)
{
	const FCity* C = World.GetCities().Find(City);
	return C && C->Civilization == Civ && !C->bIsCapital && XWNetwork::GetCount(World, FNetNode::Of(City), FNetNode::Of(Civ), RemissionCounter) <= 0;
}

bool GrantRemission(FXWWorld& World, FCivilizationHandle Civ, FCityHandle City)
{
	if (!CanGrantRemission(World, Civ, City)) { return false; }
	XWNetwork::AddCount(World, FNetNode::Of(City), FNetNode::Of(Civ), RemissionCounter, FMath::CeilToInt(Params().RemissionYears * TurnsPerYear(World)));
	return true;
}

void NoteGraft(FXWWorld& World, FCityHandle City, FPersonHandle Person, float Gold)
{
	if (Gold <= 0.0f || !World.GetCities().Find(City)) { return; }
	FCityRevenue& R = World.Revenue.Cities.FindOrAdd(City);
	R.Graft.Add(EYieldType::Gold, Gold);
	R.Grafter = Person;   // 同一年城主也贪了的话记后来的这个（年账只记一个贪的人）
}

void NoteRelief(FXWWorld& World, FCityHandle City, int32 UntilTurn)
{
	if (!World.GetCities().Find(City)) { return; }
	int32& Until = World.Revenue.Cities.FindOrAdd(City).ReliefUntil;
	Until = FMath::Max(Until, UntilTurn);
}

void NoteAmnesty(FXWWorld& World, FCityHandle City, int32 UntilTurn)
{
	if (!World.GetCities().Find(City)) { return; }
	int32& Until = World.Revenue.Cities.FindOrAdd(City).AmnestyUntil;
	Until = FMath::Max(Until, UntilTurn);
}

void NoteSubsidy(FXWWorld& World, FCityHandle City)
{
	Ledger(World, City).LastSubsidyTurn = World.GetCurrentTurn();
}

void NoteExposed(FXWWorld& World, FPersonHandle Person, float Gold)
{
	if (Gold > 0.0f) { World.Revenue.Exposed.FindOrAdd(Person) += Gold; }
}

int32 GetArrears(const FXWWorld& World, FPersonHandle Person, FCityHandle City)
{
	return Person.IsSet() && City.IsSet() ? XWNetwork::GetCount(World, FNetNode::Of(Person), FNetNode::Of(City), ArrearsCounter) : 0;
}

float GetExposed(const FXWWorld& World, FPersonHandle Person)
{
	const float* G = World.Revenue.Exposed.Find(Person);
	return G ? *G : 0.0f;
}

float Recover(FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !P->Civilization.IsSet()) { return 0.0f; }
	const float Take = FMath::Min(GetExposed(World, Person), FMath::Max(0.0f, XWHoldings::Get(World, FHolder::OfPerson(Person), EYieldType::Gold)));
	if (Take <= 0.0f) { return 0.0f; }
	XWHoldings::Transfer(World, FHolder::OfPerson(Person), FHolder::Treasury(P->Civilization), EYieldType::Gold, Take, TEXT("Recover"));
	World.Revenue.Exposed.FindOrAdd(Person) -= Take;
	if (const FPersonHandle King = World.GetRulerOf(P->Civilization); King.IsSet()) { XWNetwork::Add(World, FNetNode::Of(Person), TEXT("Hatred"), FNetNode::Of(King), Params().RecoverResentment, TEXT("Recover")); }
	return Take;
}

bool IsDocked(const FXWWorld& World, FPersonHandle Person)
{
	const int32* Until = World.Revenue.DockedUntil.Find(Person);
	return Until && World.GetCurrentTurn() < *Until;
}

void Pardon(FXWWorld& World, FPersonHandle Person, bool bClearExposed)
{
	World.Revenue.DockedUntil.Remove(Person);
	if (bClearExposed) { World.Revenue.Exposed.Remove(Person); }
}

void DockPay(FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	if (!P || !P->Civilization.IsSet()) { return; }
	World.Revenue.DockedUntil.Add(Person, World.GetCurrentTurn() + FMath::CeilToInt(Params().DockPayYears * TurnsPerYear(World)));
	if (const FPersonHandle King = World.GetRulerOf(P->Civilization); King.IsSet()) { XWNetwork::Add(World, FNetNode::Of(Person), TEXT("Hatred"), FNetNode::Of(King), Params().DockPayResentment, TEXT("DockPay")); }
}

} // namespace XWRevenue
