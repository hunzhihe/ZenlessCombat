// Copyright (c) ZenlessCombat. All Rights Reserved.

using UnrealBuildTool;

/**
 * ZC_Core：项目最底层模块。
 * 只提供通用基础设施（GameplayTag、日志、战斗通用类型），
 * 不允许依赖任何其他 ZC_* 模块，保证依赖方向永远指向 Core。
 */
public class ZC_Core : ModuleRules
{
	public ZC_Core(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			// FNativeGameplayTag 所属模块，标签注册依赖它
			"GameplayTags"
		});
	}
}
