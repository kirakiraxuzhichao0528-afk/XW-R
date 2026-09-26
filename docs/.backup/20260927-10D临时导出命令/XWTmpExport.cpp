// 临时：把代码里写死的内容表原样导出成数据文件（ER-6-10D）。导完删掉，不提交。
#include "Core/XWData.h"
#include "Core/XWParams.h"
#include "Dom/JsonObject.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Entity/BuildingTypes.h"
#include "World/ResourceTypes.h"
#include "Entity/AppearanceTypes.h"
#include "Entity/NameTable.h"
#include "Entity/PersonFactory.h"
#include "Entity/PersonTemplate.h"
#include "World/ImprovementTypes.h"
#include "World/LandmarkTypes.h"
#include "World/Wonders.h"
#include "World/ProjectTypes.h"
#include "World/Projects.h"
#include "Progress/CivilizationProgress.h"
#include "Progress/PolicyContent.h"
#include "Progress/ProgressTree.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	void SaveJson(const TSharedRef<FJsonObject>& Root, const TCHAR* FileName)
	{
		FString Text;
		const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
			TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Text);
		FJsonSerializer::Serialize(Root, Writer);
		const FString Path = XWData::GetDataDir() / FileName;
		FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogTemp, Display, TEXT("[XW.Export] 写出 %s"), *Path);
	}

	void ExportProgress()
	{
		TArray<TSharedPtr<FJsonValue>> Nodes;
		for (const FProgressNode& Node : XWProgress::GetPlaceholderTrees().GetAllNodes())
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("id"), Node.Id.ToString());
			O->SetStringField(TEXT("name"), Node.DisplayName);
			O->SetStringField(TEXT("tree"), GetProgressTreeName(Node.Tree));
			O->SetNumberField(TEXT("era"), Node.Era);
			O->SetNumberField(TEXT("cost"), Node.Cost);
			TArray<TSharedPtr<FJsonValue>> Pre;
			for (FName P : Node.Prerequisites) { Pre.Add(MakeShared<FJsonValueString>(P.ToString())); }
			O->SetArrayField(TEXT("prerequisites"), Pre);
			TArray<TSharedPtr<FJsonValue>> Un;
			for (const FProgressUnlock& U : Node.Unlocks)
			{
				TSharedRef<FJsonObject> UO = MakeShared<FJsonObject>();
				UO->SetStringField(TEXT("type"), GetUnlockTypeName(U.Type));
				UO->SetStringField(TEXT("id"), U.Id.ToString());
				Un.Add(MakeShared<FJsonValueObject>(UO));
			}
			O->SetArrayField(TEXT("unlocks"), Un);
			if (Node.Boost.IsSet())
			{
				TSharedRef<FJsonObject> B = MakeShared<FJsonObject>();
				B->SetStringField(TEXT("type"), GetBoostConditionName(Node.Boost.Type));
				B->SetStringField(TEXT("target"), Node.Boost.TargetId.IsNone() ? FString() : Node.Boost.TargetId.ToString());
				B->SetNumberField(TEXT("count"), Node.Boost.Count);
				O->SetObjectField(TEXT("boost"), B);
			}
			Nodes.Add(MakeShared<FJsonValueObject>(O));
		}
		TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("_comment"), TEXT("星位图（知识 · 社会 · 非凡）。规则见 docs/基地/1-规格/11-进步与政体.md 与 附表/星位图-远古.md；tree 填 知识 / 社会 / 非凡，unlocks.type 填 区域 / 建筑 / 改良设施 / 单位 / 政体 / 政策卡 / 序列 / 规则或能力 / 项目 / 构筑神迹 / 装备图纸，boost.type 见附表。节点顺序就是树里的排列顺序"));
		Root->SetArrayField(TEXT("nodes"), Nodes);
		SaveJson(Root, TEXT("ProgressTree.json"));
	}

	FString CsvCell(const FString& In)
	{
		if (In.Contains(TEXT(",")) || In.Contains(TEXT("\"")) || In.Contains(TEXT("\n")))
		{
			return TEXT("\"") + In.Replace(TEXT("\""), TEXT("\"\"")) + TEXT("\"");
		}
		return In;
	}

	void SaveCsv(const FString& Comment, const TArray<FString>& Header, const TArray<TArray<FString>>& Rows, const TCHAR* FileName)
	{
		FString Text = CsvCell(TEXT("# ") + Comment) + TEXT("\n") + FString::Join(Header, TEXT(",")) + TEXT("\n");
		for (const TArray<FString>& Row : Rows)
		{
			TArray<FString> Cells;
			for (const FString& C : Row) { Cells.Add(CsvCell(C)); }
			Text += FString::Join(Cells, TEXT(",")) + TEXT("\n");
		}
		const FString Path = XWData::GetDataDir() / FileName;
		FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8);
		UE_LOG(LogTemp, Display, TEXT("[XW.Export] 写出 %s（%d 行）"), *Path, Rows.Num());
	}

	FString Num0(double V) { return V == 0.0 ? FString() : XWData::FormatNumber(V); }
	FString IdOrEmpty(FName N) { return N.IsNone() ? FString() : N.ToString(); }

	void ExportBuildings(const TCHAR* FileName)
	{
		const TArray<FString> Header = { TEXT("Id"), TEXT("Name"), TEXT("District"), TEXT("Prerequisite"), TEXT("MutexGroup"),
			TEXT("Abilities"), TEXT("Points"), TEXT("Yields"), TEXT("Housing"), TEXT("SpecialistSlots"), TEXT("Serenity"),
			TEXT("LoyaltyPerTurn"), TEXT("CultureAtFullLoyalty"), TEXT("StorageSlots"), TEXT("EffectRange"), TEXT("RangedYields"),
			TEXT("RangedSerenity"), TEXT("ProductionCost"), TEXT("GoldMaintenance"), TEXT("PowerCost"), TEXT("PowerOutput"),
			TEXT("PowerPerFuel"), TEXT("FuelResource"), TEXT("PoweredYields"), TEXT("PoweredSerenity"), TEXT("PoweredRangedSerenity"),
			TEXT("TradeRouteCapacity"), TEXT("GovernorBonus"), TEXT("StrategicCapacityBonus"), TEXT("DivinityRecoveryBonus"),
			TEXT("AngelSlots"), TEXT("SquadCap"), TEXT("RequiresRiver"), TEXT("MaxCraftTier"), TEXT("NoGoldPurchase"),
			TEXT("WallDamageReductionPercent"), TEXT("CharmingNeighborYields"), TEXT("BreathtakingNeighborYields") };
		TArray<TArray<FString>> Rows;
		for (const FBuildingDef& D : XWBuilding::GetAll())
		{
			TArray<FString> Abilities;
			for (EBuildingAbility A : D.Abilities) { Abilities.Add(GetBuildingAbilityName(A)); }
			TArray<FString> Points;
			for (const FBuildingPointGain& P : D.PointsPerTurn) { Points.Add(P.PointId.ToString() + TEXT(" ") + XWData::FormatNumber(P.PerTurn)); }
			Rows.Add({ D.Id.ToString(), D.DisplayName, GetDistrictTypeName(D.RequiredDistrict), IdOrEmpty(D.Prerequisite),
				IdOrEmpty(D.MutexGroup), FString::Join(Abilities, TEXT(" | ")), FString::Join(Points, TEXT(" | ")),
				XWData::FormatYields(D.Yields), Num0(D.Housing), Num0(D.SpecialistSlots), Num0(D.Serenity), Num0(D.LoyaltyPerTurn),
				Num0(D.CultureAtFullLoyalty), Num0(D.StorageSlots), Num0(D.EffectRange), XWData::FormatYields(D.RangedYields),
				Num0(D.RangedSerenity), Num0(D.ProductionCost), Num0(D.GoldMaintenance), Num0(D.PowerCost), Num0(D.PowerOutput),
				Num0(D.PowerPerFuel), IdOrEmpty(D.FuelResource), XWData::FormatYields(D.PoweredYields), Num0(D.PoweredSerenity),
				Num0(D.PoweredRangedSerenity), Num0(D.TradeRouteCapacity), Num0(D.GovernorBonus), Num0(D.StrategicCapacityBonus),
				Num0(D.DivinityRecoveryBonus), Num0(D.AngelSlots), Num0(D.SquadCap), D.bRequiresRiver ? TEXT("是") : TEXT(""),
				Num0(D.MaxCraftTier), D.bNoGoldPurchase ? TEXT("是") : TEXT(""), Num0(D.WallDamageReductionPercent),
				XWData::FormatYields(D.CharmingNeighborYields), XWData::FormatYields(D.BreathtakingNeighborYields) });
		}
		SaveCsv(TEXT("建筑（一栋一行）。规则见 docs/基地/1-规格/10-建筑与改良.md 与 附表/建筑核定表.md；District 填区域中文名，产出写「食物 2 · 信仰 1」，Points 写「点数Id 数值 | …」，开关填「是」或留空，数值留空 = 0"),
			Header, Rows, FileName);
	}

	TArray<TSharedPtr<FJsonValue>> EffectsJson(const TArray<FPolicyEffect>& Effects)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FPolicyEffect& E : Effects)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("type"), GetPolicyEffectTypeName(E.Type));
			O->SetNumberField(TEXT("value"), E.Value);
			if (E.Yield != EYieldType::Num) { O->SetStringField(TEXT("yield"), GetYieldName(E.Yield)); }
			O->SetStringField(TEXT("scaleBy"), GetScalingAttributeName(E.ScaleBy));
			Out.Add(MakeShared<FJsonValueObject>(O));
		}
		return Out;
	}

	void ExportPolicies(const TCHAR* FileName)
	{
		TArray<TSharedPtr<FJsonValue>> Govs;
		for (const FGovernmentDef& G : XWPolicy::GetGovernments())
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("id"), G.Id.ToString());
			O->SetStringField(TEXT("name"), G.DisplayName);
			O->SetNumberField(TEXT("tier"), G.Tier);
			O->SetStringField(TEXT("capitalLordTitle"), G.CapitalLordTitle);
			O->SetStringField(TEXT("otherLordTitle"), G.OtherLordTitle);
			O->SetArrayField(TEXT("capitalLordEffects"), EffectsJson(G.CapitalLordEffects));
			O->SetArrayField(TEXT("otherLordEffects"), EffectsJson(G.OtherLordEffects));
			O->SetStringField(TEXT("succession"), GetSuccessionRuleName(G.Succession));
			TSharedRef<FJsonObject> Slots = MakeShared<FJsonObject>();
			for (int32 I = 0; I < (int32)EPolicySlotType::Num; ++I) { Slots->SetNumberField(GetPolicySlotTypeName((EPolicySlotType)I), G.SlotCounts[I]); }
			O->SetObjectField(TEXT("slots"), Slots);
			O->SetStringField(TEXT("legacy"), G.Legacy);
			Govs.Add(MakeShared<FJsonValueObject>(O));
		}
		TArray<TSharedPtr<FJsonValue>> Cards;
		for (const FPolicyCardDef& C : XWPolicy::GetPolicyCards())
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("id"), C.Id.ToString());
			O->SetStringField(TEXT("name"), C.DisplayName);
			O->SetStringField(TEXT("slot"), GetPolicySlotTypeName(C.Slot));
			O->SetStringField(TEXT("effect"), C.Effect);
			O->SetArrayField(TEXT("effects"), EffectsJson(C.Effects));
			O->SetBoolField(TEXT("awaitingSystem"), C.bAwaitingSystem);
			O->SetNumberField(TEXT("baseWeight"), C.BaseWeight);
			Cards.Add(MakeShared<FJsonValueObject>(O));
		}
		TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("_comment"), TEXT("政体与政令。规则见 docs/基地/1-规格/11-进步与政体.md 与 附表/王与城主.md、附表/星位图-远古.md；effects.type 填 首都产出 / 本城产出 / 本城忠诚 / 有守军时忠诚 / 商路金币 / 改良加速百分比 / 维护费减免 / 买地折扣百分比 / 新城城主加成翻倍，yield 填产出中文名（不涉及产出就不写），scaleBy 填 无 / 力量 / 耐力 / 智力 / 敏捷；slot 填 王令 / 城令；awaitingSystem = 效果还没有系统接"));
		Root->SetArrayField(TEXT("governments"), Govs);
		Root->SetArrayField(TEXT("cards"), Cards);
		SaveJson(Root, FileName);
	}

	FString PlacementText(const FResourcePlacement& P)
	{
		TArray<FString> Parts;
		if (P.Terrain != ETerrainType::Num) { Parts.Add(GetTerrainName(P.Terrain)); }
		if (P.Elevation != EElevationType::Num) { Parts.Add(GetElevationName(P.Elevation)); }
		if (P.Feature != EFeatureType::None) { Parts.Add(GetFeatureName(P.Feature)); }
		return FString::Join(Parts, TEXT("+"));
	}

	void ExportResources(const TCHAR* FileName)
	{
		const TArray<FString> Header = { TEXT("Id"), TEXT("Name"), TEXT("Class"), TEXT("Weight"), TEXT("Yields"),
			TEXT("StockpilePerTurn"), TEXT("RevealedBy"), TEXT("Serenity"), TEXT("AppeasementRarityBoost"),
			TEXT("Terrains"), TEXT("Features"), TEXT("Elevations"), TEXT("Placements") };
		TArray<TArray<FString>> Rows;
		for (const FResourceDefinition& D : XWResources::GetAll())
		{
			TArray<FString> Terrains, Features, Elevations, Placements;
			for (ETerrainType T : D.AllowedTerrains) { Terrains.Add(GetTerrainName(T)); }
			for (EFeatureType F : D.AllowedFeatures) { Features.Add(GetFeatureName(F)); }
			for (EElevationType E : D.AllowedElevations) { Elevations.Add(GetElevationName(E)); }
			for (const FResourcePlacement& P : D.Placements) { Placements.Add(PlacementText(P)); }
			Rows.Add({ D.Name.ToString(), D.DisplayName, GetResourceClassName(D.Class), XWData::FormatNumber(D.Weight),
				XWData::FormatYields(D.Yields), Num0(D.StockpilePerTurn), IdOrEmpty(D.RevealedBy), Num0(D.Serenity),
				XWData::FormatNumber(D.AppeasementRarityBoost), FString::Join(Terrains, TEXT(" | ")),
				FString::Join(Features, TEXT(" | ")), FString::Join(Elevations, TEXT(" | ")), FString::Join(Placements, TEXT(" | ")) });
		}
		SaveCsv(TEXT("资源（一种一行）。规则见 docs/基地/1-规格/01-世界与地图.md 与 附表/资源表.md；Class 填 奖励 / 安抚物 / 战略 / 奢侈品；Terrains / Features / Elevations 是旧式投放条件（空 = 不限）；Placements 是文明6 式投放规则，每一项写成「地形+起伏+地貌」——地形、起伏不写 = 不限，地貌不写 = 必须没有地貌；RevealedBy 填星位图节点 Id（后面时代的节点现在还不存在，不查）"),
			Header, Rows, FileName);
	}

	template <typename T, typename F>
	FString JoinNames(const TArray<T>& Items, F NameOf)
	{
		TArray<FString> Parts;
		for (const T& Item : Items) { Parts.Add(NameOf(Item)); }
		return FString::Join(Parts, TEXT(" | "));
	}
	FString Yes(bool b) { return b ? TEXT("是") : TEXT(""); }

	void ExportImprovements(const TCHAR* FileName)
	{
		const TArray<FString> Header = { TEXT("Id"), TEXT("Name"), TEXT("BuildTurns"), TEXT("Yields"), TEXT("Housing"),
			TEXT("Terrains"), TEXT("Features"), TEXT("Elevations"), TEXT("TerrainOverrideFeatures"), TEXT("RequiresResource"),
			TEXT("ImprovedResources"), TEXT("AppealDelta"), TEXT("PowerOutput"), TEXT("TechBonuses"), TEXT("RequiresWater"),
			TEXT("DefenseBonus"), TEXT("MountainPass") };
		TArray<TArray<FString>> Rows;
		for (const FImprovementDef& D : XWImprovements::GetAll())
		{
			TArray<FString> Bonuses;
			for (const FImprovementTechBonus& B : D.TechBonuses) { Bonuses.Add(B.UnlockId.ToString() + TEXT(" = ") + XWData::FormatYields(B.Bonus)); }
			Rows.Add({ D.Id.ToString(), D.DisplayName, XWData::FormatNumber(D.BuildTurns), XWData::FormatYields(D.Yields), Num0(D.Housing),
				JoinNames(D.AllowedTerrains, [](ETerrainType V) { return FString(GetTerrainName(V)); }),
				JoinNames(D.AllowedFeatures, [](EFeatureType V) { return FString(GetFeatureName(V)); }),
				JoinNames(D.AllowedElevations, [](EElevationType V) { return FString(GetElevationName(V)); }),
				JoinNames(D.TerrainOverrideFeatures, [](EFeatureType V) { return FString(GetFeatureName(V)); }),
				Yes(D.bRequiresResource), JoinNames(D.ImprovedResources, [](FName V) { return V.ToString(); }),
				Num0(D.AppealDelta), Num0(D.PowerOutput), FString::Join(Bonuses, TEXT(" | ")), Yes(D.bRequiresWater),
				Num0(D.DefenseBonus), Yes(D.bMountainPass) });
		}
		SaveCsv(TEXT("改良设施（一种一行）。规则见 docs/基地/1-规格/10-建筑与改良.md；Terrains / Features / Elevations 空 = 不限，Features 里「无」= 空地；TerrainOverrideFeatures：有这种地貌就不看地形；ImprovedResources 填资源 Id；TechBonuses 每项写成「节点Id = 食物 1」"),
			Header, Rows, FileName);
	}

	void ExportLandmarks(const TCHAR* FileName)
	{
		const TArray<FString> Header = { TEXT("Id"), TEXT("Name"), TEXT("Prototype"), TEXT("Class"), TEXT("TileCount"), TEXT("Site"),
			TEXT("Workable"), TEXT("TileYields"), TEXT("AdjacentYields"), TEXT("AdjacentAppeal"), TEXT("Reward"), TEXT("ExtraReward"),
			TEXT("Effects"), TEXT("EffectText") };
		TArray<TArray<FString>> Rows;
		for (const FLandmarkDef& D : XWLandmarks::GetAll())
		{
			Rows.Add({ D.Id.ToString(), D.DisplayName, D.Prototype, GetLandmarkClassName(D.Class), XWData::FormatNumber(D.TileCount),
				GetLandmarkSiteName(D.Site), Yes(D.bWorkable), XWData::FormatYields(D.TileYields), XWData::FormatYields(D.AdjacentYields),
				XWData::FormatNumber(D.AdjacentAppeal), GetLandmarkRewardName(D.Reward), Yes(D.bExtraReward),
				JoinNames(D.Effects, [](ELandmarkEffect V) { return FString(GetLandmarkEffectName(V)); }), D.EffectText });
		}
		SaveCsv(TEXT("天然神迹（一种一行）。规则见 docs/基地/1-规格/附表/神迹表.md；⚠️ 行的顺序就是存档里存的下标，只能往后加、不能插在中间或删；Class 填 丰饶 / 余辉 / 启示 / 庇护 / 灾厄；Workable 是 = 可工作可通行，空 = 不可通行；Effects 填效果名（各归其系统，没接的只记着）；EffectText 是给人看的一句话"),
			Header, Rows, FileName);
	}

	void ExportWonders(const TCHAR* FileName)
	{
		const TArray<FString> Header = { TEXT("Id"), TEXT("Name"), TEXT("Civ6Name"), TEXT("ProductionCost"), TEXT("Yields"), TEXT("Housing"), TEXT("Placement") };
		TArray<TArray<FString>> Rows;
		for (const FWonderDef& D : XWWonder::GetAll())
		{
			Rows.Add({ D.Id.ToString(), D.DisplayName, D.Civ6Name, XWData::FormatNumber(D.ProductionCost), XWData::FormatYields(D.Yields),
				Num0(D.Housing), D.PlacementText });
		}
		SaveCsv(TEXT("构筑神迹（一种一行）。规则见 docs/基地/1-规格/10-建筑与改良.md；这里只有名字、造价、自带产出 / 住房和给人看的放置要求——放置规则与特殊效果在代码里（World/Wonders.cpp），加新行要同时补代码"),
			Header, Rows, FileName);
	}

	void ExportProjects(const TCHAR* FileName)
	{
		const TArray<FString> Header = { TEXT("Id"), TEXT("Name"), TEXT("District"), TEXT("RequiredBuilding"), TEXT("Kind"), TEXT("Turns"),
			TEXT("CostYield"), TEXT("CostAmount"), TEXT("GainYield"), TEXT("GainAmount"), TEXT("ResultId") };
		auto YieldOrEmpty = [](EYieldType Y) { return Y == EYieldType::Num ? FString() : FString(GetYieldName(Y)); };
		TArray<TArray<FString>> Rows;
		for (const FProjectDef& D : XWProject::GetAll())
		{
			Rows.Add({ D.Id.ToString(), D.DisplayName, GetDistrictTypeName(D.District), IdOrEmpty(D.RequiredBuilding), GetProjectKindName(D.Kind),
				Num0(D.Turns), YieldOrEmpty(D.CostYield), Num0(D.CostAmount), YieldOrEmpty(D.GainYield), Num0(D.GainAmount), IdOrEmpty(D.ResultId) });
		}
		SaveCsv(TEXT("区域项目（一种一行）。规则见 docs/基地/1-规格/10-建筑与改良.md；Kind 填 持续（每回合扣 Cost 给 Gain）/ 有结果（Turns 回合后交出 ResultId）；产出名用中文；ResultId 由代码接（现在只有 TreasureMap）"),
			Header, Rows, FileName);
	}

	class FExportVisitor final : public FXWParamVisitor
	{
	public:
		FExportVisitor(const TCHAR* InSystem, TArray<TArray<FString>>& InRows) : System(InSystem), Rows(InRows) {}
		virtual void Field(const TCHAR* Name, float& Value) override { Add(Name, XWData::FormatNumber(Value)); }
		virtual void Field(const TCHAR* Name, int32& Value) override { Add(Name, FString::FromInt(Value)); }
		virtual void Field(const TCHAR* Name, bool& Value) override { Add(Name, Value ? TEXT("是") : TEXT("否")); }
		virtual void Field(const TCHAR* Name, FName& Value) override { Add(Name, Value.ToString()); }
		virtual void FloatArray(const TCHAR* Name, float* Values, int32 Count) override
		{
			TArray<FString> Parts;
			for (int32 Index = 0; Index < Count; ++Index) { Parts.Add(XWData::FormatNumber(Values[Index])); }
			Add(Name, FString::Join(Parts, TEXT(" | ")));
		}
	private:
		void Add(const TCHAR* Name, const FString& Value) { Rows.Add({ System, Name, Value, FString() }); }
		FString System;
		TArray<TArray<FString>>& Rows;
	};

	void ExportParams(const TCHAR* FileName)
	{
		const TArray<FString> Header = { TEXT("System"), TEXT("Field"), TEXT("Value"), TEXT("Note") };
		TArray<TArray<FString>> Rows;
		XWParams::ForEachSystem([&Rows](const TCHAR* System, TFunctionRef<void(FXWParamVisitor&)> Visit)
		{
			FExportVisitor Exporter(System, Rows);
			Visit(Exporter);
		});
		SaveCsv(TEXT("规则数值参数（一行一个）。规则见 docs/基地/1-规格/ 各系统那一份；System · Field 对应代码里的参数结构与字段，不能改名；Value：数字照写，开关填 是 / 否，一组数用 | 隔开；Note 只给人看。缺行、多行、写错都会在开局前拦下"),
			Header, Rows, FileName);
	}

	double J(float V) { return FCString::Atod(*XWData::FormatNumber(V)); }

	TArray<TSharedPtr<FJsonValue>> BandsJson(const FRollDistribution& D)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FRollBand& B : D.Bands)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetNumberField(TEXT("min"), J(B.Min));
			O->SetNumberField(TEXT("max"), J(B.Max));
			O->SetNumberField(TEXT("weight"), J(B.Weight));
			O->SetStringField(TEXT("shape"), GetRollShapeName(B.Shape));
			if (B.Shape == ERollShape::Normal) { O->SetNumberField(TEXT("center"), J(B.Center)); O->SetNumberField(TEXT("deviation"), J(B.Deviation)); }
			if (B.Shape == ERollShape::PowerLow) { O->SetNumberField(TEXT("skew"), J(B.Skew)); }
			Out.Add(MakeShared<FJsonValueObject>(O));
		}
		return Out;
	}

	void ExportTemplates(const TCHAR* FileName)
	{
		const FPersonTemplate& T = XWPersonTemplates::GetDefault();
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("id"), T.Id.ToString());
		O->SetArrayField(TEXT("reasonCapacity"), BandsJson(T.ReasonCapacity));
		O->SetArrayField(TEXT("attributeGrowth"), BandsJson(T.AttributeGrowth));
		O->SetNumberField(TEXT("attributeBase"), J(T.AttributeBase));
		O->SetNumberField(TEXT("mortalMovement"), J(T.MortalMovement));
		O->SetNumberField(TEXT("femaleRatio"), J(T.FemaleRatio));
		O->SetNumberField(TEXT("birthAge"), T.BirthAge);
		TSharedRef<FJsonObject> H = MakeShared<FJsonObject>();
		TSharedRef<FJsonObject> W = MakeShared<FJsonObject>();
		for (int32 G = 0; G < (int32)EGender::Num; ++G)
		{
			H->SetArrayField(GetGenderName((EGender)G), BandsJson(T.Height[G]));
			W->SetArrayField(GetGenderName((EGender)G), BandsJson(T.Weight[G]));
		}
		O->SetObjectField(TEXT("height"), H);
		O->SetObjectField(TEXT("weight"), W);
		TSharedRef<FJsonObject> Div = MakeShared<FJsonObject>();
		Div->SetNumberField(TEXT("min"), T.MortalDivinityMin);
		Div->SetNumberField(TEXT("max"), T.MortalDivinityMax);
		O->SetObjectField(TEXT("mortalDivinity"), Div);

		TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("_说明"), TEXT("人物模板（ER-6-10D D-7）。规则见 docs/基地/1-规格/03-人与序列.md。每个分布是若干档：min / max / weight（相对权重）/ shape（均匀 / 正态 / 偏低）；正态另填 center / deviation，偏低另填 skew。height / weight 按性别各一套。mortalDivinity 是凡人出生带的神性（整数均匀随机）。现在只有 Default 一个模板"));
		Root->SetArrayField(TEXT("templates"), { MakeShared<FJsonValueObject>(O) });
		SaveJson(Root, FileName);
	}

	void ExportNames(const TCHAR* FileName)
	{
		TArray<TArray<FString>> Rows;
		for (const FString& Name : XWNames::GetAll()) { Rows.Add({ Name, FString() }); }
		SaveCsv(TEXT("人名池（一个一行）。各神话里的凡人（英雄、王、匠人、先知、旅人）——不用神名、不用半神，绝不能有「亚当」「夏娃」（开局检查会拦）；Group 是出处，只给人看，不进人物（用户定：出处会变成一种身份）；会重名，见 H-23"),
			{ TEXT("Name"), TEXT("Group") }, Rows, FileName);
	}

	void ExportPalettes(const TCHAR* FileName)
	{
		TArray<TArray<FString>> Rows;
		for (EAppearanceColor Target : { EAppearanceColor::Skin, EAppearanceColor::Hair })
		{
			for (const FAppearancePaletteEntry& E : XWAppearance::GetPaletteEntries(Target))
			{
				Rows.Add({ GetAppearanceColorName(Target), FString::Printf(TEXT("#%02X%02X%02X"), E.Color.R, E.Color.G, E.Color.B),
					E.bDark ? TEXT("是") : TEXT(""), E.Name });
			}
		}
		SaveCsv(TEXT("外观色板（一色一行，占位的合理值，不是美术定稿）。Palette 填 肤色 / 发色（须色跟着发色走，瞳色没有表）；Color 写 #RRGGBB；Dark 标「是」的：肤色是深肤色，发色是深色系——深肤色只从深色系头发里挑；表中顺序就是抽签顺序；Name 只给人看"),
			{ TEXT("Palette"), TEXT("Color"), TEXT("Dark"), TEXT("Name") }, Rows, FileName);
	}

	void ExportQuestionnaire(const TCHAR* FileName)
	{
		TArray<TArray<FString>> Rows;
		for (const XWPersonFactory::FQuestionnaireItem& Q : XWPersonFactory::GetQuestionnaire())
		{
			Rows.Add({ Q.Prompt, GetPersonalityAxisName(Q.Axis), XWData::FormatNumber(Q.Weight) });
		}
		SaveCsv(TEXT("人格问卷（一题一行，占位题库）。Axis 填人格轴的中文名；Weight 是答「是」时把这条轴推向哪边、推多少（正负号是方向）；随机造人时每题随机作答"),
			{ TEXT("Prompt"), TEXT("Axis"), TEXT("Weight") }, Rows, FileName);
	}

	void Run(const TArray<FString>& Args)
	{
		const FString What = Args.Num() > 0 ? Args[0] : TEXT("");
		if (What == TEXT("Progress")) { ExportProgress(); }
		if (What == TEXT("Policies")) { ExportPolicies(Args.Num() > 1 ? *Args[1] : TEXT("Policies.json")); }
		if (What == TEXT("Resources")) { ExportResources(Args.Num() > 1 ? *Args[1] : TEXT("Resources.csv")); }
		if (What == TEXT("Improvements")) { ExportImprovements(Args.Num() > 1 ? *Args[1] : TEXT("Improvements.csv")); }
		if (What == TEXT("Landmarks")) { ExportLandmarks(Args.Num() > 1 ? *Args[1] : TEXT("NaturalWonders.csv")); }
		if (What == TEXT("Wonders")) { ExportWonders(Args.Num() > 1 ? *Args[1] : TEXT("Wonders.csv")); }
		if (What == TEXT("Projects")) { ExportProjects(Args.Num() > 1 ? *Args[1] : TEXT("Projects.csv")); }
		if (What == TEXT("Params")) { ExportParams(Args.Num() > 1 ? *Args[1] : TEXT("Params.csv")); }
		if (What == TEXT("Templates")) { ExportTemplates(Args.Num() > 1 ? *Args[1] : TEXT("PersonTemplates.json")); }
		if (What == TEXT("Names")) { ExportNames(Args.Num() > 1 ? *Args[1] : TEXT("Names.csv")); }
		if (What == TEXT("Palettes")) { ExportPalettes(Args.Num() > 1 ? *Args[1] : TEXT("Palettes.csv")); }
		if (What == TEXT("Questionnaire")) { ExportQuestionnaire(Args.Num() > 1 ? *Args[1] : TEXT("Questionnaire.csv")); }
		if (What == TEXT("Buildings")) { ExportBuildings(Args.Num() > 1 ? *Args[1] : TEXT("Buildings.csv")); }
	}

	static FAutoConsoleCommand GTmp(TEXT("XW.Tmp.Export"), TEXT("临时"), FConsoleCommandWithArgsDelegate::CreateStatic(&Run));
}
