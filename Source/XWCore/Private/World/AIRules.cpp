// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/AIRules.h"

#include "Core/XWData.h"
#include "Entity/CivilizationTypes.h"
#include "Misc/DefaultValueHelper.h"
#include "Entity/DistrictTypes.h"
#include "Progress/ProgressTypes.h"
#include "World/Creeds.h"
#include "World/YieldTypes.h"

namespace XWAIRules
{

namespace
{
	const TCHAR* File = TEXT("AIRules.csv");

	/** 类别 → 键 → 值 */
	TMap<FString, TMap<FName, float>>& Storage() { static TMap<FString, TMap<FName, float>> Table; return Table; }
	bool& Loaded() { static bool b = false; return b; }

	const TCHAR* const Kinds[] = { TEXT("研究解锁"), TEXT("研究加分"), TEXT("产出权重"), TEXT("排产区域"), TEXT("信条方向"), TEXT("阈值") };
	const TCHAR* const Thresholds[] = { TEXT("议和厌战线"), TEXT("代表团留钱"), TEXT("修复分"), TEXT("构筑神迹分"), TEXT("住房紧张权重"),
		TEXT("住房宽松权重"), TEXT("城墙加分"), TEXT("项目留钱倍数"), TEXT("买地留钱"), TEXT("买地最低分"), TEXT("资源加分"), TEXT("杀光上限比例"),
		TEXT("外派人口比"), TEXT("城里至少留"), TEXT("遇敌回撤距离"), TEXT("建改良最低收益"), TEXT("在耕加成"), TEXT("每城工匠上限"), TEXT("工作最多等"),
		TEXT("开拓最少人口"), TEXT("开拓最远距离"), TEXT("建城距离折扣"), TEXT("建城最低分"), TEXT("同时开拓上限"), TEXT("当专家最低净收益"),
		TEXT("同时探查上限"), TEXT("探查最远距离"), TEXT("秘藏神谕存量上限"), TEXT("丘陵探查最低神性"),
		TEXT("同时传教上限"), TEXT("传教最远距离"),
		TEXT("同时闯关队数"), TEXT("闯神迹最远距离"), TEXT("闯关最低成功率"), TEXT("闯关连败上限"), TEXT("装备存量上限"),
		TEXT("出征人数一档"), TEXT("出征人数二档"), TEXT("出征人数三档"), TEXT("敌群范围"),
		TEXT("同时救助上限"), TEXT("救助最远距离"),
		TEXT("同时出征队数"), TEXT("出征最远距离"), TEXT("城边怪范围"), TEXT("出征最多回合"), TEXT("出征集合距离"), TEXT("远征巢母守墓者"),
		TEXT("心理活动字数"), TEXT("候选格子上限"), TEXT("方针最多几条"), TEXT("每城精英数"), TEXT("精英每种候选数"), TEXT("每人记几条"), TEXT("大事记几条"), TEXT("记忆截几个字"), TEXT("剧情路线最多几条"), TEXT("祈愿留钱倍数") };

	void Load(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Kind"), TEXT("Key"), TEXT("Value") };
		TMap<FString, TMap<FName, float>> Out;
		FXWCsvTable T;
		XWData::LoadCsv(File, Required, T, OutErrors);
		const int32 KindCol = T.FindColumn(TEXT("Kind"));
		const int32 KeyCol = T.FindColumn(TEXT("Key"));
		const int32 ValueCol = T.FindColumn(TEXT("Value"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			const FString Kind = T.Get(Row, KindCol);
			const FString Key = T.Get(Row, KeyCol);
			float Value = 0.0f;
			if (!XWData::ParseFloat(T, Row, ValueCol, Value, OutErrors)) { continue; }
			bool bKnownKind = false;
			for (const TCHAR* K : Kinds) { if (Kind == K) { bKnownKind = true; } }
			if (!bKnownKind) { OutErrors.Add(T.Where(Row, TEXT("Kind")) + TEXT(" 不认识的类别：") + Kind); continue; }
			if (Kind == TEXT("研究解锁"))
			{
				bool bType = false;
				for (int32 U = 0; U < (int32)EUnlockType::Num; ++U) { if (Key == GetUnlockTypeName((EUnlockType)U)) { bType = true; } }
				if (!bType) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" 不是解锁种类的中文名：") + Key); continue; }
			}
			if (Kind == TEXT("产出权重"))
			{
				bool bYield = false;
				for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y) { if (Key == GetYieldName((EYieldType)Y)) { bYield = true; } }
				if (!bYield) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" 不是产出的中文名：") + Key); continue; }
			}
			if (Kind == TEXT("排产区域"))
			{
				bool bDistrict = false;
				for (int32 D = 0; D < (int32)EDistrictType::Num; ++D) { if (Key == GetDistrictTypeId((EDistrictType)D)) { bDistrict = true; } }
				if (!bDistrict) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" 不是区域 Id：") + Key); continue; }
			}
			if (Kind == TEXT("信条方向"))
			{
				bool bDirection = false;
				for (int32 D = 0; D < (int32)ECreedDirection::Num; ++D) { if (Key == GetCreedDirectionName((ECreedDirection)D)) { bDirection = true; } }
				if (!bDirection) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" 不是信条方向（产出 / 城市 / 信仰）：") + Key); continue; }
			}
			if (Key.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" 是空的")); continue; }
			TMap<FName, float>& Section = Out.FindOrAdd(Kind);
			if (Section.Contains(FName(*Key))) { OutErrors.Add(T.Where(Row, TEXT("Key")) + TEXT(" 重复：") + Key); continue; }
			Section.Add(FName(*Key), Value);
		}
		for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y)   // 产出权重七项一行不能少（市民分配、扩边、城主都靠它，H-20）
		{
			const TMap<FName, float>* Section = Out.Find(TEXT("产出权重"));
			if (!Section || !Section->Contains(FName(GetYieldName((EYieldType)Y)))) { OutErrors.Add(FString::Printf(TEXT("%s 缺产出权重「%s」"), File, GetYieldName((EYieldType)Y))); }
		}
		for (const TCHAR* Key : Thresholds)
		{
			const TMap<FName, float>* Section = Out.Find(TEXT("阈值"));
			if (!Section || !Section->Contains(FName(Key))) { OutErrors.Add(FString::Printf(TEXT("%s 缺阈值「%s」"), File, Key)); }
		}
		Storage() = MoveTemp(Out);
		Loaded() = true;
	}

	FXWDataTableRegistrar GTable(TEXT("AIRules"), [](TArray<FString>& OutErrors) { Load(OutErrors); });

	const TMap<FString, TMap<FName, float>>& Get()
	{
		if (!Loaded())
		{
			TArray<FString> Errors;
			Load(Errors);
			XWData::LogErrors(TEXT("AIRules"), Errors);
		}
		return Storage();
	}

	// ---- 方针表（AI/Directions.csv，g5d） ----

	const TCHAR* DirectionFile = TEXT("AI/Directions.csv");

	TArray<FDirectionDef>& DirectionStorage() { static TArray<FDirectionDef> Table; return Table; }
	bool& DirectionsLoaded() { static bool b = false; return b; }

	/** 「产出权重 食物 ×1.3」→ 一项调整；不对返回 false 并写原因 */
	bool ParseAdjust(const FString& Text, FDirectionAdjust& Out, FString& OutWhy)
	{
		TArray<FString> Parts;
		Text.ParseIntoArrayWS(Parts);
		if (Parts.Num() != 3) { OutWhy = TEXT("要写成「类别 键 ×系数」或「阈值 键 +数」，三段用空格隔开"); return false; }
		Out.Kind = Parts[0];
		Out.Key = FName(*Parts[1]);
		FString Number = Parts[2];
		if (Number.StartsWith(TEXT("×")) || Number.StartsWith(TEXT("*"))) { Out.bMultiply = true; Number.RightChopInline(1); }
		else if (Number.StartsWith(TEXT("+"))) { Out.bMultiply = false; Number.RightChopInline(1); }
		else if (Number.StartsWith(TEXT("-"))) { Out.bMultiply = false; }
		else { OutWhy = TEXT("第三段要以 × / + / - 开头"); return false; }
		if (!FDefaultValueHelper::ParseFloat(Number, Out.Value)) { OutWhy = TEXT("不是数：") + Parts[2]; return false; }

		bool bKnownKind = false;
		for (const TCHAR* K : Kinds) { if (Out.Kind == K) { bKnownKind = true; } }
		if (!bKnownKind) { OutWhy = TEXT("不认识的类别：") + Out.Kind; return false; }
		if (Out.Kind == TEXT("阈值") && !GetDirectionThresholds().Contains(Parts[1]))
		{
			OutWhy = TEXT("这个阈值不能被方针调：") + Parts[1] + TEXT("（能调的：") + FString::Join(GetDirectionThresholds(), TEXT(" / ")) + TEXT("）");
			return false;
		}
		const TMap<FName, float>* Section = Get().Find(Out.Kind);
		if (!Section || !Section->Contains(Out.Key)) { OutWhy = FString::Printf(TEXT("AIRules.csv 里没有「%s」「%s」"), *Out.Kind, *Parts[1]); return false; }
		return true;
	}

	void LoadDirections(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Name"), TEXT("Note"), TEXT("Adjust") };
		TArray<FDirectionDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(DirectionFile, Required, T, OutErrors);
		const int32 IdCol = T.FindColumn(TEXT("Id"));
		const int32 NameCol = T.FindColumn(TEXT("Name"));
		const int32 NoteCol = T.FindColumn(TEXT("Note"));
		const int32 AdjustCol = T.FindColumn(TEXT("Adjust"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FDirectionDef Def;
			Def.Id = FName(*T.Get(Row, IdCol).TrimStartAndEnd());
			Def.Name = T.Get(Row, NameCol).TrimStartAndEnd();
			Def.Note = T.Get(Row, NoteCol);
			if (Def.Id.IsNone() || Def.Name.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" Id、Name 不能空")); continue; }
			if (Out.ContainsByPredicate([&Def](const FDirectionDef& X) { return X.Id == Def.Id; })) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" 重复：") + Def.Id.ToString()); continue; }
			TArray<FString> Items;
			XWData::SplitList(T.Get(Row, AdjustCol), Items);
			bool bOk = Items.Num() > 0;
			if (!bOk) { OutErrors.Add(T.Where(Row, TEXT("Adjust")) + TEXT(" 至少写一项")); }
			for (const FString& Item : Items)
			{
				FDirectionAdjust A;
				FString Why;
				if (!ParseAdjust(Item, A, Why)) { OutErrors.Add(T.Where(Row, TEXT("Adjust")) + TEXT(" 「") + Item + TEXT("」") + Why); bOk = false; continue; }
				Def.Adjusts.Add(A);
			}
			if (!bOk) { continue; }
			Def.AdjustText = FString::Join(Items, TEXT("、"));
			Out.Add(MoveTemp(Def));
		}
		DirectionStorage() = MoveTemp(Out);
		DirectionsLoaded() = true;
	}

	FXWDataTableRegistrar GDirectionTable(TEXT("AIDirections"), [](TArray<FString>& OutErrors) { LoadDirections(OutErrors); });

	/** 按文明的方针调一个值：没定方针、或方针里没有这一项，原样返回（长跑不开大模型时一个字都不变） */
	float Adjust(const TCHAR* Kind, FName Key, float Base, const FCivilization* Civ)
	{
		if (!Civ || Civ->Directions.Num() == 0) { return Base; }
		float Mul = 1.0f, Add = 0.0f;
		bool bAny = false;
		for (FName Id : Civ->Directions)
		{
			const FDirectionDef* Def = FindDirection(Id);
			if (!Def) { continue; }
			for (const FDirectionAdjust& A : Def->Adjusts)
			{
				if (A.Key != Key || A.Kind != Kind) { continue; }
				bAny = true;
				if (A.bMultiply) { Mul *= A.Value; } else { Add += A.Value; }
			}
		}
		return bAny ? Base * Mul + Add : Base;
	}
}

float GetWeight(const TCHAR* Kind, FName Key, float Default, const FCivilization* Civ)
{
	const TMap<FName, float>* Section = Get().Find(Kind);
	const float* Value = Section ? Section->Find(Key) : nullptr;
	return Adjust(Kind, Key, Value ? *Value : Default, Civ);
}

float WeightedYield(const FYields& Yields, const FCivilization* Civ)
{
	float V = 0.0f;
	for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y) { V += Yields.Get((EYieldType)Y) * GetWeight(TEXT("产出权重"), FName(GetYieldName((EYieldType)Y)), 0.0f, Civ); }
	return V;
}

float GetThreshold(const TCHAR* Key, const FCivilization* Civ)
{
	return GetWeight(TEXT("阈值"), FName(Key), 0.0f, Civ);   // 缺了加载时已报错
}

const TArray<FDirectionDef>& GetDirections()
{
	if (!DirectionsLoaded())
	{
		TArray<FString> Errors;
		LoadDirections(Errors);
		XWData::LogErrors(TEXT("AIDirections"), Errors);
	}
	return DirectionStorage();
}

const FDirectionDef* FindDirection(FName Id)
{
	return GetDirections().FindByPredicate([Id](const FDirectionDef& D) { return D.Id == Id; });
}

namespace
{
	// ---- 交战姿态表（AI/Tactics.csv，g6a） ----

	const TCHAR* TacticFile = TEXT("AI/Tactics.csv");

	TArray<FTacticDef>& TacticStorage() { static TArray<FTacticDef> Table; return Table; }
	bool& TacticsLoaded() { static bool b = false; return b; }

	void LoadTactics(TArray<FString>& OutErrors)
	{
		static const TArray<FString> Required = { TEXT("Id"), TEXT("Name"), TEXT("Note"), TEXT("Fight"), TEXT("Retreat"), TEXT("CityRange") };
		TArray<FTacticDef> Out;
		FXWCsvTable T;
		XWData::LoadCsv(TacticFile, Required, T, OutErrors);
		const int32 IdCol = T.FindColumn(TEXT("Id"));
		const int32 NameCol = T.FindColumn(TEXT("Name"));
		const int32 NoteCol = T.FindColumn(TEXT("Note"));
		const int32 FightCol = T.FindColumn(TEXT("Fight"));
		const int32 RetreatCol = T.FindColumn(TEXT("Retreat"));
		const int32 RangeCol = T.FindColumn(TEXT("CityRange"));
		for (int32 Row = 0; Row < T.Rows.Num(); ++Row)
		{
			FTacticDef Def;
			Def.Id = FName(*T.Get(Row, IdCol).TrimStartAndEnd());
			Def.Name = T.Get(Row, NameCol).TrimStartAndEnd();
			Def.Note = T.Get(Row, NoteCol);
			if (Def.Id.IsNone() || Def.Name.IsEmpty()) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" Id、Name 不能空")); continue; }
			if (Out.ContainsByPredicate([&Def](const FTacticDef& X) { return X.Id == Def.Id; })) { OutErrors.Add(T.Where(Row, TEXT("Id")) + TEXT(" 重复：") + Def.Id.ToString()); continue; }
			const FString Fight = T.Get(Row, FightCol).TrimStartAndEnd();
			if (Fight == TEXT("打")) { Def.bFight = true; }
			else if (Fight == TEXT("不打")) { Def.bFight = false; }
			else { OutErrors.Add(T.Where(Row, TEXT("Fight")) + TEXT(" 要填 打 / 不打：") + Fight); continue; }
			const FString Retreat = T.Get(Row, RetreatCol).TrimStartAndEnd();
			if (Retreat == TEXT("规则")) { Def.Retreat = ETacticRetreat::Rule; }
			else if (Retreat == TEXT("不撤")) { Def.Retreat = ETacticRetreat::Never; }
			else if (Retreat == TEXT("撤")) { Def.Retreat = ETacticRetreat::Always; }
			else { OutErrors.Add(T.Where(Row, TEXT("Retreat")) + TEXT(" 要填 规则 / 不撤 / 撤：") + Retreat); continue; }
			if (!T.Get(Row, RangeCol).TrimStartAndEnd().IsEmpty() && !XWData::ParseInt(T, Row, RangeCol, Def.CityRange, OutErrors)) { continue; }
			Out.Add(MoveTemp(Def));
		}
		if (!Out.ContainsByPredicate([](const FTacticDef& D) { return D.Id == FName(TEXT("Rule")); })) { OutErrors.Add(FString::Printf(TEXT("%s 缺「Rule」（照规则）那一行：只选了集火目标时按它打"), TacticFile)); }
		TacticStorage() = MoveTemp(Out);
		TacticsLoaded() = true;
	}

	FXWDataTableRegistrar GTacticTable(TEXT("AITactics"), [](TArray<FString>& OutErrors) { LoadTactics(OutErrors); });
}

const TArray<FTacticDef>& GetTactics()
{
	if (!TacticsLoaded())
	{
		TArray<FString> Errors;
		LoadTactics(Errors);
		XWData::LogErrors(TEXT("AITactics"), Errors);
	}
	return TacticStorage();
}

const FTacticDef* FindTactic(FName Id)
{
	return GetTactics().FindByPredicate([Id](const FTacticDef& D) { return D.Id == Id; });
}

const TArray<FString>& GetDirectionThresholds()
{
	// 调用点传了文明的那几条（Rules.cpp）；要加先去调用点传文明
	static const TArray<FString> Keys = { TEXT("开拓最少人口"), TEXT("同时开拓上限"), TEXT("同时传教上限"), TEXT("买地留钱"),
		TEXT("同时出征队数"), TEXT("装备存量上限"), TEXT("城墙加分") };
	return Keys;
}

} // namespace XWAIRules
