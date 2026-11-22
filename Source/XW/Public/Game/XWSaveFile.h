// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Game/XWNoticeLog.h"
#include "Game/XWSessionSubsystem.h"

class FXWWorld;

/**
 * ============================================================================
 * 存档文件（MF.7）
 * ============================================================================
 *
 * 【布局】二进制，依次是：
 *
 *   uint32  Magic = 'XWSV'
 *   int32   FileVersion
 *   FString 摘要 JSON —— 名字（手动存档，MF.9）、回合、文明数、保存时间、游戏版本 +「开局配置」（光照 / 美术 / 地图参数）
 *           ⭐ 摘要加字段不用升文件版本：读的时候缺的字段取默认值
 *   ……      FXWWorld::SerializeState（自带世界状态版本与规则参数指纹）
 *
 *   ⭐ 摘要放在世界数据前面：MF.8 的存档列表只读摘要，不用把整个世界读出来。
 *      列表还会顺带读世界状态开头的版本号与规则指纹，提前判断能不能读。
 *
 * 【读档后 3D 地图的高度】生成上下文不在存档里 ——
 *    用摘要里的地图参数重新生成一遍（生成器是确定性的），只拿来画高度；
 *    地块本身以存档里的地图为准。
 *
 * 【位置】Saved/XW/Saves/<槽名>.xwsave —— 快速存档 Quick（F5）、自动存档 Auto_<回合>（MF.8，保留最新 N 个）、
 *         手动存档 Save_<保存时间>（MF.9；玩家起的名字写在摘要里，不进文件名，免得特殊字符和重名）
 * ============================================================================
 */
/** 存档能不能读（MF.8 列表用：不兼容的照样列出，但置灰并说明原因） */
enum class EXWSaveCompat : uint8
{
	Ok,
	/** 不是本游戏的存档，或文件头 / 摘要损坏 */
	Corrupt,
	/** 存档文件格式版本不符 */
	FileVersion,
	/** 世界状态版本不符（存哪些成员变了） */
	StateVersion,
	/** 规则参数结构变了（指纹不符） */
	RuleParams,
};

class FJsonObject;

struct XW_API FXWSaveSummary
{
	/** 玩家起的名字（手动存档）；空 = 按槽名显示 */
	FString Name;

	int32 Turn = 0;
	int32 CivilizationCount = 0;
	FDateTime SavedAt;
	FString GameVersion;

	/** 开局配置（种子、尺寸在 Config.MapGen 里） */
	FXWNewGameConfig Config;

	/** 这一局弹过的布告 Id（NB.2；第 152 问缩成集合）：放在摘要里，不升 `FileVersion`，缺字段 = 什么都没弹过 */
	TArray<FString> ShownNotices;

	/** 存档时正在写的指令日志文件名（`Saved/XW/CommandLogs/` 下）、那时它写到了第几行（AI g7 重放：从这一行往后读）。旧存档缺 = 空 */
	FString CommandLog;
	int32 CommandLogLines = 0;

	/** 剧情的表现层进度（玩家介入 A-3d）：新手指引开关、播过的「一局一次」剧情 */
	FXWStoryProgress Story;

	/** 存档时的年份、时代 Id、在不在临世里（C3 第 23 步：主菜单「继续」与存档行写「第 6 年 · 古典时代」）。旧存档缺 = 0 / 空 */
	int32 Year = 0;
	FString Era;
	bool bInCourt = false;

	// --- 以下不在文件里，读摘要时填 ---------------------------------------------------
	FString Path;
	/** 文件名去掉扩展名（Quick / Auto_0010 ……） */
	FString SlotName;
	EXWSaveCompat Compat = EXWSaveCompat::Corrupt;

	bool IsLoadable() const { return Compat == EXWSaveCompat::Ok; }
};

/**
 * 表现层要随存档存的东西（布告日志）由它在自己的 cpp 里登记读写：存档不回头调表现层。
 * 写的时候给的是这次要存的内容（`FXWSaveSummary` 里填好的那几项），读的时候写进读出来的摘要
 */
struct XW_API FXWSaveSectionRegistrar
{
	using FWrite = void (*)(const FXWSaveSummary& Content, FJsonObject& Root);
	using FRead = void (*)(const FJsonObject& Root, FXWSaveSummary& Out);
	FXWSaveSectionRegistrar(FWrite Write, FRead Read);
};

/**
 * 摘要里要从世界读、但读法归上层系统的几项（年份 `Year`、在不在临世里 `bInCourt`）：由上层（游戏流程）在自己的 cpp 里登记一个填法，
 * 存档不回头调御前日（代码规范落地 B6）。存的时候按登记先后调，填进一份空摘要再写进 JSON；没人登记时写默认值（0 / false）
 */
struct XW_API FXWSaveWorldInfoRegistrar
{
	using FFill = void (*)(const FXWWorld& World, FXWSaveSummary& Out);
	explicit FXWSaveWorldInfoRegistrar(FFill Fill);
};

namespace XWSaveFile
{
	inline constexpr uint32 Magic = 0x56535758;   // 'XWSV'（小端写入）
	inline constexpr int32 FileVersion = 1;

	XW_API FString GetSaveDirectory();
	XW_API FString GetSlotPath(const FString& SlotName);

	/** 快速存档的槽名 */
	inline const TCHAR* const QuickSlot = TEXT("Quick");

	/** 自动存档的槽名前缀：Auto_0010 */
	inline const TCHAR* const AutosavePrefix = TEXT("Auto_");
	XW_API FString GetAutosaveSlotName(int32 Turn);

	/** 手动存档的槽名前缀：Save_20260917_183012 */
	inline const TCHAR* const ManualPrefix = TEXT("Save_");
	XW_API FString MakeManualSlotName();

	/** 手动存档名字的最大长度 */
	inline constexpr int32 MaxNameLength = 24;

	XW_API bool Save(const FString& Path, FXWWorld& World, const FXWNewGameConfig& Config,
		const FString& Name = FString(), const TArray<FString>& ShownNotices = TArray<FString>(),
		const FString& CommandLog = FString(), int32 CommandLogLines = 0, const FXWStoryProgress& Story = FXWStoryProgress());

	/**
	 * 读整个存档。OutWorld 必须是**全新构造**的世界（见 FXWWorld::SerializeState）。
	 * @return 文件不存在、标记 / 版本 / 规则参数指纹不符都返回 false，并在日志里说明原因
	 */
	XW_API bool Load(const FString& Path, FXWWorld& OutWorld, FXWSaveSummary& OutSummary);

	/** 同 Load，但从内存读。What = 日志里怎么称呼它 */
	XW_API bool LoadFromBytes(const TArray<uint8>& Bytes, const FString& What, FXWWorld& OutWorld, FXWSaveSummary& OutSummary);

	/**
	 * 只读文件头：摘要 + 世界状态开头的版本号与规则指纹（存档列表用，不读整个世界）。
	 * @return 摘要读出来了（OutSummary.Compat 另说明能不能读档）
	 */
	XW_API bool ReadSummary(const FString& Path, FXWSaveSummary& OutSummary);

	/**
	 * 存档目录下的 .xwsave，**新的在前**；读不出摘要的也列出（Compat = Corrupt，时间取文件修改时间）。
	 * @param SlotPrefix 只列槽名以它开头的（比如 ManualPrefix）；空 = 全部
	 */
	XW_API void ListSaves(TArray<FXWSaveSummary>& OutSaves, const FString& SlotPrefix = FString());

	/** 最新的一个可读存档（「继续游戏」用） */
	XW_API bool FindLatestLoadable(FXWSaveSummary& OutSummary);

	XW_API bool DeleteSave(const FString& Path);

	/** 自动存档只留最新的 KeepCount 个（按文件修改时间），多的删掉 */
	XW_API void PruneAutosaves(int32 KeepCount);

	/** 列表上显示的名字：玩家起的名字 / 快速存档 / 自动存档 / 槽名 */
	XW_API FText GetDisplayName(const FXWSaveSummary& Summary);

	/** 不能读的原因（Ok 时为空） */
	XW_API FText GetCompatText(EXWSaveCompat Compat);
}
