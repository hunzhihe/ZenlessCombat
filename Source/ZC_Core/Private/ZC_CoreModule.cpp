// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "Modules/ModuleManager.h"

/**
 * ZC_Core 模块入口。
 *
 * 本模块只承载"无状态的基础设施"（GameplayTag 声明、日志分类、通用数据类型），
 * 因此不需要自定义启动逻辑，直接使用引擎默认模块实现：
 *   - 模块加载时：FNativeGameplayTag 通过静态对象自动完成注册
 *   - 模块卸载时：标签随之自动注销
 *
 * 将来若需要注册子系统、控制台命令或调试菜单，
 * 把 FDefaultModuleImpl 换成自定义的 IModuleInterface 实现即可。
 */
IMPLEMENT_MODULE(FDefaultModuleImpl, ZC_Core)
