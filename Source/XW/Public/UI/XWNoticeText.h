// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * ============================================================================
 * ⭐⭐ 布告定义表（NB.0）—— **句子不写在代码里**
 * ============================================================================
 *
 * 【⚠️ 为什么要有它】
 *
 *   ⭐ 在它之前，游戏里每一句给玩家看的话都写死在 C++ 里
 *      （`ShowToast()` 的十几处，以及当时编年史那 11 条）——
 *      ⚠️⚠️ 改一个字就要重编译，写文案的人碰不到。
 *
 *   ⭐⭐ 现在它们在 `Content/XW/Text/Notices.json` 里，
 *      改完敲 `XW.Text.Reload` 当场生效。
 *
 * 【⭐ 一条布告定义是五个字段】（2026-09-20 用户定，照通行骨架）
 *
 *   ⭐ 这个结构不是我们发明的 —— 文明 6 的「历史时刻」、Paradox 的 `events/*.txt`、
 *      RimWorld 的 `IncidentDef`、矮人要塞的 `announcements.txt` 都是这五块：
 *
 *     | 字段     | 管什么                                     |
 *     | -------- | ------------------------------------------ |
 *     | `When`   | ⭐ **触发点** —— 引擎在哪个时刻扫一遍      |
 *     | `Level`  | ⭐ **轻重** —— 弹窗 / 一行 / 只进日志      |
 *     | `Once`   | ⭐ **节流** —— 只弹一次                    |
 *     | `Title`  | 标题                                       |
 *     | `Body`   | 正文（`{Subject}` 这类占位符在这儿）       |
 *
 *   ⚠️⚠️ **触发点是数据不是代码** —— ⭐ 这是它与「在开局那里硬调一次 `ShowNotice()`」
 *      的根本区别：加一条布告**不需要改代码**。
 *
 * 【⏳ 现在还没有的三样】（都是往**同一张表加字段**，不推倒重来）
 *
 *   | ⏳ | 是什么                    | 状态 |
 *   | -- | ------------------------- | ---- |
 *   | ①  | `Condition` 条件表达式    | ⚠️ **撤下**（2026-09-21 用户：先不用做） |
 *   | ②  | `Options[]` 玩家选项 + 后果 | ⚠️ **撤下**（同上） |
 *   | ③  | `Image` / `Sound`         | 未排 |
 *
 *   ⚠️⚠️ 所以这张表目前只有「**节点**」没有「**条件**」：
 *      ⭐ `When` 能让它在某个时刻问一次，⚠️ 但「回合 ≥ 10 **且** 文明数 ≥ 3」写不出来。
 *
 * 【⚠️ 占位符用 `FChronicleEntry` 的字段名】
 *
 *   ⭐⭐ `{Subject}` `{Other}` `{Count}` `{Amount}` `{Turn}` —— 抄的是编年史的字段名，
 *      ⚠️⚠️ 编年史那 11 条句子 2026-09-21 已**整个删掉**（NB.3，用户会重做）——
 *      ⭐ 字段名仍然沿用，以后重做时不用再设计一次格式。
 *
 * 【位置】`Content/XW/Text/Notices.json`
 *   ⚠️ 不放 `Saved/` —— 那是玩家数据目录，⭐ 这是**作者写的内容**，随工程走。
 * ============================================================================
 */


/** ⭐ 一条布告有多重 —— ⚠️ 是表里的字段，不是代码里的分支（照矮人要塞 `announcements.txt`） */
enum class EXWNoticeLevel : uint8
{
	/** ⭐⭐ 屏幕正中模态卡片，压暗背景、要点确认 —— ⚠️ 打断玩家 */
	Modal = 0,

	/** ⭐ 屏幕上方一行，几秒后消失 —— 复用现成的 `ShowToast()` */
	Toast,

	/** ⚠️ 不弹，只进日志 —— ⭐ 流水账用这一档 */
	Silent,
};

XW_API const TCHAR* GetXWNoticeLevelName(EXWNoticeLevel Level);


/**
 * ⭐ 一条布告的定义 —— ⚠️ 从 JSON 读进来，运行期只读。
 */
struct FXWNoticeDef
{
	/** ⭐ 唯一键，例如 `Notice.Opening.Barrier` */
	FString Id;

	/**
	 * ⭐⭐ 触发点。⚠️ 认得的值：
	 *
	 *   `Manual`            ⭐ 默认 —— 只能代码 / 控制台手动弹
	 *   `Startup`           ⭐ 开局（NB.1 实现）
	 *   `TurnBegin`         ⏳ 每回合开始 —— ⚠️ **还没人扫它**
	 *   `Chronicle.<类别>`  ⏳ 某类编年史事实发生时 —— ⚠️⚠️ **还没人扫它**，
	 *                       ⭐ 而且编年史的句子已删，接它时要重写文案
	 *
	 * ⚠️ 表里写了本轮还没实现的触发点**不报错也不会弹** —— ⭐ 加载时会打一行 Log 提醒。
	 */
	FString When;

	EXWNoticeLevel Level = EXWNoticeLevel::Modal;

	/** ⭐ 只弹一次。⚠️ 「弹过没有」记在布告日志里（NB.2），跟着存档走 */
	bool bOnce = true;

	FText Title;
	FText Body;
};


/**
 * ⭐ 填进占位符的那几个值 —— ⚠️ 字段名与 `FChronicleEntry` 对齐（见文件头）。
 */
struct FXWNoticeArgs
{
	FString Subject;
	FString Other;
	int32   Count  = 0;
	float   Amount = 0.0f;
	int32   Turn   = 0;
};


/**
 * ⭐⭐ 布告定义表。⚠️ 进程内一份，第一次用的时候加载。
 */
class XW_API FXWNoticeText
{
public:
	/** ⚠️ 格式版本；不兼容的改动要 +1（表里的 `Version` 对不上就整份不要） */
	static constexpr int32 FormatVersion = 1;

	/** ⭐ 第一次调用时加载 */
	static FXWNoticeText& Get();

	static FString GetFilePath();

	/**
	 * ⭐⭐ 重读整张表 —— 控制台 `XW.Text.Reload` 用。
	 * @return 读到了、版本对、而且**一条校验错误都没有**才返回 true
	 */
	bool Reload();

	/** ⚠️ 加载出错时的人话说明；没出错就是空的 */
	const FString& GetLoadError() const { return LoadError; }

	int32 Num() const { return Defs.Num(); }

	/** ⚠️ 找不到返回 nullptr —— ⭐ 调用方要处理（写错 Id 是最常见的错） */
	const FXWNoticeDef* Find(const FString& Id) const;

	/** ⭐ 取某个触发点上的全部布告 —— ⚠️ 按**文件里的顺序**返回（确定性） */
	void FindByWhen(const FString& When, TArray<const FXWNoticeDef*>& Out) const;

	/**
	 * ⭐⭐ 取一串剧本 Id —— ⚠️ 表里 `Scripts` 那一段，例如 `Opening`。
	 * ⭐ 以后信仰、开局流程要加几段话，往数组里加行就行，不碰代码。
	 */
	const TArray<FString>& GetScript(const FString& Name) const;

	/** ⭐ 把 `{Subject}` 这类占位符换成实际值 */
	static FText Format(const FText& Template, const FXWNoticeArgs& Args);

private:
	bool LoadFromFile();

	/** ⚠️ 读文件 → 文本。⭐ UTF-8（带不带 BOM 都行）与 UTF-16 都认，见 .cpp 里的说明 */
	static bool ReadTextFile(const FString& Path, FString& OutText);

	TArray<FXWNoticeDef> Defs;
	TMap<FString, int32> IdToIndex;
	TMap<FString, TArray<FString>> Scripts;

	FString LoadError;
};
