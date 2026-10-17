// Copyright Epic Games, Inc. All Rights Reserved.

#include "Render/XWArtTestHex.h"

#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogXWArtTest, Log, All);

namespace XWArtTestHexLocal
{
	// Paper2D 自带的遮罩精灵材质，贴图参数名 SpriteTexture
	const TCHAR* UnlitMaterialPath = TEXT("/Paper2D/MaskedUnlitSpriteMaterial.MaskedUnlitSpriteMaterial");
	const TCHAR* LitMaterialPath = TEXT("/Paper2D/MaskedLitSpriteMaterial.MaskedLitSpriteMaterial");
	const FName TextureParam(TEXT("SpriteTexture"));

	// 高 > 宽 × 2 的图当墙
	bool IsWallImage(const FIntPoint& Size)
	{
		return Size.Y > Size.X * 2;
	}

	// 按想要的朝向加三角形：法线反了就交换后两个点（UE 正面法线 = (P1 − P2) × (P0 − P2)）
	void AddArtTestTriangle(TArray<int32>& Triangles, const TArray<FVector>& Verts,
		int32 A, int32 B, int32 C, const FVector& WantNormal)
	{
		const FVector Normal = (Verts[B] - Verts[C]) ^ (Verts[A] - Verts[C]);
		if ((Normal | WantNormal) < 0.0)
		{
			Swap(B, C);
		}
		Triangles.Add(A);
		Triangles.Add(B);
		Triangles.Add(C);
	}
}

AXWArtTestHex::AXWArtTestHex()
{
	PrimaryActorTick.bCanEverTick = false;

	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->bUseAsyncCooking = false;
	RootComponent = Mesh;
}

void AXWArtTestHex::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// 生成关卡的命令行里不建：贴图都是临时的，存不进关卡
	if (!IsRunningCommandlet())
	{
		Rebuild();
	}
}

void AXWArtTestHex::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();

	// 打开关卡、开 PIE 时不会重跑构造，这里补一次
	if (!bBuilt && !IsTemplate() && !IsRunningCommandlet())
	{
		Rebuild();
	}
}

void AXWArtTestHex::ReloadImages()
{
	TextureCache.Reset();
	TextureSizeCache.Reset();
	Rebuild();
}

AXWArtTestHex::FLoadedImage AXWArtTestHex::LoadImageFile(const FString& Path, bool bCropToOpaque)
{
	FLoadedImage Result;

	const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*Path);
	const FString Key = Path + TEXT("|") + Stamp.ToString();
	if (const TObjectPtr<UTexture2D>* Cached = TextureCache.Find(Key))
	{
		Result.Texture = Cached->Get();
		Result.Size = TextureSizeCache.FindRef(Key);
		return Result;
	}

	FImage Image;
	if (!FImageUtils::LoadImage(*Path, Image))
	{
		UE_LOG(LogXWArtTest, Warning, TEXT("Cannot read image: %s"), *Path);
		return Result;
	}
	Image.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);

	// 先按原尺寸判断是不是墙；墙不裁，地面裁掉透明白边
	if (bCropToOpaque && !XWArtTestHexLocal::IsWallImage(FIntPoint(Image.SizeX, Image.SizeY)))
	{
		const TArrayView64<FColor> Pixels = Image.AsBGRA8();
		int32 MinX = Image.SizeX, MinY = Image.SizeY, MaxX = -1, MaxY = -1;
		for (int32 Y = 0; Y < Image.SizeY; ++Y)
		{
			for (int32 X = 0; X < Image.SizeX; ++X)
			{
				if (Pixels[int64(Y) * Image.SizeX + X].A > 128)
				{
					MinX = FMath::Min(MinX, X);
					MaxX = FMath::Max(MaxX, X);
					MinY = FMath::Min(MinY, Y);
					MaxY = FMath::Max(MaxY, Y);
				}
			}
		}

		if (MaxX >= MinX && MaxY >= MinY)
		{
			FImage Cropped(MaxX - MinX + 1, MaxY - MinY + 1, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			const TArrayView64<FColor> Out = Cropped.AsBGRA8();
			for (int32 Y = 0; Y < Cropped.SizeY; ++Y)
			{
				for (int32 X = 0; X < Cropped.SizeX; ++X)
				{
					FColor C = Pixels[int64(Y + MinY) * Image.SizeX + (X + MinX)];
					// 边缘半透明的像素一律算不透明，免得六边形边上被裁出缺口
					C.A = 255;
					Out[int64(Y) * Cropped.SizeX + X] = C;
				}
			}
			Image = MoveTemp(Cropped);
		}
	}

	UTexture2D* Texture = nullptr;
	const FName TextureName = MakeUniqueObjectName(GetTransientPackage(), UTexture2D::StaticClass(),
		*FString::Printf(TEXT("XWArtTest_%s"), *FPaths::GetBaseFilename(Path).Replace(TEXT(" "), TEXT("_"))));

#if WITH_EDITOR
	// 编辑器里走「带源数据再构建」这条路，会生成 mip，拉远了不闪
	if (UTexture* Built = FImageUtils::CreateTexture(ETextureClass::TwoD, Image, GetTransientPackage(),
		TextureName.ToString(), RF_Transient, false))
	{
		Texture = Cast<UTexture2D>(Built);
		if (Texture)
		{
			Texture->SRGB = true;
			Texture->CompressionSettings = TC_EditorIcon;
			Texture->MipGenSettings = TMGS_SimpleAverage;
			Texture->LODGroup = TEXTUREGROUP_World;
			Texture->AddressX = TA_Clamp;
			Texture->AddressY = TA_Clamp;
			Texture->PostEditChange();
		}
	}
#endif

	if (!Texture)
	{
		Texture = FImageUtils::CreateTexture2DFromImage(Image);
		if (Texture)
		{
			Texture->AddressX = TA_Clamp;
			Texture->AddressY = TA_Clamp;
			Texture->UpdateResource();
		}
	}

	if (!Texture)
	{
		UE_LOG(LogXWArtTest, Warning, TEXT("Cannot create texture: %s"), *Path);
		return Result;
	}

	Result.Texture = Texture;
	Result.Size = FIntPoint(Image.SizeX, Image.SizeY);
	TextureCache.Add(Key, Texture);
	TextureSizeCache.Add(Key, Result.Size);
	return Result;
}

UMaterialInstanceDynamic* AXWArtTestHex::MakeMaterial(UTexture2D* Texture)
{
	UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr,
		bLit ? XWArtTestHexLocal::LitMaterialPath : XWArtTestHexLocal::UnlitMaterialPath);
	if (!Parent)
	{
		UE_LOG(LogXWArtTest, Warning, TEXT("Paper2D sprite material not found"));
		return nullptr;
	}

	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Parent, this);
	// 临时材质不进关卡存档（引用的贴图本身也是临时的）
	MID->SetFlags(RF_Transient);
	MID->SetTextureParameterValue(XWArtTestHexLocal::TextureParam, Texture);
	return MID;
}

void AXWArtTestHex::Rebuild()
{
	if (!Mesh)
	{
		return;
	}
	bBuilt = true;
	Mesh->ClearAllMeshSections();

	const FString Dir = ImageDir.Path;
	if (Dir.IsEmpty() || !IFileManager::Get().DirectoryExists(*Dir))
	{
		UE_LOG(LogXWArtTest, Warning, TEXT("Image folder not set or missing: '%s'"), *Dir);
		return;
	}

	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.png")), true, false);
	Files.Sort();

	TArray<FLoadedImage> Walls;
	TArray<FLoadedImage> Grounds;
	for (const FString& File : Files)
	{
		const FLoadedImage Loaded = LoadImageFile(Dir / File, true);
		if (!Loaded.Texture)
		{
			continue;
		}
		(XWArtTestHexLocal::IsWallImage(Loaded.Size) ? Walls : Grounds).Add(Loaded);
	}

	// 尖顶六边形：顶点 i 在 30° + 60° × i（旋转 0 时顶点 1 朝 +Y，即离镜头远的一侧）
	TArray<FVector2D> Corners;
	for (int32 I = 0; I < 6; ++I)
	{
		const double Angle = FMath::DegreesToRadians(30.0 + 60.0 * I + YawOffset);
		Corners.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * HexRadius);
	}

	// 7 格：中心 + 沿六条边法线方向的一圈
	TArray<FVector2D> Centers;
	Centers.Add(FVector2D::ZeroVector);
	const double NeighborDistance = FMath::Sqrt(3.0) * HexRadius;
	for (int32 K = 0; K < 6; ++K)
	{
		const double Angle = FMath::DegreesToRadians(60.0 + 60.0 * K + YawOffset);
		Centers.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * NeighborDistance);
	}

	// 六边形在屏幕轴向上的半宽 / 半高（贴图不跟着转，始终图片上方朝 +Y）
	double HalfW = 0.0, HalfH = 0.0;
	for (const FVector2D& C : Corners)
	{
		HalfW = FMath::Max(HalfW, FMath::Abs(C.X));
		HalfH = FMath::Max(HalfH, FMath::Abs(C.Y));
	}

	int32 Section = 0;

	if (Grounds.Num() > 0)
	{
		for (int32 HexIndex = 0; HexIndex < Centers.Num(); ++HexIndex)
		{
			const FLoadedImage& Ground = Grounds[HexIndex % Grounds.Num()];

			// 贴图等比铺满六边形的外接矩形，多出来的部分裁掉（平顶时正好贴合）
			const double Aspect = double(Ground.Size.X) / double(FMath::Max(1, Ground.Size.Y));
			const double RectHalfH = FMath::Max(HalfH, HalfW / Aspect);
			const double RectHalfW = RectHalfH * Aspect;

			TArray<FVector> Verts;
			TArray<int32> Tris;
			TArray<FVector> Normals;
			TArray<FVector2D> UVs;
			TArray<FLinearColor> Colors;
			TArray<FProcMeshTangent> Tangents;

			auto AddVert = [&](const FVector2D& Local)
			{
				const FVector2D P = Centers[HexIndex] + Local;
				Verts.Add(FVector(P.X, P.Y, 0.0));
				Normals.Add(FVector::UpVector);
				// 屏幕右方是 −X、上方是 +Y
				UVs.Add(FVector2D(0.5 - Local.X / (2.0 * RectHalfW), 0.5 - Local.Y / (2.0 * RectHalfH)));
				Colors.Add(FLinearColor::White);
				Tangents.Add(FProcMeshTangent(-1.0f, 0.0f, 0.0f));
			};

			AddVert(FVector2D::ZeroVector);
			for (const FVector2D& C : Corners)
			{
				AddVert(C);
			}
			for (int32 I = 0; I < 6; ++I)
			{
				XWArtTestHexLocal::AddArtTestTriangle(Tris, Verts, 0, 1 + I, 1 + (I + 1) % 6, FVector::UpVector);
			}

			Mesh->CreateMeshSection_LinearColor(Section, Verts, Tris, Normals, UVs, Colors, Tangents, false);
			Mesh->SetMaterial(Section, MakeMaterial(Ground.Texture));
			++Section;
		}
	}

	// 中心格的墙：从 WallStartEdge 起连续几条边，图 1、2、3 依次往屏幕右边排
	for (int32 J = 0; J < Walls.Num() && J < 6; ++J)
	{
		const FLoadedImage& Wall = Walls[J];
		const int32 Edge = (WallStartEdge + J) % 6;
		const FVector2D Left = Corners[Edge];
		const FVector2D Right = Corners[(Edge + 1) % 6];
		const double EdgeLength = FVector2D::Distance(Left, Right);
		const double Height = EdgeLength * double(Wall.Size.Y) / double(FMath::Max(1, Wall.Size.X)) * WallHeightScale;

		// 墙面朝格心，也就是朝镜头
		const FVector2D Mid = (Left + Right) * 0.5;
		const FVector Inward = FVector(-Mid.X, -Mid.Y, 0.0).GetSafeNormal();
		const FVector Along = FVector(Right.X - Left.X, Right.Y - Left.Y, 0.0).GetSafeNormal();

		TArray<FVector> Verts = {
			FVector(Left.X, Left.Y, Height),
			FVector(Right.X, Right.Y, Height),
			FVector(Right.X, Right.Y, 0.0),
			FVector(Left.X, Left.Y, 0.0) };
		TArray<FVector2D> UVs = { FVector2D(0, 0), FVector2D(1, 0), FVector2D(1, 1), FVector2D(0, 1) };
		TArray<FVector> Normals = { Inward, Inward, Inward, Inward };
		TArray<FLinearColor> Colors = { FLinearColor::White, FLinearColor::White, FLinearColor::White, FLinearColor::White };
		const FProcMeshTangent Tangent(Along, false);
		TArray<FProcMeshTangent> Tangents = { Tangent, Tangent, Tangent, Tangent };
		TArray<int32> Tris;
		XWArtTestHexLocal::AddArtTestTriangle(Tris, Verts, 0, 1, 2, Inward);
		XWArtTestHexLocal::AddArtTestTriangle(Tris, Verts, 0, 2, 3, Inward);

		Mesh->CreateMeshSection_LinearColor(Section, Verts, Tris, Normals, UVs, Colors, Tangents, false);
		Mesh->SetMaterial(Section, MakeMaterial(Wall.Texture));
		++Section;
	}

	UE_LOG(LogXWArtTest, Log, TEXT("Art test hex built: %d ground images, %d wall images, %d sections"),
		Grounds.Num(), Walls.Num(), Section);
}
