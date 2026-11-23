// Copyright Epic Games, Inc. All Rights Reserved.

#include "CharacterMaker2D/XWCM2DCharacterComponent.h"

#include "CharacterMaker2D/XWCM2DRigAsset.h"
#include "CharacterMaker2D/XWCM2DAnimAsset.h"
#include "Engine/DataTable.h"
#include "PaperSprite.h"
#include "PaperSpriteComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Game/XWGameLog.h"

namespace
{
	/** 头发 / 头盔 / 箭三条联动规则里出现的节点名，集中在这里免得散落成字面量。 */
	const FName NodeHair(TEXT("Hair"));
	const FName NodeHairHelmet(TEXT("Hair_Helmet"));
	const FName NodeArrow(TEXT("Arrow"));
	const FName NodeBolt(TEXT("Bolt"));
}

UXWCM2DCharacterComponent::UXWCM2DCharacterComponent()
{
	// 动画靠组件自己推进，所以要 Tick。没在播的时候 TickComponent 立刻返回。
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UXWCM2DCharacterComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (bBillboard && IsBuilt())
	{
		// 用玩家相机；命令行 / 没有玩家时拿不到，就保持当前朝向不动
		// （验证脚本走 FaceCamera 显式给位置，不依赖这里）。
		if (const APlayerCameraManager* Cam =
			UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0))
		{
			FaceCamera(Cam->GetCameraLocation());
		}
	}

	if (PlayingClip.IsNone() || !AnimSet)
	{
		return;
	}
	const FXWCM2DAnimClip* Clip = AnimSet->FindClip(PlayingClip);
	if (!Clip || Clip->Duration <= 0.0f)
	{
		return;
	}

	const float Previous = PlayTime;
	PlayTime += DeltaTime * PlayRate;

	if (Clip->bLoop)
	{
		// 先按未回绕的时间派发事件，再回绕 —— 否则跨越循环点的那一帧会漏掉事件。
		FireEventsBetween(*Clip, Previous, PlayTime);
		PlayTime = FMath::Fmod(PlayTime, Clip->Duration);
		if (PlayTime < 0.0f)
		{
			PlayTime += Clip->Duration;
		}
	}
	else
	{
		FireEventsBetween(*Clip, Previous, PlayTime);
		PlayTime = FMath::Min(PlayTime, Clip->Duration);
	}

	EvaluateAnimation(PlayTime);
}

// ---------------------------------------------------------------- 建树

void UXWCM2DCharacterComponent::DestroyRig()
{
	for (const TPair<FName, TObjectPtr<USceneComponent>>& Pair : NodeComponents)
	{
		if (Pair.Value)
		{
			Pair.Value->DestroyComponent();
		}
	}
	NodeComponents.Empty();
	SpriteByName.Empty();
	NodeOrder.Empty();
}

/** BuildRig 的一步：给有渲染器的节点建精灵组件（可移动、排序、底色、prefab 自带的图） */
static UPaperSpriteComponent* CreateNodeSprite(AActor* Owner, FName ObjectName, const FXWCM2DRigNode& Node, const FLinearColor& BowstringColor)
{
	UPaperSpriteComponent* Sprite =
		NewObject<UPaperSpriteComponent>(Owner, UPaperSpriteComponent::StaticClass(), ObjectName);
	// ⚠️ Static 的精灵组件会拒绝 SetSprite（静默返回 false），换装就全不生效。
	Sprite->SetMobility(EComponentMobility::Movable);
	Sprite->SetTranslucentSortPriority(Node.SortingOrder);
	// 弦单独染色；其余一律白色，由 SetColorTarget 按需要改 RGB。
	// ⚠️ alpha 仍然走 DefaultAlpha —— 动画会改 alpha，别在这儿写死。
	const FLinearColor BaseRGB = UXWCM2DCharacterComponent::IsBowstringNode(Node.Name)
		? BowstringColor : FLinearColor::White;
	Sprite->SetSpriteColor(
		FLinearColor(BaseRGB.R, BaseRGB.G, BaseRGB.B, Node.DefaultAlpha));
	// prefab 自带的图先挂上；可换的部分随后由 InitState 的 ApplySprites 覆盖。
	// ⚠️ 顺序不能反 —— 13 个节点（身体 / 头 / 影子 / Dead 组 / 表情眼）
	// 只有这一个图源，部件表根本不管它们。
	if (UPaperSprite* Default = Node.DefaultSprite.LoadSynchronous())
	{
		Sprite->SetSprite(Default);
	}
	return Sprite;
}

void UXWCM2DCharacterComponent::BuildRig()
{
	DestroyRig();

	if (!Rig || !PartsTable)
	{
		UE_LOG(LogXW, Warning,
			TEXT("XWCM2D: BuildRig needs Rig and PartsTable, now Rig=%s PartsTable=%s"),
			Rig ? TEXT("set") : TEXT("empty"), PartsTable ? TEXT("set") : TEXT("empty"));
		return;
	}

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		UE_LOG(LogXW, Warning, TEXT("XWCM2D: component has no Owner during BuildRig"));
		return;
	}

	// ⚠️ UE 里一个 Actor 内的组件名必须唯一，而原包的节点短名**不唯一**：
	// 分组节点 Bow 底下还有个精灵节点也叫 Bow（Crossbow 同理）。直接拿短名建组件，
	// 第二个会撞上第一个，引擎直接 Fatal：「Cannot replace existing object of a
	// different class」。所以短名被占用时改用路径形式（HandRight_Bow_Bow）。
	TSet<FName> UsedNames;

	// 骨架是前序排列，所以遍历到某个节点时它的父节点必定已经建好。
	for (const FXWCM2DRigNode& Node : Rig->Nodes)
	{
		// 根节点（Character）就是本组件，不另建。
		if (Node.Parent.IsNone())
		{
			NodeComponents.Add(Node.Path, this);
			NodeOrder.Add(Node.Path);
			UsedNames.Add(Node.Name);
			continue;
		}

		USceneComponent* Parent = nullptr;
		if (TObjectPtr<USceneComponent>* Found = NodeComponents.Find(Node.Parent))
		{
			Parent = *Found;
		}
		if (!Parent)
		{
			// 前序保证了这不该发生；真发生了说明骨架数据坏了，说清楚是哪一个。
			UE_LOG(LogXW, Warning,
				TEXT("XWCM2D: parent %s of node %s not built yet; is the rig not in pre-order?"),
				*Node.Path.ToString(), *Node.Parent.ToString());
			continue;
		}

		FName ObjectName = Node.Name;
		if (UsedNames.Contains(ObjectName))
		{
			ObjectName = FName(*Node.Path.ToString().Replace(TEXT("/"), TEXT("_")));
		}
		UsedNames.Add(ObjectName);

		USceneComponent* Created = nullptr;
		if (Node.bHasRenderer)
		{
			UPaperSpriteComponent* Sprite = CreateNodeSprite(Owner, ObjectName, Node, BowstringColor);
			Created = Sprite;
			// 部件表按短名找渲染器；精灵节点的短名彼此唯一，可以直接做索引。
			SpriteByName.Add(Node.Name, Sprite);
		}
		else
		{
			Created = NewObject<USceneComponent>(Owner, USceneComponent::StaticClass(), ObjectName);
			Created->SetMobility(EComponentMobility::Movable);
		}

		Created->SetupAttachment(Parent);
		Created->RegisterComponent();
		Created->SetRelativeLocation(Node.Location);
		Created->SetRelativeRotation(Node.Rotation);
		Created->SetRelativeScale3D(Node.Scale);
		Created->SetVisibility(Node.bActiveByDefault, /*bPropagateToChildren=*/false);

		NodeComponents.Add(Node.Path, Created);
		NodeOrder.Add(Node.Path);
	}

	BuildColorTargets();
	InitState();
}

void UXWCM2DCharacterComponent::BuildColorTargets()
{
	ColorNodes.Empty();
	GroupTypes.Empty();

	PartsTable->ForeachRow<FXWCM2DPartCategoryRow>(TEXT("XWCM2D BuildColorTargets"),
		[this](const FName&, const FXWCM2DPartCategoryRow& Row)
		{
			if (Row.UICategory != EXWCM2DUICategory::None)
			{
				GroupTypes.FindOrAdd(Row.UICategory).AddUnique(Row.Type);
			}
			if (!Row.bCanChangeColor)
			{
				return;
			}
			// 可染色类别的渲染器节点，就是这个染色目标要涂的节点。
			// 这样 Skin→Body+Head、Hair→Hair、HelmetHair→Hair_Helmet、Beard→Beard
			// 全部从数据推出来，不必像原包那样把节点名写死在代码里。
			TArray<FName>& Nodes = ColorNodes.FindOrAdd(Row.ColorTarget);
			for (const FXWCM2DRendererSlot& Slot : Row.Renderers)
			{
				Nodes.AddUnique(Slot.Node);
			}
		});

	// **Eye 不参与染色**：眼睛本来就有预设，再加调色板太奇怪。
	//
	//   源数据里 Eye 的 `canChangeColor` 就是 **0**，上面的循环永远轮不到它；
	//      20 个瞳孔预设自己就带颜色，叠一层染色只会把它们调脏。
	//
	//   要接上的话四处一起：这儿、`AppearanceRoll.cpp` 的 `RollColors`
	//      与 `GetColorPalette`、以及面板的 `TintTargetOf`。
}

void UXWCM2DCharacterComponent::InitState()
{
	ActiveIndices.Empty();
	Visibility.Empty();

	PartsTable->ForeachRow<FXWCM2DPartCategoryRow>(TEXT("XWCM2D InitState"),
		[this](const FName&, const FXWCM2DPartCategoryRow& Row)
		{
			ActiveIndices.Add(Row.Type, 0);
			Visibility.Add(Row.Type, true);
		});

	// 分组里只有第一个类型可见，其余藏起来 —— 否则八把武器会同时叠在手上。
	for (const TPair<EXWCM2DUICategory, TArray<EXWCM2DPartsType>>& Pair : GroupTypes)
	{
		for (int32 i = 1; i < Pair.Value.Num(); ++i)
		{
			Visibility.Add(Pair.Value[i], false);
		}
	}

	// 这两类不由玩家直接选，跟着别人走，默认都藏着。
	Visibility.Add(EXWCM2DPartsType::Arrow, false);
	Visibility.Add(EXWCM2DPartsType::HelmetHair, false);

	Colors.Empty();
	for (uint8 i = 0; i < static_cast<uint8>(EXWCM2DColorTarget::Count); ++i)
	{
		Colors.Add(static_cast<EXWCM2DColorTarget>(i), FLinearColor::White);
	}

	PartsTable->ForeachRow<FXWCM2DPartCategoryRow>(TEXT("XWCM2D InitApply"),
		[this](const FName&, const FXWCM2DPartCategoryRow& Row)
		{
			ApplySprites(Row, 0);
			if (Row.bCanToggle)
			{
				const bool* Vis = Visibility.Find(Row.Type);
				SetCategoryVisible(Row, Vis && *Vis);
			}
		});

	SyncHelmetHairVisibility();
	SyncArrowVisibility();
}

// ------------------------------------------------------------ 内部工具

const FXWCM2DPartCategoryRow* UXWCM2DCharacterComponent::FindRow(EXWCM2DPartsType Type) const
{
	if (!PartsTable)
	{
		return nullptr;
	}
	const FXWCM2DPartCategoryRow* Result = nullptr;
	PartsTable->ForeachRow<FXWCM2DPartCategoryRow>(TEXT("XWCM2D FindRow"),
		[&Result, Type](const FName&, const FXWCM2DPartCategoryRow& Row)
		{
			if (Row.Type == Type)
			{
				Result = &Row;
			}
		});
	return Result;
}

UPaperSpriteComponent* UXWCM2DCharacterComponent::FindSpriteComp(FName NodeName) const
{
	// 短名索引，只含精灵节点 —— 不会撞上同名的分组节点。
	const TObjectPtr<UPaperSpriteComponent>* Found = SpriteByName.Find(NodeName);
	return Found ? Found->Get() : nullptr;
}

void UXWCM2DCharacterComponent::ApplySprites(const FXWCM2DPartCategoryRow& Row, int32 Index)
{
	for (const FXWCM2DRendererSlot& Slot : Row.Renderers)
	{
		UPaperSpriteComponent* Comp = FindSpriteComp(Slot.Node);
		if (!Comp || Slot.Sprites.Num() == 0)
		{
			continue;
		}
		// 短数组回退到 0（原 PartsManager.cs:532）。弓的两根弦各只有一张固定图，
		// 装第 8 款弓时弦仍取第 0 张 —— 不这样做，换到第 2 款弓以后弦就没了。
		const int32 Use = Slot.Sprites.IsValidIndex(Index) ? Index : 0;
		if (UPaperSprite* Sprite = Slot.Sprites[Use].LoadSynchronous())
		{
			Comp->SetSprite(Sprite);
		}
	}
}

void UXWCM2DCharacterComponent::SetCategoryVisible(const FXWCM2DPartCategoryRow& Row, bool bNewVisible)
{
	for (const FXWCM2DRendererSlot& Slot : Row.Renderers)
	{
		if (UPaperSpriteComponent* Comp = FindSpriteComp(Slot.Node))
		{
			Comp->SetVisibility(bNewVisible, /*bPropagateToChildren=*/false);
		}
	}
}

bool UXWCM2DCharacterComponent::IsBowstringNode(FName NodeName)
{
	return NodeName == TEXT("Bow_Line_Up")
		|| NodeName == TEXT("Bow_Line_Down")
		|| NodeName == TEXT("Crossbow_Line_Up")
		|| NodeName == TEXT("Crossbow_Line_Down");
}

bool UXWCM2DCharacterComponent::IsHandRightWeapon(EXWCM2DPartsType Type)
{
	switch (Type)
	{
	case EXWCM2DPartsType::Sword:
	case EXWCM2DPartsType::Axe:
	case EXWCM2DPartsType::Bow:
	case EXWCM2DPartsType::Wand:
	case EXWCM2DPartsType::Staff:
	case EXWCM2DPartsType::Spear:
	case EXWCM2DPartsType::Blunt:
	case EXWCM2DPartsType::Crossbow:
		return true;
	default:
		return false;
	}
}

// -------------------------------------------------------------- 两条联动

void UXWCM2DCharacterComponent::SyncArrowVisibility()
{
	const bool bBow = Visibility.FindRef(EXWCM2DPartsType::Bow);
	const bool bCrossbow = Visibility.FindRef(EXWCM2DPartsType::Crossbow);

	// ⚠️ 这条联动是**节点级**的，不是类别级：箭跟弓走、弩箭跟弩走，各管各的。
	if (UPaperSpriteComponent* Comp = FindSpriteComp(NodeArrow))
	{
		Comp->SetVisibility(bBow, false);
	}
	if (UPaperSpriteComponent* Comp = FindSpriteComp(NodeBolt))
	{
		Comp->SetVisibility(bCrossbow, false);
	}

	Visibility.Add(EXWCM2DPartsType::Arrow, bBow || bCrossbow);
}

void UXWCM2DCharacterComponent::SyncHelmetHairVisibility()
{
	const bool bHairWanted = Visibility.FindRef(EXWCM2DPartsType::Hair);
	const bool bHelmetVisible = Visibility.FindRef(EXWCM2DPartsType::Helmet);

	UPaperSpriteComponent* HairComp = FindSpriteComp(NodeHair);
	UPaperSpriteComponent* HelmetHairComp = FindSpriteComp(NodeHairHelmet);

	// 三态，照抄原 SyncHelmetHairVisibility：戴上头盔时换成「头盔版头发」，
	// 而不是把头发直接藏掉 —— 否则戴盔就变秃。
	bool bHelmetHairOn = false;
	if (bHairWanted && bHelmetVisible)
	{
		if (HairComp) { HairComp->SetVisibility(false, false); }
		if (HelmetHairComp) { HelmetHairComp->SetVisibility(true, false); }
		bHelmetHairOn = true;
	}
	else if (bHairWanted && !bHelmetVisible)
	{
		if (HairComp) { HairComp->SetVisibility(true, false); }
		if (HelmetHairComp) { HelmetHairComp->SetVisibility(false, false); }
	}
	else
	{
		if (HairComp) { HairComp->SetVisibility(false, false); }
		if (HelmetHairComp) { HelmetHairComp->SetVisibility(false, false); }
	}

	Visibility.Add(EXWCM2DPartsType::HelmetHair, bHelmetHairOn);
}

// -------------------------------------------------------------- 换装接口

void UXWCM2DCharacterComponent::EquipPart(EXWCM2DPartsType Type, int32 Index)
{
	const FXWCM2DPartCategoryRow* Row = FindRow(Type);
	if (!Row || Row->PartCount <= 0)
	{
		return;
	}

	Index = FMath::Clamp(Index, 0, Row->PartCount - 1);
	ActiveIndices.Add(Type, Index);
	ApplySprites(*Row, Index);

	// 之前被卸下过的话，装上就恢复可见。
	if (Row->bCanToggle && !Visibility.FindRef(Type))
	{
		Visibility.Add(Type, true);
		SetCategoryVisible(*Row, true);
	}

	if (IsHandRightWeapon(Type))
	{
		SyncArrowVisibility();
	}

	// 换发型时头盔版头发要换成同一款，否则戴上头盔头发会跳成另一个样式。
	if (Type == EXWCM2DPartsType::Hair)
	{
		if (const FXWCM2DPartCategoryRow* HelmetHairRow = FindRow(EXWCM2DPartsType::HelmetHair))
		{
			if (Index < HelmetHairRow->PartCount)
			{
				ActiveIndices.Add(EXWCM2DPartsType::HelmetHair, Index);
				ApplySprites(*HelmetHairRow, Index);
			}
		}
	}

	if (Type == EXWCM2DPartsType::Helmet || Type == EXWCM2DPartsType::Hair)
	{
		SyncHelmetHairVisibility();
	}
}

void UXWCM2DCharacterComponent::EquipFromGroup(EXWCM2DUICategory Group,
	EXWCM2DPartsType Type, int32 Index)
{
	if (const TArray<EXWCM2DPartsType>* Types = GroupTypes.Find(Group))
	{
		for (EXWCM2DPartsType Other : *Types)
		{
			if (Other != Type)
			{
				TogglePart(Other, false);
			}
		}
	}
	TogglePart(Type, true);
	EquipPart(Type, Index);
}

void UXWCM2DCharacterComponent::UnequipPart(EXWCM2DPartsType Type)
{
	const FXWCM2DPartCategoryRow* Row = FindRow(Type);
	if (!Row || !Row->bCanToggle)
	{
		return;	// Skin 和 Eye 摘不掉
	}

	Visibility.Add(Type, false);
	SetCategoryVisible(*Row, false);
	ActiveIndices.Add(Type, -1);

	if (IsHandRightWeapon(Type))
	{
		SyncArrowVisibility();
	}
	if (Type == EXWCM2DPartsType::Helmet || Type == EXWCM2DPartsType::Hair)
	{
		SyncHelmetHairVisibility();
	}
}

void UXWCM2DCharacterComponent::TogglePart(EXWCM2DPartsType Type, bool bNewVisible)
{
	const FXWCM2DPartCategoryRow* Row = FindRow(Type);
	if (!Row || !Row->bCanToggle)
	{
		return;
	}

	Visibility.Add(Type, bNewVisible);
	SetCategoryVisible(*Row, bNewVisible);

	if (IsHandRightWeapon(Type))
	{
		SyncArrowVisibility();
	}
	if (Type == EXWCM2DPartsType::Helmet || Type == EXWCM2DPartsType::Hair)
	{
		SyncHelmetHairVisibility();
	}
}

// ---------------------------------------------------------------- 染色

void UXWCM2DCharacterComponent::ApplyColorToTarget(EXWCM2DColorTarget Target, FLinearColor Color)
{
	const TArray<FName>* Nodes = ColorNodes.Find(Target);
	if (!Nodes)
	{
		return;
	}
	for (FName NodeName : *Nodes)
	{
		if (UPaperSpriteComponent* Comp = FindSpriteComp(NodeName))
		{
			// 保留节点自己的 alpha（Shadow 是 0.333），只换 RGB。
			const FLinearColor Current = Comp->GetSpriteColor();
			Comp->SetSpriteColor(FLinearColor(Color.R, Color.G, Color.B, Current.A));
		}
	}
}

void UXWCM2DCharacterComponent::SetColorTarget(EXWCM2DColorTarget Target, FLinearColor Color)
{
	Colors.Add(Target, Color);
	ApplyColorToTarget(Target, Color);
}

FLinearColor UXWCM2DCharacterComponent::GetColorTarget(EXWCM2DColorTarget Target) const
{
	const FLinearColor* Found = Colors.Find(Target);
	return Found ? *Found : FLinearColor::White;
}

// ---------------------------------------------------------------- 预设

bool UXWCM2DCharacterComponent::ApplyPreset(FName PresetRow)
{
	if (!PresetsTable)
	{
		return false;
	}
	const FXWCM2DPresetRow* Preset =
		PresetsTable->FindRow<FXWCM2DPresetRow>(PresetRow, TEXT("XWCM2D ApplyPreset"), false);
	if (!Preset)
	{
		return false;
	}

	for (const FXWCM2DPresetSlot& Slot : Preset->Parts)
	{
		if (Slot.Index < 0)
		{
			UnequipPart(Slot.Type);
		}
		else
		{
			// UsedIndex 已经在解析时按原包规则处理过越界（四套预设的 Arrow 下标是 10
			// 而实际只有 10 件）。这里直接用它，不再判一次。
			EquipPart(Slot.Type, Slot.UsedIndex);
		}
	}

	for (const FXWCM2DPresetColor& Color : Preset->Colors)
	{
		SetColorTarget(Color.Target, Color.Color);
	}
	return true;
}

FXWCM2DPresetRow UXWCM2DCharacterComponent::ExportCurrentAsPreset() const
{
	FXWCM2DPresetRow Row;
	if (!PartsTable)
	{
		return Row;
	}

	PartsTable->ForeachRow<FXWCM2DPartCategoryRow>(TEXT("XWCM2D Export"),
		[this, &Row](const FName&, const FXWCM2DPartCategoryRow& Cat)
		{
			FXWCM2DPresetSlot Slot;
			Slot.Type = Cat.Type;
			// 藏起来的类别记 −1（没装备），与原包预设里 −1 的含义一致。
			// 名字避开 bVisible：USceneComponent 有个同名成员，会被当作遮蔽报错。
			const bool bShown = IsPartVisible(Cat.Type);
			const int32 Index = GetActiveIndex(Cat.Type);
			Slot.Index = (bShown && Index >= 0) ? Index : -1;
			Slot.UsedIndex = Slot.Index;
			Slot.bClamped = false;
			Row.Parts.Add(Slot);
		});
	// 类型序号排序，导出的预设与原包的十套结构一致，便于比对。
	Row.Parts.Sort([](const FXWCM2DPresetSlot& A, const FXWCM2DPresetSlot& B)
	{
		return static_cast<uint8>(A.Type) < static_cast<uint8>(B.Type);
	});

	for (uint8 i = 0; i < static_cast<uint8>(EXWCM2DColorTarget::Count); ++i)
	{
		FXWCM2DPresetColor Color;
		Color.Target = static_cast<EXWCM2DColorTarget>(i);
		Color.Color = GetColorTarget(Color.Target);
		Row.Colors.Add(Color);
	}
	return Row;
}

// ---------------------------------------------------------------- 查询

int32 UXWCM2DCharacterComponent::GetPartCount(EXWCM2DPartsType Type) const
{
	const FXWCM2DPartCategoryRow* Row = FindRow(Type);
	return Row ? Row->PartCount : 0;
}

int32 UXWCM2DCharacterComponent::GetActiveIndex(EXWCM2DPartsType Type) const
{
	const int32* Found = ActiveIndices.Find(Type);
	return Found ? *Found : -1;
}

bool UXWCM2DCharacterComponent::IsPartVisible(EXWCM2DPartsType Type) const
{
	const bool* Found = Visibility.Find(Type);
	return Found && *Found;
}

TArray<FName> UXWCM2DCharacterComponent::GetNodeNames() const
{
	return NodeOrder;
}

FName UXWCM2DCharacterComponent::GetSpriteNameOnNode(FName NodeName) const
{
	UPaperSpriteComponent* Comp = FindSpriteComp(NodeName);
	if (!Comp)
	{
		return NAME_None;
	}
	UPaperSprite* Sprite = Comp->GetSprite();
	return Sprite ? Sprite->GetFName() : NAME_None;
}

bool UXWCM2DCharacterComponent::IsNodeVisible(FName NodeName) const
{
	// 按短名问的是精灵节点（分组节点没有可见性语义）。
	const USceneComponent* Comp = FindSpriteComp(NodeName);
	if (!Comp)
	{
		return false;
	}
	// 沿父链累积：父节点藏了，子节点再"可见"也看不到。
	while (Comp)
	{
		if (!Comp->IsVisible())
		{
			return false;
		}
		if (Comp == this)
		{
			break;
		}
		Comp = Comp->GetAttachParent();
	}
	return true;
}

FLinearColor UXWCM2DCharacterComponent::GetNodeColor(FName NodeName) const
{
	UPaperSpriteComponent* Comp = FindSpriteComp(NodeName);
	return Comp ? Comp->GetSpriteColor() : FLinearColor::White;
}

FVector UXWCM2DCharacterComponent::GetNodeRelativeLocation(FName NodePath) const
{
	const TObjectPtr<USceneComponent>* Found = NodeComponents.Find(NodePath);
	return (Found && *Found) ? Found->Get()->GetRelativeLocation() : FVector::ZeroVector;
}

FRotator UXWCM2DCharacterComponent::GetNodeRelativeRotation(FName NodePath) const
{
	const TObjectPtr<USceneComponent>* Found = NodeComponents.Find(NodePath);
	return (Found && *Found) ? Found->Get()->GetRelativeRotation() : FRotator::ZeroRotator;
}

FVector UXWCM2DCharacterComponent::GetNodeRelativeScale(FName NodePath) const
{
	const TObjectPtr<USceneComponent>* Found = NodeComponents.Find(NodePath);
	return (Found && *Found) ? Found->Get()->GetRelativeScale3D() : FVector::OneVector;
}

FVector UXWCM2DCharacterComponent::GetNodeRotatedForward(FName NodePath) const
{
	const TObjectPtr<USceneComponent>* Found = NodeComponents.Find(NodePath);
	if (!Found || !*Found)
	{
		return FVector::ForwardVector;
	}
	return Found->Get()->GetRelativeRotation().RotateVector(FVector::ForwardVector);
}


// ---------------------------------------------------------------- 动画

TArray<FName> UXWCM2DCharacterComponent::GetClipNames() const
{
	return AnimSet ? AnimSet->GetClipNames() : TArray<FName>();
}

bool UXWCM2DCharacterComponent::PlayAnimation(FName ClipName)
{
	if (!AnimSet || !IsBuilt())
	{
		return false;
	}
	const FXWCM2DAnimClip* Clip = AnimSet->FindClip(ClipName);
	if (!Clip)
	{
		return false;
	}
	// 换片段前先归位：上一个片段动过的节点，这个片段未必再管，
	// 不恢复的话会留着上一个动作的残留姿势。
	RestoreRestPose();

	PlayingClip = ClipName;
	PlayTime = 0.0f;
	LastEventTime = 0.0f;

	AnimatedNodes.Reset();
	for (const FXWCM2DAnimTrack& Track : Clip->Tracks)
	{
		AnimatedNodes.Add(Track.Node);
	}

	EvaluateAnimation(0.0f);
	return true;
}

void UXWCM2DCharacterComponent::StopAnimation()
{
	PlayingClip = NAME_None;
	PlayTime = 0.0f;
	RestoreRestPose();
}

void UXWCM2DCharacterComponent::SetAnimationTime(float NewTime)
{
	if (PlayingClip.IsNone() || !AnimSet)
	{
		return;
	}
	const FXWCM2DAnimClip* Clip = AnimSet->FindClip(PlayingClip);
	if (!Clip || Clip->Duration <= 0.0f)
	{
		return;
	}
	PlayTime = FMath::Clamp(NewTime, 0.0f, Clip->Duration);
	LastEventTime = PlayTime;
	EvaluateAnimation(PlayTime);
}

void UXWCM2DCharacterComponent::RestoreRestPose()
{
	if (!Rig)
	{
		return;
	}
	for (const FXWCM2DRigNode& Node : Rig->Nodes)
	{
		if (!AnimatedNodes.Contains(Node.Path))
		{
			continue;
		}
		if (TObjectPtr<USceneComponent>* Found = NodeComponents.Find(Node.Path))
		{
			if (USceneComponent* Comp = Found->Get())
			{
				Comp->SetRelativeLocation(Node.Location);
				Comp->SetRelativeRotation(Node.Rotation);
				Comp->SetRelativeScale3D(Node.Scale);
			}
		}
		if (UPaperSpriteComponent* Sprite = FindSpriteComp(Node.Name))
		{
			const FLinearColor C = Sprite->GetSpriteColor();
			Sprite->SetSpriteColor(FLinearColor(C.R, C.G, C.B, Node.DefaultAlpha));
			if (const TObjectPtr<UPaperSprite>* Before = SpriteBeforeAnim.Find(Node.Name)) { Sprite->SetSprite(Before->Get()); }
		}
		if (const bool* bWasVisible = VisibleBeforeAnim.Find(Node.Path))
		{
			if (TObjectPtr<USceneComponent>* Found = NodeComponents.Find(Node.Path))
			{
				if (USceneComponent* Comp = Found->Get()) { Comp->SetVisibility(*bWasVisible, /*bPropagateToChildren=*/false); }
			}
		}
	}
	AnimatedNodes.Reset();
	VisibleBeforeAnim.Reset();
	SpriteBeforeAnim.Reset();
}

namespace
{
	/** 阶跃求值：取时间不晚于 Time 的最后一个关键帧（部件开关、逐帧换贴图不插值） */
	float EvalStep(const FXWCM2DAnimCurve& Curve, float Time)
	{
		if (Curve.Keys.Num() == 0) { return 0.0f; }
		float Value = Curve.Keys[0].Value;
		for (const FXWCM2DAnimKey& Key : Curve.Keys)
		{
			if (Key.Time > Time) { break; }
			Value = Key.Value;
		}
		return Value;
	}
}

void UXWCM2DCharacterComponent::EvaluateAnimation(float Time)
{
	if (!AnimSet || !Rig || PlayingClip.IsNone())
	{
		return;
	}
	const FXWCM2DAnimClip* Clip = AnimSet->FindClip(PlayingClip);
	if (!Clip)
	{
		return;
	}

	for (const FXWCM2DAnimTrack& Track : Clip->Tracks)
	{
		TObjectPtr<USceneComponent>* Found = NodeComponents.Find(Track.Node);
		if (!Found || !Found->Get())
		{
			continue;
		}
		USceneComponent* Comp = Found->Get();

		switch (Track.Kind)
		{
		case EXWCM2DTrackKind::Position:
		{
			// 位置曲线是**替换**节点的相对位置，不是叠加。而骨架的 Location.Y
			// 里含着绘制序的深度偏移（sortingOrder × DepthStep）—— 直接套用曲线
			// 会把它冲掉，40 个参与动画的节点层叠关系就全乱了。所以在这里补回来。
			const FXWCM2DRigNode* Node = Rig->FindNodeByPath(Track.Node);
			const float DepthBias = Node ? Node->SortingOrder * Rig->DepthStep : 0.0f;
			Comp->SetRelativeLocation(FVector(
				Track.X.Eval(Time),
				DepthBias + Track.Y.Eval(Time),
				Track.Z.Eval(Time)));
			break;
		}
		case EXWCM2DTrackKind::Euler:
			// 只有 Pitch：Unity 的 2D 旋转绕 Z，在 UE 的 XZ 平面里是绕 Y。
			Comp->SetRelativeRotation(FRotator(Track.X.Eval(Time), 0.0f, 0.0f));
			break;

		case EXWCM2DTrackKind::Scale:
			Comp->SetRelativeScale3D(FVector(
				Track.X.Eval(Time), Track.Y.Eval(Time), Track.Z.Eval(Time)));
			break;

		case EXWCM2DTrackKind::ColorAlpha:
		{
			// 轨道用完整路径，而精灵索引按短名 —— 拿骨架把路径翻回短名。
			const FXWCM2DRigNode* Node = Rig->FindNodeByPath(Track.Node);
			if (Node)
			{
				if (UPaperSpriteComponent* Sprite = FindSpriteComp(Node->Name))
				{
					const FLinearColor C = Sprite->GetSpriteColor();
					Sprite->SetSpriteColor(FLinearColor(C.R, C.G, C.B, Track.X.Eval(Time)));
				}
			}
			break;
		}

		case EXWCM2DTrackKind::Active:   // 部件开关（怪物包：受击闪光、攻击特效、死亡碎块）
			if (!VisibleBeforeAnim.Contains(Track.Node)) { VisibleBeforeAnim.Add(Track.Node, Comp->IsVisible()); }
			Comp->SetVisibility(EvalStep(Track.X, Time) > 0.5f, /*bPropagateToChildren=*/false);
			break;

		case EXWCM2DTrackKind::Sprite:   // 逐帧换贴图（怪物包的火）
		{
			const FXWCM2DRigNode* Node = Rig->FindNodeByPath(Track.Node);
			UPaperSpriteComponent* Sprite = Node ? FindSpriteComp(Node->Name) : nullptr;
			const int32 Frame = FMath::RoundToInt(EvalStep(Track.X, Time));
			if (Sprite && Track.Sprites.IsValidIndex(Frame))
			{
				if (UPaperSprite* Image = Track.Sprites[Frame].LoadSynchronous())
				{
					if (!SpriteBeforeAnim.Contains(Node->Name)) { SpriteBeforeAnim.Add(Node->Name, Sprite->GetSprite()); }
					Sprite->SetSprite(Image);
				}
			}
			break;
		}
		}
	}
}

void UXWCM2DCharacterComponent::FireEventsBetween(const FXWCM2DAnimClip& Clip,
	float From, float To)
{
	if (Clip.Events.Num() == 0 || To <= From)
	{
		LastEventTime = To;
		return;
	}

	// 循环片段里 To 可能已经越过了尾巴，这时要分成 [From, Duration) 和 [0, To-Duration)
	// 两段来看，否则跨越循环点的那一帧事件会被漏掉。
	const float Duration = Clip.Duration;
	auto FireRange = [this, &Clip](float A, float B)
	{
		for (const FXWCM2DAnimEvent& Event : Clip.Events)
		{
			if (Event.Time > A && Event.Time <= B)
			{
				OnAnimationEvent.Broadcast(Clip.Name, Event.Name);
			}
		}
	};

	if (Clip.bLoop && To > Duration && Duration > 0.0f)
	{
		FireRange(From, Duration);
		float Wrapped = FMath::Fmod(To, Duration);
		FireRange(-KINDA_SMALL_NUMBER, Wrapped);
	}
	else
	{
		FireRange(From, To);
	}
	LastEventTime = To;
}


// ------------------------------------------------------- 朝向与 billboard

float UXWCM2DCharacterComponent::ComputeBillboardYaw(const FVector& CameraLocation,
	const FVector& SelfLocation)
{
	// 只看水平分量：Z 差多少都不影响朝向，角色要始终竖直站着。
	const FVector Flat(CameraLocation.X - SelfLocation.X,
		CameraLocation.Y - SelfLocation.Y, 0.0);
	if (Flat.IsNearlyZero())
	{
		return 0.0f;
	}
	// 精灵铺在 XZ 平面、正面朝 −Y，所以让 −Y 指向相机：
	// 朝向相机的 Yaw 就是「相机方向的 Yaw」再转 90°。
	return FMath::RadiansToDegrees(FMath::Atan2(Flat.Y, Flat.X)) + 90.0f;
}

void UXWCM2DCharacterComponent::FaceCamera(const FVector& CameraLocation)
{
	const float Yaw = ComputeBillboardYaw(CameraLocation, GetComponentLocation());
	// ⚠️ 只设 Yaw：Pitch / Roll 留 0，否则俯视时角色会躺倒对着相机。
	SetWorldRotation(FRotator(0.0f, Yaw, 0.0f));
}

void UXWCM2DCharacterComponent::SetFacingRight(bool bRight)
{
	bFacingRight = bRight;
	// 整体水平翻转。⚠️ 负缩放会翻转法线，单面材质会让精灵整个消失 ——
	// 所以 448 个 sprite 用的必须是双面材质。
	FVector Scale = GetRelativeScale3D();
	Scale.X = FMath::Abs(Scale.X) * (bRight ? 1.0f : -1.0f);
	SetRelativeScale3D(Scale);
}

bool UXWCM2DCharacterComponent::GetVisibleBoundsWorldZ(float& OutMinZ, float& OutMaxZ) const
{
	OutMinZ = 0.0f;
	OutMaxZ = 0.0f;
	if (!IsBuilt())
	{
		return false;
	}
	// 只算可见的精灵节点：隐藏的武器和 Dead 组不该撑大包围盒。
	bool bAny = false;
	for (const TPair<FName, TObjectPtr<UPaperSpriteComponent>>& Pair : SpriteByName)
	{
		UPaperSpriteComponent* Comp = Pair.Value;
		if (!Comp || !Comp->IsVisible() || !Comp->GetSprite())
		{
			continue;
		}
		const FBoxSphereBounds B = Comp->CalcBounds(Comp->GetComponentTransform());
		const float Top = static_cast<float>(B.Origin.Z + B.BoxExtent.Z);
		const float Bottom = static_cast<float>(B.Origin.Z - B.BoxExtent.Z);
		if (!bAny)
		{
			OutMinZ = Bottom;
			OutMaxZ = Top;
			bAny = true;
		}
		else
		{
			OutMinZ = FMath::Min(OutMinZ, Bottom);
			OutMaxZ = FMath::Max(OutMaxZ, Top);
		}
	}
	return bAny;
}

float UXWCM2DCharacterComponent::GetCharacterHeight() const
{
	float MinZ = 0.0f;
	float MaxZ = 0.0f;
	return GetVisibleBoundsWorldZ(MinZ, MaxZ) ? (MaxZ - MinZ) : 0.0f;
}
