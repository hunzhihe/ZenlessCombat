// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Modules/ModuleManager.h"

/**
 * ZC_Animation 模块入口。
 *
 * 阶段一只建立模块骨架：AnimNotifyState（攻击窗口 / 连招窗口 / 无敌帧 / 弹刀窗口）
 * 是纯 UObject，随资源加载自动可用，不需要模块级初始化。
 * 阶段二加入动画组件与 AnimInstance 基类后，仍可保持默认实现。
 */
IMPLEMENT_MODULE(FDefaultModuleImpl, ZC_Animation)
