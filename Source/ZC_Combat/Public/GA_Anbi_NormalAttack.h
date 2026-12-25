// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCGameplayAbility.h"
#include "ZCCharacterDataAsset.h"
#include "GA_Anbi_NormalAttack.generated.h"

class UAnimMontage;

/**
 * 普攻连段时间参数（纯逻辑计算结果，便于测试与日志）。
 *
 * 时间轴（以蒙太奇时间为准；蒙太奇 = [攻击片段 | 收招序列]，攻击片段可配置起始/终止点）：
 *
 *   Start ─── BufferStart ─── (可缓存输入区间) ─── BufferEnd ─── TransitionTime ─── End ─── 蒙太奇结束
 *   |                           缓存区间（窗口内按键 → 缓存）        | 开始混合到下一段 | 攻击片段结束（收招开始） |
 *
 *   - BufferStart/End = Start + 有效攻击时长 × 比例（编辑器可调；有效时长 = End − Start）
 *   - TransitionTime  = End − 衔接混合时长（不低于 Start；缓存输入后在此刻混合到下一段，跳过收招）
 */
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCComboBufferTiming
{
	GENERATED_BODY()

	/** 攻击片段起始时间（秒，蒙太奇时间） */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Anbi|Combo")
	float AttackPhaseStartTime = 0.0f;

	/** 有效攻击时长（秒）= 攻击片段终止 − 起始 */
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
 * 攻击片段起止范围（解析后的有效播放区间，秒，蒙太奇时间）。
 */
USTRUCT(BlueprintType)
struct ZC_COMBAT_API FZCComboAttackPhaseRange
{
	GENERATED_BODY()

	/** 攻击片段播放起始时间（秒，蒙太奇时间；也是蒙太奇开始播放的位置） */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Anbi|Combo")
	float StartTime = 0.0f;

	/** 攻击片段终止时间（秒，蒙太奇时间；到达后视为进入收招序列） */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Anbi|Combo")
	float EndTime = 0.0f;

	/** 有效攻击时长（秒）= EndTime − StartTime */
	UPROPERTY(BlueprintReadOnly, Category = "ZC|Anbi|Combo")
	float Duration = 0.0f;
};

/**
 * GA_Anbi_NormalAttack：Anbi 普攻连段（整个 L1~L4 连段在这一个 GA 中完成）。
 *
 * 段配置来自 `Segments`（默认 4 段，对应蒙太奇 AMT_NormalAttack_End_1 ~ End_4，也可由
 * UZCCharacterDataAsset::NormalAttack 下发覆盖）。每个蒙太奇内部都包含「攻击序列 + 收招序列」两段
 * （如 End_1 = L1_00_Attack 0.70s + L1_01_End 2.27s，总长 2.97s）。
 *
 * 行为：
 *   1. 激活时从第 1 段开始：嵌套播放该段蒙太奇（bStopAllMontages=false，便于与上一段混出交叉混合）
 *   2. 按玩家输入攻击键推进段数：本 GA 激活期间按攻击键 → 交给 NotifyAttackInput：
 *        · 位置落在 [BufferWindowStart, BufferWindowEnd]（占攻击序列时长的比例，编辑器可调）→ 缓存输入
 *        · 已到衔接时刻（攻击序列末尾 − 混合时长）或之后才按 → 立即切下一段
 *        · 过早（窗口起点前）或过晚（窗口终点后 / 已进入收招）→ 忽略
 *   3. 有缓存输入且到达衔接时刻 → 停掉当前段蒙太奇（以 ComboTransitionBlendTime 混出），
 *      立刻在同一 GA 内开始下一段（下一段以同样的混合时长混入）→ 跳过本段的收招序列
 *   4. 没有缓存输入 → 当前段蒙太奇完整播完（攻击 + 收招）后结束整个连段
 *   5. 末段（L4）同样接受缓存输入：衔接时刻到达后以混合时长切回第 1 段（L1），
 *      重新开始一个新的普攻循环（L1→L2→L3→L4→L1…）；末段不缓存则在 L4 完整播完攻击 + 收招后结束
 *   6. 非攻击序列（收招序列）中按攻击键：立即跳过剩余收招，以 ComboTransitionBlendTime 混出并混入
 *      第 1 段（L1），马上从普攻一段重新开始新一轮循环（任何段的收招都会回到 L1）；
 *      本 GA 未激活（Idle/移动等非攻击状态）时按攻击键由角色输入层激活本 GA，同样从第 1 段开始
 *   7. 攻击片段起止时间：每段可配 AttackPhaseStartTime（默认 0，蒙太奇播放起点）与
 *      AttackPhaseEndTime（默认 0 = 自动取蒙太奇第一段动画结束时间）；蒙太奇以起始时间为
 *      InTimeToStartMontageAt 开始播放，以终止时间作为攻击序列结束/收招开始时刻；
 *      缓存窗口比例、衔接时刻、播放倍率、移动跳过收招、收招判定均按 [Start, End] 有效区间计算
 *   8. 第一段动画序列（攻击序列）播放倍率：每段可配 AttackPhasePlayRate（默认 1.2）；
 *      已缓存下一步攻击输入时按该倍率播放；没有缓存输入时按完整比例 1.0 播放；
 *      收招序列始终按 1.0 播放。倍率动态切换时重排衔接/结束计时器（真实时间按倍率折算）
 *   9. 移动输入忽略收招：攻击序列期间检测到移动输入（且未缓存下一段攻击）→ 攻击序列播完后
 *      不再播放收招序列，直接混出结束连段把控制权交还移动；若已在收招序列中检测到移动输入，
 *      立即结束连段（收招可被移动输入取消）。缓存攻击输入优先于移动输入
 *   10. 被受击/闪避/弹刀/特殊技/终结技等取消时（AssetTags 含 State.Attacking）→ 结束并混出蒙太奇
 *
 * 配置来源：
 *   - 类默认值：本类属性（可在蓝图子类细节面板修改）
 *   - 角色数据资产：UZCCharacterDataAsset::NormalAttack（ApplyCharacterData 在角色初始化时下发，优先生效）
 *
 * 说明：本阶段只负责蒙太奇播放/输入缓存/收招跳过；命中判定等后续接入。
 */
UCLASS(BlueprintType, Blueprintable)
class ZC_COMBAT_API UGA_Anbi_NormalAttack : public UZCGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_Anbi_NormalAttack();

	/** 应用角色数据资产的「普攻连段」配置（4 段蒙太奇、逐段缓存区间、混合时长） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

	/** 找到当前正在激活的普攻连段 GA（没有则返回 nullptr）；供角色输入层转发攻击键 */
	static UGA_Anbi_NormalAttack* FindActiveAttack(const AActor* Owner);

	/**
	 * 玩家按下攻击键：在缓存窗口内则缓存本次输入；
	 * 若当前位置已到/超过衔接时刻则立即切到下一段。返回是否接受（缓存或已切段）。
	 * 完美变招（L3_Perfect）可重写本函数加入完美输入窗口判定。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Anbi|Combo")
	virtual bool NotifyAttackInput();

	/** 当前正在播放的连段段序号（0=L1 … 3=L4；未激活返回 INDEX_NONE） */
	UFUNCTION(BlueprintPure, Category = "ZC|Anbi|Combo")
	int32 GetCurrentSegmentIndex() const { return CurrentSegmentIndex; }

	/** 连段总段数 */
	UFUNCTION(BlueprintPure, Category = "ZC|Anbi|Combo")
	int32 GetSegmentCount() const { return Segments.Num(); }

	/** 当前是否已缓存下一段攻击输入（等待衔接时刻） */
	UFUNCTION(BlueprintPure, Category = "ZC|Anbi|Combo")
	bool HasBufferedAttackInput() const { return bBufferedAttackInput; }

	/** 是否普攻分支技 GA（GA_Anbi_Branch_Normal / GA_Anbi_Skill）；用于区分日志/技能收招再触发等 */
	virtual bool IsBranchSkillAbility() const { return false; }

	/**
	 * 普攻分支技请求（右键触发；右键不进入输入缓存，攻击序列中按下无效）：
	 *   - 当前有普攻 / 变招 / 分支技类 GA 激活：
	 *       · 若仍处于攻击序列 → 忽略本次右键（不排队、不缓存；需等攻击序列结束后再按）；
	 *       · 若处于收招序列（攻击序列已结束）→ 立即结束当前 GA 并切换/再次触发分支技（打断收招）；
	 *         分支技自身收招中再次按右键即打断收招再次触发技能（形态由当前能量重新选择）
	 *   - 当前没有普攻类 GA 激活（待机/移动等）→ 直接激活分支技
	 * 返回是否受理（切换/再次触发/激活成功）；攻击序列中被忽略返回 false。
	 */
	static bool RequestBranchSkill(AActor* Owner, TSubclassOf<UGA_Anbi_NormalAttack> SkillAbilityClass);

	/**
	 * 纯逻辑：分支技右键输入时机是否有效。
	 * 未激活普攻类 GA → 有效；普攻类 GA 激活时仅收招序列（攻击序列已结束）有效，攻击序列中无效。
	 */
	static bool IsBranchSkillInputTimingValid(bool bNormalAttackActive, bool bInRecoveryPhase);

	/**
	 * 当前是否处于普攻 L3 阶段（普通 GA 激活到索引 2；GA_Anbi_L3_Perfect 恒为 true）。
	 * L3 攻击序列的输入缓存窗口内按右键 → 记录后，等 L3 攻击序列播完切到 GA_Anbi_L4_Skill。
	 */
	virtual bool IsL3AttackStage() const { return CurrentSegmentIndex == 2; }

	/** 是否已记录“L3 缓存窗口内右键请求 L4 变招技能”（L3 攻击序列播完后执行） */
	UFUNCTION(BlueprintPure, Category = "ZC|Anbi|Combo")
	bool HasPendingL4SkillRequest() const { return bPendingL4SkillRequest; }

	/**
	 * L3 阶段右键请求 L4 变招技能（GA_Anbi_L4_Skill）：
	 *   - 仅在 L3 阶段的攻击序列输入缓存窗口内有效（过早/收招中无效）
	 *   - 记录请求后，等 L3 攻击序列播完（衔接点）切换到 GA_Anbi_L4_Skill
	 *     （由它按当时能量选择 AMT_NormalAttack_3toNormalSkill / AMT_NormalAttack_3toPerfectSkill）
	 *   - 已到/超过衔接点时立即切换
	 */
	bool RequestL4SkillFromL3();

	/** 纯逻辑：能否在 L3 阶段接受 L4 变招技能的右键请求（必须在 L3 阶段、攻击序列内、落在缓存窗口内） */
	static bool CanRequestL4Skill(bool bInL3Stage, bool bInRecoveryPhase, bool bInBufferWindow);

	// ---------------- 纯逻辑（自动化测试/日志用） ----------------
	/**
	 * 解析攻击片段的实际起止范围（秒，蒙太奇时间）：
	 *   - 起始夹到 [0, MontageLength]
	 *   - 配置终止 > 0 用配置值，否则（0 = 自动）用 AutoAttackEndTime（第一段动画结束时间）
	 *   - 终止夹到 [0, MontageLength]；非法区间（终止 <= 起始）回退为播完剩余整段蒙太奇
	 */
	static FZCComboAttackPhaseRange ResolveAttackPhaseRange(float MontageLength, float AutoAttackEndTime, float ConfigStartTime, float ConfigEndTime);

	/**
	 * 计算普攻连段的时间参数（比例会被钳制到 0~1，起止顺序颠倒时自动交换）。
	 * AttackPhaseStartTime 为攻击片段起始偏移（秒，蒙太奇时间），默认 0 兼容旧调用。
	 */
	static FZCComboBufferTiming ComputeBufferTiming(float AttackPhaseDuration, float BufferStartRatio, float BufferEndRatio, float TransitionBlendTime, float AttackPhaseStartTime = 0.0f);

	/** 输入位置（秒，蒙太奇时间）是否落在输入缓存窗口内（闭区间） */
	static bool IsPositionInBufferWindow(float Position, const FZCComboBufferTiming& Timing);

	/** 取蒙太奇中攻击序列（第一段动画）的自动结束时间；没有轨道时退回蒙太奇总长 */
	static float ComputeAttackPhaseDuration(const UAnimMontage* Montage);

	/**
	 * 下一段序号（循环连段）：末段之后回到第 0 段（L1），开始新一轮普攻循环；
	 * 索引非法（负数/越界）或段数 <= 0 时返回 INDEX_NONE
	 */
	static int32 GetNextSegmentIndex(int32 InCurrentIndex, int32 InSegmentCount);

	/**
	 * 解析播放倍率：攻击序列内且已缓存下一步攻击输入（bHasNextStepInput）→ 配置倍率（夹到 [0.1, 4.0]）；
	 * 未缓存输入或已进入收招序列 → 1.0（完整比例）
	 */
	static float ResolveAttackPlayRate(bool bHasNextStepInput, float ConfiguredPlayRate, bool bInAttackPhase);

	/** 从 CurrentPosition 按 PlayRate 播到 TargetPosition 所需的真实时间（秒）；目标已过则返回 0 */
	static float ComputeRealTimeRemaining(float CurrentPosition, float TargetPosition, float PlayRate);

	/**
	 * 从 CurrentPosition 播到整段蒙太奇（攻击 + 收招）结束所需真实时间（秒）：
	 * 到 AttackPhaseEndTime 之前按 AttackPlayRate 折算，之后收招序列固定 1.0 倍率
	 */
	static float ComputeRealTimeToMontageEnd(float CurrentPosition, float AttackPhaseEndTime, float MontageLength, float AttackPlayRate);

	/**
	 * 攻击序列播完时是否因移动输入忽略收招：有移动输入且没有缓存下一段攻击输入。
	 * 已缓存攻击输入时优先衔接下一段（返回 false）
	 */
	static bool ShouldSkipRecoveryByMoveInput(bool bHasMoveInput, bool bHasBufferedAttackInput);

	/**
	 * 当前位置是否处于收招序列（非攻击序列）：收招阶段标记已置位，或位置已超过攻击片段终止时间。
	 * 位于收招序列时按攻击键 → 立即切换到第 1 段（L1）重新开始
	 */
	static bool IsInRecoveryPhase(float CurrentPosition, float AttackPhaseEndTime, bool bRecoveryPhaseFlag);

	// ---------------- 配置（类默认值；可被 UZCCharacterDataAsset::NormalAttack 覆盖） ----------------
	/** L1~L4 各段配置：蒙太奇 + 输入缓存窗口（占攻击序列时长的比例） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Combo")
	TArray<FZCNormalAttackSegmentData> Segments;

	/** 段间衔接时的交叉混合时长（秒）：上一段蒙太奇混出 + 下一段蒙太奇混入共用 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Combo", meta = (ClampMin = "0.0"))
	float ComboTransitionBlendTime = 0.10f;

	/** 被外部取消（受击/闪避/弹刀/特殊技等）时，当前段蒙太奇混出时长（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Combo", meta = (ClampMin = "0.0"))
	float CancelBlendOutTime = 0.10f;

	/**
	 * 连段推进到第 3 段（L3，索引 2）时接管的完美变招技能类（默认 GA_Anbi_L3_Perfect）。
	 * 仅当角色已授予该技能时才执行跨 GA 切换；留空或未授予则继续播放内部 L3 段（兼容旧行为）
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|Combo")
	TSubclassOf<UGA_Anbi_NormalAttack> L3PerfectAbilityClass;

	/**
	 * 本段蒙太奇播放入场时的混入时长（秒）。
	 * 默认沿用段间衔接混合时长 ComboTransitionBlendTime；
	 * 注意 RootMotionFromEverything 下混入期间根运动按混合权重缩放，
	 * 依赖前段根位移的 GA（如 GA_Anbi_RushAttack）可重写为更短的独立混入时长以保留位移
	 */
	virtual float GetMontageBlendInTime() const { return ComboTransitionBlendTime; }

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

	/** 把一份普攻连段配置写入本技能字段（构造时用默认配置，运行时用数据资产） */
	void ApplyComboConfig(const FZCNormalAttackComboData& Combo);

	/** 把完美变招段配置映射为单段普攻配置（Segments 重置为 1 段；供 L3_Perfect / L4_Perfect 复用） */
	void ApplyPerfectSegmentConfig(const FZCPerfectAttackSegmentData& PerfectSegment);

	/** 把一份普攻段配置直接设为唯一段（Segments 重置为 1 段；供分支技等单段 GA 复用） */
	void ApplySingleSegmentConfig(const FZCNormalAttackSegmentData& Segment);

	/**
	 * 将当前段蒙太奇按衔接混合时长混出并结束本 GA，下一帧在角色上激活目标技能并指定起始段。
	 * 用于正常连段与完美变招 GA 之间的跨技能切换（如 L3_Perfect → L4_Perfect、L3_Perfect → 正常 L4）
	 */
	void HandOffToAbility(TSubclassOf<UGA_Anbi_NormalAttack> AbilityClass, int32 StartSegmentIndex);

	/** 下一帧在 Owner 的技能实例上写入起始段并尝试激活目标技能类 */
	static void RequestActivateAbilityAtSegment(AActor* Owner, TSubclassOf<UGA_Anbi_NormalAttack> AbilityClass, int32 StartSegmentIndex);

	/** Owner 的 ASC 是否已授予目标技能类（用于安全判断能否跨 GA 切换） */
	static bool IsAbilityGranted(const AActor* Owner, TSubclassOf<UGA_Anbi_NormalAttack> AbilityClass);

	/** 开始播放指定段（设置当前段、混入播放蒙太奇、布置衔接/结束计时器；子类可重写重置自身状态） */
	virtual bool BeginSegment(int32 SegmentIndex);

	/** 切到下一段：停掉当前段蒙太奇（衔接混合时长混出）→ 同一 GA 内开始下一段（子类可重写为跨 GA 切换） */
	virtual void AdvanceToNextSegment();

	/** 收招序列中按攻击键：跳过剩余收招，以衔接混合时长混出并混入第 1 段（L1）重新开始（子类可重写） */
	virtual void RestartFromFirstSegment(float CurrentPosition);

	/** 衔接时刻计时器回调：有缓存输入则切下一段 */
	void HandleTransitionTimeReached();

	/** 当前段整段蒙太奇（含收招）播完：结束连段 */
	void HandleMontageFinished();

	/** 按当前位置计算应使用的播放倍率（攻击序列内已缓存下一步输入 → 配置倍率；否则 1.0） */
	float ComputeDesiredPlayRate(float CurrentPosition) const;

	/** 按当前位置刷新蒙太奇播放倍率；倍率变化时更新蒙太奇并重排计时器 */
	void RefreshPlayRate();

	/** 设置当前生效的蒙太奇播放倍率（不重排计时器） */
	void ApplyActivePlayRate(float NewRate);

	/** 按当前倍率从当前位置重排 衔接 / 攻击段结束 / 整段结束 三个计时器 */
	void SchedulePhaseTimers(float CurrentPosition);

	/** 攻击序列播完进入收招：恢复 1.0 倍率播放收招序列；若有移动输入则忽略收招直接结束连段 */
	virtual void HandleAttackPhaseEnded();

	/** 当前是否有移动输入（最近一帧移动输入非零） */
	bool HasMoveInput() const;

	/** 轮询移动输入：标记“跳过收招”；已进入收招序列时立即结束连段（子类可重写忽略攻击期间的移动输入） */
	virtual void HandleMoveInputPoll();

	/** 当前蒙太奇播放位置（秒）：优先读 AnimInstance，读不到时退回本段激活后经过的世界时间 */
	float GetCurrentMontagePosition() const;

	/** 当前段配置（索引非法返回 nullptr） */
	const FZCNormalAttackSegmentData* GetCurrentSegmentConfig() const;

	/** 停止当前蒙太奇（按给定混出时长） */
	void StopActiveMontage(float BlendOutTime);

private:
	/** 跨 GA 切换时由 RequestActivateAbilityAtSegment 写入的起始段索引（激活时消费并清零） */
	int32 PendingStartSegmentIndex = 0;

	/** 是否正在跨 GA 切换（用于 EndAbility 日志区分“衔接变招”） */
	bool bHandoffTransition = false;

protected:
	/** 当前段正在播放/混出的蒙太奇 */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveMontage;

	/** 是否已记录 L3 缓存窗口内右键请求 L4 变招技能（L3 攻击序列播完后切到 GA_Anbi_L4_Skill） */
	bool bPendingL4SkillRequest = false;

	/** 当前段序号（0=L1 … 3=L4） */
	int32 CurrentSegmentIndex = INDEX_NONE;

	/** 是否已缓存下一段攻击输入 */
	bool bBufferedAttackInput = false;

	/** 是否正在执行切段（防重入） */
	bool bIsAdvancing = false;

	/** 当前段攻击片段起始时间（秒，蒙太奇时间） */
	float ActiveAttackPhaseStartTime = 0.0f;

	/** 当前段攻击片段终止时间（秒，蒙太奇时间）：到达后进入收招序列 */
	float ActiveAttackPhaseEndTime = 0.0f;

	/** 当前段有效攻击时长（秒）= 终止 − 起始 */
	float ActiveAttackPhaseDuration = 0.0f;

	/** 当前段整段蒙太奇时长（攻击 + 收招，秒） */
	float ActiveMontageLength = 0.0f;

	/** 当前生效的蒙太奇播放倍率（攻击序列内随下一步输入切换；收招阶段为 1.0） */
	float ActivePlayRate = 1.0f;

	/** 是否已进入收招阶段（攻击序列结束计时器触发后置位，防止边界处倍率来回抖动） */
	bool bRecoveryPhase = false;

	/** 当前段攻击序列期间是否检测到移动输入（攻击序列结束时据此忽略收招） */
	bool bMoveInputDetected = false;

	/** 本次结束是否由移动输入触发（用于 EndAbility 日志区分“移动忽略收招”） */
	bool bEndedByMoveInput = false;

	/** 当前段的衔接时刻（秒，蒙太奇时间） */
	float TransitionTime = 0.0f;

	/** 本段开始时刻（世界时间，秒）：读不到 AnimInstance 时用来估算位置 */
	double StartTimeSeconds = -1.0;

	/** 衔接时刻计时器 */
	FTimerHandle TransitionTimerHandle;

	/** 攻击序列结束（进入收招）计时器 */
	FTimerHandle AttackEndTimerHandle;

	/** 整段播完计时器 */
	FTimerHandle EndTimerHandle;

	/** 移动输入轮询计时器 */
	FTimerHandle MoveInputPollTimerHandle;
};
