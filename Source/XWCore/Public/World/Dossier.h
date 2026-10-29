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
 * 进存档；发给大模型时按两项挑几条：重要（表里的 × `ImportanceWeight`）+ 最近（每回合 × `RecencyDecay` 衰减，× `RecencyWeight`）。
 * 原来还有一项「与这次问的事相关」（嵌入向量的余弦），2026-10-29 用户定连同本地模型一起去掉。
 * 只给大模型看，不影响规则；每局可导出（开发命令 `XW.Dossier export`）。
 * ============================================================================
 */

struct FDossierParams
{
	/** 每人最多留几条：满了丢分最低的（重要 × 最近） */
	int32 MaxEntries = 30;
	/** 发给模型时挑几条 */
	int32 Shown = 5;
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
	/** 保留：嵌入向量，2026-10-29 起不再算、一直空着；删不删（存档 167 → 168）等用户定 */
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
	/** 挑给模型看的几条（重要与最近），按分从高到低 */
	XWCORE_API void Select(const FXWWorld& World, FPersonHandle Person, TArray<const FDossierEntry*>& Out);
	/** 全部档案写成 JSON（导出） */
	XWCORE_API FString ExportJson(const FXWWorld& World);
}
