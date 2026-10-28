// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Entity/EntityHandles.h"

class FXWWorld;
struct FExperienceDef;

/**
 * ============================================================================
 * 角色档案（第一版落地 L8b-6，用户定补充 4、N8 档案甲、题 4 乙；方案 Plans/方案草稿/L8b-大模型.md 第七节）
 * ============================================================================
 *
 * 每个人一生的大事记成一条条话（经历的新一段、`DossierEvents.csv` 列的世界事件：成婚、结仇、被俘、抗旨……两个人的事两边都记），
 * 进存档；发给大模型时按 Generative Agents 的三项挑几条：相关（嵌入向量的余弦 × `RelevanceWeight`）+ 重要（表里的 × `ImportanceWeight`）
 * + 最近（每回合 × `RecencyDecay` 衰减，× `RecencyWeight`）。向量由大模型调度用嵌入模型算（本地 `/embeddings`），算不出就空着，只看重要与最近。
 * 只给大模型看，不影响规则；每局可导出（开发命令 `XW.Dossier export`）。
 * ============================================================================
 */

struct FDossierParams
{
	/** 每人最多留几条：满了丢分最低的（重要 × 最近） */
	int32 MaxEntries = 30;
	/** 发给模型时挑几条 */
	int32 Shown = 5;
	float RelevanceWeight = 3.0f;
	float ImportanceWeight = 2.0f;
	float RecencyWeight = 0.5f;
	float RecencyDecay = 0.99f;
	/** 表里没写的事（经历）多重要 */
	float DefaultImportance = 0.4f;
};

struct FDossierEntry
{
	int32 Turn = 0;
	FName Kind;
	FString Text;
	float Importance = 0.0f;
	/** 嵌入向量（空 = 还没算） */
	TArray<float> Vector;

	friend FArchive& operator<<(FArchive& Ar, FDossierEntry& E) { Ar << E.Turn << E.Kind << E.Text << E.Importance << E.Vector; return Ar; }
};

struct FWorldDossiers
{
	TMap<FPersonHandle, TArray<FDossierEntry>> ByPerson;
};

namespace XWDossier
{
	/** 记一条（满了丢分最低的） */
	XWCORE_API void Add(FXWWorld& World, FPersonHandle Person, FName Kind, const FString& Text, float Importance);
	/** 经历记了新的一段（经历账本叫）：也进档案 */
	XWCORE_API void OnExperience(FXWWorld& World, FPersonHandle Person, const FExperienceDef& Def, FPersonHandle Other, FCityHandle City);
	/** 算好的向量填回去（大模型调度叫；那一条已经不是 Text 了就不填） */
	XWCORE_API void SetVector(FXWWorld& World, FPersonHandle Person, int32 Index, const FString& Text, const TArray<float>& Vector);
	/** 还没算向量的条目（最多 Max 条，按人、条目的先后）：OutPeople[i] 的第 OutIndices[i] 条 */
	XWCORE_API void GetUnembedded(const FXWWorld& World, int32 Max, TArray<FPersonHandle>& OutPeople, TArray<int32>& OutIndices, TArray<FString>& OutTexts);
	/** 挑给模型看的几条（Query 空 = 只看重要与最近），按分从高到低 */
	XWCORE_API void Select(const FXWWorld& World, FPersonHandle Person, const TArray<float>& Query, TArray<const FDossierEntry*>& Out);
	/** 全部档案写成 JSON（导出） */
	XWCORE_API FString ExportJson(const FXWWorld& World);
}
