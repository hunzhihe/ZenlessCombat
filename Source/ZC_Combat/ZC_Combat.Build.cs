// Copyright (c) ZenlessCombat. All Rights Reserved.

using UnrealBuildTool;

/**
 * ZC_Combat：战斗核心模块。
 * 负责技能生命周期（GAS）、属性、连招、命中判定、伤害、闪避、失衡、连携。
 * 依赖方向：ZC_Core ← ZC_Combat，禁止反向依赖。
 */
public class ZC_Combat : ModuleRules
{
	public ZC_Combat(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			// GAS 本体
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			// 项目基础模块
			"ZC_Core"
		});
	}
}
