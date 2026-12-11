// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Modules/ModuleManager.h"

/**
 * ZC_AI 模块入口。
 *
 * 敌人由关卡或 GameMode 生成，行为树资源按需加载，无模块级状态。
 * 阶段六加入 Boss 阶段管理、攻击模式数据与自定义 BT 任务时，
 * 仍以 UObject 形式存在，模块入口可保持默认实现。
 */
IMPLEMENT_MODULE(FDefaultModuleImpl, ZC_AI)
