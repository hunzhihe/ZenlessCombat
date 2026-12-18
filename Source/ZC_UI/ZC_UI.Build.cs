// Copyright (c) ZenlessCombat. All Rights Reserved.

using UnrealBuildTool;

/**
 * ZC_UI：战斗 UI 模块。
 *
 * 技术方案已定为 CommonUI（设计文档 V1.1 3.7 节）：
 *   - 常驻 HUD 继承 UCommonUserWidget，不进可激活堆栈，避免抢占战斗输入
 *   - 独占输入面板继承 UCommonActivatableWidget
 *   - 输入模式由 CommonUI 控件堆栈统一驱动
 *
 * 当前已实现：失衡条表现层（ZCStaggerBarWidget / ZCStaggerBarWidgetComponent /
 * ZCStaggerBarSubsystem / ZCCombatUISettings）；其余 HUD 控件在后续阶段补齐。
 */
public class ZC_UI : ModuleRules
{
	public ZC_UI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"UMG",
			"Slate",
			"SlateCore",
			"GameplayTags",
			"CommonUI",
			"CommonInput",
			"DeveloperSettings",
			"ZC_Core",
			"ZC_Combat"
		});
	}
}
