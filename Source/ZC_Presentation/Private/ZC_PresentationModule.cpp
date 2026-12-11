// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Modules/ModuleManager.h"

/**
 * ZC_Presentation 模块入口。
 *
 * 表现层最终是一个 WorldSubsystem（命中特效、Hit Stop、镜头震动统一调度），
 * 阶段七引入时改成继承 IModuleInterface 并注册子系统即可。
 * 当前只保留模块骨架，保证依赖方向与工程结构先立起来。
 */
IMPLEMENT_MODULE(FDefaultModuleImpl, ZC_Presentation)
