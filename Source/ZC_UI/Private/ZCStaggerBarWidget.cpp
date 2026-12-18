// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCStaggerBarWidget.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateBrush.h"

void UZCStaggerBarWidget::SetViewData(const FZCStaggerBarViewData& InViewData)
{
	const bool bWasStaggered = ViewData.bStaggered;
	const bool bWasVisible = ViewData.bVisible;

	ViewData = InViewData;

	// 蓝图钩子：WBP 在这里把 ViewData 绑到自己的控件 / 材质 / 动画
	OnStaggerBarViewDataUpdated(ViewData);

	if (InViewData.bStaggered != bWasStaggered)
	{
		OnStaggerStateChanged(InViewData.bStaggered);
	}

	// 兜底绘制走 NativePaint：数据变化时（含失衡倒计时每帧递减）触发重绘
	if (ViewData.bVisible || bWasVisible)
	{
		InvalidateLayoutAndVolatility();
	}
}

int32 UZCStaggerBarWidget::NativePaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	// UMG 自己的绘制（WBP 子控件 / BP 的 OnPaint）先画；兜底条画在更上层
	const int32 OutLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	if (!bUseDefaultRender || !ViewData.bVisible)
	{
		return OutLayer;
	}

	const FVector2f LocalSize = AllottedGeometry.GetLocalSize();
	const float Width = LocalSize.X;
	const float Height = LocalSize.Y;
	if (Width < 1.0f || Height < 1.0f)
	{
		return OutLayer;
	}

	// 贴图资源按需懒加载（软引用填进类默认值即可，不需要提前常驻）
	if (!BackgroundTexture.IsNull() && BackgroundTexture.Get() == nullptr)
	{
		const_cast<UZCStaggerBarWidget*>(this)->BackgroundTexture.LoadSynchronous();
	}
	if (!FillTexture.IsNull() && FillTexture.Get() == nullptr)
	{
		const_cast<UZCStaggerBarWidget*>(this)->FillTexture.LoadSynchronous();
	}
	if (!FrameTexture.IsNull() && FrameTexture.Get() == nullptr)
	{
		const_cast<UZCStaggerBarWidget*>(this)->FrameTexture.LoadSynchronous();
	}

	const float TimeSeconds = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;

	// 脉动系数（0~1）：只有"接近满值 / 失衡倒计时"时使用；其余时间 Pulse 恒为 1，条不闪
	float Pulse = 1.0f;
	if (Style.PulseFrequencyHz > 0.0f && Style.PulseMinBrightness < 1.0f)
	{
		const float Wave = 0.5f + 0.5f * FMath::Sin(TimeSeconds * 2.0f * PI * Style.PulseFrequencyHz);
		Pulse = FMath::Lerp(Style.PulseMinBrightness, 1.0f, Wave);
	}

	const float CornerRadius = Height * FMath::Clamp(Style.CornerRadiusRatio, 0.0f, 0.5f);
	const float OutlineWidth = Height * FMath::Clamp(Style.OutlineWidthRatio, 0.0f, 0.5f);
	const float InnerPadding = Height * FMath::Clamp(Style.InnerPaddingRatio, 0.0f, 0.5f);

	const FVector2f FullPos(0.0f, 0.0f);
	const FVector2f FullSize(Width, Height);
	const FPaintGeometry FullGeometry = AllottedGeometry.ToPaintGeometry(FullSize, FSlateLayoutTransform(FullPos));

	// ---------------- 1) 底槽 ----------------
	if (UTexture2D* BackgroundTex = BackgroundTexture.Get())
	{
		FSlateBrush Brush;
		Brush.SetResourceObject(BackgroundTex);
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.SetImageSize(FVector2f(Width, Height));
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, FullGeometry, &Brush, ESlateDrawEffect::None, FLinearColor::White);
	}
	else
	{
		const FSlateRoundedBoxBrush TrackBrush(Style.TrackColor, CornerRadius);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, FullGeometry, &TrackBrush, ESlateDrawEffect::None, FLinearColor::White);
	}

	// ---------------- 2) 填充 ----------------
	const float InnerWidth = FMath::Max(Width - InnerPadding * 2.0f, 0.0f);
	const float InnerHeight = FMath::Max(Height - InnerPadding * 2.0f, 0.0f);

	// 未失衡：填失衡值比例；失衡中：条改为"剩余失衡时间"倒计时（从满递减到 0）
	const float FillRatio = FMath::Clamp(ViewData.bStaggered ? ViewData.StaggerRemainingRatio : ViewData.Ratio, 0.0f, 1.0f);
	const bool bNearFull = !ViewData.bStaggered && FillRatio >= Style.NearFullRatio;

	// 颜色：累积中（琥珀）→ 近满（亮金 + 脉动）；失衡中（红橙 + 脉动）
	FLinearColor FillColor = Style.FillColor;
	if (ViewData.bStaggered)
	{
		FillColor = FLinearColor(
			Style.StaggeredFillColor.R * Pulse,
			Style.StaggeredFillColor.G * Pulse,
			Style.StaggeredFillColor.B * Pulse,
			Style.StaggeredFillColor.A);
	}
	else if (bNearFull)
	{
		FillColor = FLinearColor(
			Style.NearFullFillColor.R * Pulse,
			Style.NearFullFillColor.G * Pulse,
			Style.NearFullFillColor.B * Pulse,
			Style.NearFullFillColor.A);
	}

	if (FillRatio > 0.001f && InnerWidth > 0.5f && InnerHeight > 0.5f)
	{
		// 少量累积时也露出一个小圆头，避免"打了却看不到条动"
		const float FillWidth = FMath::Min(
			FMath::Max(InnerWidth * FillRatio, FMath::Min(InnerHeight, InnerWidth)),
			InnerWidth);
		const FVector2f FillPos(InnerPadding, InnerPadding);
		const FVector2f FillSize(FillWidth, InnerHeight);
		const FPaintGeometry FillGeometry = AllottedGeometry.ToPaintGeometry(FillSize, FSlateLayoutTransform(FillPos));

		if (UTexture2D* FillTex = FillTexture.Get())
		{
			// 贴图按 UV 裁剪左段：条越满，采样贴图越靠右，整张图不会被压扁变形
			FSlateBrush Brush;
			Brush.SetResourceObject(FillTex);
			Brush.DrawAs = ESlateBrushDrawType::Image;
			Brush.SetImageSize(FVector2f(InnerWidth, InnerHeight));
			Brush.SetUVRegion(FBox2f(FVector2f(0.0f, 0.0f), FVector2f(FillRatio, 1.0f)));
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, FillGeometry, &Brush, ESlateDrawEffect::None, FLinearColor::White);
		}
		else
		{
			const FSlateRoundedBoxBrush FillBrush(FillColor, FMath::Max(CornerRadius - InnerPadding, 0.0f));
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, FillGeometry, &FillBrush, ESlateDrawEffect::None, FLinearColor::White);
		}
	}

	// ---------------- 3) 外框 ----------------
	if (OutlineWidth > 0.01f && Style.OutlineColor.A > 0.0f)
	{
		if (UTexture2D* FrameTex = FrameTexture.Get())
		{
			FSlateBrush Brush;
			Brush.SetResourceObject(FrameTex);
			Brush.DrawAs = ESlateBrushDrawType::Image;
			Brush.SetImageSize(FVector2f(Width, Height));
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, FullGeometry, &Brush, ESlateDrawEffect::None, FLinearColor::White);
		}
		else
		{
			const FSlateRoundedBoxBrush FrameBrush(FLinearColor::Transparent, CornerRadius, Style.OutlineColor, OutlineWidth);
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, FullGeometry, &FrameBrush, ESlateDrawEffect::None, FLinearColor::White);
		}
	}

	return LayerId + 3;
}
