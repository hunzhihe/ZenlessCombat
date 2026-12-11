// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Modules/ModuleManager.h"

/**
 * ZC_Combat 模块入口。
 *
 * 战斗逻辑全部以 UObject / UActorComponent / UGameplayAbility 的形式存在，
 * 由角色在运行时创建或授予，不需要模块级单例，因此这里用默认模块实现。
 *
 * 若后续要统一初始化 GAS（如 UAbilitySystemGlobals::Get().InitGlobalData()），
 * 或注册战斗调试命令，则应改为自定义模块并重写 StartupModule。
 */
IMPLEMENT_MODULE(FDefaultModuleImpl, ZC_Combat)
