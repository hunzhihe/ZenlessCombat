// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Modules/ModuleManager.h"

/**
 * ZC_Characters 模块入口。
 *
 * 角色本身是 Actor，由关卡或 GameMode 生成，模块不需要额外初始化。
 * 三人小队（ZCTeamSubsystem）在阶段五引入时，会改为自定义模块以注册 WorldSubsystem。
 */
IMPLEMENT_MODULE(FDefaultModuleImpl, ZC_Characters)
