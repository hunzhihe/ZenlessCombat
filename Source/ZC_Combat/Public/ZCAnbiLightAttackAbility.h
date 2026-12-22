// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCGameplayAbility.h"
#include "ZCAnbiLightAttackAbility.generated.h"

class UAnimMontage;
class UZCCharacterDataAsset;
struct FZCNormalAttackComboData;
struct FZCNormalAttackSegmentData;

/**
 * 普攻连段时间参数（纯逻辑计算结果，便于测试与日志）。
 *
 * 时间轴（以蒙太奇时间为准；蒙太奇 = [攻击序列 | 收招序列]）：
 *
 *   0 ─── BufferStart ─── (可缓存输入区间) ─── BufferEnd ─── TransitionTime ─── AttackPhaseDuration ─── 蒙太奇结束
 *   |                        缓存区间（窗口内按键 → 缓存）        | 开始混合到下一段 | 攻击序列结束（收招开始） |
 *
 *   - BufferStart/End = 攻击序列时长 × 比例（编辑器可调）
 *   - TransitionTime  = 攻击序列时长 − 衔接混合时长（缓存到输入后，在此刻混合到下一段，跳过收招）
 */
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCComboBufferTiming
{
	GENERATED_BODY()

	/** 攻击序列（蒙太奇第一段动画）时长（秒） */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Anbi|Combo")
	float AttackPhaseDuration = 0.0f;

	/** 输入缓存窗口起点（秒，蒙太奇时间） */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Anbi|Combo")
	float BufferStartTime = 0.0f;

	/** 输入缓存窗口终点（秒，蒙太奇时间） */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Anbi|Combo")
	float BufferEndTime = 0.0f;

	/** 衔接时刻（秒，蒙太奇时间）：缓存到输入后在此刻混合到下一段蒙太奇 */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Anbi|Combo")
	float TransitionTime = 0.0f;
};

/**
 * Anbi 普攻连段技能基类（新规范：一段普攻 = 一个 GA + 一个蒙太奇）。
 *
 * 子类：UGA_Anbi_L1 ~ UGA_Anbi_L4，分别对应蒙太奇 AMT_NormalAttack_End_1 ~ End_4。
 * 每个蒙太奇内部都包含「攻击序列 + 收招序列」两段（如 End_1 = L1_00_Attack + L1_01_End）。
 *
 * 行为：
 *   1. 激活时播放自己的蒙太奇（不停止其他蒙太奇，以便上一段淡出与这一段混入形成交叉混合）
 *   2. 按玩家输入攻击键推进段数：当前段激活期间按攻击键 → 交给 NotifyAttackInput：
 *        · 位置落在 [BufferWindowStart, BufferWindowEnd]（占攻击序列时长的比例，编辑器可调）→ 缓存输入
 *        · 已到衔接时刻（攻击序列末尾 − 混合时长）或之后才按 → 立即衔接下一段
 *        · 过早（窗口起点前）或过晚（窗口终点后 / 已进入收招）→ 忽略
 *   3. 有缓存输入且到达衔接时刻 → 结束自己（蒙太奇以 ComboTransitionBlendTime 混出），
 *      立刻激活 NextComboAbility（下一段以同样的混合时长混入）→ 跳过本段的收招序列
 *   4. 没有缓存输入 → 蒙太奇完整播完（攻击 + 收招）后由计时器结束技能
 *   5. 被受击/闪避/弹刀/特殊技/终结技等取消时（AssetTags 含 State.Attacking）→ 结束并混出蒙太奇
 *
 * 配置来源：
 *   - 类默认值：本类属性（可在蓝图子类细节面板修改）
 *   - 角色数据资产：UZCCharacterDataAsset::NormalAttack 对应段（ApplyCharacterData 在角色初始化时下发，优先生效）
 *
 * 说明：本阶段只负责蒙太奇播放/输入缓存/收招跳过；命中判定等后续接入。
 */
UCLASS(Abstract, BlueprintType, Blueprintable)
class ZC_COMBAT_API UZCAnbiLightAttackAbility : public UZCGameplayAbility
{
	GENERATED_BODY()

public:
	UZCAnbiLightAttackAbility();

	/** 应用角色数据资产「普攻连段」中本段对应的配置（蒙太奇、缓存区间、混合时长） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

	/** 找到当前正在激活的普攻连段技能（没有则返回 nullptr）；供角色输入层转发攻击键 */
	static UZCAnbiLightAttackAbility* FindActiveAttack(const AActor* Owner);

	/** 本段在普攻连段中的序号（0=L1 … 3=L4；子类重写） */
	virtual int32 GetComboSegmentIndex() const { return 0; }

	/**
	 * 玩家按下攻击键：在缓存窗口内则缓存本次输入；
	 * 若当前位置已到/超过衔接时刻则立即衔接到下一段。返回是否接受（缓存或衔接成功）。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Anbi|Combo")
	bool NotifyAttackInput();

	/** 当前是否已缓存下一段攻击输入（等待衔接时刻） */
	UFUNCTION(BlueprintPure, Category = "ZC|Anbi|Combo")
	bool HasBufferedAttackInput() const { return bBufferedAttackInput; }

	// ---------------- 纯逻辑（自动化测试/日志用） ----------------
	/** 计算普攻连段的时间参数（比例会被钳制到 0~1，起止顺序颠倒时自动交换） */
	static FZCComboBufferTiming ComputeBufferTiming(float AttackPhaseDuration, float BufferStartRatio, float BufferEndRatio, float TransitionBlendTime);

	/** 输入位置（秒，蒙太奇时间）是否落在输入缓存窗口内（闭区间） */
	static bool IsPositionInBufferWindow(float Position, const FZCComboBufferTiming& Timing);

	/** 取蒙太奇中攻击序列（第一段动画）的结束时间；没有轨道时退回蒙太奇总长 */
	static float ComputeAttackPhaseDuration(const UAnimMontage* Montage);

	// ---------------- 配置（类默认值；可被 UZCCharacterDataAsset::NormalAttack 覆盖） ----------------
	/** 本段普攻蒙太奇（如 AMT_NormalAttack_End_1：内含攻击序列 + 收招序列） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Combo")
	TSoftObjectPtr<UAnimMontage> AttackMontage;

	/** 下一段连段技能（缓存到输入并到达衔接时刻后激活；末段为空） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Combo")
	TSubclassOf<UZCAnbiLightAttackAbility> NextComboAbility;

	/** 输入缓存窗口起点（占攻击序列时长比例 0~1）：早于该时刻的攻击输入不缓存 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Combo", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BufferWindowStartRatio = 0.0f;

	/** 输入缓存窗口终点（占攻击序列时长比例 0~1）：晚于该时刻（已进入收招）的攻击输入不缓存 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Combo", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BufferWindowEndRatio = 1.0f;

	/** 衔接下一段时的交叉混合时长（秒）：本段蒙太奇混出 + 下一段蒙太奇混入共用 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Combo", meta = (ClampMin = "0.0"))
	float ComboTransitionBlendTime = 0.10f;

	/** 被外部取消（受击/闪避/弹刀/特殊技等）时，本段蒙太奇混出时长（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Combo", meta = (ClampMin = "0.0"))
	float CancelBlendOutTime = 0.10f;

protected:
	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;

	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		bool bReplicateEndAbility,
		bool bWasCancelled) override;

	/** 把数据资产里的一段配置写入本技能字段 */
	void ApplySegmentConfig(const FZCNormalAttackSegmentData& Segment, const FZCNormalAttackComboData& Combo);

	/** 当前蒙太奇播放位置（秒）：优先读 AnimInstance，读不到时退回激活后经过的世界时间 */
	float GetCurrentMontagePosition() const;

	/** 衔接时刻计时器回调：有缓存输入则衔接到下一段 */
	void HandleTransitionTimeReached();

	/** 结束本段（混出蒙太奇，记录为"衔接/跳过收招"），并激活 NextComboAbility */
	void AdvanceToNextCombo();

	/** 整段蒙太奇（含收招）播完：正常结束技能 */
	void HandleMontageFinished();

	/** 停止当前蒙太奇（按给定混出时长） */
	void StopActiveMontage(float BlendOutTime);

private:
	/** 当前正在播放/混出的本段蒙太奇 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveMontage;

	/** 是否已缓存了下一段攻击输入 */
	bool bBufferedAttackInput = false;

	/** 是否因衔接到下一段而结束（区分取消/自然结束） */
	bool bHandedOff = false;

	/** 本段攻击序列时长（秒） */
	float ActiveAttackPhaseDuration = 0.0f;

	/** 本次激活的衔接时刻（秒，蒙太奇时间） */
	float TransitionTime = 0.0f;

	/** 激活时刻（世界时间，秒）：读不到 AnimInstance 时用来估算位置 */
	double StartTimeSeconds = -1.0;

	/** 衔接时刻计时器 */
	FTimerHandle TransitionTimerHandle;

	/** 整段播完计时器 */
	FTimerHandle EndTimerHandle;
};
