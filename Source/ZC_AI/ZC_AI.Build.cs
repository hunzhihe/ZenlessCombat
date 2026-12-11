// Copyright (c) ZenlessCombat. All Rights Reserved.

using UnrealBuildTool;

/**
 * ZC_AI：敌人与 Boss 模块。
 * 阶段一只提供一个可被攻击的敌人基类（供伤害链路验证），
 * 行为树、感知、攻击模式在阶段六实现。
 */
public class ZC_AI : ModuleRules
{
	public ZC_AI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GameplayAbilities",
			"GameplayTags",
			"ZC_Core",
			"ZC_Combat",
			// 敌人复用角色基类（ASC/属性集/受伤逻辑），保持单一实现
			"ZC_Characters"
		});
	}
}
