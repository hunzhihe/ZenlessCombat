// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Modules/ModuleManager.h"

/**
 * ZC_Tests 模块入口。
 *
 * 自动化测试通过 IMPLEMENT_SIMPLE_AUTOMATION_TEST 宏在静态初始化阶段自行注册，
 * 不依赖模块启动回调；模块只需被加载（Runtime + Default 加载阶段）即可生效。
 *
 * 注意：测试代码被 WITH_DEV_AUTOMATION_TESTS 包裹，Shipping 包中不会编入。
 */
IMPLEMENT_MODULE(FDefaultModuleImpl, ZC_Tests)
