// Copyright (c) ZenlessCombat. All Rights Reserved.

using UnrealBuildTool;

/**
 * ZC_Tests：自动化测试模块。
 * 承载项目级回归测试（属性裁剪、伤害结算、连招窗口、角色切换等）。
 */
public class ZC_Tests : ModuleRules
{
	public ZC_Tests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"UMG",
			"GameplayAbilities",
			"GameplayTags",
			"ZC_Core",
			"ZC_Combat",
			"ZC_Characters",
			"ZC_AI",
			// 失衡条表现层（Widget / 设置 / 组件）的 CDO 与纯逻辑测试
			"ZC_UI",
			// 独立相机系统（导演 / 相机子系统 / 纯数学）测试
			"ZC_Presentation"
		});
	}
}
