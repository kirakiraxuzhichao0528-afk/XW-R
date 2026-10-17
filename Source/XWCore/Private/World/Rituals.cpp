// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/Rituals.h"
#include "World/BattleState.h"

#include "Algo/StableSort.h"

#include "Core/XWData.h"
#include "Entity/EntityRegistry.h"
#include "Entity/GodRegistry.h"
#include "Entity/SequenceTable.h"
#include "Progress/CivilizationProgress.h"
#include "World/BattleZones.h"
#include "World/Combat.h"
#include "World/Diplomacy.h"
#include "World/Governor.h"
#include "World/Commands.h"
#include "World/Experience.h"
#include "World/Monsters.h"
#include "World/ReasonPool.h"
#include "World/ResourceTypes.h"
#include "World/Items.h"
#include "World/ItemTypes.h"
#include "World/AppeasementTypes.h"
#include "World/Decrees.h"
#include "World/XWWorld.h"
#include "Core/XWText.h"

const TCHAR* GetRitualVictimName(ERitualVictim Kind)
{
	switch (Kind)
	{
	case ERitualVictim::DownedEnemy:        return XWText::Ptr(TEXT("Enum.ERitualVictim.DownedEnemy"));
	case ERitualVictim::DownedRogue:        return XWText::Ptr(TEXT("Enum.ERitualVictim.DownedRogue"));
	case ERitualVictim::DownedMonster:      return XWText::Ptr(TEXT("Enum.ERitualVictim.DownedMonster"));
	case ERitualVictim::DownedUnaffiliated: return XWText::Ptr(TEXT("Enum.ERitualVictim.DownedUnaffiliated"));
	case ERitualVictim::OwnPerson:          return XWText::Ptr(TEXT("Enum.ERitualVictim.OwnPerson"));
	case ERitualVictim::Appeasement:        return XWText::Ptr(TEXT("Enum.ERitualVictim.Appeasement"));
	case ERitualVictim::Equipment:          return XWText::Ptr(TEXT("Enum.ERitualVictim.Equipment"));
	default:                                return XWText::Ptr(TEXT("Enum.ERitualVictim.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetRitualVictimName */
const TCHAR* GetRitualVictimId(ERitualVictim Value)
{
	switch (Value)
	{
	case ERitualVictim::DownedEnemy: return TEXT("DownedEnemy");
	case ERitualVictim::DownedRogue: return TEXT("DownedRogue");
	case ERitualVictim::DownedMonster: return TEXT("DownedMonster");
	case ERitualVictim::DownedUnaffiliated: return TEXT("DownedUnaffiliated");
	case ERitualVictim::OwnPerson: return TEXT("OwnPerson");
	case ERitualVictim::Appeasement: return TEXT("Appeasement");
	case ERitualVictim::Equipment: return TEXT("Equipment");
	default: return TEXT("?");
	}
}

const TCHAR* GetPrayerKindName(EPrayerKind Kind)
{
	switch (Kind)
	{
	case EPrayerKind::Yield:    return XWText::Ptr(TEXT("Enum.EPrayerKind.Yield"));
	case EPrayerKind::Growth:   return XWText::Ptr(TEXT("Enum.EPrayerKind.Growth"));
	case EPrayerKind::Serenity: return XWText::Ptr(TEXT("Enum.EPrayerKind.Serenity"));
	default:                    return XWText::Ptr(TEXT("Enum.EPrayerKind.Default"));
	}
}

const TCHAR* GetRitualRewardName(ERitualReward Kind)
{
	switch (Kind)
	{
	case ERitualReward::Treasury: return XWText::Ptr(TEXT("Enum.ERitualReward.Treasury"));
	case ERitualReward::Prayer:   return XWText::Ptr(TEXT("Enum.ERitualReward.Prayer"));
	default:                      return XWText::Ptr(TEXT("Enum.ERitualReward.Default"));
	}
}

/** 英文 Id（日语版 T-1a）：数据表、JSON 里认这个；显示名用 GetRitualRewardName */
const TCHAR* GetRitualRewardId(ERitualReward Value)
{
	switch (Value)
	{
	case ERitualReward::Treasury: return TEXT("Treasury");
	case ERitualReward::Prayer: return TEXT("Prayer");
	default: return TEXT("?");
	}
}

namespace XWRituals
{

namespace
{
	TArray<FRitualListener>& RitualListeners() { static TArray<FRitualListener> List; return List; }

	/** 献祭完成：告诉登记来听的系统（神谕，解耦 J8） */
	void NotifyRitualDone(FXWWorld& World, const FRitualOffering& Offering)
	{
		for (FRitualListener Listener : RitualListeners()) { Listener(World, Offering); }
	}
}

void AddListener(FRitualListener Listener)
{
	if (Listener) { RitualListeners().Add(Listener); }
}

namespace
{
	const TCHAR* File = TEXT("Rituals.csv");
	/** 城里候选列几个本国的人（神性上限最低的几个；控制给大模型的候选数，D-3a） */
	constexpr int32 InCityOwnVictims = 2;

	TArray<FRitualDef>& Storage() { static TArray<FRitualDef> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Unlock"), TEXT("Coefficient"), TEXT("Victims"), TEXT("GodDivinityShare"), TEXT("Reward"), TEXT("RewardCoefficient") };
		TArray<FRitualDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const int32 Before = OutErrors.Num();
			FRitualDef D;
			D.Id = XWData::ParseIdCell(T, Row, TEXT("Id"));
			D.Name = XWData::Text(TEXT("Rituals"), D.Id.ToString(), TEXT("Name"), &OutErrors);
			D.Unlock = XWData::ParseIdCell(T, Row, TEXT("Unlock"));
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("Coefficient")), D.Coefficient, OutErrors);
			XWData::ParseEnumList(T, Row, TEXT("Victims"), &GetRitualVictimId, D.Victims, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("GodDivinityShare")), D.GodDivinityShare, OutErrors);
			XWData::ParseEnumCell(T, Row, TEXT("Reward"), &GetRitualRewardId, D.Reward, OutErrors);
			XWData::ParseFloat(T, Row, T.FindColumn(TEXT("RewardCoefficient")), D.RewardCoefficient, OutErrors);
			if (OutErrors.Num() != Before) { continue; }
			if (D.Id.IsNone() || D.Name.IsEmpty()) { OutErrors.Add(T.Where(Row) + TEXT(" missing Id or Name")); continue; }
			if (D.GodDivinityShare < 0.0f || D.GodDivinityShare > 1.0f) { OutErrors.Add(T.Where(Row, TEXT("GodDivinityShare")) + TEXT(" must be 0~1")); continue; }
			Out.Add(MoveTemp(D));
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("Rituals"), [](TArray<FString>& OutErrors) { Load(OutErrors); });
	FXWTextRefreshRegistrar GText([]() { for (FRitualDef& D : Storage()) { D.Name = XWData::Text(TEXT("Rituals"), D.Id.ToString(), TEXT("Name")); } });   // 切语言时重填显示文字（日语版 T-7）

	FCommandResult Result(bool bOk, const TCHAR* Code, const FString& Text)
	{
		FCommandResult R;
		R.bOk = bOk;
		R.Code = Code;
		R.Text = Text;
		return R;
	}

	int32 TurnsFor(const FXWWorld& World, float Divinity)
	{
		return 1 + FMath::CeilToInt(Divinity / FMath::Max(1.0f, World.RitualParams.TurnsPerDivinity));
	}

	float PerTurnFor(const FXWWorld& World, const FRitualDef& Def, float Divinity, FCivilizationHandle Civ)
	{
		const float Percent = XWDecrees::GetEffect(World, Civ, TEXT("RitualCostPercent"));   // 神令 · 祭礼从简（E-3a，已封顶 −50%）
		return Divinity * World.RitualParams.CostPerDivinity * Def.Coefficient * (1.0f + Percent / 100.0f);
	}

	FString NameOf(const FXWWorld& World, FPersonHandle H)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		return P ? P->Name : FString(TEXT("?"));
	}

	/** 这件东西在不在这座城的库里 */
	bool IsStoredIn(const FXWWorld& World, FItemHandle Item, FCityHandle City)
	{
		const FItemInstance* It = World.Items.Find(Item);
		return It && City.IsSet() && It->Where.Place == EItemPlace::City && It->Where.City == City;
	}

	FString ItemNameOf(const FXWWorld& World, FItemHandle Item)
	{
		const FItemInstance* It = World.Items.Find(Item);
		if (!It) { return TEXT("?"); }
		const FItemDef* Def = XWItems::FindDef(It->DefId);
		const FString Name = Def ? Def->DisplayName : It->DefId.ToString();
		if (Def && Def->Category == XWItems::GetAppeasementCategory()) { return XWText::Fmt(TEXT("OraclePanel.ItemTier"), TEXT("Name"), FText::FromString(Name), TEXT("Tier"), FText::FromString(GetAppeasementTierName((EAppeasementTier)It->Tier))); }
		return Name;
	}

	/** 一场仪式的大小：人按神性上限、怪物按血量上限；供品按凝固的理性（D-3a） */
	float SizeOf(const FXWWorld& World, const FXWCommand& C)
	{
		if (C.Item.IsSet())
		{
			const FItemInstance* It = World.Items.Find(C.Item);
			return It ? It->StoredReason : 0.0f;
		}
		return GetVictimDivinity(World, C.Target);
	}

	/** 回报系数 = 仪式表的 RewardCoefficient + 每份奇珍 `Ritual.LuxuryBonus`（D-3a） */
	float RewardMultiplier(const FXWWorld& World, const FRitualDef& Def, int32 Luxuries)
	{
		return Def.RewardCoefficient + Luxuries * World.RitualParams.LuxuryBonus;
	}

	/**
	 * 仪式完成（血饲 D-2a / 祈愿 D-2b / 供奉 D-3a）：理性归本文明的神（犹格进犹格池）。
	 * 人：神性按比例给神、其余 × 回报系数进国库；祈愿再给目标城加成（持续回合 × 回报系数）；祭品随后死去（怪物走「怪物死了」，掉落给主持者的文明；主角会门后归来）。
	 * 物：凝固的理性归神、物品销毁；国库神性 = 理性 × 回报系数
	 */
	void CompleteRitual(FXWWorld& World, const FRitualRun& Run, const FRitualDef& Def)
	{
		FCivilization* Civ = World.GetEntities().FindCivilization(Run.Civ);
		if (!Civ) { return; }
		const FGodHandle GodHandle = World.FindGodOf(Run.Civ);
		FGod* God = World.GetGods().Find(GodHandle);
		const bool bYog = GodHandle.IsSet() && GodHandle == World.GetGods().FindPlayerGod();
		const float Mult = RewardMultiplier(World, Def, Run.Luxuries.Num());

		if (Run.Item.IsSet())   // 供奉
		{
			FItemInstance* It = World.Items.Find(Run.Item);
			if (!It) { return; }
			const FString ItemName = ItemNameOf(World, Run.Item);
			const float Reason = It->StoredReason;
			if (God && !bYog && Reason > 0.0f)   // 别的神：理性加到神身上；犹格文明的随销毁回犹格池
			{
				World.GetReasonPool().MoveIntoField(God->Reason, Reason);   // 舍入差额退回犹格池（守恒）
				It->StoredReason = 0.0f;
			}
			FRitualOffering Offering;   // 神谕（D-3b）
			Offering.Civ = Run.Civ;
			Offering.Ritual = Run.Ritual;
			Offering.Kind = ClassifyItem(World, Run.Item);
			XWItems::Destroy(World, Run.Item);
			const float ToTreasury = Reason * Mult;
			Civ->Treasury.Values[(int32)EYieldType::Divinity] += ToTreasury;
			UE_LOG(LogTemp, Log, TEXT("[XW] %s: %s performs %s, offering %s: reason %.0f to %s, treasury divinity +%.0f (return x%.1f)"),
				*Civ->Name, *NameOf(World, Run.Host), *Def.Name, *ItemName, Reason, God ? *God->Name : TEXT("?"), ToTreasury, Mult);
			NotifyRitualDone(World, Offering);
			return;
		}

		FPerson* Victim = World.GetEntities().FindPerson(Run.Victim);
		if (!Victim) { return; }
		FRitualOffering Offering;   // 神谕（D-3b）：死之前记下祭品是什么
		Offering.Civ = Run.Civ;
		Offering.Ritual = Run.Ritual;
		Offering.Kind = ClassifyVictim(World, Run.Civ, Run.Victim);
		Offering.bNestMother = XWMonsters::IsNestMother(World, Run.Victim);
		Offering.VictimGod = Victim->BelievedGod;
		const float Reason = Victim->ReasonCapacity;
		if (God && !bYog && Reason > 0.0f)   // 别的神：理性加到神身上（犹格的理性就是犹格池，下面死的时候照常回池）
		{
			World.GetReasonPool().MoveIntoField(God->Reason, Reason);   // 舍入差额退回犹格池（守恒）
			Victim->ReasonCapacity = 0.0f;
		}
		const float ToGod = Run.VictimDivinity * Def.GodDivinityShare;
		const float ToTreasury = (Run.VictimDivinity - ToGod) * Mult;
		if (God) { God->Divinity += ToGod; }
		Civ->Treasury.Values[(int32)EYieldType::Divinity] += ToTreasury;
		Victim->BoundReason = 0.0f;   // 不再散落在地图上
		Victim->WoundedTroops = 0.0f;

		const FString VictimName = Victim->Name;
		FString Extra;
		if (Def.Reward == ERitualReward::Prayer)   // 祈愿（D-2b）：目标城加成，新的盖掉旧的
		{
			if (FCity* City = World.GetCities().Find(Run.TargetCity))
			{
				const FRitualParams& P = World.RitualParams;
				const int32 BaseTurns = FMath::RoundToInt(P.PrayerBaseTurns) + FMath::CeilToInt(Run.VictimDivinity / FMath::Max(1.0f, P.PrayerTurnsPerDivinity));
				const int32 Turns = FMath::Max(1, FMath::RoundToInt(BaseTurns * Mult));
				City->PrayerKind = FMath::Clamp(Run.Choice, 0, (int32)EPrayerKind::Num - 1);
				City->PrayerUntil = World.GetCurrentTurn() + Turns - 1;
				Extra = XWText::Fmt(TEXT("Ritual.PrayerGranted"), TEXT("City"), FText::FromString(City->Name), TEXT("Prayer"), FText::FromString(GetPrayerKindName((EPrayerKind)City->PrayerKind)), TEXT("Turn"), XWText::Int(City->PrayerUntil));
			}
		}
		if (Run.Luxuries.Num() > 0) { Extra += XWText::Fmt(TEXT("Ritual.LuxuryBonus"), TEXT("Count"), XWText::Int(Run.Luxuries.Num()), TEXT("Mult"), XWText::Num(Mult, 1)); }
		UE_LOG(LogTemp, Log, TEXT("[XW] %s: %s performs %s, sacrificing %s: reason %.0f to %s, divinity %.0f to the god, %.0f to the treasury%s"),
			*Civ->Name, *NameOf(World, Run.Host), *Def.Name, *VictimName, Reason, God ? *God->Name : TEXT("?"), ToGod, ToTreasury, *Extra);
		if (Victim->IsMonster())
		{
			XWExperience::OnMonsterSlain(World, Run.Victim, Run.Host);
			XWMonsters::Slay(World, Run.Victim, Run.Host);
		}
		else
		{
			World.KillPerson(Run.Victim, Run.Host, TEXT("Sacrifice"));   // 死因给人际：祭品身边的人怨恨下令的王（重做落地 1b）
		}
		NotifyRitualDone(World, Offering);
	}
}

const TArray<FRitualDef>& GetAll()
{
	if (!Loaded())
	{
		TArray<FString> Errors;
		Load(Errors);
		XWData::LogErrors(TEXT("Rituals"), Errors);
	}
	return Storage();
}

const FRitualDef* Find(FName Id)
{
	return GetAll().FindByPredicate([Id](const FRitualDef& D) { return D.Id == Id; });
}

ERitualVictim ClassifyVictim(const FXWWorld& World, FCivilizationHandle Civ, FPersonHandle Handle)
{
	const FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!P) { return ERitualVictim::Num; }
	if (P->Civilization == Civ && Civ.IsSet()) { return ERitualVictim::OwnPerson; }
	if (!P->IsOnMap() || !P->IsIncapacitated()) { return ERitualVictim::Num; }   // 别人只能献倒下的
	if (P->IsMonster()) { return ERitualVictim::DownedMonster; }
	if (P->bRogue) { return ERitualVictim::DownedRogue; }
	if (!P->Civilization.IsSet()) { return ERitualVictim::DownedUnaffiliated; }
	return ERitualVictim::DownedEnemy;
}

float GetVictimDivinity(const FXWWorld& World, FPersonHandle Handle)
{
	const FPerson* P = World.GetEntities().FindPerson(Handle);
	if (!P) { return 0.0f; }
	return P->IsMonster() ? P->MonsterMaxBlood : P->GetDivinityCeiling();
}

bool IsVictim(const FXWWorld& World, FPersonHandle Person)
{
	return World.Rituals.ContainsByPredicate([Person](const FRitualRun& R) { return R.Victim == Person; });
}

bool IsVictimOfCiv(const FXWWorld& World, FPersonHandle Person, FCivilizationHandle Civ)
{
	return World.Rituals.ContainsByPredicate([Person, Civ](const FRitualRun& R) { return R.Victim == Person && R.Civ == Civ; });
}

bool IsHost(const FXWWorld& World, FPersonHandle Person)
{
	return World.Rituals.ContainsByPredicate([Person](const FRitualRun& R) { return R.Host == Person; });
}

FCityHandle GetDeciderCity(const FXWWorld& World, FPersonHandle Host)
{
	const FPerson* P = World.GetEntities().FindPerson(Host);
	if (!P || !P->Civilization.IsSet()) { return FCityHandle(); }
	if (!P->IsOnMap())   // 在城里主持（D-3a）：归这座城
	{
		const FCityHandle Here = World.GetCities().GetCityOf(Host);
		const FCity* HereCity = World.GetCities().Find(Here);
		return HereCity && HereCity->Civilization == P->Civilization ? Here : FCityHandle();
	}
	const FCity* City = World.GetCities().Find(P->FromCity);
	return City && City->Civilization == P->Civilization ? P->FromCity : FCityHandle();
}

FPersonHandle GetOrderer(const FXWWorld& World, FPersonHandle Host)
{
	const FPerson* P = World.GetEntities().FindPerson(Host);
	if (!P || !P->Civilization.IsSet()) { return FPersonHandle(); }
	const FCityHandle City = GetDeciderCity(World, Host);
	if (City.IsSet() && XWGovernor::IsGovernorPresent(City, World)) { return World.GetCities().Find(City)->Governor; }
	const FPersonHandle King = World.GetCities().GetKingOf(P->Civilization);
	return World.GetEntities().FindPerson(King) ? King : FPersonHandle();
}

bool EstimateCost(const FXWWorld& World, const FXWCommand& C, int32& OutTurns, float& OutPerTurn)
{
	const FRitualDef* Def = Find(C.Id);
	if (!Def) { return false; }
	const float D = SizeOf(World, C);
	OutTurns = TurnsFor(World, D);
	const FPerson* Host = World.GetEntities().FindPerson(C.Actor);
	OutPerTurn = PerTurnFor(World, *Def, D, Host ? Host->Civilization : FCivilizationHandle());
	return true;
}

void GatherCandidates(const FXWWorld& World, FCivilizationHandle CivHandle, FCityHandle Decider, FPersonHandle Issuer, TArray<FXWCommand>& Out)
{
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivHandle);
	if (!Civ || !Issuer.IsSet()) { return; }
	TArray<const FRitualDef*> Open;
	for (const FRitualDef& D : GetAll()) { if (Civ->Progress.HasResearched(D.Unlock)) { Open.Add(&D); } }
	if (Open.Num() == 0) { return; }
	TArray<FCityHandle> OwnCities;
	World.GetCities().GetCitiesOf(CivHandle, OwnCities);
	World.GetEntities().ForEachPerson([&](FPersonHandle VictimHandle, const FPerson& V)
	{
		if (!V.IsOnMap() || !V.IsIncapacitated() || IsVictim(World, VictimHandle)) { return; }
		const ERitualVictim Kind = ClassifyVictim(World, CivHandle, VictimHandle);
		if (Kind == ERitualVictim::Num || Kind == ERitualVictim::OwnPerson) { return; }   // 地图上的本国人不列（城里的本国人在下面）
		TArray<int32> Tiles;
		World.GetGrid().GetNeighbors(V.TileIndex, Tiles);
		Tiles.Insert(V.TileIndex, 0);
		for (int32 T : Tiles)
		{
			for (FPersonHandle HostHandle : World.GetOccupancy().GetPeopleAt(T))
			{
				const FPerson* H = World.GetEntities().FindPerson(HostHandle);
				if (HostHandle == VictimHandle || !H || H->Civilization != CivHandle || !H->IsStanding() || H->bRogue || H->IsMonster()) { continue; }
				if (GetDeciderCity(World, HostHandle) != Decider || IsHost(World, HostHandle)) { continue; }
				for (const FRitualDef* D : Open)
				{
					if (!D->Victims.Contains(Kind)) { continue; }
					FXWCommand C;
					C.Verb = ECommandVerb::Sacrifice;
					C.Issuer = Issuer;
					C.Actor = HostHandle;
					C.Source = ECommandSource::Rule;
					C.Target = VictimHandle;
					C.Id = D->Id;
					C.City = Decider;
					if (D->Reward != ERitualReward::Prayer) { Out.Add(C); continue; }
					FCityHandle Near;
					int32 Best = MAX_int32;
					for (FCityHandle CH : OwnCities)
					{
						const FCity* City = World.GetCities().Find(CH);
						const int32 Dist = City ? World.GetGrid().GetDistance(City->CenterTile, H->TileIndex) : MAX_int32;
						if (Dist < Best) { Best = Dist; Near = CH; }
					}
					if (!Near.IsSet()) { continue; }
					C.TargetCity = Near;
					for (int32 K = 0; K < (int32)EPrayerKind::Num; ++K) { C.Slot = K; Out.Add(C); }
				}
			}
		}
	});

	// 城里的（D-3a）：供奉库里的东西、献同城的本国的人
	const FCity* City = World.GetCities().Find(Decider);
	if (!City || City->Civilization != CivHandle) { return; }
	FPersonHandle HostHandle;
	for (FPersonHandle H : City->Citizens)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (P && P->BelievedGod.IsSet() && P->IsStanding() && !IsHost(World, H)) { HostHandle = H; break; }
	}
	if (!HostHandle.IsSet()) { return; }
	auto Make = [&](FName Ritual)
	{
		FXWCommand C;
		C.Verb = ECommandVerb::Sacrifice;
		C.Issuer = Issuer;
		C.Actor = HostHandle;
		C.Source = ECommandSource::Rule;
		C.Id = Ritual;
		C.City = Decider;
		return C;
	};
	TArray<FItemHandle> Stored;
	XWItems::GetStoredIn(World, Decider, Stored);
	TSet<FString> SeenItems;
	for (FItemHandle Item : Stored)
	{
		const ERitualVictim Kind = ClassifyItem(World, Item);
		const FItemInstance* It = World.Items.Find(Item);
		if (Kind == ERitualVictim::Num || !It || IsItemOffered(World, Item)) { continue; }
		const FString Key = FString::Printf(TEXT("%s#%d"), *It->DefId.ToString(), (int32)It->Tier);
		if (SeenItems.Contains(Key)) { continue; }
		SeenItems.Add(Key);
		for (const FRitualDef* D : Open)
		{
			if (!D->Victims.Contains(Kind)) { continue; }
			FXWCommand C = Make(D->Id);
			C.Item = Item;
			Out.Add(C);
		}
	}
	TArray<FPersonHandle> Own;
	for (FPersonHandle H : City->Citizens)
	{
		const FPerson* P = World.GetEntities().FindPerson(H);
		if (P && H != HostHandle && !IsVictim(World, H)) { Own.Add(H); }
	}
	Algo::StableSort(Own, [&World](FPersonHandle A, FPersonHandle B) { return GetVictimDivinity(World, A) < GetVictimDivinity(World, B); });
	const FGodHandle OwnGod = World.FindGodOf(CivHandle);
	TArray<FPersonHandle> Victims;
	for (int32 I = 0; I < Own.Num(); ++I)   // 神性上限最低的几个 + 信别的神的全部（D-3d）
	{
		const FPerson* P = World.GetEntities().FindPerson(Own[I]);
		if (I < InCityOwnVictims || (P->BelievedGod.IsSet() && P->BelievedGod != OwnGod)) { Victims.Add(Own[I]); }
	}
	for (int32 I = 0; I < Victims.Num(); ++I)
	{
		for (const FRitualDef* D : Open)
		{
			if (!D->Victims.Contains(ERitualVictim::OwnPerson)) { continue; }
			FXWCommand C = Make(D->Id);
			C.Target = Victims[I];
			if (D->Reward != ERitualReward::Prayer) { Out.Add(C); continue; }
			C.TargetCity = Decider;
			for (int32 K = 0; K < (int32)EPrayerKind::Num; ++K) { C.Slot = K; Out.Add(C); }
		}
	}
}

EPrayerKind GetPrayer(const FXWWorld& World, FCityHandle CityHandle)
{
	const FCity* City = World.GetCities().Find(CityHandle);
	if (!City || City->PrayerKind == INDEX_NONE || City->PrayerUntil < World.GetCurrentTurn()) { return EPrayerKind::Num; }
	return (EPrayerKind)FMath::Clamp(City->PrayerKind, 0, (int32)EPrayerKind::Num - 1);
}

ERitualVictim ClassifyItem(const FXWWorld& World, FItemHandle Item)
{
	const FItemInstance* It = World.Items.Find(Item);
	const FItemDef* Def = It ? XWItems::FindDef(It->DefId) : nullptr;
	if (!Def) { return ERitualVictim::Num; }
	if (Def->Category == XWItems::GetAppeasementCategory()) { return ERitualVictim::Appeasement; }
	if (Def->Category == XWItems::GetEquipmentCategory()) { return ERitualVictim::Equipment; }
	return ERitualVictim::Num;
}

bool IsItemOffered(const FXWWorld& World, FItemHandle Item)
{
	return Item.IsSet() && World.Rituals.ContainsByPredicate([Item](const FRitualRun& R) { return R.Item == Item; });
}

FCommandResult CheckStart(const FXWWorld& World, FPersonHandle HostHandle, const FXWCommand& C)
{
	const FRitualDef* Def = Find(C.Id);
	if (!Def) { return Result(false, TEXT("UnknownRitual"), XWText::Str(TEXT("Ritual.UnknownRitual"))); }
	const FPerson* Host = World.GetEntities().FindPerson(HostHandle);
	if (!Host || !Host->Civilization.IsSet() || !Host->BelievedGod.IsSet()) { return Result(false, TEXT("NoFaith"), XWText::Str(TEXT("Ritual.NoFaith"))); }
	const FCivilization* Civ = World.GetEntities().FindCivilization(Host->Civilization);
	if (!Civ || !Civ->Progress.HasResearched(Def->Unlock))
	{
		const FProgressNode* N = World.GetTrees().FindNode(Def->Unlock);   // 写节点名，查不到才写 Id（日语版 T-10c）
		return Result(false, TEXT("NotUnlocked"), XWText::Fmt(TEXT("OraclePanel.NeedNode"), TEXT("Node"), FText::FromString(N ? N->DisplayName : Def->Unlock.ToString())));
	}
	// 主持者在地图上，或在本国的城里（城里只能供奉、献同城的本国的人，D-3a）
	const FCityHandle HostCity = Host->IsOnMap() ? FCityHandle() : World.GetCities().GetCityOf(HostHandle);
	const FCity* HostCityPtr = World.GetCities().Find(HostCity);
	if (!Host->IsStanding() || (!Host->IsOnMap() && (!HostCityPtr || HostCityPtr->Civilization != Host->Civilization)))
	{
		return Result(false, TEXT("NotOnMap"), XWText::Str(TEXT("Ritual.NotOnMap")));
	}
	if (Host->IsOnMap() && XWBattleState::FindZoneOf(World, HostHandle) != INDEX_NONE) { return Result(false, TEXT("InBattle"), XWText::Str(TEXT("Ritual.InBattle"))); }
	if (IsHost(World, HostHandle)) { return Result(false, TEXT("Busy"), XWText::Str(TEXT("Ritual.Busy"))); }

	if (C.Item.IsSet())   // 供奉（D-3a）
	{
		if (!HostCity.IsSet()) { return Result(false, TEXT("NotInCity"), XWText::Str(TEXT("Ritual.NotInCity"))); }
		if (!IsStoredIn(World, C.Item, HostCity)) { return Result(false, TEXT("NoItem"), XWText::Str(TEXT("Ritual.NoItem"))); }
		if (IsItemOffered(World, C.Item)) { return Result(false, TEXT("Taken"), XWText::Str(TEXT("Ritual.Taken"))); }
		const ERitualVictim Kind = ClassifyItem(World, C.Item);
		if (Kind == ERitualVictim::Num || !Def->Victims.Contains(Kind)) { return Result(false, TEXT("BadVictim"), XWText::Fmt(TEXT("Ritual.BadVictim"), TEXT("Ritual"), FText::FromString(Def->Name))); }
	}
	else
	{
		const FPerson* Victim = World.GetEntities().FindPerson(C.Target);
		if (!Victim || C.Target == HostHandle) { return Result(false, TEXT("NoVictim"), XWText::Str(TEXT("Ritual.NoVictim"))); }
		if (IsVictim(World, C.Target)) { return Result(false, TEXT("Taken"), XWText::Str(TEXT("Ritual.Taken2"))); }
		const ERitualVictim Kind = ClassifyVictim(World, Host->Civilization, C.Target);
		if (Kind == ERitualVictim::Num || !Def->Victims.Contains(Kind)) { return Result(false, TEXT("BadVictim"), XWText::Fmt(TEXT("Ritual.BadVictim"), TEXT("Ritual"), FText::FromString(Def->Name))); }
		if (HostCity.IsSet())
		{
			if (Kind != ERitualVictim::OwnPerson || World.GetCities().GetCityOf(C.Target) != HostCity) { return Result(false, TEXT("NotNear"), XWText::Str(TEXT("Ritual.NotNear"))); }
		}
		else if (!Victim->IsOnMap() || World.GetGrid().GetDistance(Host->TileIndex, Victim->TileIndex) > 1)
		{
			return Result(false, TEXT("NotNear"), XWText::Str(TEXT("Ritual.NotNear2")));
		}
	}
	if (Def->Reward == ERitualReward::Prayer)   // 祈愿：本国的城、三种加成之一（D-2b）
	{
		const FCity* City = World.GetCities().Find(C.TargetCity);
		const int32 Choice = C.Slot == INDEX_NONE ? 0 : C.Slot;
		if (!City || City->Civilization != Host->Civilization) { return Result(false, TEXT("NoCity"), XWText::Str(TEXT("Ritual.NoCity"))); }
		if (Choice < 0 || Choice >= (int32)EPrayerKind::Num) { return Result(false, TEXT("BadChoice"), XWText::Str(TEXT("Ritual.BadChoice"))); }
	}
	// 附带的奇珍（D-3a）：最多几份、不能同种、库里要有
	if (C.Ids.Num() > World.RitualParams.LuxuryMaxPieces) { return Result(false, TEXT("TooManyLuxuries"), XWText::Fmt(TEXT("Ritual.TooManyLuxuries"), TEXT("Max"), XWText::Int(World.RitualParams.LuxuryMaxPieces))); }
	TSet<FName> Seen;
	for (FName Lux : C.Ids)
	{
		const FResourceDefinition* R = XWResources::Find(Lux);
		if (!R || R->Class != EResourceClass::Luxury) { return Result(false, TEXT("NotLuxury"), XWText::Fmt(TEXT("Ritual.NotLuxury"), TEXT("Name"), FText::FromString(Lux.ToString()))); }
		if (Seen.Contains(Lux)) { return Result(false, TEXT("DuplicateLuxury"), XWText::Str(TEXT("Ritual.DuplicateLuxury"))); }
		Seen.Add(Lux);
		if (Civ->ResourceStockpile.FindRef(Lux) < 1.0f) { return Result(false, TEXT("NoLuxury"), XWText::Fmt(TEXT("Ritual.NoLuxury"), TEXT("Name"), FText::FromString(R->DisplayName))); }
	}
	const float PerTurn = PerTurnFor(World, *Def, SizeOf(World, C), Host->Civilization);
	if (Civ->GetTreasury(EYieldType::Divinity) < PerTurn) { return Result(false, TEXT("NoDivinity"), XWText::Fmt(TEXT("Ritual.NoDivinity"), TEXT("PerTurn"), XWText::Num(PerTurn))); }
	return Result(true, TEXT("Ok"), XWText::Str(TEXT("Ritual.Ok")));
}

FCommandResult Start(FXWWorld& World, FPersonHandle HostHandle, const FXWCommand& C)
{
	const FCommandResult Check = CheckStart(World, HostHandle, C);
	if (!Check.bOk) { return Check; }
	const FRitualDef* Def = Find(C.Id);
	FPerson* Host = World.GetEntities().FindPerson(HostHandle);
	FCivilization* Civ = World.GetEntities().FindCivilization(Host->Civilization);

	FRitualRun Run;
	Run.Ritual = C.Id;
	Run.Host = HostHandle;
	Run.Civ = Host->Civilization;
	Run.InCity = Host->IsOnMap() ? FCityHandle() : World.GetCities().GetCityOf(HostHandle);
	Run.HostTile = Host->IsOnMap() ? Host->TileIndex : INDEX_NONE;
	Run.HostEngagedAtStart = Host->LastEngagedTurn;
	Run.StartTurn = World.GetCurrentTurn();
	Run.Item = C.Item;
	FString VictimName;
	if (C.Item.IsSet()) { VictimName = ItemNameOf(World, C.Item); }
	else
	{
		const FPerson* Victim = World.GetEntities().FindPerson(C.Target);
		Run.Victim = C.Target;
		Run.VictimTile = Victim->IsOnMap() ? Victim->TileIndex : INDEX_NONE;
		VictimName = Victim->Name;
	}
	Run.VictimDivinity = SizeOf(World, C);
	Run.TurnsTotal = TurnsFor(World, Run.VictimDivinity);
	Run.PerTurn = PerTurnFor(World, *Def, Run.VictimDivinity, Run.Civ);
	Run.TurnsDone = 1;   // 开始这一回合算第 1 回合，先付
	Run.TargetCity = C.TargetCity;
	Run.Choice = C.Slot == INDEX_NONE ? 0 : C.Slot;
	Run.Luxuries = C.Ids;
	for (FName Lux : C.Ids) { Civ->ResourceStockpile.FindOrAdd(Lux) -= 1.0f; }   // 附带的奇珍开始时就扣，作废不退（D-3a）
	Civ->Treasury.Values[(int32)EYieldType::Divinity] -= Run.PerTurn;
	Host->MovementLeft = 0.0f;
	Host->AttacksLeft = 0;
	World.Rituals.Add(Run);
	const FString LuxText = C.Ids.Num() > 0 ? XWText::Fmt(TEXT("Ritual.WithLuxury"), TEXT("Count"), XWText::Int(C.Ids.Num())) : FString();
	UE_LOG(LogTemp, Log, TEXT("[XW] %s starts %s, sacrificing %s: %d turns, treasury divinity -%.0f per turn%s"), *Host->Name, *Def->Name, *VictimName, Run.TurnsTotal, Run.PerTurn, *LuxText);
	return Result(true, TEXT("Ok"), XWText::Fmt(TEXT("Ritual.Started"), TEXT("Ritual"), FText::FromString(Def->Name), TEXT("Turns"), XWText::Int(Run.TurnsTotal), TEXT("PerTurn"), XWText::Num(Run.PerTurn), TEXT("Luxury"), FText::FromString(LuxText)));
}

void Tick(FXWWorld& World)
{
	TArray<FRitualRun> Runs = MoveTemp(World.Rituals);
	World.Rituals.Reset();
	for (FRitualRun& Run : Runs)
	{
		const FRitualDef* Def = Find(Run.Ritual);
		const FPerson* Host = World.GetEntities().FindPerson(Run.Host);
		const FPerson* Victim = World.GetEntities().FindPerson(Run.Victim);
		FCivilization* Civ = World.GetEntities().FindCivilization(Run.Civ);
		const bool bInCity = Run.InCity.IsSet();
		FString Why;
		if (!Def || !Civ) { Why = XWText::Str(TEXT("Ritual.VoidGone")); }
		else if (!Host || !Host->IsStanding() || (!bInCity && !Host->IsOnMap())) { Why = XWText::Str(TEXT("Ritual.VoidHostDown")); }
		else if (bInCity ? World.GetCities().GetCityOf(Run.Host) != Run.InCity : Host->TileIndex != Run.HostTile) { Why = XWText::Str(TEXT("Ritual.VoidHostLeft")); }
		else if (!bInCity && Host->LastEngagedTurn != Run.HostEngagedAtStart) { Why = XWText::Str(TEXT("Ritual.VoidHostBattle")); }
		else if (Run.Item.IsSet() && !IsStoredIn(World, Run.Item, Run.InCity)) { Why = XWText::Str(TEXT("Ritual.VoidOffering")); }
		else if (!Run.Item.IsSet() && bInCity && (!Victim || World.GetCities().GetCityOf(Run.Victim) != Run.InCity)) { Why = XWText::Str(TEXT("Ritual.VoidVictimCity")); }
		else if (!Run.Item.IsSet() && !bInCity && (!Victim || !Victim->IsOnMap() || Victim->TileIndex != Run.VictimTile)) { Why = XWText::Str(TEXT("Ritual.VoidVictimGone")); }
		else if (Def->Reward == ERitualReward::Prayer
			&& (!World.GetCities().Find(Run.TargetCity) || World.GetCities().Find(Run.TargetCity)->Civilization != Run.Civ)) { Why = XWText::Str(TEXT("Ritual.VoidPrayerCity")); }
		else if (Run.TurnsDone < Run.TurnsTotal && Civ->GetTreasury(EYieldType::Divinity) < Run.PerTurn) { Why = XWText::Str(TEXT("Ritual.VoidNoDivinity")); }
		if (!Why.IsEmpty())
		{
			UE_LOG(LogTemp, Log, TEXT("[XW] %s: %s cancelled: %s (spent costs not refunded)"), *NameOf(World, Run.Host), Def ? *Def->Name : TEXT("ritual"), *Why);
			continue;
		}
		if (Run.TurnsDone < Run.TurnsTotal)
		{
			Civ->Treasury.Values[(int32)EYieldType::Divinity] -= Run.PerTurn;
			++Run.TurnsDone;
		}
		if (Run.TurnsDone < Run.TurnsTotal) { World.Rituals.Add(Run); continue; }
		CompleteRitual(World, Run, *Def);
		XWBattle::AdvanceAll(World);
	}
}

void TickGroundLoot(FXWWorld& World)
{
	for (int32 I = World.GroundLoot.Num() - 1; I >= 0; --I)
	{
		const FGroundLoot& Pile = World.GroundLoot[I];
		FCivilization* Civ = nullptr;
		FString Finder;
		for (FPersonHandle H : World.GetOccupancy().GetPeopleAt(Pile.Tile))   // 谁先站上去归谁（同一格按占格顺序）
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (!P || P->IsMonster() || P->bRogue || !P->IsStanding()) { continue; }
			Civ = World.GetEntities().FindCivilization(P->Civilization);
			if (Civ) { Finder = P->Name; break; }
		}
		if (!Civ) { continue; }
		FString Got;
		for (int32 R = 0; R < Pile.Resources.Num(); ++R)
		{
			Civ->ResourceStockpile.FindOrAdd(Pile.Resources[R]) += (float)Pile.Counts[R];
			const FResourceDefinition* Def = XWResources::Find(Pile.Resources[R]);
			Got += FString::Printf(TEXT("%s%s %d"), Got.IsEmpty() ? TEXT("") : *XWText::Str(TEXT("Common.ListSep")), Def ? *Def->DisplayName : *Pile.Resources[R].ToString(), Pile.Counts[R]);
		}
		UE_LOG(LogTemp, Log, TEXT("[XW] %s at tile %d picked up %s for %s"), *Finder, Pile.Tile, *Got, *Civ->Name);
		World.GroundLoot.RemoveAt(I);
	}
}

} // namespace XWRituals

// 登记给战斗（解耦 J8）：正被献祭的祭品倒下满回合不死，战斗不回头调献祭
namespace
{
	FXWDownedDeathExemptionRegistrar GRitualVictimExemption(&XWRituals::IsVictim);
}
