// Copyright Epic Games, Inc. All Rights Reserved.

// 开发命令 · 界面驱动（实机试玩 P1，方案 DevDocs/5-Flow/Plans/实机试玩.md）：
// 像玩家一样经过界面玩——合成真实的鼠标、键盘事件交给 Slate（走命中测试、冒泡、键盘焦点），不直接调规则；
// 屏幕上看得见的字列进日志（「看屏幕」）；只截游戏画面；外面往指令文件追加命令，游戏照序执行、把执行时的日志写进结果文件。

#include "Game/XWDevCommands.h"

#include "UI/C3/SXWGuide.h"
#include "UI/C3/SXWHud.h"
#include "UI/C3/SXWLayerHost.h"
#include "UI/C3/XWC3Court.h"
#include "World/CourtDay.h"
#include "World/XWWorld.h"

#include "Containers/Ticker.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/OutputDevice.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SWindow.h"

namespace
{
	/** 屏幕上一段字：在哪、有多大、可见 */
	struct FDriveText
	{
		FString Text;
		FVector2D Center;
		FVector2D Size;
		int32 Depth = 0;
	};

	/** 从层宿主往下找看得见的字（按绘制次序：后找到的叠在上面）；Out 里同一段字可能有几处 */
	void CollectTexts(const TSharedRef<SWidget>& W, int32 Depth, TArray<FDriveText>& Out)
	{
		if (!W->GetVisibility().IsVisible()) { return; }
		if (W->GetType() == FName(TEXT("STextBlock")))
		{
			const FString T = StaticCastSharedRef<STextBlock>(W)->GetText().ToString().TrimStartAndEnd();
			const FGeometry G = W->GetTickSpaceGeometry();
			const FVector2D Size = G.GetAbsoluteSize();
			if (!T.IsEmpty() && Size.X > 1.0 && Size.Y > 1.0)
			{
				FDriveText D;
				D.Text = T.Replace(TEXT("\n"), TEXT(" "));
				D.Center = G.GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5));
				D.Size = Size;
				D.Depth = Depth;
				Out.Add(MoveTemp(D));
			}
		}
		FChildren* Children = W->GetChildren();
		if (!Children) { return; }
		for (int32 I = 0; I < Children->Num(); ++I) { CollectTexts(Children->GetChildAt(I), Depth + 1, Out); }
	}

	void AllTexts(TArray<FDriveText>& Out)
	{
		Out.Reset();
		if (TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false)) { CollectTexts(H.ToSharedRef(), 0, Out); }
	}

	TSharedPtr<FGenericWindow> ViewportNativeWindow()
	{
		if (!GEngine || !GEngine->GameViewport) { return nullptr; }
		const TSharedPtr<SWindow> Win = GEngine->GameViewport->GetWindow();
		return Win.IsValid() ? Win->GetNativeWindow() : nullptr;
	}

	/** 在屏幕坐标 At 合成一次点击（移过去、按下、抬起） */
	void ClickAt(const FVector2D& At, bool bRight)
	{
		if (!FSlateApplication::IsInitialized()) { return; }
		FSlateApplication& App = FSlateApplication::Get();
		const TSharedPtr<FGenericWindow> Native = ViewportNativeWindow();
		const FKey Button = bRight ? EKeys::RightMouseButton : EKeys::LeftMouseButton;
		const FVector2D Last = App.GetCursorPos();
		App.SetCursorPos(At);
		App.ProcessMouseMoveEvent(FPointerEvent(0, At, Last, TSet<FKey>(), EKeys::Invalid, 0.0f, FModifierKeysState()));
		TSet<FKey> Down;
		Down.Add(Button);
		// 按钮松开时要「悬停在钮上」才算点击：查一下鼠标下最里层那个控件悬停上没有（点了没反应时看这一行）
		const FWidgetPath Under = App.LocateWindowUnderMouse(At, App.GetInteractiveTopLevelWindows());
		TSharedPtr<SWidget> Hovered;   // 路径上最里层悬停着的（文字块自己不记悬停，看外面那颗钮）
		for (int32 I = Under.Widgets.Num() - 1; I >= 0 && !Hovered.IsValid(); --I) { if (Under.Widgets[I].Widget->IsHovered()) { Hovered = Under.Widgets[I].Widget; } }
		App.ProcessMouseButtonDownEvent(Native, FPointerEvent(0, At, At, Down, Button, 0.0f, FModifierKeysState()));
		App.ProcessMouseButtonUpEvent(FPointerEvent(0, At, At, TSet<FKey>(), Button, 0.0f, FModifierKeysState()));
		if (!Under.IsValid()) { XW_DEV_LOG(TEXT("  nothing under %.0f,%.0f"), At.X, At.Y); }
		else if (!Hovered.IsValid()) { XW_DEV_LOG(TEXT("  under: %s, nothing hovered (the click may not count)"), *Under.Widgets.Last().Widget->GetTypeAsString()); }
	}

	/** 找字：完全相同的先，没有就找包含的；Nth 从 1 数（默认最上面那一处） */
	bool FindText(const FString& Want, int32 Nth, FDriveText& Out, int32* OutCount = nullptr)
	{
		TArray<FDriveText> All;
		AllTexts(All);
		TArray<FDriveText> Hit;
		for (const FDriveText& T : All) { if (T.Text == Want) { Hit.Add(T); } }
		if (Hit.Num() == 0) { for (const FDriveText& T : All) { if (T.Text.Contains(Want)) { Hit.Add(T); } } }
		if (OutCount) { *OutCount = Hit.Num(); }
		if (Hit.Num() == 0) { return false; }
		const int32 I = Nth > 0 ? FMath::Clamp(Nth - 1, 0, Hit.Num() - 1) : Hit.Num() - 1;
		Out = Hit[I];
		return true;
	}

	void UIDump(const TArray<FString>& Args)
	{
		TArray<FDriveText> All;
		AllTexts(All);
		const FString Filter = Args.Num() > 0 ? Args[0] : FString();
		XW_DEV_LOG(TEXT("dump: %d texts on screen"), All.Num());
		for (int32 I = 0; I < All.Num(); ++I)
		{
			const FDriveText& T = All[I];
			if (!Filter.IsEmpty() && !T.Text.Contains(Filter)) { continue; }
			XW_DEV_LOG(TEXT("  [%03d] (%4.0f,%4.0f %3.0fx%2.0f) %s"), I, T.Center.X, T.Center.Y, T.Size.X, T.Size.Y, *T.Text.Left(80));
		}
	}

	void UIClick(const TArray<FString>& Args)
	{
		if (Args.Num() < 1) { XW_DEV_LOG(TEXT("Usage: XW.UI.Click <text | #ControlId | @x,y> [right] [nth]")); return; }
		bool bRight = false;
		int32 Nth = 0;
		FString Want = Args[0];
		for (int32 I = 1; I < Args.Num(); ++I)
		{
			if (Args[I] == TEXT("right")) { bRight = true; }
			else if (Args[I].IsNumeric()) { Nth = FCString::Atoi(*Args[I]); }
			else { Want += TEXT(" ") + Args[I]; }   // 字里带空格
		}
		FVector2D At;
		if (Want.StartsWith(TEXT("@")))   // 屏幕坐标
		{
			FString X, Y;
			Want.RightChop(1).Split(TEXT(","), &X, &Y);
			At = FVector2D(FCString::Atof(*X), FCString::Atof(*Y));
			XW_DEV_LOG(TEXT("click at %.0f,%.0f%s"), At.X, At.Y, bRight ? TEXT(" right") : TEXT(""));
		}
		else if (Want.StartsWith(TEXT("#")))   // 登记过的控件
		{
			const TSharedPtr<SWidget> W = XWC3Guide::FindMark(FName(*Want.RightChop(1)));
			if (!W.IsValid() || !W->GetVisibility().IsVisible()) { XW_DEV_LOG(TEXT("click %s: no such visible control"), *Want); return; }
			At = W->GetTickSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5));
		}
		else
		{
			FDriveText T;
			int32 Count = 0;
			if (!FindText(Want, Nth, T, &Count)) { XW_DEV_LOG(TEXT("click \"%s\": not on screen"), *Want); return; }
			At = T.Center;
			XW_DEV_LOG(TEXT("click \"%s\" (%d matches) -> \"%s\" at %.0f,%.0f%s"), *Want, Count, *T.Text.Left(40), At.X, At.Y, bRight ? TEXT(" right") : TEXT(""));
		}
		ClickAt(At, bRight);
	}

	void UIKey(const TArray<FString>& Args)
	{
		if (Args.Num() < 1 || !FSlateApplication::IsInitialized()) { XW_DEV_LOG(TEXT("Usage: XW.UI.Key <key name, e.g. Enter Escape Up SpaceBar T>")); return; }
		const FKey Key(*Args[0]);
		if (!Key.IsValid()) { XW_DEV_LOG(TEXT("key %s: unknown"), *Args[0]); return; }
		FSlateApplication& App = FSlateApplication::Get();
		const TSharedPtr<SWidget> Focus = App.GetKeyboardFocusedWidget();
		XW_DEV_LOG(TEXT("key %s (focus: %s)"), *Args[0], Focus.IsValid() ? *Focus->GetTypeAsString() : TEXT("none"));
		const FKeyEvent E(Key, FModifierKeysState(), 0, false, 0, 0);
		App.ProcessKeyDownEvent(E);
		App.ProcessKeyUpEvent(E);
	}

	void UIShot(const TArray<FString>& Args)
	{
		const FString Name = Args.Num() > 0 ? Args[0] : FString::Printf(TEXT("shot_%lld"), FDateTime::Now().GetTicks());
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("XW") / TEXT("Drive") / TEXT("shots") / (Name + TEXT(".png")));
		// 当场截游戏窗口（Slate 画一遍窗口读回来）：截的就是这一刻；不成再退回引擎的截图请求（那个要等下一次画视口，会慢一步）
		const TSharedPtr<SWindow> Win = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
		TArray<FColor> Pixels;
		FIntVector Size(0, 0, 0);
		if (Win.IsValid() && FSlateApplication::Get().TakeScreenshot(Win.ToSharedRef(), Pixels, Size) && Size.X > 0 && Size.Y > 0)
		{
			for (FColor& C : Pixels) { C.A = 255; }
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
			const FImageView View(Pixels.GetData(), Size.X, Size.Y);
			const bool bOk = FImageUtils::SaveImageByExtension(*File, View);
			XW_DEV_LOG(TEXT("shot -> %s (%dx%d%s)"), *File, Size.X, Size.Y, bOk ? TEXT("") : TEXT(", save failed"));
			return;
		}
		FScreenshotRequest::RequestScreenshot(File, /*bShowUI*/ true, /*bAddFilenameSuffix*/ false);   // 只截游戏视口，不抢焦点
		XW_DEV_LOG(TEXT("shot -> %s (deferred)"), *File);
	}

	/** 一行状态：临世、各层页数、HUD、教学、键盘焦点（看「界面卡住」是谁挡的） */
	void UIState(const TArray<FString>&)
	{
		const FXWWorld* W = XWC3Court::World();
		const TSharedPtr<SXWLayerHost> H = SXWLayerHost::Get(false);
		using L = SXWLayerHost::ELayer;
		const TSharedPtr<SWidget> Focus = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetKeyboardFocusedWidget() : nullptr;
		XW_DEV_LOG(TEXT("state: turn %d, court %d, in court %d, due %d | layers resident %d page %d panel %d card %d modal %d | hud %d | %s | focus %s"),
			W ? W->GetCurrentTurn() : -1, W ? W->Court.CourtNo : -1, W && XWCourtDay::IsInCourt(*W) ? 1 : 0, XWC3Court::IsCourtDue() ? 1 : 0,
			H.IsValid() ? H->CountIn(L::Resident) : -1, H.IsValid() ? H->CountIn(L::Page) : -1, H.IsValid() ? H->CountIn(L::Panel) : -1, H.IsValid() ? H->CountIn(L::Card) : -1, H.IsValid() ? H->CountIn(L::Modal) : -1,
			XWC3Hud::IsOpen() ? 1 : 0, *XWC3Guide::DescribeState(), Focus.IsValid() ? *Focus->GetTypeAsString() : TEXT("none"));
	}

	// --- 指令文件：外面追加命令，游戏照序执行 ---

	/** 执行一行时把日志收下来写进结果文件 */
	class FDriveCapture : public FOutputDevice
	{
	public:
		FString Text;
		virtual void Serialize(const TCHAR* V, ELogVerbosity::Type, const FName& Category) override
		{
			Text += Category.ToString() + TEXT(": ") + V + TEXT("\n");
		}
	};

	struct FDriveState
	{
		bool bOn = false;
		FString Dir;
		int64 ReadBytes = 0;
		int32 Done = 0;
		double WaitUntil = 0.0;
		FTSTicker::FDelegateHandle Ticker;
	};
	FDriveState& Drive() { static FDriveState S; return S; }

	void AppendOut(const FString& Text)
	{
		FFileHelper::SaveStringToFile(Text, *(Drive().Dir / TEXT("out.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}

	/** 一帧最多执行一行（让界面有一帧反应）；`wait <秒>` 停一会儿再读下一行 */
	bool DriveTick(float)
	{
		FDriveState& S = Drive();
		if (!S.bOn) { return false; }
		if (FPlatformTime::Seconds() < S.WaitUntil) { return true; }
		const FString In = S.Dir / TEXT("in.txt");
		const int64 Size = IFileManager::Get().FileSize(*In);
		if (Size <= S.ReadBytes) { return true; }
		FString All;
		if (!FFileHelper::LoadFileToString(All, *In)) { return true; }
		FTCHARToUTF8 Bytes(*All);
		const int32 Start = static_cast<int32>(FMath::Min<int64>(S.ReadBytes, Bytes.Length()));
		const FString Rest = FString(UTF8_TO_TCHAR(Bytes.Get() + Start));
		int32 Eol = INDEX_NONE;
		if (!Rest.FindChar(TEXT('\n'), Eol)) { return true; }   // 一行还没写完
		const FString Line = Rest.Left(Eol).TrimStartAndEnd();
		S.ReadBytes += FTCHARToUTF8(*Rest.Left(Eol + 1)).Length();
		++S.Done;
		if (Line.IsEmpty() || Line.StartsWith(TEXT("#"))) { return true; }
		if (Line.StartsWith(TEXT("wait ")))
		{
			S.WaitUntil = FPlatformTime::Seconds() + FCString::Atof(*Line.RightChop(5));
			AppendOut(FString::Printf(TEXT(">>> %d %s\n"), S.Done, *Line));
			return true;
		}
		FDriveCapture Capture;
		GLog->AddOutputDevice(&Capture);
		if (GEngine && GEngine->GameViewport) { GEngine->GameViewport->ConsoleCommand(Line); }
		GLog->RemoveOutputDevice(&Capture);
		AppendOut(FString::Printf(TEXT(">>> %d %s\n%s"), S.Done, *Line, *Capture.Text));
		return true;
	}

	void DriveCmd(const TArray<FString>& Args)
	{
		FDriveState& S = Drive();
		if (Args.Num() > 0 && Args[0] == TEXT("off"))
		{
			S.bOn = false;
			if (FSlateApplication::IsInitialized()) { FSlateApplication::Get().SetHandleDeviceInputWhenApplicationNotActive(false); }
			if (S.Ticker.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(S.Ticker); S.Ticker.Reset(); }
			XW_DEV_LOG(TEXT("drive off"));
			return;
		}
		S.Dir = FPaths::ConvertRelativePathToFull(Args.Num() > 1 ? Args[1] : FPaths::ProjectSavedDir() / TEXT("XW") / TEXT("Drive"));
		IFileManager::Get().MakeDirectory(*S.Dir, true);
		FFileHelper::SaveStringToFile(FString(), *(S.Dir / TEXT("in.txt")));
		FFileHelper::SaveStringToFile(FString(), *(S.Dir / TEXT("out.txt")));
		S.ReadBytes = 0;
		S.Done = 0;
		S.WaitUntil = 0.0;
		if (!S.bOn) { S.Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&DriveTick), 0.0f); }
		S.bOn = true;
		// 游戏窗口不在前台、被别的窗口盖着时，Slate 每帧按真实光标补发的鼠标移动找不到控件，会把悬停清掉，合成的点击就落空；开着驱动时让它照样处理
		if (FSlateApplication::IsInitialized()) { FSlateApplication::Get().SetHandleDeviceInputWhenApplicationNotActive(true); }
		XW_DEV_LOG(TEXT("drive on: append commands to %s/in.txt, results in out.txt"), *S.Dir);
	}

	XW_DEV_COMMAND(GXWDevUIDump, "XW.UI.Dump", "UI driver (play test): lists the visible text on screen with position and size (the driver's way to read the screen). Usage: XW.UI.Dump [filter]", UIDump)
	XW_DEV_COMMAND(GXWDevUIClick, "XW.UI.Click", "UI driver (play test): synthesizes a real mouse click through Slate on visible text, a registered control or screen coordinates. Usage: XW.UI.Click <text | #ControlId | @x,y> [right] [nth]", UIClick)
	XW_DEV_COMMAND(GXWDevUIKey, "XW.UI.Key", "UI driver (play test): synthesizes a key press through Slate keyboard focus. Usage: XW.UI.Key <key, e.g. Enter Escape Up>", UIKey)
	XW_DEV_COMMAND(GXWDevUIState, "XW.UI.State", "UI driver (play test): one line of UI state: court, pages per layer, HUD, tutorial step, keyboard focus. Usage: XW.UI.State", UIState)
	XW_DEV_COMMAND(GXWDevUIShot, "XW.UI.Shot", "UI driver (play test): screenshot of the game viewport only to Saved/XW/Drive/shots. Usage: XW.UI.Shot [name]", UIShot)
	XW_DEV_COMMAND(GXWDevDrive, "XW.Drive", "UI driver (play test): watches a command file; each appended line runs in order and its log goes to out.txt; a line 'wait <sec>' pauses. Usage: XW.Drive on [dir] | off", DriveCmd)
}
