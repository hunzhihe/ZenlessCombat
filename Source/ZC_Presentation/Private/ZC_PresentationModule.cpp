// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Modules/ModuleManager.h"

/**
 * ZC_Presentation 模块入口。
 *
 * 当前已落地：独立战斗相机系统（UZCCameraSubsystem + AZCCombatCameraDirector + 纯数学 ZCCombatCameraTypes），
 * 由相机导演统一计算跟随/观察/偏移/旋转/FOV/碰撞/换人时间轴/震动，不依赖角色 SpringArm。
 * 后续阶段：Niagara 特效、Hit Stop、Slow Motion、音效统一在这里扩展。
 */
IMPLEMENT_MODULE(FDefaultModuleImpl, ZC_Presentation)
