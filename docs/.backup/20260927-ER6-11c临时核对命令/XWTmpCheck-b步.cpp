// 临时核对（ER-6-11c b 步），不提交，核完删
#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "MapGen/MapGenerator.h"
#include "MapGen/MapGenContext.h"
#include "World/XWWorld.h"
#include "World/Serenity.h"
#include "World/Items.h"
#include "World/ResourceTypes.h"
#include "World/ImprovementTypes.h"
#include "World/EquipmentTypes.h"
#include "Entity/CivilizationTypes.h"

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
	if (!CivH.IsSet()) { UE_LOG(LogTemp, Error, TEXT("[TMP] 没城")); return; }
	const FCity* City = World.GetCities().Find(CivCities[0]);

	UE_LOG(LogTemp, Display, TEXT("[TMP] 奇珍道具定义还在吗：柑橘 %d；安抚物定义在吗：%d"),
		XWItems::FindDef(TEXT("Lux.Citrus")) != nullptr, XWItems::GetAllDefs().Num());
	const FEquipmentSetDef* Set = XWEquipment::FindSetForResource(TEXT("Lux.Citrus"));
	const FEquipmentSetDef* Set2 = XWEquipment::FindSetForResource(TEXT("Lux.Musk"));
	UE_LOG(LogTemp, Display, TEXT("[TMP] 柑橘属于 %s；麝香属于 %s"), Set ? *Set->Name : TEXT("?"), Set2 ? *Set2->Name : TEXT("?"));

	// 挑 4 块非市中心的领土格
	TArray<int32> Tiles;
	for (int32 T : City->OwnedTiles) { if (T != City->CenterTile) { Tiles.Add(T); } if (Tiles.Num() >= 4) { break; } }
	if (Tiles.Num() < 4) { UE_LOG(LogTemp, Error, TEXT("[TMP] 领土不够")); return; }
	FWorldMap& Map = World.GetMapMutable();
	auto Put = [&](int32 T, const TCHAR* Res, const TCHAR* Imp)
	{
		Map.SetResource(T, XWResources::FindId(Res));
		Map.SetImprovement(T, Imp ? XWImprovements::FindId(Imp) : FImprovementId());
	};
	const float Before = XWSerenity::GetCivilizationLuxurySerenity(CivH, World);
	Put(Tiles[0], TEXT("Lux.Citrus"), TEXT("Plantation"));
	Put(Tiles[1], TEXT("Lux.Citrus"), TEXT("Plantation"));   // 同一种第二块
	Put(Tiles[2], TEXT("Lux.Marble"), nullptr);               // 没改良
	Put(Tiles[3], TEXT("Lux.Pearls"), TEXT("Mine"));          // 改良配不上
	UE_LOG(LogTemp, Display, TEXT("[TMP] 安宁度（奇珍）：摆之前 %.1f，摆之后 %.1f（应 1：柑橘两块只算一次，大理石没改良、珍珠配错改良都不算）"),
		Before, XWSerenity::GetCivilizationLuxurySerenity(CivH, World));

	Put(Tiles[3], TEXT("Lux.Pearls"), TEXT("FishingBoats"));
	UE_LOG(LogTemp, Display, TEXT("[TMP] 珍珠改对渔船后：%.1f（应 2）"), XWSerenity::GetCivilizationLuxurySerenity(CivH, World));

	for (int32 i = 0; i < 3; ++i) { World.AdvanceTurn(); }
	const FCivilization* Civ = World.GetEntities().FindCivilization(CivH);
	UE_LOG(LogTemp, Display, TEXT("[TMP] 走 3 回合后存量：柑橘 %.0f（应 6）珍珠 %.0f（应 3）大理石 %.0f（应 0）"),
		Civ->GetStockpile(TEXT("Lux.Citrus")), Civ->GetStockpile(TEXT("Lux.Pearls")), Civ->GetStockpile(TEXT("Lux.Marble")));
}

static FAutoConsoleCommand GTmp(TEXT("XW.Tmp.SkillCheck"), TEXT("临时"), FConsoleCommandDelegate::CreateStatic(&Run));
