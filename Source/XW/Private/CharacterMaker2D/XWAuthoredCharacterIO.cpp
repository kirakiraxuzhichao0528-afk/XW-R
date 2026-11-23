// Copyright Epic Games, Inc. All Rights Reserved.

#include "CharacterMaker2D/XWAuthoredCharacterIO.h"

#include "Dom/JsonObject.h"
#include "Entity/AppearanceTypes.h"
#include "Entity/Personality.h"
#include "Entity/PersonTypes.h"
#include "Entity/PersonTemplate.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Core/XWText.h"
#include "Game/XWGameLog.h"

namespace XWAuthoredCharacterIO
{
namespace
{
	const TCHAR* KeyVersion    = TEXT("version");
	const TCHAR* KeyCharacters = TEXT("characters");

	TSharedRef<FJsonObject> ToJson(const FAuthoredCharacter& C)
	{
		TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();

		Obj->SetStringField(TEXT("id"), C.Id);
		Obj->SetStringField(TEXT("name"), C.Name);
		Obj->SetNumberField(TEXT("gender"), static_cast<int32>(C.Gender));
		Obj->SetNumberField(TEXT("age"), C.Age);
		Obj->SetNumberField(TEXT("height"), C.Height);
		Obj->SetNumberField(TEXT("weight"), C.Weight);
		Obj->SetNumberField(TEXT("reasonCapacity"), C.ReasonCapacity);
		Obj->SetStringField(TEXT("savedAt"), C.SavedAt.ToIso8601());

		{
			TArray<TSharedPtr<FJsonValue>> Growth;
			for (float G : C.AttributeGrowth)
			{
				Growth.Add(MakeShared<FJsonValueNumber>(G));
			}
			Obj->SetArrayField(TEXT("attributeGrowth"), Growth);
		}

		// 性格：十六型 + 八维
		{
			TSharedRef<FJsonObject> Personality = MakeShared<FJsonObject>();
			Personality->SetStringField(TEXT("type"), C.Personality.Type.IsNone() ? FString() : C.Personality.Type.ToString());
			TArray<TSharedPtr<FJsonValue>> Functions;
			for (float F : C.Personality.Functions)
			{
				Functions.Add(MakeShared<FJsonValueNumber>(F));
			}
			Personality->SetArrayField(TEXT("functions"), Functions);
			Obj->SetObjectField(TEXT("personality"), Personality);
		}

		// --- 外观：部件**名**（不是下标）---
		//
		//   存下标的话，部件表一重排（加一件、改一次导入脚本）
		//      所有存下来的角色就会**集体穿错衣服** ——
		//      而那看着像美术问题，查不到这个文件上。
		{
			TSharedRef<FJsonObject> Look = MakeShared<FJsonObject>();

			TArray<TSharedPtr<FJsonValue>> Parts;
			for (int32 Index = 0; Index < static_cast<int32>(EAppearanceSlot::Num); ++Index)
			{
				Parts.Add(MakeShared<FJsonValueString>(   // 空槽写空串，不写 "None"；读的时候两种都当空
					C.Appearance.Parts[Index].IsNone() ? FString() : C.Appearance.Parts[Index].ToString()));
			}
			Look->SetArrayField(TEXT("parts"), Parts);

			TArray<TSharedPtr<FJsonValue>> Colors;
			for (const FColor& Color : C.Appearance.Colors)
			{
				Colors.Add(MakeShared<FJsonValueString>(Color.ToHex()));
			}
			Look->SetArrayField(TEXT("colors"), Colors);

			Obj->SetObjectField(TEXT("appearance"), Look);
		}

		return Obj;
	}

	// 性格：格式是 {type, functions}。
	//   旧格式（四根轴的数组）或没有性格的，按这个人的 Id 定种子重新随机；
	//   只看 Id，不看在文件里排第几，也不动世界的随机流。写回时是新格式。
	void ReadPersonality(const TSharedPtr<FJsonObject>& Obj, FAuthoredCharacter& Out)
	{
		const TSharedPtr<FJsonObject>* Personality = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Functions = nullptr;
		FString Type;
		if (Obj->TryGetObjectField(TEXT("personality"), Personality)
			&& (*Personality)->TryGetStringField(TEXT("type"), Type) && !Type.IsEmpty()
			&& (*Personality)->TryGetArrayField(TEXT("functions"), Functions))
		{
			Out.Personality.Type = FName(*Type);
			for (int32 Index = 0; Index < static_cast<int32>(ECognitiveFunction::Num) && Index < Functions->Num(); ++Index)
			{
				Out.Personality.Functions[Index] = static_cast<float>((*Functions)[Index]->AsNumber());
			}
		}
		else
		{
			FRandomStream Stream(static_cast<int32>(FCrc::StrCrc32(*Out.Id)));
			Out.Personality = XWPersonality::Roll(Stream);
		}
	}

	/** 外观：部件名与染色 */
	void ReadAppearance(const TSharedPtr<FJsonObject>& Obj, FAuthoredCharacter& Out)
	{
		const TSharedPtr<FJsonObject>* Look = nullptr;
		if (Obj->TryGetObjectField(TEXT("appearance"), Look) && Look)
		{
			const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
			if ((*Look)->TryGetArrayField(TEXT("parts"), Parts))
			{
				for (int32 Index = 0;
					Index < static_cast<int32>(EAppearanceSlot::Num) && Index < Parts->Num(); ++Index)
				{
					const FString Part = (*Parts)[Index]->AsString();
					Out.Appearance.Parts[Index] = Part.IsEmpty()
						? NAME_None : FName(*Part);
				}
			}

			// --- 老存档里可能躺着盔下发 ---
			//
			//   老版本会把它存下来，而它是**完全派生**的。
			//   读回来就清掉：留着的话内存里那份结构体就是不诚实的，
			//      而下一个人看到那个字段有值，很容易去“修好”桥接层让它重新生效
			//      —— 那就把「染发多一层头发」那个 bug 请回来了。
			Out.Appearance.Parts[static_cast<int32>(EAppearanceSlot::HelmetHair)] = NAME_None;

			const TArray<TSharedPtr<FJsonValue>>* Colors = nullptr;
			if ((*Look)->TryGetArrayField(TEXT("colors"), Colors))
			{
				for (int32 Index = 0;
					Index < static_cast<int32>(EAppearanceColor::Num) && Index < Colors->Num(); ++Index)
				{
					Out.Appearance.Colors[Index] =
						FColor::FromHex((*Colors)[Index]->AsString());
				}
			}
		}
	}

	bool FromJson(const TSharedPtr<FJsonObject>& Obj, FAuthoredCharacter& Out, FString& OutWhy)
	{
		if (!Obj.IsValid())
		{
			OutWhy = TEXT("entry is not an object");
			return false;
		}

		Obj->TryGetStringField(TEXT("id"), Out.Id);
		Obj->TryGetStringField(TEXT("name"), Out.Name);

		// ⚠️ 老文件可能没有 id —— 用名字兜底，别把整条丢掉
		if (Out.Id.IsEmpty()) { Out.Id = Out.Name; }

		int32 GenderRaw = 0;
		Obj->TryGetNumberField(TEXT("gender"), GenderRaw);
		Out.Gender = (GenderRaw >= 0 && GenderRaw < static_cast<int32>(EGender::Num))
			? static_cast<EGender>(GenderRaw) : EGender::Male;

		Obj->TryGetNumberField(TEXT("age"), Out.Age);
		Obj->TryGetNumberField(TEXT("height"), Out.Height);
		Obj->TryGetNumberField(TEXT("weight"), Out.Weight);
		Obj->TryGetNumberField(TEXT("reasonCapacity"), Out.ReasonCapacity);

		{
			FString When;
			if (Obj->TryGetStringField(TEXT("savedAt"), When))
			{
				FDateTime::ParseIso8601(*When, Out.SavedAt);
			}
		}

		{
			const TArray<TSharedPtr<FJsonValue>>* Growth = nullptr;
			if (Obj->TryGetArrayField(TEXT("attributeGrowth"), Growth))
			{
				for (int32 Index = 0;
					Index < static_cast<int32>(EAttribute::Num) && Index < Growth->Num(); ++Index)
				{
					Out.AttributeGrowth[Index] = static_cast<float>((*Growth)[Index]->AsNumber());
				}
			}
		}

		ReadPersonality(Obj, Out);
		ReadAppearance(Obj, Out);

		return Out.Validate(OutWhy);
	}
}


namespace
{
	FString& FilePathOverride() { static FString Path; return Path; }
}

FString GetFilePath()
{
	if (!FilePathOverride().IsEmpty()) { return FilePathOverride(); }
	return FPaths::ProjectSavedDir() / TEXT("XW") / TEXT("Characters.json");
}

void SetFilePathOverrideForTests(const FString& Path)
{
	FilePathOverride() = Path;
}


TArray<FAuthoredCharacter> LoadAll()
{
	TArray<FAuthoredCharacter> Out;

	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *GetFilePath()))
	{
		// 还没捏过 —— 这是合法状态，不出声
		return Out;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		UE_LOG(LogXW, Warning,
			TEXT("[XW.Maker] %s cannot be read (invalid JSON); treated as empty."),
			*GetFilePath());
		return Out;
	}

	int32 Version = 0;
	Root->TryGetNumberField(KeyVersion, Version);
	if (Version != FormatVersion)
	{
		UE_LOG(LogXW, Warning,
			TEXT("[XW.Maker] Character file version %d, current is %d; whole file treated as empty."),
			Version, FormatVersion);
		return Out;
	}

	const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
	if (!Root->TryGetArrayField(KeyCharacters, Items))
	{
		return Out;
	}

	for (const TSharedPtr<FJsonValue>& Item : *Items)
	{
		FAuthoredCharacter Character;
		FString Why;

		if (FromJson(Item->AsObject(), Character, Why))
		{
			Out.Add(MoveTemp(Character));
		}
		else
		{
			// ⚠️ 单条坏了只跳过这一条 —— 不因为一条坏数据丢掉整份，
			//    但**要出声**：静默跳过的话，"我捏的人不见了"就查不出原因。
			UE_LOG(LogXW, Warning, TEXT("[XW.Maker] Skipped a bad character: %s"), *Why);
		}
	}

	// 新的排前面。⚠️ 必须是稳定排序：批量生成的人保存时间全一样，
	//    不稳定的 Sort 会把它们每读一次打乱一次，写回去就改了出生顺序，长跑因此分叉
	Out.StableSort([](const FAuthoredCharacter& A, const FAuthoredCharacter& B)
	{
		return A.SavedAt > B.SavedAt;
	});

	return Out;
}


/** 把整份名单写盘 —— 保存 / 删除 / 批量生成共用这一条 */
bool WriteAll(const TArray<FAuthoredCharacter>& All, FString& OutError)
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(KeyVersion, FormatVersion);

	TArray<TSharedPtr<FJsonValue>> Items;
	Items.Reserve(All.Num());
	for (const FAuthoredCharacter& C : All)
	{
		Items.Add(MakeShared<FJsonValueObject>(ToJson(C)));
	}
	Root->SetArrayField(KeyCharacters, Items);

	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	if (!FJsonSerializer::Serialize(Root, Writer))
	{
		OutError = XWText::Get(TEXT("Maker.ErrToJson")).ToString();
		return false;
	}

	if (!FFileHelper::SaveStringToFile(Text, *GetFilePath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))   // UTF-8（不指定的话有中文就存成 UTF-16），读的时候两种都认
	{
		OutError = FText::FormatNamed(XWText::Get(TEXT("Maker.ErrWriteTo")), TEXT("Path"), FText::FromString(GetFilePath())).ToString();
		return false;
	}

	OutError.Reset();
	return true;
}


bool SaveOne(const FAuthoredCharacter& Character, FString& OutError)
{
	FString Why;
	if (!Character.Validate(Why))
	{
		OutError = Why;
		return false;
	}

	TArray<FAuthoredCharacter> All = LoadAll();

	// 同名覆盖 —— 捏了三版不该留下三条
	const int32 Existing = All.IndexOfByPredicate(
		[&Character](const FAuthoredCharacter& C) { return C.Id == Character.Id; });

	if (Existing != INDEX_NONE) { All[Existing] = Character; }
	else                        { All.Add(Character); }

	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(KeyVersion, FormatVersion);

	TArray<TSharedPtr<FJsonValue>> Items;
	for (const FAuthoredCharacter& C : All)
	{
		Items.Add(MakeShared<FJsonValueObject>(ToJson(C)));
	}
	Root->SetArrayField(KeyCharacters, Items);

	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	if (!FJsonSerializer::Serialize(Root, Writer))
	{
		OutError = XWText::Get(TEXT("Maker.ErrToJson")).ToString();
		return false;
	}

	if (!FFileHelper::SaveStringToFile(Text, *GetFilePath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))   // UTF-8（不指定的话有中文就存成 UTF-16），读的时候两种都认
	{
		OutError = FText::FormatNamed(XWText::Get(TEXT("Maker.ErrWriteTo")), TEXT("Path"), FText::FromString(GetFilePath())).ToString();
		return false;
	}

	OutError.Reset();
	return true;
}


bool DeleteOne(const FString& Id, FString& OutError)
{
	TArray<FAuthoredCharacter> All = LoadAll();

	const int32 Removed = All.RemoveAll(
		[&Id](const FAuthoredCharacter& C) { return C.Id == Id; });

	// 本来就没有 —— 结果是一样的，算成功
	if (Removed == 0)
	{
		OutError.Reset();
		return true;
	}

	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(KeyVersion, FormatVersion);

	TArray<TSharedPtr<FJsonValue>> Items;
	for (const FAuthoredCharacter& C : All)
	{
		Items.Add(MakeShared<FJsonValueObject>(ToJson(C)));
	}
	Root->SetArrayField(KeyCharacters, Items);

	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(Root, Writer);

	if (!FFileHelper::SaveStringToFile(Text, *GetFilePath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))   // UTF-8（不指定的话有中文就存成 UTF-16），读的时候两种都认
	{
		OutError = FText::FormatNamed(XWText::Get(TEXT("Maker.ErrWriteTo")), TEXT("Path"), FText::FromString(GetFilePath())).ToString();
		return false;
	}

	OutError.Reset();
	return true;
}


int32 RewriteAll(FString& OutError)
{
	const TArray<FAuthoredCharacter> All = LoadAll();
	if (All.Num() == 0)
	{
		OutError = TEXT("no characters to rewrite");
		return -1;
	}
	if (!WriteAll(All, OutError)) { return -1; }
	OutError.Reset();
	return All.Num();
}

int32 GenerateBatch(int32 Count, int32 Seed, FString& OutError)
{
	if (Count <= 0)
	{
		OutError = TEXT("count must be positive");
		return 0;
	}

	// 追加到已有的后面 —— 不清空，
	//    玩家手捏的那些不该被一条开发命令抹掉。
	TArray<FAuthoredCharacter> All = LoadAll();
	const int32 Before = All.Num();
	All.Reserve(Before + Count);

	// 走**工坊同一套代码** —— 另写一套滚法的话，
	//    命令生出来的人和界面上滚出来的人会是两种东西，
	//    而那种不一致只会在很久以后表现为“批量生的人怎么不太对”。
	const FPersonTemplate& Template = XWPersonTemplates::GetDefault();
	FRandomStream Stream(Seed);

	// ⚠️ 序号从已有数量接着数 —— 再跑一次命令不会和上一批撞 Id
	const FDateTime Now = FDateTime::Now();
	int32 Written = 0;

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FPerson Rolled = XWPersonTemplates::Roll(Template, Stream);

		FAuthoredCharacter Character = FAuthoredCharacter::FromPerson(
			Rolled, XWAppearance::Roll(Stream, Rolled.Gender), Rolled.Name);

		// ⚠️ Id 用序号盖掉 `FromPerson` 里的名字 ——
		//    名字会撞，而 `SaveOne` / 这里的去重都是**同名覆盖**：
		//    不换 Id 的话生 300 个只会剩一百来个，而且不报错。
		Character.Id = FString::Printf(TEXT("AdamChild#%04d"), Before + Index + 1);
		Character.SavedAt = Now;

		FString Why;
		if (!Character.Validate(Why))
		{
			// 模板滚出一个不合法的人是**模板的问题** —— 要出声，
			//    静默跳过的话只表现为“怎么少了几个”。
			UE_LOG(LogXW, Warning,
				TEXT("[XW.Maker] Batch generation skipped one: %s"), *Why);
			continue;
		}

		All.Add(MoveTemp(Character));
		++Written;
	}

	if (!WriteAll(All, OutError))
	{
		return 0;
	}

	OutError.Reset();
	return Written;
}


int32 Count()
{
	return LoadAll().Num();
}

} // namespace XWAuthoredCharacterIO
