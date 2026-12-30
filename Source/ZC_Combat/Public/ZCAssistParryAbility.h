// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ZCGameplayAbility.h"
#include "ZCAssistParryAbility.generated.h"

class UAnimMontage;
class UZCAbilitySystemComponent;
class UZCCombatComponent;
class UZCCharacterDataAsset;
struct FZCAssistParryConfig;

/**
 * 换人弹刀（极限支援）GA 基类：GA_Parry_L（敌轻攻击）/ GA_Parry_H（敌重攻击）。
 *
 * 触发：敌人攻击前摇期间（State.EnemyWindup）按下换人键（Q/E），被替换角色 A 原地播放退场蒙太奇，
 *       新上场角色 B 由 UZCTeamSubsystem 摆好弹刀起点后激活对应弹刀 GA
 *       （重攻击前摇含 State.EnemyWindup.Heavy → GA_Parry_H，否则 GA_Parry_L）。
 *
 * 公共规则（本基类）：
 *   - AssetTags：Ability.AssistParry + State.Attacking（可被闪避/支援突击/连携/终结技/换人的 CancelAttackingAbilities 取消；
 *     故意不含 Ability.Parry —— 弹刀成功时 NotifyAttackParried 的 CancelAbilitiesByTag(Ability.Parry) 不会打断弹刀动作本身）
 *   - ActivationOwnedTags：State.Attacking + State.AssistParrying（动作锁定：动画实例忽略移动转向/TurnBack）
 *   - 起手：Commit → 取消残留攻击/招架/闪避 → 绑定 CombatComponent::OnParrySuccess → 挂 loose
 *     State.Parrying + State.AssistParry 开启 ParryWindow（默认 0.6s，覆盖敌人 0.4s 前摇）→ BeginParrySequence()（子类表现序列）
 *   - 窗口内被敌人命中：伤害层归类为招架 → NotifyAttackParried 清窗口、硬直敌人、开支援追击窗口；
 *     本 GA 收到 OnParrySuccess → OnParrySuccess(Attacker) 虚函数（重击弹刀在这里启动定格/击退；轻击无需额外动作）
 *   - 受击/闪避/连携/支援突击/终结技/再次换人等取消 GA：EndAbility 清理计时/委托/标签并停掉蒙太奇
 *   - 追击：支援追击窗口内按左键（槽位 AssistFollowUp）由输入层调用 CanTriggerFollowUpAttack() 判定，
 *     允许则 CancelForFollowUpAttack()（0 秒停蒙太奇并结束本 GA）后激活 GA_Anbi_RushAttack（GA_RushAttack）
 *
 * 子类：
 *   - UGA_Parry_L：直接从头播完整段 AMT_Parry_L（B 从 A 正后方以该蒙太奇根位移为距离出发，终点恰为 A 原位置）
 *   - UGA_Parry_H：AMT_Parry_Start 开头姿势定格等待 → 招架成功后切 AMT_Parry_H 定格在第 1 秒姿势 1 秒
 *     （被重击击退约 200cm、期间输入全锁 State.AssistParryKnockback）→ 从第 1 秒恢复播放 → 追击窗口内可接 RushAttack
 *
 * 配置来源：UZCCharacterDataAsset::AssistParry（FZCAssistParryConfig）。
 */
UCLASS(Abstract, BlueprintType, Blueprintable)
class ZC_COMBAT_API UZCAssistParryAbility : public UZCGameplayAbility
{
	GENERATED_BODY()

public:
	UZCAssistParryAbility();

	/** 应用角色数据资产的换人弹刀配置（按 IsHeavyParry 选择对应蒙太奇） */
	virtual void ApplyCharacterData(const UZCCharacterDataAsset& Data) override;

	/** 是否为重攻击弹刀（GA_Parry_H 返回 true；子类重写） */
	virtual bool IsHeavyParry() const PURE_VIRTUAL(UZCAssistParryAbility::IsHeavyParry, return false;);

	/** 找到 Owner 当前正在激活的换人弹刀 GA（GA_Parry_L / GA_Parry_H）；无则 nullptr */
	static UZCAssistParryAbility* FindActiveAssistParry(const AActor* Owner);

	/**
	 * 当前是否允许按攻击键触发追击（GA_RushAttack）：
	 * 默认 true（轻击弹刀：弹刀成功开窗后任意时刻可接）；重击弹刀在等待/定格击退 1 秒期间返回 false（此前输入无效）
	 */
	virtual bool CanTriggerFollowUpAttack() const { return true; }

	/**
	 * 重击弹刀：是否正处于定格/击退阶段（State.AssistParryKnockback）。
	 * 相机据此在该阶段叠加"向角色逐渐缩进"的效果；轻击弹刀恒为 false。
	 */
	virtual bool IsParryKnockbackActive() const { return false; }

	/** 重击弹刀：定格/击退阶段的线性进度（0→1，击退结束=1）；非重击或未在击退返回 0 */
	virtual float GetParryKnockbackProgress() const { return 0.0f; }

	/**
	 * 追击输入触发：以 0 秒混出停掉弹刀蒙太奇并结束本 GA（清 OwnedTags / 计时 / 委托 / 窗口标签），
	 * 由输入层随后激活 GA_Anbi_RushAttack（同一帧可激活，不再被 State.Attacking 阻挡）
	 */
	void CancelForFollowUpAttack();

	/**
	 * 纯逻辑：击退位移距离（Elapsed 0→Duration：0 → Distance，ease-out 先快后慢；负数/超时夹到 0 / Distance）
	 */
	static float ComputeKnockbackDistance(float Elapsed, float Duration, float Distance);

	/**
	 * 纯逻辑：蒙太奇整段根运动位移长度（水平面，cm）；无根运动 / 无轨道 / 非法蒙太奇返回 0。
	 * 用于轻击弹刀：B 从 A 正后方该距离处出发，走完 AMT_Parry_L 的根位移后恰好到达 A 原位置。
	 */
	static float ComputeMontageRootMotionDistance(const UAnimMontage* Montage);

	/**
	 * 敌人攻击判定是否已到达并弹刀成功（仅由 OnParrySuccess 回调置位）。
	 * 轻击弹刀相机据此在"判定到达"这一刻开始过渡到瞬间视角并震动（不由动画通知驱动）。
	 */
	bool HasParrySucceeded() const { return bParrySucceeded; }

	/** 在蒙太奇通知列表中查找指定名称通知的触发时刻（秒，蒙太奇时间）；找不到返回 -1 */
	static float FindMontageNotifyTime(const UAnimMontage* Montage, FName NotifyName);

	/** 当前正在播放/定格的弹刀蒙太奇（轻击 = AMT_Parry_L；未开始/已清理返回 nullptr） */
	UAnimMontage* GetActiveParryMontage() const { return ActiveParryMontage; }

	/**
	 * 当前弹刀蒙太奇的播放位置（秒，蒙太奇时间轴）：
	 * 优先读 AnimInstance::Montage_GetPosition；蒙太奇已播完/实例丢失时用起手经过时间 × PlayRate 兜底。
	 * 供表现层（相机系统）判断"攻击序列播完 / 进入收招序列"。
	 */
	float GetParryMontagePosition() const;

	// ---------------- 配置（能被 UZCCharacterDataAsset::AssistParry 覆盖） ----------------
	/** 当前弹刀 GA 的蒙太奇参数字段（供测试/调试读取） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry")
	TSoftObjectPtr<UAnimMontage> ParryMontage;

	/** 重击弹刀等待姿势蒙太奇（AMT_Parry_Start；只取开头姿势定格，不走时） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry")
	TSoftObjectPtr<UAnimMontage> HeavyStartMontage;

	/** 招架判定窗口（秒，从 GA 起手开始计） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.05"))
	float ParryWindow = 0.6f;

	/** 弹刀蒙太奇播放倍率 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.05", ClampMax = "4.0"))
	float PlayRate = 1.0f;

	/** 蒙太奇混入时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.0"))
	float BlendInTime = 0.06f;

	/** 蒙太奇混出时间（秒；被取消/中断时停止蒙太奇用） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.0"))
	float BlendOutTime = 0.2f;

	/** 蒙太奇缺失时的兜底时长（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.1"))
	float FallbackDuration = 3.0f;

	/** 重击弹刀：AMT_Parry_H 恢复播放的起始时间点（秒；攻击序列第 1 秒 = 1.0） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.0"))
	float HeavyResumeTime = 1.0f;

	/** 重击弹刀：在恢复时间点定格（被重击击退）的时长（秒，默认 1.0） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.0"))
	float HeavyFreezeDuration = 1.0f;

	/** 重击弹刀：定格期间被击退的距离（cm，默认 200） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.0"))
	float HeavyKnockbackDistance = 200.0f;

	/** 重击弹刀：等待敌人攻击判定到达（招架成功）的最长等待时间（秒；超时则从 0 正常播放 AMT_Parry_H） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.1"))
	float HeavyWaitTimeout = 2.0f;

	/** 轻击弹刀起点距离自动计算失败时的兜底值（cm，默认 220，对应 AMT_Parry_L 整段根位移） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.0"))
	float FallbackApproachDistance = 220.0f;

	/** 招架支援弹刀瞬间通知名（AMT_Parry_L 的 PlayMontageNotify；从这里开始播放并触发相机瞬间视角） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Anbi|AssistParry")
	FName ParryMomentNotifyName = TEXT("招架支援弹刀瞬间");

	/** 轻击弹刀等待敌人攻击判定到达的超时时间（秒；同 HeavyWaitTimeout） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Anbi|AssistParry", meta = (ClampMin = "0.1"))
	float LightWaitTimeout = 2.0f;


protected:
	/** 把配置写入技能字段（构造时用默认配置，运行时用数据资产） */
	void ApplyConfig(const FZCAssistParryConfig& Config);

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

	/**
	 * 起手表现序列（基类默认实现即轻击弹刀：从头播放整段 ParryMontage，播完结束）；
	 * 重击弹刀重写为"AMT_Parry_Start 开头姿势定格等待敌人攻击判定到达"。
	 */
	virtual void BeginParrySequence();

	/** 弹刀成功回调（OnParrySuccess 广播）：重击弹刀重写为切 AMT_Parry_H 定格 1 秒 + 击退；轻击无需处理 */
	virtual void OnParrySuccess(AActor* Attacker) {}

	/** 挂 loose State.Parrying + State.AssistParry 并开启 ParryWindow 计时 */
	void StartParryWindow();

	/** 招架窗口到点：移除 State.Parrying + State.AssistParry（弹刀失败；蒙太奇继续播完） */
	void ClearParryWindow();

	/** 绑定/解绑 CombatComponent::OnParrySuccess */
	void BindParrySuccess();
	void UnbindParrySuccess();

	/** 播放蒙太奇（从 FromTime 开始，独占槽位 bStopAllMontages=true）；bPauseAtStart 时立即停在 FromTime（只显示该时刻姿势） */
	void PlayMontageAt(UAnimMontage* Montage, float FromTime, bool bPauseAtStart, float BlendIn);

	/** 安全停止蒙太奇（不依赖 Montage_IsPlaying：暂停中的蒙太奇也要能停掉） */
	void StopMontageSafe(UAnimMontage* Montage, float OutBlendTime);

	/** 清理本 GA 的全部计时器（窗口/结束/等待超时） */
	void ClearAllTimers();

	/** 设置蒙太奇结束计时（到点 FinishParryMontage） */
	void SetEndTimer(float Seconds);

	/** 蒙太奇播完：正常结束 GA */
	void FinishParryMontage();

	/** 取所属角色的项目 ASC / 战斗组件 */
	UZCAbilitySystemComponent* GetOwnerZCASC() const;
	UZCCombatComponent* GetOwnerCombat() const;

	/** 取所属角色的动画实例（绑定 MontageNotify 用） */
	UAnimInstance* GetOwnerAnimInstance() const;

	/** 当前正在播/定格的弹刀蒙太奇（GA_Parry_H 为 AMT_Parry_H；轻击为 AMT_Parry_L） */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveParryMontage;

	/** 等待姿势蒙太奇（GA_Parry_H 为 AMT_Parry_Start，定格在首帧） */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveWaitMontage;

	/** 招架窗口计时 */
	FTimerHandle ParryWindowTimerHandle;

	/** 弹刀蒙太奇结束计时 */
	FTimerHandle ParryEndTimerHandle;

	/** 重击弹刀等待敌人攻击判定到达的超时计时 */
	FTimerHandle ParryWaitTimerHandle;

	/** 本次是否已弹刀成功（敌人攻击判定到达 → OnParrySuccess；防止重复进入定格/击退/瞬间镜头） */
	bool bParrySucceeded = false;

	/** 弹刀表现序列（BeginParrySequence）开始的世界时间（秒；蒙太奇位置读不到时的兜底估算用） */
	float ParrySequenceWorldStartTime = 0.0f;

private:
	/** OnParrySuccess 动态委托接收器：转发到虚函数 OnParrySuccess */
	UFUNCTION()
	void HandleOwnerParrySuccess(AActor* Attacker);
};
