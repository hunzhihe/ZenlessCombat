// Copyright (c) ZenlessCombat. All Rights Reserved.

using UnrealBuildTool;

/**
 * ZC_Presentation：战斗表现模块。
 * 阶段一只建立模块骨架；Niagara 特效、Hit Stop、镜头震动、音效在阶段七实现。
 *
 * 设计红线：表现层只订阅战斗事件，不允许反向修改战斗数据。
 */
public class ZC_Presentation : ModuleRules
{
	public ZC_Presentation(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GameplayTags",
			"ZC_Core"
		});
	}
}
