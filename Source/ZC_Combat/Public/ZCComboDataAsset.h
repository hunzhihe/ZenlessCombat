// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "ZCComboTypes.h"
#include "ZCComboDataAsset.generated.h"

/**
 * 连招配置资产。
 *
 * 一段连招 = 若干 FZCComboSegment 的顺序表。角色身上可以挂不同资产，
 * 从而实现"每个角色一套连招"而不改代码。
 *
 * 当前阶段没有制作资产，组件在未指定资产时回退到 MakeDefaultCombo() 的内置四段，
 * 保证逻辑可以先跑通；等策划配好资产，替换引用即可。
 */
UCLASS(BlueprintType)
class ZC_COMBAT_API UZCComboDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** 连招段序列，按数组顺序依次衔接（可直接在资产细节面板里增删、调数值） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ZC|Combo")
	TArray<FZCComboSegment> Segments;

	/**
	 * 一键填充内置四段默认值。
	 * 只用于新建资产时快速起一个可用配置，之后再手改比例即可。
	 */
	UFUNCTION(CallInEditor, Category = "ZC|Combo")
	void ResetToDefaultCombo();

	/**
	 * 内置默认四段连招（无资产时使用），与 AMT_NormalAttack 的 Attack1~Attack4 对齐。
	 * 数值刻意做成"越往后越慢、倍率越高"：前两段快而轻，第三段变重，第四段收尾最重。
	 */
	UFUNCTION(BlueprintPure, Category = "ZC|Combo")
	static TArray<FZCComboSegment> MakeDefaultCombo();
};
