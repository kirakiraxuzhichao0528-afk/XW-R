// 临时核对（ER-6-11a b 步），不提交，核完删
#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/MapGenContext.h"
#include "World/XWWorld.h"
#include "World/SkillResearch.h"
#include "World/NeutralSkillPool.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/MemoryReader.h"

static void Dump(const TCHAR* Tag, const FCivilization& Civ)
{
	FString S;
	for (const FSkillBlueprint& B : Civ.SkillBlueprints)
	{
		const FNeutralSkillDef* D = XWNeutralSkills::Find(B.Skill);
		S += FString::Printf(TEXT("%s%s "), D ? *D->Name : *B.Skill.ToString(), B.bUnlocked ? TEXT("✓") : TEXT("·"));
	}
	const float* P = Civ.Points.Find(XWSkillResearch::ResearchPointId);
	UE_LOG(LogTemp, Display, TEXT("[TMP] %s 点数 %.1f | %s"), Tag, P ? *P : -1.0f, *S);
}

static void Run()
{
	FMapGenParams Params; Params.Seed = 20260920; Params.HexWidth = 60; Params.HexHeight = 40;
	FMapGenContext Context; { const FMapGenerator G; G.Generate(Params, Context); }
	FXWWorld World;
	World.InitializeNewGame(Context);
	World.StartGame();
	FCivilizationHandle CivH; TArray<FCityHandle> CivCities;
	for (int32 Turn = 0; Turn < 300 && CivCities.Num() == 0; ++Turn)
	{
		World.AdvanceTurn();
		TArray<FCivilizationHandle> Civs; World.GetEntities().GetAllCivilizations(Civs);
		for (FCivilizationHandle H : Civs) { CivCities.Reset(); World.GetCities().GetCitiesOf(H, CivCities); if (CivCities.Num() > 0) { CivH = H; break; } }
	}
	FCivilization* Civ = World.GetEntities().FindCivilization(CivH);
	if (!Civ) { UE_LOG(LogTemp, Error, TEXT("[TMP] 没有有城的文明")); return; }
	UE_LOG(LogTemp, Display, TEXT("[TMP] 文明 %s，城 %d"), *Civ->Name, CivCities.Num());

	// ① 没有图书馆：点数 0
	TArray<FName> Out;
	XWSkillResearch::TickCivilization(World, CivH, Out);
	Dump(TEXT("①无图书馆"), *Civ);

	// ② 塞 4 张 D 级 + 1 张缺表的，给 12 点：应解开前两张，第三张（5 点）不够停，缺表跳过
	TArray<const FNeutralSkillDef*> D; XWNeutralSkills::GetConverted(ESkillGrade::D, D);
	XWSkillResearch::AddBlueprint(*Civ, D[0]->Id);
	XWSkillResearch::AddBlueprint(*Civ, FName(TEXT("Skill.999999")));
	XWSkillResearch::AddBlueprint(*Civ, D[1]->Id);
	XWSkillResearch::AddBlueprint(*Civ, D[2]->Id);
	XWSkillResearch::AddBlueprint(*Civ, D[3]->Id);
	UE_LOG(LogTemp, Display, TEXT("[TMP] 重复加 → %d"), XWSkillResearch::AddBlueprint(*Civ, D[0]->Id));
	Civ->Points.FindOrAdd(XWSkillResearch::ResearchPointId) = 12.0f;
	XWSkillResearch::TickCivilization(World, CivH, Out);
	Dump(TEXT("②12点"), *Civ);
	UE_LOG(LogTemp, Display, TEXT("[TMP] 解开 %d 张；Knows(D0)=%d Knows(D2)=%d"), Out.Num(),
		XWSkillResearch::Knows(*Civ, D[0]->Id), XWSkillResearch::Knows(*Civ, D[2]->Id));

	// ③ 把 D3 挪到没解开的最前；再给 3 点（库里 2+3=5）：应解开 D3
	UE_LOG(LogTemp, Display, TEXT("[TMP] 挪 D3 → %d；挪已解开的 D0 → %d"),
		XWSkillResearch::MoveToFront(*Civ, D[3]->Id), XWSkillResearch::MoveToFront(*Civ, D[0]->Id));
	Dump(TEXT("③挪后"), *Civ);
	Civ->Points.FindOrAdd(XWSkillResearch::ResearchPointId) += 3.0f;
	XWSkillResearch::TickCivilization(World, CivH, Out);
	Dump(TEXT("③+3点"), *Civ);

	// ④ 市中心塞一座图书馆（跳过放置规则，只测点数入库）：每回合 +1
	TArray<FDistrictHandle> Ds; World.GetDistricts().GetDistrictsOf(CivCities[0], Ds);
	if (FDistrict* Dist = Ds.Num() ? World.GetDistricts().Find(Ds[0]) : nullptr) { Dist->Buildings.Add(FDistrictBuilding(TEXT("Library"))); }
	for (int32 i = 0; i < 5; ++i) { XWSkillResearch::TickCivilization(World, CivH, Out); }
	Dump(TEXT("④图书馆5回合"), *Civ);

	// ⑤ 存档往返
	TArray<uint8> Bytes;
	{ FMemoryWriter W(Bytes); World.SerializeState(W); }
	FXWWorld World2;
	{ FMemoryReader R(Bytes); UE_LOG(LogTemp, Display, TEXT("[TMP] 读档 %d"), World2.SerializeState(R)); }
	if (FCivilization* C2 = World2.GetEntities().FindCivilization(CivH)) { Dump(TEXT("⑤读档后"), *C2); }
}

static FAutoConsoleCommand GTmp(TEXT("XW.Tmp.SkillCheck"), TEXT("临时"), FConsoleCommandDelegate::CreateStatic(&Run));
