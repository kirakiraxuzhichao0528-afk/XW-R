// 临时核对（ER-6-11a d 步），不提交，核完删
#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/MapGenContext.h"
#include "World/XWWorld.h"
#include "World/SkillResearch.h"
#include "World/SkillSlots.h"
#include "World/NeutralSkillPool.h"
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

	TArray<FCivilizationHandle> Civs;
	for (int32 Turn = 0; Turn < 300 && Civs.Num() < 2; ++Turn) { World.AdvanceTurn(); World.GetEntities().GetAllCivilizations(Civs); }
	if (Civs.Num() < 2) { UE_LOG(LogTemp, Error, TEXT("[TMP] 不到两个文明")); return; }
	const FCivilizationHandle CivH = Civs[0], OtherH = Civs[1];
	FCivilization* Civ = World.GetEntities().FindCivilization(CivH);

	TArray<FPersonHandle> Mortals;
	for (int32 Turn = 0; Turn < 300 && Mortals.Num() < 3; ++Turn)
	{
		if (Turn > 0) { World.AdvanceTurn(); }
		Civ = World.GetEntities().FindCivilization(CivH);
		if (!Civ) { break; }
		Mortals.Reset();
		for (FPersonHandle H : Civ->People)
		{
			const FPerson* P = World.GetEntities().FindPerson(H);
			if (P && P->Rank == ESequenceRank::Mortal) { Mortals.Add(H); }
			if (Mortals.Num() >= 3) { break; }
		}
	}
	if (!Civ || Mortals.Num() < 3) { UE_LOG(LogTemp, Error, TEXT("[TMP] 凡人不够")); return; }
	UE_LOG(LogTemp, Display, TEXT("[TMP] 文明 %s，凡人 %d"), *Civ->Name, Mortals.Num());

	TArray<const FNeutralSkillDef*> D; XWNeutralSkills::GetConverted(ESkillGrade::D, D);
	XWSkillResearch::AddBlueprint(*Civ, D[0]->Id);
	XWSkillResearch::AddBlueprint(*Civ, D[1]->Id);
	Civ->SkillBlueprints[0].bUnlocked = true;   // D0 解开，D1 没解开

	auto Try = [&](const TCHAR* Tag, FPersonHandle P, int32 Slot, FName Skill)
	{
		UE_LOG(LogTemp, Display, TEXT("[TMP] %s → %s"), Tag, XWSkillSlots::GetResultName(XWSkillSlots::Equip(World, P, Slot, Skill)));
	};
	Try(TEXT("表里没有"), Mortals[0], 0, TEXT("Skill.999999"));
	Try(TEXT("S 级未换算"), Mortals[0], 0, XWNeutralSkills::GetAll().Last().Id);
	Try(TEXT("D1 没解开"), Mortals[0], 0, D[1]->Id);
	Try(TEXT("槽 2"), Mortals[0], 1, D[0]->Id);
	Try(TEXT("槽 5"), Mortals[0], 4, D[0]->Id);
	Try(TEXT("没有这个人"), FPersonHandle(), 0, D[0]->Id);
	Try(TEXT("D0 装给甲"), Mortals[0], 0, D[0]->Id);
	Try(TEXT("D0 装给乙"), Mortals[1], 0, D[0]->Id);
	Try(TEXT("D0 装给丙"), Mortals[2], 0, D[0]->Id);

	// 走一整回合：合规的不该被卸
	World.AdvanceTurn();
	auto SlotOf = [&](FPersonHandle P) { const FPerson* X = World.GetEntities().FindPerson(P); return X ? X->SkillSlots[0].ToString() : FString(TEXT("(人没了)")); };
	UE_LOG(LogTemp, Display, TEXT("[TMP] 过一回合：甲 %s 乙 %s 丙 %s"), *SlotOf(Mortals[0]), *SlotOf(Mortals[1]), *SlotOf(Mortals[2]));

	// 存档往返
	TArray<uint8> Bytes;
	{ FMemoryWriter W(Bytes); World.SerializeState(W); }
	{
		FXWWorld World2; FMemoryReader R(Bytes);
		const bool bOk = World2.SerializeState(R);
		const FPerson* P = World2.GetEntities().FindPerson(Mortals[0]);
		UE_LOG(LogTemp, Display, TEXT("[TMP] 读档 %d，甲槽 1 = %s"), bOk, P ? *P->SkillSlots[0].ToString() : TEXT("-"));
	}

	// 失效：甲升初阶、乙换到别的文明、丙没了文明
	World.GetEntities().FindPerson(Mortals[0])->Rank = ESequenceRank::LowExtraordinary;
	World.GetEntities().FindPerson(Mortals[1])->Civilization = OtherH;
	World.GetEntities().FindPerson(Mortals[2])->Civilization = FCivilizationHandle();
	const int32 Removed = XWSkillSlots::TickValidate(World);
	UE_LOG(LogTemp, Display, TEXT("[TMP] 失效后卸下 %d：甲 %s 乙 %s 丙 %s"), Removed, *SlotOf(Mortals[0]), *SlotOf(Mortals[1]), *SlotOf(Mortals[2]));
	Try(TEXT("初阶再装槽 1"), Mortals[0], 0, D[0]->Id);
	Try(TEXT("别的文明的人装 D0"), Mortals[1], 0, D[0]->Id);
	Try(TEXT("没文明的人装 D0"), Mortals[2], 0, D[0]->Id);
}

static FAutoConsoleCommand GTmp(TEXT("XW.Tmp.SkillCheck"), TEXT("临时"), FConsoleCommandDelegate::CreateStatic(&Run));
