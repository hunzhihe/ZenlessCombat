// Copyright (c) ZenlessCombat. All Rights Reserved.

using UnrealBuildTool;

/**
 * ZC_Characters：角色模块。
 * 统一角色基类、玩家角色、三人小队与角色切换；依赖 ZC_Combat 拿 GAS 能力。
 */
public class ZC_Characters : ModuleRules
{
	public ZC_Characters(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GameplayAbilities",
			"GameplayTags",
			"EnhancedInput",
			"InputCore",
			"ZC_Core",
			"ZC_Combat",
			// 换人时把移动档位（walk/run）继承给新角色（读取/写入 UZCAnimInstance 的移动状态）
			"ZC_Animation"
		});
	}
}
