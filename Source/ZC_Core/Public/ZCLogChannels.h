// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Logging/LogMacros.h"

/**
 * 项目日志分类。
 * 按模块拆分，便于用日志过滤面板只看关心的部分。
 *
 * 注意：这些分类定义在 ZC_Core，其他模块会跨 DLL 引用，
 * 因此必须带 ZC_CORE_API 导出，否则会出现 LNK2001 未解析外部符号。
 */
ZC_CORE_API DECLARE_LOG_CATEGORY_EXTERN(LogZC, Log, All);
ZC_CORE_API DECLARE_LOG_CATEGORY_EXTERN(LogZCCombat, Log, All);
ZC_CORE_API DECLARE_LOG_CATEGORY_EXTERN(LogZCCharacter, Log, All);
ZC_CORE_API DECLARE_LOG_CATEGORY_EXTERN(LogZCAnimation, Log, All);
ZC_CORE_API DECLARE_LOG_CATEGORY_EXTERN(LogZCAI, Log, All);
ZC_CORE_API DECLARE_LOG_CATEGORY_EXTERN(LogZCUI, Log, All);
ZC_CORE_API DECLARE_LOG_CATEGORY_EXTERN(LogZCPresentation, Log, All);
ZC_CORE_API DECLARE_LOG_CATEGORY_EXTERN(LogZCTest, Log, All);
