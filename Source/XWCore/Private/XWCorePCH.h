// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

// XWCore 自己的预编译头：Build.cs 设了 FPSemantics = Precise，共享 PCH 的浮点设置对不上，UBT 不让用，
// 所以本模块用这个私有 PCH。只放 CoreMinimal，别往里加本模块的头——各文件照 CS-3 自己 include 用到的东西
#include "CoreMinimal.h"
