// Copyright Epic Games, Inc. All Rights Reserved.

#include "World/AIRules.h"

#include "Core/XWData.h"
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
		TEXT("心理活动字数"), TEXT("候选格子上限") };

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
}

float GetWeight(const TCHAR* Kind, FName Key, float Default)
{
	const TMap<FName, float>* Section = Get().Find(Kind);
	const float* Value = Section ? Section->Find(Key) : nullptr;
	return Value ? *Value : Default;
}

float WeightedYield(const FYields& Yields)
{
	float V = 0.0f;
	for (int32 Y = 0; Y < (int32)EYieldType::Num; ++Y) { V += Yields.Get((EYieldType)Y) * GetWeight(TEXT("产出权重"), FName(GetYieldName((EYieldType)Y)), 0.0f); }
	return V;
}

float GetThreshold(const TCHAR* Key)
{
	return GetWeight(TEXT("阈值"), FName(Key), 0.0f);   // 缺了加载时已报错
}

} // namespace XWAIRules
