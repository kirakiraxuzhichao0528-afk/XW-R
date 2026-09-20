// Copyright Epic Games, Inc. All Rights Reserved.
//
// ⚠️⚠️ **本文件是生成的，不要手改。**
//    生成器：`Scripts/gen_appearance_catalogue.py`
//    数据源：`RawAssets/2DMinimal-CharacterMaker/_parsed/parts.json`
//    ⭐ 那份 JSON 同时也是 `XW` 侧资产的来源 —— **两边同源**。

#include "Entity/AppearanceTypes.h"

namespace XWAppearance
{
namespace
{
	const FName Parts_Eye[] = {
		FName(TEXT("Body_Eye_001")), FName(TEXT("Body_Eye_002_Black")),
		FName(TEXT("Body_Eye_002_Blue")), FName(TEXT("Body_Eye_003")), FName(TEXT("Body_Eye_004")),
		FName(TEXT("Body_Eye_005")), FName(TEXT("Body_Eye_006")), FName(TEXT("Body_Eye_007")),
		FName(TEXT("Body_Eye_008")), FName(TEXT("Body_Eye_009")), FName(TEXT("Body_Eye_010_Black")),
		FName(TEXT("Body_Eye_010_Green")), FName(TEXT("Body_Eye_011")), FName(TEXT("Body_Eye_012")),
		FName(TEXT("Body_Eye_013")), FName(TEXT("Body_Eye_014")), FName(TEXT("Body_Eye_015")),
		FName(TEXT("Body_Eye_016")), FName(TEXT("Body_Eye_017")), FName(TEXT("Body_Eye_018")),
	};

	const FName Parts_Hair[] = {
		FName(TEXT("Body_Hair_001")), FName(TEXT("Body_Hair_002")), FName(TEXT("Body_Hair_003")),
		FName(TEXT("Body_Hair_004")), FName(TEXT("Body_Hair_005")), FName(TEXT("Body_Hair_006")),
		FName(TEXT("Body_Hair_007")), FName(TEXT("Body_Hair_008")), FName(TEXT("Body_Hair_009")),
		FName(TEXT("Body_Hair_010")), FName(TEXT("Body_Hair_011")), FName(TEXT("Body_Hair_012")),
		FName(TEXT("Body_Hair_013")), FName(TEXT("Body_Hair_014")), FName(TEXT("Body_Hair_015")),
		FName(TEXT("Body_Hair_016")), FName(TEXT("Body_Hair_017")), FName(TEXT("Body_Hair_018")),
		FName(TEXT("Body_Hair_019")), FName(TEXT("Body_Hair_020")), FName(TEXT("Body_Hair_021")),
		FName(TEXT("Body_Hair_022")), FName(TEXT("Body_Hair_023")), FName(TEXT("Body_Hair_024")),
		FName(TEXT("Body_Hair_025")), FName(TEXT("Body_Hair_026")),
	};

	const FName Parts_Helmet[] = {
		FName(TEXT("FA_Helmet_001_Brown")), FName(TEXT("FA_Helmet_001_Ivory")),
		FName(TEXT("FA_Helmet_002_Brown")), FName(TEXT("FA_Helmet_002_SilverBlue")),
		FName(TEXT("FA_Helmet_003_Wood")), FName(TEXT("FA_Helmet_003_Yellow")),
		FName(TEXT("FA_Helmet_004_White")), FName(TEXT("FA_Helmet_005_GrayWood")),
		FName(TEXT("FA_Helmet_006_Wood")), FName(TEXT("FA_Helmet_007_RedWhite")),
		FName(TEXT("FA_Helmet_008_Wood")), FName(TEXT("FA_Helmet_009_Blue")),
		FName(TEXT("FA_Helmet_009_Red")), FName(TEXT("FA_Helmet_010_Gray")),
		FName(TEXT("FA_Helmet_011_Green")), FName(TEXT("FA_Helmet_011_Red")),
		FName(TEXT("FA_Helmet_012_Brown")), FName(TEXT("FA_Helmet_013_Dark")),
		FName(TEXT("FA_Helmet_013_Green")), FName(TEXT("FA_Helmet_013_Purple")),
		FName(TEXT("FA_Helmet_013_White")), FName(TEXT("FA_Helmet_014_SilverBlue")),
		FName(TEXT("FA_Helmet_014_SilverRed")), FName(TEXT("FA_Helmet_015_Brown")),
		FName(TEXT("FA_Helmet_015_Dark")), FName(TEXT("FA_Helmet_015_Gray")),
		FName(TEXT("FA_Helmet_016_Blue")), FName(TEXT("FA_Helmet_016_Wine")),
		FName(TEXT("FA_Helmet_017_WhiteGold")), FName(TEXT("FA_Helmet_018_WhiteGold")),
		FName(TEXT("FA_Helmet_019_Silver")), FName(TEXT("FA_Helmet_020_SilverGold")),
		FName(TEXT("FA_Helmet_021_Dark")), FName(TEXT("FA_Helmet_021_Gray")),
		FName(TEXT("FA_Helmet_021_Navy")), FName(TEXT("FA_Helmet_021_RedGold")),
		FName(TEXT("FA_Helmet_022_DarkBlue")), FName(TEXT("FA_Helmet_022_Purple")),
		FName(TEXT("FA_Helmet_023_Gray")), FName(TEXT("FA_Helmet_024_GrayBlue")),
		FName(TEXT("FA_Helmet_024_GrayRed")), FName(TEXT("FA_Helmet_025_Blue")),
		FName(TEXT("FA_Helmet_025_Red")), FName(TEXT("FA_Helmet_025_WhiteGold")),
		FName(TEXT("FA_Helmet_026_Brown")), FName(TEXT("FA_Helmet_026_Green")),
		FName(TEXT("FA_Helmet_027_GrayGold")), FName(TEXT("FA_Helmet_028_SilverGold")),
		FName(TEXT("FA_Helmet_029_BlueWhite")), FName(TEXT("FA_Helmet_029_GrayGold")),
		FName(TEXT("FA_Helmet_030_Gray")), FName(TEXT("FA_Helmet_030_White")),
		FName(TEXT("FA_Helmet_030_Wood")), FName(TEXT("FA_Helmet_031_Green")),
		FName(TEXT("FA_Helmet_031_Red")), FName(TEXT("FA_Helmet_031_Yellow")),
		FName(TEXT("FA_Helmet_032_DarkRed")), FName(TEXT("FA_Helmet_032_Gray")),
		FName(TEXT("FA_Helmet_032_GrayBlue")), FName(TEXT("FA_Helmet_033_BronzeWine")),
		FName(TEXT("FA_Helmet_033_GoldRed")), FName(TEXT("FA_Helmet_034_GoldPurple")),
		FName(TEXT("FA_Helmet_034_SilverRed")), FName(TEXT("FA_Helmet_035_GrayBlue")),
		FName(TEXT("FA_Helmet_035_SilverBlue")), FName(TEXT("FA_Helmet_036_SilverBlue")),
		FName(TEXT("FA_Helmet_036_SilverRed")), FName(TEXT("FA_Helmet_036_WhiteGold")),
		FName(TEXT("FA_Helmet_037_Gold")), FName(TEXT("FA_Helmet_037_SilverGreen")),
		FName(TEXT("FA_Helmet_038_RedGold")), FName(TEXT("FA_Helmet_038_SilverBlack")),
		FName(TEXT("FA_Helmet_039_BrownPink")), FName(TEXT("FA_Helmet_039_Green")),
		FName(TEXT("FA_Helmet_040_Gold")), FName(TEXT("FA_Helmet_040_GrayRed")),
	};

	const FName Parts_Beard[] = {
		FName(TEXT("Body_Beard_001")), FName(TEXT("Body_Beard_002")), FName(TEXT("Body_Beard_003")),
		FName(TEXT("Body_Beard_004")), FName(TEXT("Body_Beard_005")), FName(TEXT("Body_Beard_006")),
		FName(TEXT("Body_Beard_007")), FName(TEXT("Body_Beard_008")), FName(TEXT("Body_Beard_009")),
		FName(TEXT("Body_Beard_010")), FName(TEXT("Body_Beard_011")), FName(TEXT("Body_Beard_012")),
		FName(TEXT("Body_Beard_013")), FName(TEXT("Body_Beard_014")), FName(TEXT("Body_Beard_015")),
	};

	const FName Parts_Chest[] = {
		FName(TEXT("FA_Chest_001_Silver")), FName(TEXT("FA_Chest_002_Dark")),
		FName(TEXT("FA_Chest_002_Gray")), FName(TEXT("FA_Chest_002_Green")),
		FName(TEXT("FA_Chest_002_Purple")), FName(TEXT("FA_Chest_003_BrownWhite")),
		FName(TEXT("FA_Chest_003_GrayWhite")), FName(TEXT("FA_Chest_004_Brown")),
		FName(TEXT("FA_Chest_005_Green")), FName(TEXT("FA_Chest_006_Brown")),
		FName(TEXT("FA_Chest_006_Gray")), FName(TEXT("FA_Chest_007_Gold")),
		FName(TEXT("FA_Chest_007_GrayBrown")), FName(TEXT("FA_Chest_008_Brown")),
		FName(TEXT("FA_Chest_009_Brown")), FName(TEXT("FA_Chest_010_Brown")),
		FName(TEXT("FA_Chest_011_Brown")), FName(TEXT("FA_Chest_011_Wood")),
		FName(TEXT("FA_Chest_012_Brown")), FName(TEXT("FA_Chest_012_Yellow")),
		FName(TEXT("FA_Chest_013_Green")), FName(TEXT("FA_Chest_013_Navy")),
		FName(TEXT("FA_Chest_013_Orange")), FName(TEXT("FA_Chest_013_White")),
		FName(TEXT("FA_Chest_014_BlueGold")), FName(TEXT("FA_Chest_014_BlueRed")),
		FName(TEXT("FA_Chest_014_Gray")), FName(TEXT("FA_Chest_015_GrayBlack")),
		FName(TEXT("FA_Chest_015_GreenSilver")), FName(TEXT("FA_Chest_015_RedGold")),
		FName(TEXT("FA_Chest_015_RedSilver")), FName(TEXT("FA_Chest_016_BlueYellow")),
		FName(TEXT("FA_Chest_016_Gold")), FName(TEXT("FA_Chest_016_PurpleYellow")),
		FName(TEXT("FA_Chest_016_White")), FName(TEXT("FA_Chest_017_Gray")),
		FName(TEXT("FA_Chest_018_Silver")), FName(TEXT("FA_Chest_019_Gray")),
		FName(TEXT("FA_Chest_020_Gray")), FName(TEXT("FA_Chest_020_GreenGold")),
		FName(TEXT("FA_Chest_020_Wood")), FName(TEXT("FA_Chest_021_BrownGray")),
		FName(TEXT("FA_Chest_021_NavyGray")), FName(TEXT("FA_Chest_022_Gray")),
		FName(TEXT("FA_Chest_023_SilverGold")), FName(TEXT("FA_Chest_023_WhiteGold")),
		FName(TEXT("FA_Chest_024_Gray")), FName(TEXT("FA_Chest_025_SilverRed")),
		FName(TEXT("FA_Chest_026_Gold")), FName(TEXT("FA_Chest_026_Silver")),
		FName(TEXT("FA_Chest_027_GoldBlue")), FName(TEXT("FA_Chest_028_BlackGold")),
		FName(TEXT("FA_Chest_028_RedGold")), FName(TEXT("FA_Chest_029_Blue")),
		FName(TEXT("FA_Chest_029_Gold")), FName(TEXT("FA_Chest_029_Purple")),
		FName(TEXT("FA_Chest_029_White")),
	};

	const FName Parts_Sword[] = {
		FName(TEXT("FA_WP_Main_Sword_001_Blue")), FName(TEXT("FA_WP_Main_Sword_001_Gold")),
		FName(TEXT("FA_WP_Main_Sword_001_Silver")), FName(TEXT("FA_WP_Main_Sword_002_GoldBlack")),
		FName(TEXT("FA_WP_Main_Sword_002_GoldSilver")), FName(TEXT("FA_WP_Main_Sword_002_Wood")),
		FName(TEXT("FA_WP_Main_Sword_003_GoldRed")), FName(TEXT("FA_WP_Main_Sword_003_GrayGold")),
		FName(TEXT("FA_WP_Main_Sword_003_Green")), FName(TEXT("FA_WP_Main_Sword_003_PurpleSilver")),
		FName(TEXT("FA_WP_Main_Sword_004_BrownWhite")),
		FName(TEXT("FA_WP_Main_Sword_005_GrayWhite")),
		FName(TEXT("FA_WP_Main_Sword_005_OrangeWhite")),
		FName(TEXT("FA_WP_Main_Sword_006_BrownGray")), FName(TEXT("FA_WP_Main_Sword_007_Blue")),
		FName(TEXT("FA_WP_Main_Sword_007_Ivory")), FName(TEXT("FA_WP_Main_Sword_008_Purple")),
		FName(TEXT("FA_WP_Main_Sword_008_WoodGray")), FName(TEXT("FA_WP_Main_Sword_009_GraySilver")),
		FName(TEXT("FA_WP_Main_Sword_010_WoodSilver")),
		FName(TEXT("FA_WP_Main_Sword_011_WoodMetal")), FName(TEXT("FA_WP_Main_Sword_011_WoodRed")),
		FName(TEXT("FA_WP_Main_Sword_012_Blue")), FName(TEXT("FA_WP_Main_Sword_013_Green")),
		FName(TEXT("FA_WP_Main_Sword_014_Pink")), FName(TEXT("FA_WP_Main_Sword_015_GrayGold")),
		FName(TEXT("FA_WP_Main_Sword_016_SkyBlue")), FName(TEXT("FA_WP_Main_Sword_017_GreenRed")),
		FName(TEXT("FA_WP_Main_Sword_018_BlackSilver")), FName(TEXT("FA_WP_Main_Sword_018_Blue")),
		FName(TEXT("FA_WP_Main_Sword_018_Green")), FName(TEXT("FA_WP_Main_Sword_019_WoodSilver")),
	};

	const FName Parts_Axe[] = {
		FName(TEXT("FA_Wp_Main_Axe_001_WoodGray")), FName(TEXT("FA_WP_Main_Axe_002_WoodGray")),
		FName(TEXT("FA_WP_Main_Axe_003_WoodGray")), FName(TEXT("FA_WP_Main_Axe_004_WoodGray")),
		FName(TEXT("FA_WP_Main_Axe_005_WoodGray")), FName(TEXT("FA_WP_Main_Axe_006_WoodBronze")),
		FName(TEXT("FA_WP_Main_Axe_007_WoodGray")), FName(TEXT("FA_WP_Main_Axe_008_GrayBlue")),
		FName(TEXT("FA_WP_Main_Axe_009_GrayGreen")), FName(TEXT("FA_WP_Main_Axe_010_Blue")),
		FName(TEXT("FA_WP_Main_Axe_010_BlueGreen")), FName(TEXT("FA_WP_Main_Axe_011_GraySilver")),
		FName(TEXT("FA_WP_Main_Axe_011_RedDark")), FName(TEXT("FA_WP_Main_Axe_012_WoodGold")),
	};

	const FName Parts_Bow[] = {
		FName(TEXT("FA_WP_Main_Bow_001_WoodGreen")), FName(TEXT("FA_WP_Main_Bow_002_Wood")),
		FName(TEXT("FA_WP_Main_Bow_003_WoodGreen")), FName(TEXT("FA_WP_Main_Bow_004_GrayYellow")),
		FName(TEXT("FA_WP_Main_Bow_005_WoodRed")), FName(TEXT("FA_WP_Main_Bow_006_Brown")),
		FName(TEXT("FA_WP_Main_Bow_007_GrayWood")), FName(TEXT("FA_WP_Main_Bow_008_Red")),
		FName(TEXT("FA_WP_Main_Bow_009_WhiteBlue")), FName(TEXT("FA_WP_Main_Bow_010_Blue")),
		FName(TEXT("FA_WP_Main_Bow_010_Gold")), FName(TEXT("FA_WP_Main_Bow_010_Purple")),
		FName(TEXT("FA_WP_Main_Bow_010_Red")),
	};

	const FName Parts_Shield[] = {
		FName(TEXT("FA_WP_Sub_Shield_001_WoodYellow")), FName(TEXT("FA_WP_Sub_Shield_002_WoodGray")),
		FName(TEXT("FA_WP_Sub_Shield_003_Gray")), FName(TEXT("FA_WP_Sub_Shield_004_Silver")),
		FName(TEXT("FA_WP_Sub_Shield_005_Gold")), FName(TEXT("FA_WP_Sub_Shield_005_WoodGray")),
		FName(TEXT("FA_WP_Sub_Shield_006_Gold")), FName(TEXT("FA_WP_Sub_Shield_007_GoldGray")),
		FName(TEXT("FA_WP_Sub_Shield_007_PinkBrown")), FName(TEXT("FA_WP_Sub_Shield_007_RedBlue")),
		FName(TEXT("FA_WP_Sub_Shield_008_BlueGold")), FName(TEXT("FA_WP_Sub_Shield_009_BlueGold")),
		FName(TEXT("FA_WP_Sub_Shield_009_RedGold")), FName(TEXT("FA_WP_Sub_Shield_009_WhiteGold")),
		FName(TEXT("FA_WP_Sub_Shield_010_Gold")), FName(TEXT("FA_WP_Sub_Shield_010_Purple")),
		FName(TEXT("FA_WP_Sub_Shield_010_Silver")),
	};

	const FName Parts_Wand[] = {
		FName(TEXT("FA_WP_Main_Wand_001_GrayGreen")), FName(TEXT("FA_WP_Main_Wand_002_GoldBlue")),
		FName(TEXT("FA_WP_Main_Wand_002_GoldRed")), FName(TEXT("FA_WP_Main_Wand_003_BlueWood")),
		FName(TEXT("FA_WP_Main_Wand_004_WoodGold")), FName(TEXT("FA_WP_Main_Wand_005_GrayOrange")),
		FName(TEXT("FA_WP_Main_Wand_006_GrayPink")), FName(TEXT("FA_WP_Main_Wand_007_Wood")),
		FName(TEXT("FA_WP_Main_Wand_008_WoodPurple")), FName(TEXT("FA_WP_Main_Wand_009_WoodGold")),
	};

	const FName Parts_Staff[] = {
		FName(TEXT("FA_WP_Main_Staff_001_Wood")), FName(TEXT("FA_WP_Main_Staff_002_Wood")),
		FName(TEXT("FA_WP_Main_Staff_002_WoodDark")),
		FName(TEXT("FA_WP_Main_Staff_003_WoodSkyblue")),
		FName(TEXT("FA_WP_Main_Staff_004_WoodGreen")), FName(TEXT("FA_WP_Main_Staff_004_WoodPink")),
		FName(TEXT("FA_WP_Main_Staff_005_WoodGold")),
		FName(TEXT("FA_WP_Main_Staff_006_GrayGoldWhite")), FName(TEXT("FA_WP_Main_Staff_007_Black")),
		FName(TEXT("FA_WP_Main_Staff_007_WoodGray")), FName(TEXT("FA_WP_Main_Staff_008_GoldRed")),
		FName(TEXT("FA_WP_Main_Staff_008_WoodGold")), FName(TEXT("FA_WP_Main_Staff_008_WoodGreen")),
		FName(TEXT("FA_WP_Main_Staff_009_GrayRed")), FName(TEXT("FA_WP_Main_Staff_009_PurpleBrown")),
		FName(TEXT("FA_WP_Main_Staff_010_Blue")), FName(TEXT("FA_WP_Main_Staff_010_Gold")),
		FName(TEXT("FA_WP_Main_Staff_010_RedGold")),
	};

	const FName Parts_Spear[] = {
		FName(TEXT("FA_WP_Main_Spear_001_Wood")), FName(TEXT("FA_WP_Main_Spear_001_WoodGray")),
		FName(TEXT("FA_WP_Main_Spear_002_Wood")), FName(TEXT("FA_WP_Main_Spear_002_WoodGray")),
		FName(TEXT("FA_WP_Main_Spear_003_GrayPink")), FName(TEXT("FA_WP_Main_Spear_003_Wood")),
		FName(TEXT("FA_WP_Main_Spear_004_WoodBlue")), FName(TEXT("FA_WP_Main_Spear_005_BrownRed")),
		FName(TEXT("FA_WP_Main_Spear_006_WoodBlue")),
		FName(TEXT("FA_WP_Main_Spear_007_GraySkyblue")),
		FName(TEXT("FA_WP_Main_Spear_008_GrayGold")), FName(TEXT("FA_WP_Main_Spear_008_Wood")),
		FName(TEXT("FA_WP_Main_Spear_009_GrayBlue")), FName(TEXT("FA_WP_Main_Spear_009_Wood")),
		FName(TEXT("FA_WP_Main_Spear_010_MetalBlue")), FName(TEXT("FA_WP_Main_Spear_010_Wood")),
		FName(TEXT("FA_WP_Main_Spear_010_WoodRed")),
	};

	const FName Parts_Blunt[] = {
		FName(TEXT("FA_WP_Main_Blunt_001_Wood")), FName(TEXT("FA_WP_Main_Blunt_002_Gray")),
		FName(TEXT("FA_WP_Main_Blunt_002_Wood")), FName(TEXT("FA_WP_Main_Blunt_003_BrownGray")),
		FName(TEXT("FA_WP_Main_Blunt_004_Gray")), FName(TEXT("FA_WP_Main_Blunt_004_WoodGray")),
		FName(TEXT("FA_WP_Main_Blunt_005_Gray")), FName(TEXT("FA_WP_Main_Blunt_006_OrangeGray")),
		FName(TEXT("FA_WP_Main_Blunt_007_GrayWood")), FName(TEXT("FA_WP_Main_Blunt_007_GreenGray")),
		FName(TEXT("FA_WP_Main_Blunt_007_YellowWood")), FName(TEXT("FA_WP_Main_Blunt_008_Gray")),
		FName(TEXT("FA_WP_Main_Blunt_009_GrayWood")),
	};

	const FName Parts_Crossbow[] = {
		FName(TEXT("FA_WP_Main_Crossbow_001_WoodWhite")),
		FName(TEXT("FA_WP_Main_Crossbow_002_Green")),
		FName(TEXT("FA_WP_Main_Crossbow_003_GrayWood")),
		FName(TEXT("FA_WP_Main_Crossbow_003_PurpleBlue")),
		FName(TEXT("FA_WP_Main_Crossbow_004_Gray")), FName(TEXT("FA_WP_Main_Crossbow_005_WoodGold")),
		FName(TEXT("FA_WP_Main_Crossbow_006_GreenBlue")),
		FName(TEXT("FA_WP_Main_Crossbow_007_Gray")), FName(TEXT("FA_WP_Main_Crossbow_008")),
		FName(TEXT("FA_WP_Main_Crossbow_009")),
	};

	const FName Parts_SubItem[] = {
		FName(TEXT("FA_WP_Sub_Artifact_001_Green")), FName(TEXT("FA_WP_Sub_Artifact_001_Purple")),
		FName(TEXT("FA_WP_Sub_Artifact_002_White")), FName(TEXT("FA_WP_Sub_Bomb_001_Black")),
		FName(TEXT("FA_WP_Sub_Book_001_Blue")), FName(TEXT("FA_WP_Sub_Book_001_Green")),
		FName(TEXT("FA_WP_Sub_Book_001_Purple")), FName(TEXT("FA_WP_Sub_Book_001_Red")),
		FName(TEXT("FA_WP_Sub_Cheese_001_White")), FName(TEXT("FA_WP_Sub_Cheese_001_Yellow")),
		FName(TEXT("FA_WP_Sub_Egg_001_Gold")), FName(TEXT("FA_WP_Sub_Egg_001_Gray")),
		FName(TEXT("FA_WP_Sub_Egg_001_Green")), FName(TEXT("FA_WP_Sub_Egg_001_PinkYellow")),
		FName(TEXT("FA_WP_Sub_Egg_001_WhiteOrange")), FName(TEXT("FA_WP_Sub_Food_001_Rainbow")),
		FName(TEXT("FA_WP_Sub_Food_002_Green")), FName(TEXT("FA_WP_Sub_Food_002_Orange")),
		FName(TEXT("FA_WP_Sub_Ingot_001_Blue")), FName(TEXT("FA_WP_Sub_Ingot_001_Bluesky")),
		FName(TEXT("FA_WP_Sub_Ingot_001_Bronze")), FName(TEXT("FA_WP_Sub_Ingot_001_Brown")),
		FName(TEXT("FA_WP_Sub_Ingot_001_Gold")), FName(TEXT("FA_WP_Sub_Ingot_001_Green")),
		FName(TEXT("FA_WP_Sub_Ingot_001_Purple")), FName(TEXT("FA_WP_Sub_Ingot_001_Red")),
		FName(TEXT("FA_WP_Sub_Ingot_001_Silver")), FName(TEXT("FA_WP_Sub_MagicBall_001_Blue")),
		FName(TEXT("FA_WP_Sub_MagicBall_001_Purple")), FName(TEXT("FA_WP_Sub_Meat_001_Brown")),
		FName(TEXT("FA_WP_Sub_Meat_001_Wood")), FName(TEXT("FA_WP_Sub_Mushroom_001_Blue")),
		FName(TEXT("FA_WP_Sub_Mushroom_001_Green")), FName(TEXT("FA_WP_Sub_Mushroom_001_Purple")),
		FName(TEXT("FA_WP_Sub_Mushroom_001_Red")), FName(TEXT("FA_WP_Sub_Potion_001_Blue")),
		FName(TEXT("FA_WP_Sub_Potion_001_Green")), FName(TEXT("FA_WP_Sub_Potion_001_Purple")),
		FName(TEXT("FA_WP_Sub_Potion_001_Red")), FName(TEXT("FA_WP_Sub_Potion_001_Yellow")),
		FName(TEXT("FA_WP_Sub_Potion_002_Blue")), FName(TEXT("FA_WP_Sub_Potion_002_Green")),
		FName(TEXT("FA_WP_Sub_Potion_002_Purple")), FName(TEXT("FA_WP_Sub_Potion_002_Red")),
		FName(TEXT("FA_WP_Sub_Potion_002_Yellow")), FName(TEXT("FA_WP_Sub_Skull_001_White")),
		FName(TEXT("FA_WP_Sub_Stick_001_WoodBlue")), FName(TEXT("FA_WP_Sub_Stick_001_WoodGold")),
		FName(TEXT("FA_WP_Sub_Stick_001_WoodRed")), FName(TEXT("FA_WP_Sub_Stone_001_Bronze")),
		FName(TEXT("FA_WP_Sub_Stone_001_Gold")), FName(TEXT("FA_WP_Sub_Stone_001_Gray")),
	};

	const FName Parts_Arrow[] = {
		FName(TEXT("FA_Consumable_Arrow_001_YellowWood")),
		FName(TEXT("FA_Consumable_Arrow_002_SilverBlue")),
		FName(TEXT("FA_Consumable_Arrow_002_SilverGreen")),
		FName(TEXT("FA_Consumable_Arrow_003_GoldRed")), FName(TEXT("FA_Consumable_Arrow_003_Gray")),
		FName(TEXT("FA_Consumable_Arrow_004_Brown")),
		FName(TEXT("FA_Consumable_Arrow_005_SilverGreen")),
		FName(TEXT("FA_Consumable_Arrow_006_Red")), FName(TEXT("FA_Consumable_Arrow_007_GrayBlue")),
		FName(TEXT("FA_Consumable_Arrow_008_Blue")),
	};

	const FName Parts_HelmetHair[] = {
		FName(TEXT("Body_Helmet_Hair_001")), FName(TEXT("Body_Helmet_Hair_002")),
		FName(TEXT("Body_Helmet_Hair_003")), FName(TEXT("Body_Helmet_Hair_004")),
		FName(TEXT("Body_Helmet_Hair_005")), FName(TEXT("Body_Helmet_Hair_006")),
		FName(TEXT("Body_Helmet_Hair_007")), FName(TEXT("Body_Helmet_Hair_008")),
		FName(TEXT("Body_Helmet_Hair_009")), FName(TEXT("Body_Helmet_Hair_010")),
		FName(TEXT("Body_Helmet_Hair_011")), FName(TEXT("Body_Helmet_Hair_012")),
		FName(TEXT("Body_Helmet_Hair_013")), FName(TEXT("Body_Helmet_Hair_014")),
		FName(TEXT("Body_Helmet_Hair_015")), FName(TEXT("Body_Helmet_Hair_016")),
		FName(TEXT("Body_Helmet_Hair_017")), FName(TEXT("Body_Helmet_Hair_018")),
		FName(TEXT("Body_Helmet_Hair_019")), FName(TEXT("Body_Helmet_Hair_020")),
		FName(TEXT("Body_Helmet_Hair_021")), FName(TEXT("Body_Helmet_Hair_022")),
		FName(TEXT("Body_Helmet_Hair_023")), FName(TEXT("Body_Helmet_Hair_024")),
		FName(TEXT("Body_Helmet_Hair_025")), FName(TEXT("Body_Helmet_Hair_026")),
	};

	struct FSlotInfo
	{
		const FName* Parts;
		int32 Count;
		EAppearanceGroup Group;
		bool bCanBeEmpty;
		bool bCanChangeColor;
	};

	const FSlotInfo Slots[(int32)EAppearanceSlot::Num] = {
		{ Parts_Eye, 20, EAppearanceGroup::Eye, false, false },   // Eye
		{ Parts_Hair, 26, EAppearanceGroup::Hair, true, true },   // Hair
		{ Parts_Helmet, 76, EAppearanceGroup::Helmet, true, false },   // Helmet
		{ Parts_Beard, 15, EAppearanceGroup::Beard, true, true },   // Beard
		{ Parts_Chest, 57, EAppearanceGroup::Chest, true, false },   // Chest
		{ Parts_Sword, 32, EAppearanceGroup::HandRight, true, false },   // Sword
		{ Parts_Axe, 14, EAppearanceGroup::HandRight, true, false },   // Axe
		{ Parts_Bow, 13, EAppearanceGroup::HandRight, true, false },   // Bow
		{ Parts_Shield, 17, EAppearanceGroup::HandLeft, true, false },   // Shield
		{ Parts_Wand, 10, EAppearanceGroup::HandRight, true, false },   // Wand
		{ Parts_Staff, 18, EAppearanceGroup::HandRight, true, false },   // Staff
		{ Parts_Spear, 17, EAppearanceGroup::HandRight, true, false },   // Spear
		{ Parts_Blunt, 13, EAppearanceGroup::HandRight, true, false },   // Blunt
		{ Parts_Crossbow, 10, EAppearanceGroup::HandRight, true, false },   // Crossbow
		{ Parts_SubItem, 52, EAppearanceGroup::HandLeft, true, false },   // SubItem
		{ Parts_Arrow, 10, EAppearanceGroup::Follower, true, false },   // Arrow
		{ Parts_HelmetHair, 26, EAppearanceGroup::Follower, true, true },   // HelmetHair
		{ nullptr, 0, EAppearanceGroup::Skin, false, true },   // Skin
	};
}

TArrayView<const FName> GetParts(EAppearanceSlot Slot)
{
	const FSlotInfo& Info = Slots[(int32)Slot];
	return TArrayView<const FName>(Info.Parts, Info.Count);
}

EAppearanceGroup GetGroup(EAppearanceSlot Slot) { return Slots[(int32)Slot].Group; }
bool CanBeEmpty(EAppearanceSlot Slot) { return Slots[(int32)Slot].bCanBeEmpty; }
bool CanChangeColor(EAppearanceSlot Slot) { return Slots[(int32)Slot].bCanChangeColor; }

int32 GetTotalPartCount()
{
	int32 Total = 0;
	for (const FSlotInfo& Info : Slots) { Total += Info.Count; }
	return Total;
}

bool IsCatalogueLoaded() { return GetTotalPartCount() > 0; }

} // namespace XWAppearance
