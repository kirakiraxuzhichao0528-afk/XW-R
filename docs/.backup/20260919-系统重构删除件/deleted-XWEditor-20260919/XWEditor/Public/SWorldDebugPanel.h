// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "World/XWWorld.h"

class STextBlock;
class UTexture2D;
template <typename T> class SListView;

/**
 * ============================================================================
 * 世界调试面板
 * ============================================================================
 *
 * 左：人物列表。右：地图视图 + 视角切换。顶：回合控制。
 *
 * 【⭐ 视角切换是这个面板存在的主要理由】
 *   能亲眼看到**某个文明眼里的世界**和真实世界不一样 ——
 *   未探索的黑、过时的暗、以及"它以为敌人还在老地方"。
 *
 *   看不见就没法调。这与 M0.4 面板能单看每个 Pass 的中间结果是同一个道理。
 *
 * 【M1 阶段这是唯一的交互入口】
 *   AI 还没有（M6），玩家操作也没有（M7），所以"让人走动"只能从这里驱动。
 * ============================================================================
 */
class SWorldDebugPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SWorldDebugPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	static const FName TabId;

private:
	/** 人物列表的一行 */
	struct FPersonRow
	{
		FPersonHandle Handle;
		FString Display;
	};

	// --- 构建 ---
	TSharedRef<SWidget> MakeToolbar();
	TSharedRef<SWidget> MakePeoplePanel();
	TSharedRef<SWidget> MakeCityPanel();
	TSharedRef<SWidget> MakeMapPanel();

	// --- 操作 ---
	void RegenerateWorld();
	void AdvanceTurn();

	/** 把选中者所属文明的三个人聚到一格建城 —— 面板上没有这个就看不到城市视图 */
	void FoundCityFromPanel();

	/**
	 * 往选中的人身上灌一口神性。
	 *
	 * ⭐ 这是**手动驱动系统 B 的唯一入口** —— 神性的真实来源要到 M6 才有，
	 *    没有它就只能干看着一套永远不会被触发的失控系统。
	 */
	void InjectDivinity();

	/** 第一座城 —— 面板上的建造按钮都作用于它 */

	/** 在第一块合法的地上建一个区域 */
	/**
	 * ⭐ 把一个区域**排进生产队列**（不是白送）。
	 * 会挑第一块合法的地；失败时把**具体原因**写进 LastActionMessage。
	 */
	void QueueDistrict(EDistrictType Type, EBuildTrack Track);

	/** ⭐ 把一栋建筑排进生产队列 */
	void QueueBuilding(FName BuildingId);

	/**
	 * 调试用：灌一大笔生产力推完队首。
	 * ⚠️ 走的是与每回合结算**完全相同**的 TickProduction ——
	 *    不是"白送一栋楼"，否则队列/前置链/目标失效在面板上永远走不到。
	 */
	void RushProduction();

	/**
	 * ⭐ 拿掉城市的安抚物 = 拿掉神性载量。
	 * 用来手动重现「强行建神迹设施」那条路径：
	 * 载量归零后已建的神迹设施会开始溢出、外泄、失效。
	 */
	/**
	 * ⭐ 把某棵树的当前研究项一次研完（M4.6）。
	 * ⚠️ 走的是与每回合相同的 InvestFuel —— 不是"白送一个科技"，
	 *    否则前置链、尤里卡折扣、时代推进在面板上永远走不到。
	 */
	void RushResearch(EProgressTree Tree);

	/**
	 * ⭐ 把第一个插着卡的插槽换成下一张可用的卡。
	 * ⚠️ 会真的扣钱 —— 扣不起时把**具体原因**写进 LastActionMessage。
	 */
	void CycleFirstPolicyCard();

	/**
	 * ⚠️ 人为制造一次文明衰落：剥夺神学树最后一个已研节点。
	 *
	 * ⭐ 用来亲眼看「时代倒退 → 神迹轨被锁」这条链 ——
	 *    它横跨时代系统与解锁系统，光看代码看不出通不通。
	 *
	 * ⏳ 真正让文明丢节点的机制（崩坏 / 被夺）在 M6 之后。
	 */
	void InflictDecline();

	/** ⭐ 三棵树 / 时代 / 政体 / 插槽 的显示行 */
	void AppendProgressLines(TArray<FString>& Lines) const;

	/** ⭐ M5：资源 / 改良 / 贸易 / 信仰坚定度 的显示行 */
	void AppendM5Lines(TArray<FString>& Lines) const;

	// --- ⭐⭐ 中间那一栏的**分页**（M6.8，2026-09-06 用户要的）------------
	//
	//   > 用户原话：「这么要扩展的面板有点多吧，能不能让调试器有个翻页」
	//
	//   ⚠️ 在此之前中间那栏是**一大坨文本**：犹格池 + 响动 + 外泄总账 +
	//      进步 + M5 + 每一座城的全部细节，全挤在一个 `CityText` 里 ——
	//      ⭐ M6 的内容还没进去就已经要滚半天。
	//
	//   ⭐ 分页**只动"怎么摆"，不动"算什么"**：
	//      现成的 `AppendProgressLines` / `AppendM5Lines` 直接变成两页。

	/** ⭐ 中间那一栏现在显示哪一页 */
	enum class EDebugPage : uint8
	{
		/** 理性池、⭐ 响动（来源分解）、外泄总账 */
		World = 0,

		/** ⭐⭐ M6 的全部：神、屏障、犹格之力、外神逼近、神性账本 */
		Pantheon,

		/** 各城市的产出 / 区域 / 生产队列 / 市民 */
		Cities,

		/** 三棵树、政策卡、时代 */
		Progress,

		/** M5：资源 / 改良 / 贸易 / 信仰坚定度 */
		Realm,

		/**
		 * ⭐⭐ **M7 的全部**：战斗 / 重伤 / 城防 / 道具 / 人格对抗（M7.8）。
		 *
		 * ⚠️⚠️ M7 做完之前，这些东西**在面板上一行都看不见** ——
		 *    ⭐ 而 M7.3 已经栽过一次：系统在跑、观测层关着，
		 *       报告说「与基线一模一样」，⚠️ 谁也发现不了。
		 */
		Battlefield,

		/**
		 * ⭐⭐⭐ 决策页：**效用 AI 想了什么**（M8.1-4）。
		 *
		 * ⚠️⚠️ 这一页是用户点名要的调试工具 ——
		 *    ⭐ 「效用 AI 树这里要做专门的调试工具，要有可视化窗口」。
		 *    ⏳ 先出**文本版**，🔗 图形化节点窗口 = M8.9。
		 *
		 * ⭐⭐ 它显示三层：目标 / 战略（⏳ 占位）/ 战术，
		 *    ⚠️ 并且**把被过滤掉的候选项也列出来**，写明为什么被滤掉 ——
		 *    ⭐⭐ 那是「系统不报错地关着」那一类病唯一的可见形式。
		 */
		Decisions,

		/**
		 * ⭐⭐⭐ 编年史页（M8.5）—— **一份可读的历史**。
		 *
		 * ⚠️ 与「决策」页性质不同：⭐ 那一页是**过程**（给开发看），
		 *    ⭐⭐ 这一页是**产出物** —— ⚠️ 玩家最后带走的就是它。
		 */
		Chronicle,

		/**
		 * 单位页（2026-09-10 用户点名要）——**所有单位集中在一处**。
		 *
		 * 人是统一实体：在城里是市民，在地图上是单位。
		 * 但此前没有任何一处能一眼看全「场上有哪些单位、各自什么状态」：
		 * 左栏人物列表只列文明名下的人，且一行只有摘要。
		 *
		 * ⚠️ 2026-09-19：神的持久化身已删，神不会再出现在这一页上。
		 *
		 * 本页走 XWUnits 查询层；选中后展开完整属性，
		 * 并给出到目标格的**寻路预览**（只看不动）。
		 */
		Units,
		Num
	};

	static const TCHAR* GetPageName(EDebugPage Page);

	/**
	 * 指令按钮的分组（2026-09-10）。
	 *
	 * 中间这一栏原先把 25 个指令按钮**全部平铺**，用户反馈「堆积了太多按钮」。
	 * 改成一排组名按钮，点哪组展开哪组、再点收起，默认 None 全收。
	 * 比四个堆叠的折叠区省地方，也不必每组各留一个标题行。
	 */
	enum class EButtonGroup : uint8
	{
		None = 0,
		Queue,      // 划区域 / 盖楼
		City,       // 城市操作
		Progress,   // 三棵树 / 政策
		Realm,      // M5：资源 / 改良 / 贸易 / 坚定度
		Num
	};

	static const TCHAR* GetButtonGroupName(EButtonGroup Group);

	/** 当前展开的指令组。None = 一个都不展开 */
	EButtonGroup CurrentButtonGroup = EButtonGroup::None;

	/** 那一排组名按钮 */
	/** 那一排组名按钮。bCityGroups 为真时只列城市栏那两组（排队/城市），否则列另两组 */
	TSharedRef<SWidget> MakeButtonGroupTabs(bool bCityGroups);

	/**
	 * 城市栏（2026-09-10）—— 与单位栏并列的独立可开关窗口。
	 *
	 * 用户：「城市页也要像是单位栏那样，是个单独可以开关的窗口，
	 * 而且对应的按钮放到那里去」。
	 *
	 * ⚠️⚠️ 同时解决一个更要紧的问题：面板上**十二个**城市相关按钮
	 *    原先全都调 GetFirstCity()，永远作用于注册表里的第一座城，
	 *    而面板上没有任何地方告诉你那是哪一座 ——
	 *    ⭐ 你以为在验第二座城，实际改的是第一座，而且不报错。
	 */
	TSharedRef<SWidget> MakeCityColumn();

	/** 当前选中的城。未选时退回第一座 —— 面板上会显示是哪一座 */
	FCityHandle SelectedCity;

	FCityHandle GetSelectedCity() const;

	/** 切到下一座城。⚠️ 十二个城市按钮全都作用于选中的这一座 */
	FReply OnCycleCityClicked();

	/** 城市栏的显隐。地图与主观测页常驻，这一栏可收 */
	bool bShowCityColumn = true;

	EDebugPage CurrentPage = EDebugPage::World;

	/** ⭐ 页签那一排 */
	void AppendUnitLines(TArray<FString>& Lines) const;

	TSharedRef<SWidget> MakePageTabs();

	/** ⭐ 世界页：理性池 + 响动 + 外泄 */
	void AppendWorldLines(TArray<FString>& Lines) const;

	/**
	 * ⭐⭐ 神谱页：M6 的东西终于有地方显示了（M6.8-2）。
	 *
	 * 神列表（状态 / 在哪儿 / 途径 / 信徒 / 神性 / 理性 / 清醒度）、
	 * ⭐ 犹格的屏障、犹格之力余额、外神逼近、⭐ 神性账本分栏。
	 */
	void AppendPantheonLines(TArray<FString>& Lines) const;

	/** ⭐ 城市页：各城市的细节 */
	void AppendCityLines(TArray<FString>& Lines) const;

	/**
	 * ⭐⭐ 战场页：M7 的全部（M7.8）。
	 *
	 * 战斗与重伤 / 城防（守军、城墙、炮台）/ ⭐ 全局道具表 /
	 * ⏳ 人格对抗（⚠️ 占位，没有 AI 调用方）。
	 */
	void AppendBattlefieldLines(TArray<FString>& Lines) const;

	/**
	 * ⭐⭐⭐ 决策页：效用 AI 的文本决策树（M8.1-4）。
	 *
	 * ⚠️ 每个文明这一回合**想了什么、每项打了几分、为什么选它**，
	 *    ⭐ 含被过滤掉的候选与被滤掉的原因。
	 */
	void AppendDecisionLines(TArray<FString>& Lines) const;

	/** ⭐⭐⭐ 编年史页：⚠️ 按回合**倒序**，最近的大事在最上面 */
	void AppendChronicleLines(TArray<FString>& Lines) const;

	/**
	 * ⭐ 选中的人若还在城里当市民，先把他派出城。
	 * ⚠️ 面板的人物列表把市民也列了出来，而市民 IsOnMap() 为假 ——
	 *    不这么做的话，玩家只会看到一句「这个人不在地图上」，
	 *    却不知道他在哪、怎么才能让他出去。
	 */
	bool EnsureOnMap(FPersonHandle Person, FString& OutNote);

	/** ⭐ 让选中的人在脚下采一次安抚物 */
	void GatherFromPanel();

	/**
	 * ⭐ 让选中的人清掉脚下的森林 / 雨林 / 沼泽（M3.1 单位动作层）。
	 * ⚠️ 走 `XWUnitAction`，不直接改地图 —— 解锁与产出结算都在那一层。
	 */
	void ClearFeatureFromPanel();

	/** ⭐ 让选中的人在脚下开工建改良设施 */
	void ImproveFromPanel();

	/** ⭐ 从第一座城开一条商路（优先国际） */
	void OpenTradeRouteFromPanel();

	/** ⚠️ 直接压低坚定度 —— 调试用，看叛离/崩解 */
	void PressLoyaltyFromPanel();

	void ClearAppeasementsFromPanel();
	void OnMapClicked(float LocalX, float LocalY);

	// --- 刷新 ---
	void RefreshPeopleList();
	void RefreshCityView();
	void RefreshMapTexture();
	void RefreshStatus();

	/** 按当前视角算出每格的显示色 */
	void BuildViewColors(TArray<FColor>& OutColors) const;

	/** 当前视角。无效句柄表示「真实世界」 */
	FCivilizationHandle Viewpoint;
	bool bViewingTruth = true;

	FXWWorld World;
	int32 Seed = 20260830;

	FPersonHandle SelectedPerson;

	/**
	 * 寻路预览的目标格。Shift + 点地图设置，INDEX_NONE 表示没设。
	 *
	 * 移动力只有 2.0，一次只能走一两格，看不出稍远的自动寻路对不对。
	 * 所以预览**不受移动力预算限制**地算完整路线，只显示不移动。
	 */
	int32 PathPreviewGoal = INDEX_NONE;

	/** 单位页是否展开选中单位的全部属性。FPerson 有 38 个字段，平铺会淹掉列表 */
	bool bShowUnitDetail = false;

	/**
	 * 左边两栏的显隐（2026-09-10）。
	 *
	 * 用户：「除了主观测面板，其他都做成可以点开关闭的子界面比较好」。
	 * 地图与中间的观测页常驻；单位栏、城市文本这两栏可以收起来给地图腾地方。
	 */
	bool bShowUnitColumn = true;
	bool bShowObserverColumn = true;

	// --- 单位指令（只接已有接口，不新增规则）---
	bool CanSelectedLeaveCity() const;
	bool CanSelectedEnterCity() const;
	FReply OnUnitLeaveCityClicked();
	FReply OnUnitEnterCityClicked();
	FReply OnUnitWalkPreviewClicked();

	/** 给第一座城买下评分最高的可购地块（M2.6）。AI 不买地，这是手动入口 */
	FReply OnBuyTileClicked();

	TArray<TSharedPtr<FPersonRow>> PeopleRows;
	TSharedPtr<SListView<TSharedPtr<FPersonRow>>> PeopleListView;

	TObjectPtr<UTexture2D> MapTexture;
	TSharedPtr<FSlateBrush> MapBrush;
	TSharedPtr<STextBlock> StatusText;
	TSharedPtr<class SBox> MapBox;

	/** 城市视图的文本。⚠️ 派生显示，每次刷新整块重算，不缓存 */
	TSharedPtr<STextBlock> CityText;

	/** 城市栏的详情文本 */
	TSharedPtr<STextBlock> CityDetailText;

	/** 一口注入多少神性。占位调试用 */
	float InjectAmount = 6.0f;

	/**
	 * 上一次操作的结果。
	 * ⭐ 面板上"点了没反应"是最难受的 —— 排队失败、建不了、缺前置
	 *    都要有一句话说清楚为什么。
	 */
	FString LastActionMessage;

	/**
	 * ⭐ 面板里 AI 要不要自己建东西。
	 * ⚠️ 默认**关** —— 与 FXWWorld 的默认相反，理由见 RegenerateWorld。
	 */
	bool bAutoBuild = false;

	/** ⭐ 拆掉最后建的那个区域 —— 腾一个区域名额出来 */
	void DemolishLastDistrict();

	/** ⭐ 手动派人上岗 / 撤下来（M6.3-2a）—— 同一个按钮来回切 */
	void ToggleSpecialist();

	/** 每格画多少像素。点击换算要用同一个值 */
	int32 CellPixels = 14;
};
