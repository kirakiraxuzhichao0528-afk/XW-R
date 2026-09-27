// 临时核对（ER-6-11a c 步），不提交，核完删
#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/MapGenContext.h"
#include "World/XWWorld.h"
#include "World/SkillResearch.h"
#include "World/NeutralSkillPool.h"
#include "World/Projects.h"
#include "Entity/CivilizationTypes.h"
#include "Entity/DistrictRegistry.h"
#include "Progress/CivilizationProgress.h"

static void Grant(FCivilizationProgress& Progress, const FProgressTreeSet& Trees, FName Id)
{
	const FProgressNode* Node = Trees.FindNode(Id);
	if (!Node || Progress.HasResearched(Id)) { return; }
	for (FName Pre : Node->Prerequisites) { Grant(Progress, Trees, Pre); }
	Progress.Researched.Add(Id);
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
	const FCityHandle CityH = CivCities[0];
	const FName Pid(TEXT("SkillResearch"));
	auto Gold = [&]() { return Civ->Treasury.Get(EYieldType::Gold); };
	auto Show = [&](const TCHAR* Tag)
	{
		const FCity* City = World.GetCities().Find(CityH);
		UE_LOG(LogTemp, Display, TEXT("[TMP] %s｜金 %.0f｜图纸 %d｜挂着项目 %d｜CanStart=%s"), Tag, Gold(), Civ->SkillBlueprints.Num(),
			City ? City->Projects.Num() : -1, XWProject::GetResultName(XWProject::CanStart(World, CityH, Pid)));
	};

	Show(TEXT("0 什么都没有"));
	Grant(Civ->Progress, World.GetTrees(), FName(TEXT("Tech.Writing")));
	Show(TEXT("1 点亮铭文"));

	FDistrictHandle Campus;
	for (int32 Tile : World.GetCities().Find(CityH)->OwnedTiles)
	{
		if (World.CanPlaceDistrict(CityH, Tile, EDistrictType::Campus) == EDistrictPlacementResult::Ok) { Campus = World.PlaceDistrict(CityH, Tile, EDistrictType::Campus); break; }
	}
	Show(TEXT("2 放了学院"));
	UE_LOG(LogTemp, Display, TEXT("[TMP] 建图书馆 %d"), World.GetDistricts().AddBuilding(Campus, TEXT("Library")));
	Show(TEXT("3 建了图书馆"));

	// a) 金 100，挂上，走 5 回合 → 一张图纸、金 70
	Civ->Treasury.Values[(int32)EYieldType::Gold] = 100.0f;
	UE_LOG(LogTemp, Display, TEXT("[TMP] 挂上 %s；再挂一次 %s"), XWProject::GetResultName(XWProject::Start(World, CityH, Pid)),
		XWProject::GetResultName(XWProject::Start(World, CityH, Pid)));
	for (int32 i = 0; i < 4; ++i) { XWProject::TickProjects(World); }
	Show(TEXT("a 4 回合"));
	XWProject::TickProjects(World);
	Show(TEXT("a 5 回合"));

	// b) 金 10：挂满也等着；给到 100 后下一回合结算
	Civ->Treasury.Values[(int32)EYieldType::Gold] = 10.0f;
	XWProject::Start(World, CityH, Pid);
	for (int32 i = 0; i < 6; ++i) { XWProject::TickProjects(World); }
	Show(TEXT("b 金 10 走 6 回合"));
	Civ->Treasury.Values[(int32)EYieldType::Gold] = 100.0f;
	XWProject::TickProjects(World);
	Show(TEXT("b 给金后"));

	// c) 挂上后把池子抽空 → 结算时撤下、不扣钱
	XWProject::Start(World, CityH, Pid);
	int32 Drawn = 0;
	while (!XWSkillResearch::DrawBlueprint(World, CivH, Campus).IsNone()) { ++Drawn; }
	TSet<FName> Unique; for (const FSkillBlueprint& B : Civ->SkillBlueprints) { Unique.Add(B.Skill); }
	UE_LOG(LogTemp, Display, TEXT("[TMP] 直接抽了 %d 张；图纸 %d 张、不重复 %d 张"), Drawn, Civ->SkillBlueprints.Num(), Unique.Num());
	for (int32 i = 0; i < 5; ++i) { XWProject::TickProjects(World); }
	Show(TEXT("c 抽空后走 5 回合"));

	// d) 全局唯一：临时把门槛改成 D，看别的文明在这个学院上还能抽几张
	TArray<FCivilizationHandle> Civs; World.GetEntities().GetAllCivilizations(Civs);
	for (int32 Turn = 0; Turn < 300 && Civs.Num() < 2; ++Turn) { World.AdvanceTurn(); World.GetEntities().GetAllCivilizations(Civs); }
	FCivilizationHandle Other; for (FCivilizationHandle H : Civs) { if (H != CivH) { Other = H; break; } }
	UE_LOG(LogTemp, Display, TEXT("[TMP] d 文明数 %d，另一个文明有效 %d、图纸 %d"), Civs.Num(),
		World.GetEntities().FindCivilization(Other) != nullptr, World.GetEntities().FindCivilization(Other) ? World.GetEntities().FindCivilization(Other)->SkillBlueprints.Num() : -1);
	TArray<FName> Cand;
	XWSkillResearch::GetDrawCandidates(World, Other, Campus, Cand);
	UE_LOG(LogTemp, Display, TEXT("[TMP] d 门槛 A：别的文明候选 %d"), Cand.Num());
	World.SkillResearchParams.GlobalUniqueFrom = TEXT("D");
	XWSkillResearch::GetDrawCandidates(World, Other, Campus, Cand);
	UE_LOG(LogTemp, Display, TEXT("[TMP] d 门槛 D：别的文明候选 %d"), Cand.Num());
}

static FAutoConsoleCommand GTmp(TEXT("XW.Tmp.SkillCheck"), TEXT("临时"), FConsoleCommandDelegate::CreateStatic(&Run));
