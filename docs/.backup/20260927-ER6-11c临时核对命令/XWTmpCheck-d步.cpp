// 临时核对（ER-6-11c d 步），不提交，核完删
#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/MapGenContext.h"
#include "World/XWWorld.h"
#include "World/Equipping.h"
#include "World/EquipmentTypes.h"
#include "World/Items.h"
#include "World/CombatStats.h"
#include "World/BattleFormation.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/PersonTypes.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/MemoryReader.h"

static void Run()
{
	FMapGenParams Params; Params.Seed = 20260920; Params.HexWidth = 60; Params.HexHeight = 40;
	FMapGenContext Context; { const FMapGenerator G; G.Generate(Params, Context); }
	FXWWorld World;
	World.InitializeNewGame(Context);
	World.StartGame();

	FCivilizationHandle CivH; TArray<FPersonHandle> InCity;
	for (int32 Turn = 0; Turn < 300 && InCity.Num() < 2; ++Turn)
	{
		World.AdvanceTurn();
		TArray<FCivilizationHandle> Civs; World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle H : Civs)
		{
			InCity.Reset();
			for (FPersonHandle P : World.GetEntities().FindCivilization(H)->People)
			{
				const FPerson* X = World.GetEntities().FindPerson(P);
				if (X && X->Rank == ESequenceRank::Mortal && World.GetCities().GetCityOf(P).IsSet()) { InCity.Add(P); }
			}
			if (InCity.Num() >= 2) { CivH = H; break; }
		}
	}
	if (!CivH.IsSet()) { UE_LOG(LogTemp, Error, TEXT("[TMP] 城里凡人不够")); return; }
	const FCityHandle Capital = World.GetCities().GetCapitalOf(CivH);
	const FPersonHandle A = InCity[0], B = InCity[1];
	FPerson* PA = World.GetEntities().FindPerson(A);

	auto Make = [&](const TCHAR* Id, uint8 Tier)
	{
		const FEquipmentDef* Def = XWEquipment::Find(Id);
		FItemInstance It; It.DefId = Def->Id; It.Tier = Tier;
		for (int32 i = 0; i < 4; ++i) { It.EquipmentBonus[i] = Def->Bonus[i]; }
		return XWItems::PlaceInstance(World, MoveTemp(It), FItemLocation::InCity(Capital));
	};
	auto R = [&](EEquipResult E) { return XWEquip::GetResultName(E); };
	auto Worn = [&](FPersonHandle P, EEquipSlot S) { const FEquipmentDef* D = XWEquip::GetWorn(World, P, S); return D ? *D->Name : TEXT("空"); };
	auto Where = [&](FItemHandle H) { const FItemInstance* It = World.Items.Find(H); return It ? GetItemPlaceName(It->Where.Place) : TEXT("没了"); };

	UE_LOG(LogTemp, Display, TEXT("[TMP] 首都库容量 %d（应 -1 不限）"), XWItems::GetCapacity(World, FItemLocation::InCity(Capital)));

	const FItemHandle Axe = Make(TEXT("Handaxe"), 0), Shield = Make(TEXT("HeavyShield"), 0), Plate = Make(TEXT("PlateArmor"), 0), Bow = Make(TEXT("Bow"), 0), FineAxe = Make(TEXT("Handaxe"), 1);
	const float Str0 = PA->Attributes.Get(EAttribute::Strength), End0 = PA->Attributes.Get(EAttribute::Endurance), Agi0 = PA->Attributes.Get(EAttribute::Agility);
	UE_LOG(LogTemp, Display, TEXT("[TMP] 甲底值 力 %.2f 耐 %.2f 敏 %.2f｜射程 %d"), Str0, End0, Agi0, XWFormation::GetWeaponRange(World, A));

	UE_LOG(LogTemp, Display, TEXT("[TMP] 穿手斧 %s；重盾 %s；板甲 %s"), R(XWEquip::Equip(World, A, Axe)), R(XWEquip::Equip(World, A, Shield)), R(XWEquip::Equip(World, A, Plate)));
	PA = World.GetEntities().FindPerson(A);
	const FCombatStats S = XWCombat::GetStatsFor(*PA, World.CombatParams);
	UE_LOG(LogTemp, Display, TEXT("[TMP] 有效：力 +%.2f 耐 +%.2f 敏 +%.2f（应 +1.5 / +1.3+4.4+4 / -1.6-2.4）｜面板 攻 %.2f 防 %.2f 速 %.2f｜底值未变 %d｜射程 %d｜手斧在 %s"),
		PA->GetEffectiveAttribute(EAttribute::Strength) - Str0, PA->GetEffectiveAttribute(EAttribute::Endurance) - End0, PA->GetEffectiveAttribute(EAttribute::Agility) - Agi0,
		S.Attack, S.Defense, S.Speed, PA->Attributes.Get(EAttribute::Strength) == Str0, XWFormation::GetWeaponRange(World, A), Where(Axe));

	UE_LOG(LogTemp, Display, TEXT("[TMP] 带着重盾穿弓 → %s"), R(XWEquip::Equip(World, A, Bow)));
	{
		const EEquipResult U = XWEquip::Unequip(World, A, EEquipSlot::OffHand);
		const EEquipResult E = XWEquip::Equip(World, A, Bow);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 脱副手 %s；再穿弓 %s → 主手 %s 副手 %s 防具 %s（板甲应自动脱）｜手斧在 %s 板甲在 %s｜射程 %d"),
			R(U), R(E), Worn(A, EEquipSlot::MainHand), Worn(A, EEquipSlot::OffHand), Worn(A, EEquipSlot::Armor), Where(Axe), Where(Plate), XWFormation::GetWeaponRange(World, A));
		const EEquipResult E2 = XWEquip::Equip(World, A, Shield);
		const EEquipResult E3 = XWEquip::Equip(World, A, Plate);
		const EEquipResult E4 = XWEquip::Equip(World, A, Make(TEXT("LeatherArmor"), 0));
		UE_LOG(LogTemp, Display, TEXT("[TMP] 拿弓穿重盾 → %s；拿弓穿板甲 → %s；拿弓穿皮甲 → %s"), R(E2), R(E3), R(E4));
	}
	UE_LOG(LogTemp, Display, TEXT("[TMP] 凡人穿优秀手斧 → %s"), R(XWEquip::Equip(World, B, FineAxe)));
	World.GetEntities().FindPerson(B)->Rank = ESequenceRank::MidExtraordinary;
	UE_LOG(LogTemp, Display, TEXT("[TMP] 中阶穿优秀手斧 → %s"), R(XWEquip::Equip(World, B, FineAxe)));
	World.GetEntities().FindPerson(B)->Rank = ESequenceRank::Mortal;

	// 存档往返
	{
		TArray<uint8> Bytes; { FMemoryWriter W(Bytes); World.SerializeState(W); }
		FXWWorld W2; FMemoryReader Rd(Bytes); const bool bOk = W2.SerializeState(Rd);
		const FPerson* P2 = W2.GetEntities().FindPerson(A);
		const FItemInstance* Bow2 = W2.Items.Find(Bow);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 读档 %d：甲主手槽有 %d，力加值 %.2f，弓位置 %s"), bOk, P2 && P2->EquipSlots[0].IsSet(),
			P2 ? P2->EquipBonus[0] : -1.0f, Bow2 ? GetItemPlaceName(Bow2->Where.Place) : TEXT("-"));
	}

	// 出城：站在市中心格能穿脱，走到别的格就不行；死在那里掉原地；乙站上去捡回最近的城
	const float Audit0 = World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items);
	{
		const int32 L = (int32)World.LeaveCity(A);
		const EEquipResult U = XWEquip::Unequip(World, A, EEquipSlot::MainHand);
		const EEquipResult E = XWEquip::Equip(World, A, Bow);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 甲出城 %d；在市中心格脱弓 %s；再穿回 %s"), L, R(U), R(E));
	}
	const FCity* Cap = World.GetCities().Find(Capital);
	int32 Away = INDEX_NONE;
	for (int32 T : Cap->OwnedTiles) { if (T != Cap->CenterTile && World.PlacePersonAt(A, T)) { Away = T; break; } }
	UE_LOG(LogTemp, Display, TEXT("[TMP] 甲走到第 %d 格，脱弓 → %s"), Away, R(XWEquip::Unequip(World, A, EEquipSlot::MainHand)));
	World.KillPerson(A);
	UE_LOG(LogTemp, Display, TEXT("[TMP] 甲死后弓在 %s（应 掉在地上）"), Where(Bow));
	World.LeaveCity(B);
	World.PlacePersonAt(B, Away);
	UE_LOG(LogTemp, Display, TEXT("[TMP] 乙站上去，捡了 %d 件；弓在 %s（城 %d）"), XWEquip::TickPickup(World), Where(Bow),
		World.Items.Find(Bow) ? (int32)(World.Items.Find(Bow)->Where.City == Capital) : -1);
	UE_LOG(LogTemp, Display, TEXT("[TMP] 守恒误差 %.4f → %.4f"), Audit0,
		World.GetReasonPool().AuditConservation(World.GetEntities(), &World.GetCities(), &World.GetGods(), &World.Items));
}

static FAutoConsoleCommand GTmp(TEXT("XW.Tmp.SkillCheck"), TEXT("临时"), FConsoleCommandDelegate::CreateStatic(&Run));
