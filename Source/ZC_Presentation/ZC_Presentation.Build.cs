// Copyright (c) ZenlessCombat. All Rights Reserved.

using UnrealBuildTool;

/**
 * ZC_Presentation：战斗表现模块（特效 / 镜头 / 打击感反馈）。
 *
 * 当前职责：独立战斗相机系统（ZC 相机导演 + 相机子系统）——
 * 把镜头拆成跟随目标、观察目标、战斗偏移、旋转、FOV、碰撞遮挡、特殊动作控制，
 * 由独立导演统一计算 POV，不再把镜头逻辑塞进角色的 SpringArm。
 * 后续扩展：Niagara 特效、Hit Stop、音效。
 *
 * 依赖方向：ZC_Core ← ZC_Combat ← ZC_Characters ← ZC_Presentation（单向，无循环）。
 * 设计红线：表现层只订阅角色/战斗事件，不允许反向修改战斗数据。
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
			"ZC_Core",
			// 相机导演需要读取跟随目标（玩家/队友）、敌人焦点与战斗回调（招架/完美闪避）
			"ZC_Combat",
			"ZC_Characters"
		});
	}
}
