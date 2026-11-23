// Copyright Epic Games, Inc. All Rights Reserved.

#include "Entity/PersonTemplate.h"

#include "Core/XWData.h"

#include "Entity/NameTable.h"
#include "Entity/PersonFactory.h"
#include "Entity/PersonTypes.h"

bool FPersonTemplate::Validate(FString& OutWhy) const
{
	FString Why;

	if (!ReasonCapacity.Validate(Why))
	{
		OutWhy = FString::Printf(TEXT("template %s reason capacity distribution: %s"),
			*Id.ToString(), *Why);
		return false;
	}

	if (!AttributeGrowth.Validate(Why))
	{
		OutWhy = FString::Printf(TEXT("template %s attribute growth distribution: %s"),
			*Id.ToString(), *Why);
		return false;
	}

	if (AttributeBase <= 0.0f)
	{
		OutWhy = FString::Printf(
			TEXT("template %s attribute base is %.2f; must be positive or everyone starts at 0"),
			*Id.ToString(), AttributeBase);
		return false;
	}

	for (int32 G = 0; G < static_cast<int32>(EGender::Num); ++G)
	{
		if (!Height[G].Validate(Why))
		{
			OutWhy = FString::Printf(TEXT("template %s height distribution (%s): %s"),
				*Id.ToString(), GetGenderName(static_cast<EGender>(G)), *Why);
			return false;
		}
		if (!Bmi[G].Validate(Why))
		{
			OutWhy = FString::Printf(TEXT("template %s bmi distribution (%s): %s"),
				*Id.ToString(), GetGenderName(static_cast<EGender>(G)), *Why);
			return false;
		}
	}

	if (FemaleRatio < 0.0f || FemaleRatio > 1.0f)
	{
		OutWhy = FString::Printf(
			TEXT("template %s female ratio is %.2f; must be in [0, 1]"),
			*Id.ToString(), FemaleRatio);
		return false;
	}

	if (MortalMovement <= 0.0f)
	{
		OutWhy = FString::Printf(
			TEXT("template %s mortal movement is %.2f; must be positive or nobody can move"),
			*Id.ToString(), MortalMovement);
		return false;
	}

	if (MortalDivinityMin < 0 || MortalDivinityMin > MortalDivinityMax)
	{
		OutWhy = FString::Printf(
			TEXT("template %s birth divinity range is %d ~ %d; min must be >= 0 and <= max"),
			*Id.ToString(), MortalDivinityMin, MortalDivinityMax);
		return false;
	}

	OutWhy.Reset();
	return true;
}


namespace XWPersonTemplates
{

// ============================================================================
// 默认模板的数值说明（数值本身在 `Content/XW/Data/PersonTemplates.json`）
// ============================================================================
// --- 理性容量 ---
//
//   普通人那档上探到 1000、集中在 300 ~ 600；1000 ~ 2000 占 4%，2000 ~ 2800 占 1%。
//
//   普通人那档用**截断正态**而不是幂偏斜：
//      「集中在 300~600」要的是"中间厚两头薄"，
//      而幂偏斜只会把人堆到区间的下端 —— 它做不出"集中"，只能做"塌陷"。
//
//   中心 450 / 标准差 120 算出来的实际分布：
//   ```
//   300 ~  600   约 84% 的人
//   600 ~ 1000   约 11%
//   1000 ~ 2000  4%
//   2000 ~ 2800  1%
//   中位数 ≈ 450
//   ```
//   想更集中就调小标准差，两个旋钮互不干扰。
// --- 四维成长 ---
//
//   基准值 10，成长区间 0.1 ~ 3.5；2 以上占 30%，3.0 以上很罕见。
//
//   「中位 1.0」与「2 以上 30%」放在一起会让 1~2 这段比 2~3 还稀
//      —— 密度在中间凹一个坑。以「2 以上 30%」为准，
//      于是中位随之落到约 **1.2**，而 1~2 与 2~3 两段的密度基本持平。
//
//   ```
//   0.1 ~ 1.0   45%
//   1.0 ~ 2.0   25%
//   2.0 ~ 3.0   27%   合起来正好 30%
//   3.0 ~ 3.5    3%   罕见
//   ```
// 初始值 = 10 × 成长 → 落在 1 ~ 35
// --- 身体 ---
//
//   性别 1 : 1；身高 150~200cm、集中在 165~180，性别影响身高与体重的分布。
//
//   “150~200、集中 165~180”是**全体人口**的描述，
//      而分布是按性别各一套 —— 所以两套合起来才要落在那个区间。
//   男 176±7（158~200）・女 166±6（150~188），1:1 合成之后：
//      中位约 171，约 **68%** 落在 165~180。想更集中就调小标准差。
//   体重从身高推：BMI 按性别各一套，体重 = BMI × 身高（米）²。

namespace
{
	const TCHAR* TemplateFile = TEXT("PersonTemplates.json");

	FPersonTemplate& DefaultStorage() { static FPersonTemplate T; return T; }
	/** 全部模板（Id → 模板） */
	TMap<FName, FPersonTemplate>& AllStorage() { static TMap<FName, FPersonTemplate> M; return M; }
	bool& TemplatesLoaded() { static bool b = false; return b; }

	/** 一个分布：若干档 {min, max, weight, shape(均匀 / 正态 / 偏低), center, deviation, skew} */
	void ParseBands(const TArray<TSharedPtr<FJsonValue>>& List, const FString& Where, FRollDistribution& Out, TArray<FString>& OutErrors)
	{
		Out.Bands.Reset();
		for (int32 Index = 0; Index < List.Num(); ++Index)
		{
			const TSharedPtr<FJsonObject>* BO = nullptr;
			if (!List[Index]->TryGetObject(BO)) { OutErrors.Add(FString::Printf(TEXT("%s band %d is not an object"), *Where, Index + 1)); continue; }
			const FJsonObject& O = **BO;
			FRollBand Band;
			double Number = 0.0;
			if (O.TryGetNumberField(TEXT("min"), Number)) { Band.Min = static_cast<float>(Number); } else { OutErrors.Add(FString::Printf(TEXT("%s band %d missing min"), *Where, Index + 1)); }
			if (O.TryGetNumberField(TEXT("max"), Number)) { Band.Max = static_cast<float>(Number); } else { OutErrors.Add(FString::Printf(TEXT("%s band %d missing max"), *Where, Index + 1)); }
			if (O.TryGetNumberField(TEXT("weight"), Number)) { Band.Weight = static_cast<float>(Number); } else { OutErrors.Add(FString::Printf(TEXT("%s band %d missing weight"), *Where, Index + 1)); }
			FString Shape;
			O.TryGetStringField(TEXT("shape"), Shape);
			if (!XWData::FindEnumByName(Shape, &GetRollShapeId, Band.Shape))
			{
				OutErrors.Add(FString::Printf(TEXT("%s band %d shape must be Uniform / Normal / PowerLow, got \"%s\""), *Where, Index + 1, *Shape));
			}
			if (Band.Shape == ERollShape::Normal)
			{
				if (O.TryGetNumberField(TEXT("center"), Number)) { Band.Center = static_cast<float>(Number); } else { OutErrors.Add(FString::Printf(TEXT("%s band %d is Normal but missing center"), *Where, Index + 1)); }
				if (O.TryGetNumberField(TEXT("deviation"), Number)) { Band.Deviation = static_cast<float>(Number); } else { OutErrors.Add(FString::Printf(TEXT("%s band %d is Normal but missing deviation"), *Where, Index + 1)); }
			}
			if (Band.Shape == ERollShape::PowerLow)
			{
				if (O.TryGetNumberField(TEXT("skew"), Number)) { Band.Skew = static_cast<float>(Number); } else { OutErrors.Add(FString::Printf(TEXT("%s band %d is PowerLow but missing skew"), *Where, Index + 1)); }
			}
			Out.Bands.Add(Band);
		}
	}

	void ParseDistribution(const FJsonObject& O, const TCHAR* Field, const FString& Where, FRollDistribution& Out, TArray<FString>& OutErrors)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!O.TryGetArrayField(Field, List)) { OutErrors.Add(FString::Printf(TEXT("%s missing %s"), *Where, Field)); return; }
		ParseBands(*List, FString::Printf(TEXT("%s %s"), *Where, Field), Out, OutErrors);
	}

	/** height / bmi：按性别各一套，键是性别的英文 Id */
	void ParseByGender(const FJsonObject& O, const TCHAR* Field, const FString& Where, FRollDistribution (&Out)[static_cast<int32>(EGender::Num)], TArray<FString>& OutErrors)
	{
		const TSharedPtr<FJsonObject>* GO = nullptr;
		if (!O.TryGetObjectField(Field, GO)) { OutErrors.Add(FString::Printf(TEXT("%s missing %s"), *Where, Field)); return; }
		for (int32 G = 0; G < static_cast<int32>(EGender::Num); ++G)
		{
			ParseDistribution(**GO, GetGenderId(static_cast<EGender>(G)), FString::Printf(TEXT("%s %s"), *Where, Field), Out[G], OutErrors);
		}
	}

	/** 读 `PersonTemplates.json` */
	void LoadTemplates(TArray<FString>& OutErrors)
	{
		FPersonTemplate Default;
		bool bFoundDefault = false;
		TMap<FName, FPersonTemplate> All;
		TSharedPtr<FJsonObject> Root;
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (XWData::LoadJson(TemplateFile, Root, OutErrors) && Root->TryGetArrayField(TEXT("templates"), List))
		{
			for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				const TSharedPtr<FJsonObject>* TO = nullptr;
				if (!Value->TryGetObject(TO)) { continue; }
				const FJsonObject& O = **TO;
				FPersonTemplate T;
				FString Id;
				O.TryGetStringField(TEXT("id"), Id);
				T.Id = FName(*Id);
				const FString Where = FString::Printf(TEXT("%s template \"%s\""), TemplateFile, *Id);
				const int32 Before = OutErrors.Num();

				ParseDistribution(O, TEXT("reasonCapacity"), Where, T.ReasonCapacity, OutErrors);
				ParseDistribution(O, TEXT("attributeGrowth"), Where, T.AttributeGrowth, OutErrors);
				double Number = 0.0;
				auto Required = [&](const TCHAR* Field) -> double
				{
					if (O.TryGetNumberField(Field, Number)) { return Number; }
					OutErrors.Add(FString::Printf(TEXT("%s missing %s"), *Where, Field));
					return 0.0;
				};
				T.AttributeBase = static_cast<float>(Required(TEXT("attributeBase")));
				T.MortalMovement = static_cast<float>(Required(TEXT("mortalMovement")));
				T.FemaleRatio = static_cast<float>(Required(TEXT("femaleRatio")));
				T.BirthAge = static_cast<int32>(Required(TEXT("birthAge")));
				ParseByGender(O, TEXT("height"), Where, T.Height, OutErrors);
				ParseByGender(O, TEXT("bmi"), Where, T.Bmi, OutErrors);
				const TSharedPtr<FJsonObject>* DO = nullptr;
				if (O.TryGetObjectField(TEXT("mortalDivinity"), DO)
					&& (*DO)->TryGetNumberField(TEXT("min"), T.MortalDivinityMin)
					&& (*DO)->TryGetNumberField(TEXT("max"), T.MortalDivinityMax))
				{
				}
				else
				{
					OutErrors.Add(Where + TEXT(" mortalDivinity must be written as {\"min\": 1, \"max\": 99}"));
				}

				FString Why;
				if (OutErrors.Num() == Before && !T.Validate(Why)) { OutErrors.Add(FString::Printf(TEXT("%s: %s"), TemplateFile, *Why)); }
				if (All.Contains(T.Id)) { OutErrors.Add(FString::Printf(TEXT("%s duplicate template Id: %s"), TemplateFile, *Id)); }
				All.Add(T.Id, T);
				if (T.Id == TEXT("Default")) { Default = T; bFoundDefault = true; }
			}
		}
		else if (Root.IsValid())
		{
			OutErrors.Add(FString::Printf(TEXT("%s missing templates array"), TemplateFile));
		}
		if (!bFoundDefault) { OutErrors.Add(FString::Printf(TEXT("%s has no template with id Default"), TemplateFile)); }

		DefaultStorage() = MoveTemp(Default);
		AllStorage() = MoveTemp(All);
		TemplatesLoaded() = true;
	}

	FXWDataTableRegistrar GTemplateTable(TEXT("PersonTemplates"), [](TArray<FString>& OutErrors) { LoadTemplates(OutErrors); });
}

const FPersonTemplate& GetDefault()
{
	if (!TemplatesLoaded())
	{
		TArray<FString> Errors;
		LoadTemplates(Errors);
		XWData::LogErrors(TEXT("PersonTemplates"), Errors);
	}
	return DefaultStorage();
}


const FPersonTemplate* Find(FName Id)
{
	GetDefault();   // 没读过先读
	return AllStorage().Find(Id);
}

FPerson Roll(const FPersonTemplate& Template, FRandomStream& Stream)
{
	FPerson Person;

	// --- 身份 ---
	Person.Name = XWNames::Roll(Stream);

	// 出生必须是凡人 —— 没有第二种可能，所以不查模板
	Person.Rank = ESequenceRank::Mortal;
	Person.State = EPersonState::InCity;

	// 移动力显式铺上 —— 别靠 `FPerson` 的结构体默认值
	Person.MaxMovement = Template.MortalMovement;
	Person.MovementLeft = Person.MaxMovement;

	// --- 身体 ---
	//
	//   顺序要紧：**先定性别**，身高体重才知道该查哪一套分布。
	Person.Gender = (Stream.FRand() < Template.FemaleRatio)
		? EGender::Female : EGender::Male;

	// 年龄是**固定值不是抽样**（模板的 birthAge）；之后每年由 `XWAging::Tick` 长一岁。
	Person.Age = Template.BirthAge;

	const int32 G = static_cast<int32>(Person.Gender);
	Person.Height = Template.Height[G].Roll(Stream);
	const float HeightM = Person.Height / 100.0f;
	Person.Weight = FMath::RoundToFloat(Template.Bmi[G].Roll(Stream) * HeightM * HeightM);   // 体重从身高推

	// --- 人格：按人群比例抽十六型，再给八维（`XWPersonality::Roll`） ---
	Person.Personality = XWPersonFactory::RollPersonality(Stream);

	// --- 理性容量：容纳神性的盒子大小 ---
	//
	//    不是燃料上限。出生时定，死时整份交回（`XWReason::ReturnAllReason`）。
	Person.ReasonCapacity = Template.ReasonCapacity.Roll(Stream);

	// --- 四维：成长先滚，初始值由成长算出来 ---
	//
	//   顺序要紧：`InitFromGrowth` 读的是成长，先算初始值就全是 0。
	//   四维各滚一次，但共用同一个分布。
	for (int32 Index = 0; Index < static_cast<int32>(EAttribute::Num); ++Index)
	{
		Person.Attributes.Growth[Index] = Template.AttributeGrowth.Roll(Stream);
	}
	Person.Attributes.InitFromGrowth(Template.AttributeBase);

	// --- 出生带神性：模板 `mortalDivinity` 区间里均匀随机，在四维之后滚，四维的随机序不变 ---
	//
	//   当前神性就是兵力（战斗读它，不另存血量）。
	//   它不破守恒：**神性来自阿撒托斯，整个不守恒**；守恒的是理性，而这里一点理性都不动。
	Person.BoundReason = RollMortalDivinity(Stream);

	return Person;
}


float RollMortalDivinity(FRandomStream& Stream)
{
	const FPersonTemplate& T = GetDefault();
	return static_cast<float>(Stream.RandRange(T.MortalDivinityMin, T.MortalDivinityMax));
}


FPerson RollDefault(FRandomStream& Stream)
{
	return Roll(GetDefault(), Stream);
}

} // namespace XWPersonTemplates
