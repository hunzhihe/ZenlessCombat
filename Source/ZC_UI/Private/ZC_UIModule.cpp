// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Modules/ModuleManager.h"

/**
 * ZC_UI 模块入口。
 *
 * 阶段一只建立模块与 CommonUI 依赖关系。
 * 后续常驻 HUD 会以 UCommonUserWidget 形式挂到 GameViewport，
 * 独占输入面板以 UCommonActivatableWidget 形式压入控件堆栈；
 * 两者都不需要模块级初始化，因此保持默认模块实现。
 */
IMPLEMENT_MODULE(FDefaultModuleImpl, ZC_UI)
