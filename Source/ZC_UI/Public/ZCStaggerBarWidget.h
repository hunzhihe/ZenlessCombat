// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "CommonUserWidget.h"
#include "ZCStaggerViewTypes.h"
#include "ZCStaggerBarWidget.generated.h"

class UTexture2D;

/**
 * 失衡条兜底样式（C++ 默认绘制用；WBP 自绘时可忽略）。
 * 只在没有接入贴图 / WBP 资源时生效，颜色均为线性空间。
 */
USTRUCT(BlueprintType)
struct ZC_UI_API FZCStaggerBarStyle
{
	GENERATED_BODY()

	/** 底槽颜色（未填充部分） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor TrackColor = FLinearColor(0.02f, 0.02f, 0.03f, 0.72f);

	/** 填充色（失衡值累积中） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor FillColor = FLinearColor(1.0f, 0.52f, 0.04f, 1.0f);

	/** 接近满值时的填充色（切亮金并脉动，提示即将失衡） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor NearFullFillColor = FLinearColor(1.0f, 0.82f, 0.25f, 1.0f);

	/** 失衡中（倒计时）填充色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor StaggeredFillColor = FLinearColor(1.0f, 0.16f, 0.08f, 1.0f);

	/** 外框颜色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style")
	FLinearColor OutlineColor = FLinearColor(0.06f, 0.05f, 0.04f, 0.9f);

	/** 外框线宽（相对条高的比例；默认 0.08，设为 0 不画外框） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float OutlineWidthRatio = 0.08f;

	/** 底槽/填充与外框之间的内边距（相对条高的比例） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float InnerPaddingRatio = 0.12f;

	/** 圆角半径（相对条高的比例；0.5 = 胶囊形，0 = 直角） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float CornerRadiusRatio = 0.5f;

	/** 进入"接近满值"闪烁提示的阈值（0~1） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float NearFullRatio = 0.85f;

	/** 脉动频率（Hz）：接近满值 / 失衡倒计时时闪烁；0 = 关闭 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style", meta = (ClampMin = "0.0"))
	float PulseFrequencyHz = 4.0f;

	/** 脉动最低亮度（0~1；1 = 不脉动） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Style", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PulseMinBrightness = 0.65f;
};

/**
 * 失衡条 Widget 基类（CommonUI 体系：继承 UCommonUserWidget）。
 *
 * 两条使用路径：
 *   1. 【现在 / 无 UI 资源】直接用 C++ 兜底绘制：NativePaint 用 Slate 画一条圆角进度条
 *      （底槽 + 按比例填充 + 外框；累积中琥珀色，接近满值亮金脉动，失衡中红橙倒计时脉动）。
 *      也可在类默认值里填 BackgroundTexture / FillTexture / FrameTexture 三张贴图替换纯色块。
 *   2. 【以后 / WBP 资源就绪】建 WBP 继承本类：类默认值里把 bUseDefaultRender 设为 false，
 *      在 OnStaggerBarViewDataUpdated / OnStaggerStateChanged 里驱动自己的 Image / ProgressBar / 动画。
 *      替换入口在 UZCCombatUISettings::StaggerBarWidgetClass（项目设置里指到该 WBP 即可全局生效）。
 *
 * 数据流：UZCCombatComponent → FZCStaggerBarViewData → UZCStaggerBarWidgetComponent（每帧推）
 *        → SetViewData → 本类绘制/蓝图事件。只读战斗数据，不反向修改。
 */
UCLASS(BlueprintType, Blueprintable, meta = (DisplayName = "ZC Stagger Bar Widget"))
class ZC_UI_API UZCStaggerBarWidget : public UCommonUserWidget
{
	GENERATED_BODY()

public:
	/** 推送视图数据（由 UZCStaggerBarWidgetComponent / 未来 HUD 调用；数据无变化时调用方不会重复推） */
	UFUNCTION(BlueprintCallable, Category = "ZC|UI|StaggerBar")
	void SetViewData(const FZCStaggerBarViewData& InViewData);

	/** 当前视图数据（C++ 只读访问） */
	const FZCStaggerBarViewData& GetViewData() const { return ViewData; }

	// ---------------- 未来 UI 资源接口 ----------------
	/** 是否使用 C++ 默认绘制（纯色/贴图条）。用 WBP 自建控件时在类默认值里设为 false */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|UI|StaggerBar|Render")
	bool bUseDefaultRender = true;

	/** 可选底槽贴图：为空用 Style.TrackColor 纯色绘制（资源就绪后直接填，无需建 WBP） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|UI|StaggerBar|Resources")
	TSoftObjectPtr<UTexture2D> BackgroundTexture;

	/** 可选填充贴图：按失衡比例裁剪左段显示（不会把整张图压扁） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|UI|StaggerBar|Resources")
	TSoftObjectPtr<UTexture2D> FillTexture;

	/** 可选外框贴图：叠在最上层，为空用 Style.OutlineColor 画圆角描边 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|UI|StaggerBar|Resources")
	TSoftObjectPtr<UTexture2D> FrameTexture;

	/** 纯色兜底样式 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|UI|StaggerBar|Style")
	FZCStaggerBarStyle Style;

	/** 蓝图钩子：每次视图数据更新（WBP 在这里把 ViewData 映射到自己的控件 / 材质参数 / 动画） */
	UFUNCTION(BlueprintImplementableEvent, Category = "ZC|UI|StaggerBar")
	void OnStaggerBarViewDataUpdated(const FZCStaggerBarViewData& InViewData);

	/** 蓝图钩子：失衡状态切换（true=进入失衡，播闪白/抖动/音效；false=失衡结束恢复） */
	UFUNCTION(BlueprintImplementableEvent, Category = "ZC|UI|StaggerBar")
	void OnStaggerStateChanged(bool bStaggered);

protected:
	virtual int32 NativePaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;

private:
	/** 当前视图数据（蓝图只读；由 SetViewData 写入） */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|UI|StaggerBar", meta = (AllowPrivateAccess = "true"))
	FZCStaggerBarViewData ViewData;
};
