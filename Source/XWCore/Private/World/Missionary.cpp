// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Missionary.h"
#include "World/Church.h"
#include "World/Bonds.h"
#include "World/Camps.h"
#include "World/Network.h"
#include "World/GodSpecials.h"
#include "World/Governor.h"
#include "World/Serenity.h"
#include "World/Stances.h"
#include "World/WorldEvents.h"
#include "World/Diplomacy.h"
#include "World/Chronicle.h"

#include "Entity/CityRegistry.h"
#include "Entity/CityTypes.h"
#include "Entity/EntityRegistry.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Entity/GodRegistry.h"
#include "Movement/MovementRules.h"
#include "World/CityDefense.h"
#include "World/Modifiers.h"
#include "Core/XWParams.h"
#include "World/Wonders.h"
#include "Entity/PersonTypes.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/ProgressTree.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetPreachResultName(EPreachResult Result)
{
	switch (Result)
	{
	case EPreachResult::Ok:            return XWText::Ptr(TEXT("Enum.EPreachResult.Ok"));
	case EPreachResult::NoPerson:      return XWText::Ptr(TEXT("Enum.EPreachResult.NoPerson"));
	case EPreachResult::NotOnMap:      return XWText::Ptr(TEXT("Enum.EPreachResult.NotOnMap"));
	case EPreachResult::Incapacitated: return XWText::Ptr(TEXT("Enum.EPreachResult.Incapacitated"));
	case EPreachResult::NotEligible:   return XWText::Ptr(TEXT("Enum.EPreachResult.NotEligible"));
	case EPreachResult::NotUnlocked:   return XWText::Ptr(TEXT("Enum.EPreachResult.NotUnlocked"));
	case EPreachResult::NoCity:        return XWText::Ptr(TEXT("Enum.EPreachResult.NoCity"));
	case EPreachResult::OwnCity:       return XWText::Ptr(TEXT("Enum.EPreachResult.OwnCity"));
	case EPreachResult::NotAdjacent:   return XWText::Ptr(TEXT("Enum.EPreachResult.NotAdjacent"));
	case EPreachResult::AlreadyActed:  return XWText::Ptr(TEXT("Enum.EPreachResult.AlreadyActed"));
	case EPreachResult::DoctrineForbids: return XWText::Ptr(TEXT("Enum.EPreachResult.DoctrineForbids"));
	default:                           return XWText::Ptr(TEXT("Enum.EPreachResult.Default"));
	}
}

const TCHAR* GetUnrestOrderResultName(EUnrestOrderResult Result)
{
	switch (Result)
	{
	case EUnrestOrderResult::Ok:          return XWText::Ptr(TEXT("Enum.EUnrestOrderResult.Ok"));
	case EUnrestOrderResult::NoCity:      return XWText::Ptr(TEXT("Enum.EUnrestOrderResult.NoCity"));
	case EUnrestOrderResult::NotInUnrest: return XWText::Ptr(TEXT("Enum.EUnrestOrderResult.NotInUnrest"));
	default:                              return XWText::Ptr(TEXT("Enum.EUnrestOrderResult.Default"));
	}
}

namespace XWMissionary
{

namespace
{
	/** 他是不是某座城的城主（按城注册表序找，找到即止） */
	bool IsGovernor(const FXWWorld& World, FPersonHandle Person)
	{
		TArray<FCityHandle> Cities;
		World.GetCities().GetAllCities(Cities);
		for (FCityHandle H : Cities)
		{
			const FCity* City = World.GetCities().Find(H);
			if (City && XWGovernor::GetGovernor(World, *City) == Person) { return true; }
		}
		return false;
	}

	/** 加完 Gain 点之后会不会改信：对这位神到 50 而且比他对别的神都高（同立场 `AddFaith` 的判定） */
	bool WouldConvert(const FXWWorld& World, FPersonHandle H, FGodHandle God, float Gain, float* OutNeed = nullptr)
	{
		const float Now = XWStances::GetFaith(World, H, God);
		float BestOther = 0.0f;
		World.GetGods().ForEachGod([&](FGodHandle G, const FGod&) { if (G != God) { BestOther = FMath::Max(BestOther, XWStances::GetFaith(World, H, G)); } });
		const float Want = FMath::Max(50.0f, BestOther + KINDA_SMALL_NUMBER);   // 50 同立场 GetMainGodByFaith
		if (OutNeed) { *OutNeed = FMath::Max(0.0f, Want - Now); }
		return FMath::Min(Now + Gain, XWParams::Get<FStancesParams>().FaithMax) >= Want;
	}

	/**
	 * 一次传教加给谁、加多少（`Resolve` 与 `Preview` 共用，5c）：城里不信这位神的人（没信仰的也算；主角不改信，知·归一之心·万呓不侵，C-1b），
	 * 每人加 布道 ÷ 抵御（同分按句柄序，确定性）
	 */
	FPreachPreview PlanPreach(const FXWWorld& World, FPersonHandle Handle, FCityHandle CityHandle, TArray<TPair<FPersonHandle, float>>* OutGains)
	{
		FPreachPreview Out;
		const FPerson* Preacher = World.GetEntities().FindPerson(Handle);
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!Preacher || !City || !Preacher->MainGod.IsSet()) { return Out; }
		const FGodHandle God = Preacher->MainGod;
		Out.Preach = GetPreach(World, Handle);
		float BestGap = -1.0f;
		for (FPersonHandle H : City->Citizens)   // 市民序：确定性
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->MainGod == God) { continue; }
			++Out.Unbelievers;
			const float Resist = FMath::Max(KINDA_SMALL_NUMBER, GetFaithResist(World, H, God));
			const float Gain = Out.Preach / Resist;
			if (OutGains) { OutGains->Emplace(H, Gain); }
			float Need = 0.0f;
			if (WouldConvert(World, H, God, Gain, &Need)) { ++Out.Converted; continue; }
			const float Gap = Need * Resist - Out.Preach;   // 布道要再多多少，这个人这次就转
			if (BestGap < 0.0f || Gap < BestGap) { BestGap = Gap; }
		}
		Out.NextGap = BestGap;
		return Out;
	}

	/** 编年史「传教」（玩家介入 E-6c1）：Count = 转过来几人；打断记 -1、Id = 原因 */
	void NotePreachChronicle(FXWWorld& World, FPersonHandle Handle, FCityHandle CityHandle, int32 Count, const FString& Why)
	{
		const FPerson* P = World.GetEntities().FindPerson(Handle);
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!P) { return; }
		FChronicleEntry Entry;
		Entry.Kind = EChronicleKind::Preached;
		Entry.Civ = P->Civilization;
		Entry.OtherCiv = City ? City->Civilization : FCivilizationHandle();
		Entry.Person = Handle;
		Entry.City = CityHandle;
		Entry.SubjectName = P->Name;
		Entry.OtherName = City ? City->Name : FString();
		Entry.Count = Count;
		Entry.Id = Why.IsEmpty() ? NAME_None : FName(*Why);
		Entry.Tile = City ? City->CenterTile : INDEX_NONE;
		XWChronicle::Note(World, MoveTemp(Entry), /*bToEvents*/ false);   // 最近发生的事已有「传教完成 / 传教被打断」，不再转一份
	}
}

float GetFaithResist(const FXWWorld& World, FPersonHandle Handle, FGodHandle God)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person || Person->IsMonster()) { return 0.0f; }
	float Resist = (IsGovernor(World, Handle) ? World.FaithParams.GovernorResist : 1.0f)
		* XWSerenity::GetResist(World, Handle);   // 心防（重做落地 1e-1）：心气低的人更容易被改信
	const FCivilization* Civ = World.GetEntities().FindCivilization(Person->Civilization);
	if (!Civ || Civ->PrimaryGod != God)   // 外神：本国的「抵御外神」（教义 · 缓行 / 万径，5c）
	{
		Resist *= FMath::Max(KINDA_SMALL_NUMBER, 1.0f + XWModifiers::Get(World, FModifierTarget::OfCiv(Person->Civilization), TEXT("FaithResistPct")).Percent / 100.0f);
	}
	return Resist;
}

float GetPreach(const FXWWorld& World, FPersonHandle Handle)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person || Person->IsMonster()) { return 0.0f; }
	const float Percent = XWModifiers::Get(World, FModifierTarget::OfCiv(Person->Civilization), TEXT("PreachPct")).Percent;   // 教义 · 低语成梦 / 万径（5c）
	return Person->GetEffectiveAttribute(EAttribute::Intelligence) * World.FaithParams.PreachMultiplier * FMath::Max(0.0f, 1.0f + Percent / 100.0f);
}

EPreachResult CanStart(const FXWWorld& World, FPersonHandle Handle, FCityHandle CityHandle)
{
	const FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person) { return EPreachResult::NoPerson; }
	if (!Person->IsOnMap()) { return EPreachResult::NotOnMap; }
	if (Person->IsIncapacitated()) { return EPreachResult::Incapacitated; }
	const FCivilization* Civ = World.GetEntities().FindCivilization(Person->Civilization);
	if (Person->IsMonster() || !Civ || !Person->MainGod.IsSet()) { return EPreachResult::NotEligible; }
	if (!XWProgress::IsUnlocked(EUnlockType::Other, TEXT("Missionary"), Civ->Progress, World.GetTrees())) { return EPreachResult::NotUnlocked; }
	if (!XWChurch::MayPreach(World, Handle)) { return EPreachResult::DoctrineForbids; }
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return EPreachResult::NoCity; }
	if (City->Civilization == Person->Civilization) { return EPreachResult::OwnCity; }
	if (World.GetGrid().GetDistance(Person->TileIndex, City->CenterTile) != 1) { return EPreachResult::NotAdjacent; }
	if (Person->AttacksLeft < World.CombatParams.AttacksPerTurn) { return EPreachResult::AlreadyActed; }
	return EPreachResult::Ok;
}

EPreachResult Start(FXWWorld& World, FPersonHandle Handle, FCityHandle CityHandle)
{
	const EPreachResult Result = CanStart(World, Handle, CityHandle);
	if (Result != EPreachResult::Ok) { return Result; }
	FPerson* Person = World.GetEntities().FindPerson(Handle);
	const bool bResume = Person->bPreachPaused && Person->PreachCity == CityHandle;   // 信条 · 注视：同一座城接着算（ER-6-11f b3）
	Person->PreachCity = CityHandle;
	Person->PreachTurns = bResume ? Person->PreachTurns : 0;
	Person->bPreachPaused = false;
	Person->AttacksLeft = 0;          // 这一回合的行动用完
	Person->MovementLeft = 0.0f;
	const FCity* City = World.GetCities().Find(CityHandle);
	UE_LOG(LogTemp, Log, TEXT("[XW] %s starts preaching to %s"), *Person->Name, City ? *City->Name : TEXT("?"));
	if (City)   // 世界事件「开始传教」（重做落地 1g，G4）：外交听它查「承诺不对我传教」
	{
		FWorldEvent E;
		E.Kind = EWorldEventKind::PreachStarted;
		E.Person = Handle;
		E.City = CityHandle;
		E.Civ = Person->Civilization;
		E.OtherCiv = City->Civilization;
		XWEvents::Note(World, MoveTemp(E));
	}
	return Result;
}

bool Interrupt(FXWWorld& World, FPersonHandle Handle, const TCHAR* Why)
{
	FPerson* Person = World.GetEntities().FindPerson(Handle);
	if (!Person || !Person->PreachCity.IsSet() || Person->bPreachPaused) { return false; }
	{
		FWorldEvent E;
		E.Kind = EWorldEventKind::PreachInterrupted;
		E.Person = Handle;
		E.City = Person->PreachCity;
		XWEvents::Note(World, MoveTemp(E));
		Person = World.GetEntities().FindPerson(Handle);
	}
	const bool bKeep = XWModifiers::Get(World, FModifierTarget::OfCiv(Person->Civilization), TEXT("PreachKeepProgress")).bFlag;   // 教义 · 注视（5c）
	NotePreachChronicle(World, Handle, Person->PreachCity, -1, bKeep ? FString(Why) + TEXT(".Kept") : FString(Why));
	Person = World.GetEntities().FindPerson(Handle);
	if (bKeep)
	{
		// 教义 · 注视：进度暂停，不清零
		UE_LOG(LogTemp, Log, TEXT("[XW] %s preaching interrupted (%s), progress of %d turns kept"), *Person->Name, Why, Person->PreachTurns);
		Person->bPreachPaused = true;
		return true;
	}
	UE_LOG(LogTemp, Log, TEXT("[XW] %s preaching interrupted (%s), progress reset"), *Person->Name, Why);
	Person->PreachCity = FCityHandle();
	Person->PreachTurns = 0;
	return true;
}

int32 Resolve(FXWWorld& World, FPersonHandle Handle, FCityHandle CityHandle)
{
	const FPerson* Preacher = World.GetEntities().FindPerson(Handle);
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!Preacher || !City || !Preacher->MainGod.IsSet()) { return 0; }
	const FGodHandle God = Preacher->MainGod;
	TArray<TPair<FPersonHandle, float>> Gains;
	const FPreachPreview Plan = PlanPreach(World, Handle, CityHandle, &Gains);
	int32 Converted = 0;
	for (const TPair<FPersonHandle, float>& G : Gains)
	{
		XWStances::AddFaith(World, G.Key, God, G.Value, TEXT("Preached"));   // 立场入口：到 50 而且最高由立场改信（5c）
		if (const FPerson* P = World.GetEntities().FindPerson(G.Key); P && P->MainGod == God) { ++Converted; }
	}
	UE_LOG(LogTemp, Log, TEXT("[XW] %s finished preaching to %s (preach %.1f, %d unbelievers): %d converted"), *Preacher->Name, *City->Name, Plan.Preach, Plan.Unbelievers, Converted);
	{
		FWorldEvent E;
		E.Kind = EWorldEventKind::PreachDone;
		E.Person = Handle;
		E.City = CityHandle;
		E.Count = Converted;
		XWEvents::Note(World, MoveTemp(E));
	}
	NotePreachChronicle(World, Handle, CityHandle, Converted, FString());
	return Converted;
}

FPreachPreview Preview(const FXWWorld& World, FPersonHandle Handle, FCityHandle CityHandle)
{
	return PlanPreach(World, Handle, CityHandle, nullptr);
}

void TickPreaching(FXWWorld& World)
{
	const int32 Turn = World.GetCurrentTurn();
	TArray<FPersonHandle> Preachers;
	World.GetEntities().ForEachPerson([&Preachers](FPersonHandle H, const FPerson& P)
	{
		if (P.PreachCity.IsSet() && !P.bPreachPaused) { Preachers.Add(H); }   // 暂停的不推进
	});
	for (FPersonHandle H : Preachers)   // ⚠️ 注册表序 —— 确定性
	{
		FPerson* P = World.GetEntities().FindPerson(H);
		const FCity* City = P ? World.GetCities().Find(P->PreachCity) : nullptr;
		if (!P) { continue; }
		if (!City || City->Civilization == P->Civilization) { Interrupt(World, H, TEXT("CityLost")); continue; }
		if (!P->IsOnMap() || P->IsIncapacitated()) { Interrupt(World, H, TEXT("Gone")); continue; }
		if (World.GetGrid().GetDistance(P->TileIndex, City->CenterTile) != 1) { Interrupt(World, H, TEXT("LeftArea")); continue; }
		if (P->LastEngagedTurn == Turn) { Interrupt(World, H, TEXT("EnteredBattle")); continue; }
		if (++P->PreachTurns < GetMissionTurns(World, H)) { continue; }
		const FCityHandle Target = P->PreachCity;
		P->PreachCity = FCityHandle();
		P->PreachTurns = 0;
		Resolve(World, H, Target);
	}
}

FGodHandle GetMajorityGod(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return FGodHandle(); }
	TArray<TPair<FGodHandle, float>> Counts;   // 按信仰度加总（重做落地 1h，C0-13）：只算主信这位神的人
	for (FPersonHandle H : City->Citizens)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (!P || !P->MainGod.IsSet()) { continue; }
		const float Faith = XWStances::GetFaith(World, H, P->MainGod);
		bool bFound = false;
		for (TPair<FGodHandle, float>& C : Counts) { if (C.Key == P->MainGod) { C.Value += Faith; bFound = true; break; } }
		if (!bFound) { Counts.Emplace(P->MainGod, Faith); }
	}
	FGodHandle Best;
	float BestCount = 0.0f;
	bool bTie = false;
	for (const TPair<FGodHandle, float>& C : Counts)
	{
		if (C.Value > BestCount) { Best = C.Key; BestCount = C.Value; bTie = false; }
		else if (C.Value == BestCount) { bTie = true; }
	}
	return bTie ? FGodHandle() : Best;
}

float GetPassiveWeight(const FXWWorld& World, FCityHandle From, FCityHandle To)
{
	const FCity* City = World.GetCities().Find(From);
	if (!City || !GetMajorityGod(World, From).IsSet()) { return 0.0f; }
	const FFaithParams& P = World.FaithParams;
	float Weight = P.PassiveWeightMajority;
	TArray<FDistrictHandle> Districts;
	World.GetDistricts().GetDistrictsOf(From, Districts);
	for (FDistrictHandle D : Districts)
	{
		const FDistrict* District = World.GetDistricts().Find(D);
		if (District && District->Type == EDistrictType::HolySite) { Weight = FMath::Max(Weight, P.PassiveWeightHolySite); break; }
	}
	if (City->bIsCapital) { Weight = FMath::Max(Weight, P.PassiveWeightHolyCity); }   // 圣城 = 首都
	Weight += XWModifiers::Apply(World, FModifierTarget::OfCity(From), TEXT("PassiveWeight"), 0.0f);   // 教义 · 一个名字、随波（5c）
	for (const FTradeRoute& Route : World.TradeRoutes)
	{
		if ((Route.HomeCity == From && Route.TargetCity == To) || (Route.HomeCity == To && Route.TargetCity == From)) { Weight += P.PassiveWeightPerTradeRoute; }
	}
	return Weight;
}

int32 GetPassiveRadius(const FXWWorld& World, FCityHandle From)
{
	const float Bonus = World.GetCities().Find(From) ? XWModifiers::Apply(World, FModifierTarget::OfCity(From), TEXT("PassiveRadius"), 0.0f) : 0.0f;   // 教义 · 捎信、涨潮（5c）
	return FMath::Max(0, World.FaithParams.PassiveRadius + FMath::RoundToInt(Bonus));
}

/** 一年几回合（信仰的力量按年写，按回合摊；第一版落地 L2a-7） */
static float MissionTurnsPerYear(const FXWWorld& World)
{
	return (float)FMath::Max(1, World.AgingParams.TurnsPerYear);
}

/** 几年换成回合：向上取整，至少 1 */
static int32 MissionYearsToTurns(const FXWWorld& World, float Years)
{
	return FMath::Max(1, FMath::CeilToInt(Years * MissionTurnsPerYear(World) - KINDA_SMALL_NUMBER));
}

int32 GetUnrestTurns(const FXWWorld& World)
{
	return MissionYearsToTurns(World, World.FaithParams.UnrestYears);
}

float GetPassiveGain(const FXWWorld& World, FCityHandle Target, FGodHandle God, float Weight)
{
	float Gain = Weight * World.FaithParams.PassiveFaithPerYear / MissionTurnsPerYear(World);
	const FCity* City = World.GetCities().Find(Target);
	const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
	if (Civ && Civ->PrimaryGod == God)   // 教义 · 蜕：本国城里本国神涨得快（5c）
	{
		Gain *= FMath::Max(0.0f, 1.0f + XWModifiers::Get(World, FModifierTarget::OfCiv(City->Civilization), TEXT("OwnGodPassivePct")).Percent / 100.0f);
	}
	return Gain;
}

int32 GetMissionTurns(const FXWWorld& World, FPersonHandle Person)
{
	const FPerson* P = World.GetEntities().FindPerson(Person);
	const float Delta = P ? XWModifiers::Apply(World, FModifierTarget::OfCiv(P->Civilization), TEXT("MissionTurns"), 0.0f) : 0.0f;   // 教义 · 火种（5c）
	return FMath::Max(1, MissionYearsToTurns(World, World.FaithParams.MissionYears) + FMath::RoundToInt(Delta));
}

int32 TickKinFaith(FXWWorld& World)
{
	const FFaithParams& P = World.FaithParams;
	// 分组：城里的人按城，还在营地的人按族群（在乎的人要在身边，信仰才传得过去）
	TMap<FNetNode, TArray<FPersonHandle>> Groups;
	TArray<FPersonHandle> People;
	World.GetEntities().GetAllPeople(People);   // 注册表序：确定
	for (FPersonHandle H : People)
	{
		const FPerson* Person = World.GetEntities().FindPerson(H);
		if (!Person || Person->IsMonster() || H == World.Adam) { continue; }
		const FCityHandle City = World.GetCities().GetCityOf(H);
		const FNetNode Group = City.IsSet() ? FNetNode::Of(City) : (!Person->Civilization.IsSet() ? XWCamps::GetClan(World, H) : FNetNode());
		if (Group.IsSet()) { Groups.FindOrAdd(Group).Add(H); }
	}
	struct FPush { FPersonHandle Who; FGodHandle God; float Amount; };
	TArray<FPush> Pushes;
	for (const TPair<FNetNode, TArray<FPersonHandle>>& G : Groups)
	{
		for (FPersonHandle H : G.Value)
		{
			const FPerson* Me = World.GetEntities().FindPerson(H);
			const float Shield = Me && Me->MainGod.IsSet() ? FMath::Clamp(1.0f - XWStances::GetFaith(World, H, Me->MainGod) / FMath::Max(1.0f, P.OwnFaithShield), 0.0f, 1.0f) : 1.0f;
			TMap<FGodHandle, float> Sum;
			for (FPersonHandle O : G.Value)
			{
				const FPerson* Other = World.GetEntities().FindPerson(O);
				if (O == H || !Other || !Other->MainGod.IsSet()) { continue; }
				float Care = XWBonds::GetCare(World, H, O);
				if (G.Key.Kind == ENetNodeKind::Organization) { Care = FMath::Max(Care, P.ClanCare); }   // 同一族群 = 一个家
				if (Care <= 0.0f) { continue; }
				const bool bLover = XWNetwork::HasLabel(World, FNetNode::Of(H), TEXT("Lover"), FNetNode::Of(O)) || XWNetwork::HasLabel(World, FNetNode::Of(H), TEXT("Soulmate"), FNetNode::Of(O)) || XWNetwork::HasLabel(World, FNetNode::Of(H), TEXT("Spouse"), FNetNode::Of(O));
				Sum.FindOrAdd(Other->MainGod) += Care / 100.0f * P.KinFaithPerYear * (bLover ? P.KinLoverMultiplier : 1.0f);
			}
			for (const TPair<FGodHandle, float>& S : Sum)
			{
				const float Amount = S.Value * (Me && Me->MainGod.IsSet() && Me->MainGod != S.Key ? Shield : 1.0f);   // 自己的神挡一挡
				if (Amount > 0.0f) { Pushes.Add({ H, S.Key, Amount }); }
			}
		}
	}
	Pushes.Sort([](const FPush& A, const FPush& B) { return A.Who.Index != B.Who.Index ? A.Who.Index < B.Who.Index : A.God.Index < B.God.Index; });   // 确定性
	int32 Converted = 0;
	for (const FPush& Push : Pushes)
	{
		const FPerson* Before = World.GetEntities().FindPerson(Push.Who);
		const FGodHandle Was = Before ? Before->MainGod : FGodHandle();
		XWStances::AddFaith(World, Push.Who, Push.God, Push.Amount, TEXT("Kin"));
		const FPerson* After = World.GetEntities().FindPerson(Push.Who);
		if (After && After->MainGod != Was && After->MainGod == Push.God) { ++Converted; }
	}
	return Converted;
}

int32 TickPassiveSpread(FXWWorld& World)
{
	const FFaithParams& P = World.FaithParams;
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);   // ⚠️ 注册表序 —— 确定性

	// 先对所有城取主流信仰的快照，这回合的转信不影响别的城这回合受的压
	TArray<FGodHandle> Majority;
	for (FCityHandle H : Cities) { Majority.Add(GetMajorityGod(World, H)); }

	int32 Converted = 0;
	for (int32 T = 0; T < Cities.Num(); ++T)
	{
		const FCity* Target = World.GetCities().Find(Cities[T]);
		if (!Target) { continue; }
		TArray<TPair<FGodHandle, float>> Pressure;   // 按神合计
		for (int32 S = 0; S < Cities.Num(); ++S)
		{
			if (S == T || !Majority[S].IsSet()) { continue; }
			const FCity* Source = World.GetCities().Find(Cities[S]);
			if (!Source) { continue; }   // 本国的城也算（用户 2026-09-30 定：替自己挡压、把改信的人拉回来）
			if (World.GetGrid().GetDistance(Source->CenterTile, Target->CenterTile) > GetPassiveRadius(World, Cities[S])) { continue; }
			const float W = GetPassiveWeight(World, Cities[S], Cities[T]);
			bool bFound = false;
			for (TPair<FGodHandle, float>& Pr : Pressure) { if (Pr.Key == Majority[S]) { Pr.Value += W; bFound = true; break; } }
			if (!bFound) { Pressure.Emplace(Majority[S], W); }
		}
		// 主角坐镇犹格首都：首都给自己施压（权重照圣城），把无信仰和改信的人拉回犹格（玩家介入 D-6d，用户定乙）。主角出城就没了
		if (World.IsPlayerControlled(Target->Civilization) && Target->Citizens.ContainsByPredicate([&World](FPersonHandle H) { const FPerson* Q = World.GetEntities().FindPerson(H); return Q && Q->bProtagonist; }))
		{
			const FGodHandle Own = World.FindGodOf(Target->Civilization);
			if (Own.IsSet())
			{
				bool bFound = false;
				for (TPair<FGodHandle, float>& Pr : Pressure) { if (Pr.Key == Own) { Pr.Value += P.PassiveWeightHolyCity; bFound = true; break; } }
				if (!bFound) { Pressure.Emplace(Own, P.PassiveWeightHolyCity); }
			}
		}
		if (Pressure.Num() == 0) { continue; }

		// 每位有压力的神都加（5c：不掷骰，借 Unciv 压力累积；按神的句柄序，确定性）
		Pressure.Sort([](const TPair<FGodHandle, float>& A, const TPair<FGodHandle, float>& B) { return A.Key.Index < B.Key.Index; });
		const FCityHandle TargetHandle = Cities[T];
		for (const TPair<FGodHandle, float>& Pr : Pressure)
		{
			const float Base = GetPassiveGain(World, TargetHandle, Pr.Key, Pr.Value);
			if (Base <= 0.0f) { continue; }
			const FGod* God = World.GetGods().Find(Pr.Key);
			const FCivilizationHandle GodCiv = God ? God->PrimaryBeliever : FCivilizationHandle();
			const FCity* Now = World.GetCities().Find(TargetHandle);
			if (!Now) { break; }
			const TArray<FPersonHandle> Citizens = Now->Citizens;   // 市民序：确定性
			for (FPersonHandle H : Citizens)
			{
				const FPerson* Person = World.GetEntities().FindPerson(H);
				if (!Person || Person->IsMonster() || Person->MainGod == Pr.Key) { continue; }
				const float Pull = 1.0f + P.PassiveIdentityPull * XWStances::GetIdentity(World, H, GodCiv) / 100.0f;
				const float Room = World.FaithParams.PassiveFaithCap - XWStances::GetFaith(World, H, Pr.Key);   // 只推到这里（L5c：背景压力推不过 50）
				if (Room <= 0.0f) { continue; }
				const float Gain = FMath::Min(Room, Base * Pull / FMath::Max(KINDA_SMALL_NUMBER, GetFaithResist(World, H, Pr.Key)));
				XWStances::AddFaith(World, H, Pr.Key, Gain, TEXT("PassiveSpread"));   // 立场入口：到 50 而且最高由立场改信
				if (const FPerson* After = World.GetEntities().FindPerson(H); After && After->MainGod == Pr.Key)
				{
					++Converted;
					UE_LOG(LogTemp, Log, TEXT("[XW] %s under faith pressure from nearby cities, %s converted (pressure %.1f)"), *Now->Name, *After->Name, Pr.Value);
				}
			}
		}
	}
	return Converted;
}

int32 TickConversion(FXWWorld& World)
{
	int32 Converted = 0;
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);   // 注册表序 —— 确定性
	for (FCityHandle CityHandle : Cities)
	{
		const FCity* City = World.GetCities().Find(CityHandle);
		if (!City) { continue; }
		const FCivilization* Civ = World.GetEntities().FindCivilization(City->Civilization);
		if (!Civ || !Civ->PrimaryGod.IsSet()) { continue; }
		if (!XWProgress::IsUnlocked(EUnlockType::Other, TEXT("ConvertFaithless"), Civ->Progress, World.GetTrees())) { continue; }

		const FDistrict* HolySite = nullptr;
		TArray<FDistrictHandle> Districts;
		World.GetDistricts().GetDistrictsOf(CityHandle, Districts);
		for (FDistrictHandle D : Districts)
		{
			const FDistrict* District = World.GetDistricts().Find(D);
			if (District && District->Type == EDistrictType::HolySite) { HolySite = District; break; }
		}
		if (!HolySite) { continue; }

		const float PerTurn = World.FaithParams.ConversionFaithPerYear / MissionTurnsPerYear(World);
		const TArray<FPersonHandle> Specialists = HolySite->Specialists;   // 名单序 —— 确定性
		for (FPersonHandle Specialist : Specialists)
		{
			const FPerson* Person = World.GetEntities().FindPerson(Specialist);
			if (!Person || Person->IsMonster() || Person->MainGod.IsSet()) { continue; }
			const float Faith = XWStances::AddFaith(World, Specialist, Civ->PrimaryGod, PerTurn, TEXT("Converted"));   // 立场入口：到 50 由立场改信
			if (World.GetEntities().FindPerson(Specialist)->MainGod != Civ->PrimaryGod) { continue; }
			++Converted;
			const FGod* God = World.GetGods().Find(Civ->PrimaryGod);
			UE_LOG(LogTemp, Log, TEXT("[XW] %s served as a specialist at the altar (faith %.0f) and converted to %s."),
				*Person->Name, Faith, God ? *God->Name : TEXT("?"));
		}
	}
	return Converted;
}

namespace
{
	/** 这位神的文明（没有 → 空） */
	FCivilizationHandle CivOfGod(const FXWWorld& World, FGodHandle God)
	{
		const FGod* G = World.GetGods().Find(God);
		return G && World.GetEntities().FindCivilization(G->PrimaryBeliever) ? G->PrimaryBeliever : FCivilizationHandle();
	}

	/** 最近发生的事（AI b5）：动荡开始 / 结束 */
	void NoteUnrest(FXWWorld& World, FCityHandle City, EWorldEventKind Kind, FGodHandle God)
	{
		FWorldEvent E;
		E.Kind = Kind;
		E.City = City;
		E.God = God;
		XWEvents::Note(World, MoveTemp(E));
	}

	void EndUnrest(FCity& City)
	{
		City.UnrestGod = FGodHandle();
		City.UnrestTurn = INDEX_NONE;
	}
}

void TickUnrest(FXWWorld& World)
{
	const int32 Turn = World.GetCurrentTurn();
	TArray<FCityHandle> Cities;
	World.GetCities().GetAllCities(Cities);   // ⚠️ 注册表序 —— 确定性
	for (FCityHandle H : Cities)
	{
		FCity* City = World.GetCities().Find(H);
		const FCivilization* Civ = City ? World.GetEntities().FindCivilization(City->Civilization) : nullptr;
		if (!City || !Civ) { continue; }
		const FGodHandle Majority = GetMajorityGod(World, H);
		const bool bForeign = Majority.IsSet() && Majority != Civ->PrimaryGod && CivOfGod(World, Majority).IsSet();

		if (!City->UnrestGod.IsSet())
		{
			if (!bForeign) { continue; }
			City->UnrestGod = Majority;
			City->UnrestTurn = Turn;
			UE_LOG(LogTemp, Log, TEXT("[XW] %s majority faith changed; faith unrest begins (purge or migrate can be ordered within %d turns)"), *City->Name, GetUnrestTurns(World));
			NoteUnrest(World, H, EWorldEventKind::UnrestStarted, Majority);
			continue;
		}
		if (!bForeign)
		{
			UE_LOG(LogTemp, Log, TEXT("[XW] %s majority faith changed back; faith unrest ends"), *City->Name);
			EndUnrest(*City);
			NoteUnrest(World, H, EWorldEventKind::UnrestEnded, FGodHandle());
			continue;
		}
		if (Majority != City->UnrestGod)
		{
			City->UnrestGod = Majority;   // 换成第三位神：改记、重新计时
			City->UnrestTurn = Turn;
			continue;
		}
		if (Turn - City->UnrestTurn >= GetUnrestTurns(World) && !(City->bIsCapital && World.IsPlayerControlled(City->Civilization)))   // 犹格的首都不到期（B-b）；别的城照常到期迁徙
		{
			UE_LOG(LogTemp, Log, TEXT("[XW] %s faith unrest expired without an order; migrating"), *City->Name);
			Migrate(World, H);
		}
	}
}

EUnrestOrderResult Purge(FXWWorld& World, FCityHandle CityHandle)
{
	FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return EUnrestOrderResult::NoCity; }
	if (!City->UnrestGod.IsSet()) { return EUnrestOrderResult::NotInUnrest; }
	const FGodHandle God = City->UnrestGod;
	const FString Name = City->Name;
	TArray<FPersonHandle> Victims;
	for (FPersonHandle H : City->Citizens)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (P && P->MainGod == God) { Victims.Add(H); }
	}
	for (FPersonHandle H : Victims) { World.KillPerson(H); }
	if (FCity* After = World.GetCities().Find(CityHandle)) { EndUnrest(*After); NoteUnrest(World, CityHandle, EWorldEventKind::UnrestEnded, FGodHandle()); }
	UE_LOG(LogTemp, Log, TEXT("[XW] %s purged %d believers of the new god; the city keeps its owner"), *Name, Victims.Num());
	return EUnrestOrderResult::Ok;
}

EUnrestOrderResult Migrate(FXWWorld& World, FCityHandle CityHandle)
{
	FCity* City = World.GetCities().Find(CityHandle);
	if (!City) { return EUnrestOrderResult::NoCity; }
	if (!City->UnrestGod.IsSet()) { return EUnrestOrderResult::NotInUnrest; }
	const FGodHandle God = City->UnrestGod;
	const FCivilizationHandle OldCiv = City->Civilization;
	const FCivilization* Civ = World.GetEntities().FindCivilization(OldCiv);
	const FGodHandle OwnGod = Civ ? Civ->PrimaryGod : FGodHandle();
	const int32 Center = City->CenterTile;
	const FString Name = City->Name;

	// 去哪：本文明最近的、主流仍是本国神的城（同距离按注册表序）
	FCityHandle Refuge;
	{
		TArray<FCityHandle> Mine;
		World.GetCities().GetCitiesOf(OldCiv, Mine);
		int32 Best = MAX_int32;
		for (FCityHandle H : Mine)
		{
			const FCity* C = World.GetCities().Find(H);
			if (H == CityHandle || !C || GetMajorityGod(World, H) != OwnGod) { continue; }
			const int32 D = World.GetGrid().GetDistance(Center, C->CenterTile);
			if (D < Best) { Best = D; Refuge = H; }
		}
	}

	// 没被转化的非凡者
	TArray<FPersonHandle> Movers;
	for (FPersonHandle H : City->Citizens)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (P && !P->IsMonster() && P->Rank != ESequenceRank::Mortal && P->MainGod != God) { Movers.Add(H); }
	}
	TArray<int32> Disk;
	World.GetGrid().GetSpiral(Center, 5, Disk);
	int32 Moved = 0, Left = 0, Lost = 0;
	for (FPersonHandle H : Movers)
	{
		const FDistrictHandle Post = World.GetDistricts().GetSpecialistDistrict(H);
		if (Post.IsSet()) { World.GetDistricts().RemoveSpecialist(Post, H, World.GetEntities()); }
		World.GetCities().RemoveCitizen(CityHandle, H);
		XWGodSpecials::OnLeftCity(World, H, CityHandle);   // 被逐出：蛇巢粮仓（L9b）
		if (Refuge.IsSet() && World.GetCities().AddCitizen(Refuge, H, World.GetEntities())) { ++Moved; continue; }

		// 没城可去：出城，变成无文明的人（用户 2026-09-30 定）
		World.GetEntities().ReassignPerson(H, FCivilizationHandle());
		const FMovementCostParams Move = World.GetMovementParamsFor(H);
		bool bOk = false;
		for (int32 T : Disk)
		{
			if (T == Center || World.IsCityCenter(T) || !XWMovement::IsStandable(World.GetMap(), T, Move) || !World.CanStandAt(H, T)) { continue; }
			bOk = World.PlacePersonAt(H, T);
			if (bOk) { break; }
		}
		if (bOk) { ++Left; } else { World.KillPerson(H); ++Lost; }
	}

	if (FCity* After = World.GetCities().Find(CityHandle)) { EndUnrest(*After); NoteUnrest(World, CityHandle, EWorldEventKind::UnrestEnded, FGodHandle()); }
	const FCivilizationHandle NewOwner = CivOfGod(World, God);
	const bool bTaken = NewOwner.IsSet() && XWCityDefense::Capture(World, CityHandle, NewOwner, /*bConquest*/ false);
	UE_LOG(LogTemp, Log, TEXT("[XW] %s migration: %d extraordinary went to other cities, %d left as unaffiliated, %d found no place; city %s"),
		*Name, Moved, Left, Lost, bTaken ? TEXT("changed hands") : TEXT("did not change hands"));
	return EUnrestOrderResult::Ok;
}

} // namespace XWMissionary
