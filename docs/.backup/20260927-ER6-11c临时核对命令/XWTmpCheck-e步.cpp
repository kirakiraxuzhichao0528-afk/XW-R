// 临时核对（ER-6-11c e 步），不提交，核完删
#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/MapGenContext.h"
#include "World/XWWorld.h"
#include "World/Equipping.h"
#include "World/EquipmentTypes.h"
#include "World/SkillSlots.h"
#include "World/SkillResearch.h"
#include "World/Items.h"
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

	FCivilizationHandle CivH; FPersonHandle A;
	for (int32 Turn = 0; Turn < 300 && !A.IsSet(); ++Turn)
	{
		World.AdvanceTurn();
		TArray<FCivilizationHandle> Civs; World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle H : Civs)
		{
			for (FPersonHandle P : World.GetEntities().FindCivilization(H)->People)
			{
				const FPerson* X = World.GetEntities().FindPerson(P);
				if (X && X->Rank == ESequenceRank::Mortal && World.GetCities().GetCityOf(P).IsSet()) { A = P; CivH = H; break; }
			}
			if (A.IsSet()) { break; }
		}
	}
	if (!A.IsSet()) { UE_LOG(LogTemp, Error, TEXT("[TMP] 城里没凡人")); return; }
	const FCityHandle Capital = World.GetCities().GetCapitalOf(CivH);
	FCivilization* Civ = World.GetEntities().FindCivilization(CivH);
	const FName Melee = TEXT("Skill.200097"), Ranged = TEXT("Skill.200100"), Any = TEXT("Skill.200108");   // 迫近 阵战|突袭 · 流矢 远射 · 裂创 全
	for (FName S : { Melee, Ranged, Any }) { XWSkillResearch::AddBlueprint(*Civ, S); }
	for (FSkillBlueprint& B : Civ->SkillBlueprints) { B.bUnlocked = true; }

	auto Make = [&](const TCHAR* Id)
	{
		FItemInstance It; It.DefId = Id; It.Tier = 0;
		return XWItems::PlaceInstance(World, MoveTemp(It), FItemLocation::InCity(Capital));
	};
	auto Try = [&](FName S) { return XWSkillSlots::GetResultName(XWSkillSlots::Equip(World, A, 0, S)); };
	auto Slot1 = [&]() { const FPerson* P = World.GetEntities().FindPerson(A); return P ? P->SkillSlots[0].ToString() : FString(TEXT("-")); };

	{ const TCHAR* R1 = Try(Melee); const TCHAR* R2 = Try(Any);
	  UE_LOG(LogTemp, Display, TEXT("[TMP] 空手：装迫近（阵战|突袭）%s；装裂创（全）%s"), R1, R2); }
	const FItemHandle Axe = Make(TEXT("Handaxe")), Bow = Make(TEXT("Bow"));
	{ const TCHAR* E = XWEquip::GetResultName(XWEquip::Equip(World, A, Axe)); const TCHAR* R1 = Try(Ranged); const TCHAR* R2 = Try(Melee);
	  UE_LOG(LogTemp, Display, TEXT("[TMP] 拿手斧（阵战）%s：装流矢（远射）%s；装迫近 %s → 槽 1 %s"), E, R1, R2, *Slot1()); }
	{ const TCHAR* E = XWEquip::GetResultName(XWEquip::Equip(World, A, Bow));
	  UE_LOG(LogTemp, Display, TEXT("[TMP] 换弓（远射）%s → 槽 1 当场 %s（应 None）"), E, *Slot1()); }
	{ const TCHAR* R = Try(Ranged); UE_LOG(LogTemp, Display, TEXT("[TMP] 拿弓装流矢 %s → 槽 1 %s"), R, *Slot1()); }
	{ const TCHAR* U = XWEquip::GetResultName(XWEquip::Unequip(World, A, EEquipSlot::MainHand));
	  UE_LOG(LogTemp, Display, TEXT("[TMP] 脱弓 %s → 槽 1 当场 %s（应 None）"), U, *Slot1()); }
	{ const TCHAR* R = Try(Any); World.AdvanceTurn();
	  UE_LOG(LogTemp, Display, TEXT("[TMP] 空手装裂创 %s，过一回合槽 1 %s（应还在）"), R, *Slot1()); }
	{
		XWEquip::Equip(World, A, Axe); const TCHAR* R = Try(Melee);
		TArray<uint8> Bytes; { FMemoryWriter W(Bytes); World.SerializeState(W); }
		FXWWorld W2; FMemoryReader Rd(Bytes); const bool bOk = W2.SerializeState(Rd);
		const FPerson* P2 = W2.GetEntities().FindPerson(A);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 拿手斧装迫近 %s；读档 %d 后槽 1 %s、主手 %d；读档世界里再查一次卸下 %d（应 0）"), R, bOk,
			P2 ? *P2->SkillSlots[0].ToString() : TEXT("-"), P2 && P2->EquipSlots[0].IsSet(), XWSkillSlots::ValidatePerson(W2, A));
	}
}

static FAutoConsoleCommand GTmp(TEXT("XW.Tmp.SkillCheck"), TEXT("临时"), FConsoleCommandDelegate::CreateStatic(&Run));
