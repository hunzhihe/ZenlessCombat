// Copyright (c) ZenlessCombat. All Rights Reserved.

using UnrealBuildTool;

/**
 * ZC_Animation：动画控制模块。
 * 阶段一只建立模块与目录骨架；
 * 阶段二开始加入 AnimInstance、攻击窗口/连招窗口/无敌帧等 AnimNotifyState。
 *
 * 设计红线（文档 9.3）：Notify 只负责"时间窗口事件"，不做伤害计算。
 */
public class ZC_Animation : ModuleRules
{
	public ZC_Animation(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GameplayAbilities",
			"GameplayAbilities",
			"GameplayTags",
			"ZC_Core",
			// 动画实例需要读取连招状态（段索引、窗口是否打开）
			"ZC_Combat"
		});
	}
}
