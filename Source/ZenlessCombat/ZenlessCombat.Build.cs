// Copyright Epic Games, Inc. All Rights Reserved.
// Copyright (c) ZenlessCombat. All Rights Reserved.

using UnrealBuildTool;

/**
 * 主游戏模块：只放"把各系统串起来"的东西（GameMode、关卡流程、启动入口）。
 * 具体玩法逻辑必须留在 ZC_* 模块里，避免主模块变成万能类集散地。
 */
public class ZenlessCombat : ModuleRules
{
	public ZenlessCombat(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			// 项目模块：GameMode 负责装配角色与敌人
			"ZC_Core",
			"ZC_Combat",
			"ZC_Characters",
			"ZC_AI"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { });
	}
}
