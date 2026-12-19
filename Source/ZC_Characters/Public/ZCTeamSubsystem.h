// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ZCTeamSubsystem.generated.h"

class AZCPlayerCharacter;
class AZCBaseCharacter;

/** 小队换人成功（FromIndex → ToIndex，均从 0 起） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FZCTeamSwitchedSignature, int32, FromIndex, int32, ToIndex);

/**
 * 三人小队管理（阶段五）。
 *
 * 职责：
 *   1. 小队名册：以 GameMode 的默认 Pawn 为 1 号位，再生成 2 名同职业队友（隐藏/无碰撞/停用移动），
 *      三名角色各自持有独立 ASC、属性集（HP/能量 等）与技能状态
 *   2. 换人：Possess 切换（旧 Pawn UnPossess → 新 Pawn Possess，输入/镜头/位置跟随切换），
 *      上场角色传送到下场角色的位置与朝向；下场角色取消一切动作并进入休眠
 *   3. 共享资源：喧响值（Decibel）与支援点（SupportPoints）全队共享 —— 换人时从下场角色搬到上场角色；
 *      能量（Energy）与 HP 各自独立，不随换人重置
 *   4. 极限支援（换人弹刀）：敌人前摇中（附近有带 State.EnemyWindup 的单位）且支援点 ≥ 1 时换人，
 *      新上场角色播 Parry_H 换人弹刀动画、挂 State.Parrying + State.AssistParry 短暂招架窗口，消耗 1 支援点；
 *      弹刀成功后由 CombatComponent 打开「支援追击窗口」，窗口内按左键释放支援突击
 *
 * 纯逻辑判定抽成静态函数（CanSwitchCharacter / CanTriggerAssistParry）便于自动化测试锁定规则。
 */
UCLASS()
class ZC_CHARACTERS_API UZCTeamSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 默认小队人数（三人小队） */
	static constexpr int32 DefaultTeamSize = 3;

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	/**
	 * 以 Leader 为 1 号位初始化小队：生成其余队友并登记（幂等）。
	 * 由 GameMode 在玩家 Pawn 就绪后调用。
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Team")
	bool InitializeTeam(AZCPlayerCharacter* Leader);

	/** 切换到指定槽位（从 0 起）；索引非法/同槽位/目标或当前死亡/当前处于锁定动作时拒绝并返回 false */
	UFUNCTION(BlueprintCallable, Category = "ZC|Team")
	bool SwitchTo(int32 TargetIndex);

	/** 循环切换到下一名存活队员（Tab） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Team")
	bool SwitchNext();

	/** 循环切换到上一名存活队员 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Team")
	bool SwitchPrevious();

	/** 小队是否已初始化 */
	UFUNCTION(BlueprintPure, Category = "ZC|Team")
	bool IsTeamInitialized() const { return TeamMembers.Num() > 0; }

	UFUNCTION(BlueprintPure, Category = "ZC|Team")
	int32 GetTeamSize() const { return TeamMembers.Num(); }

	/** 当前上场槽位（从 0 起；未初始化返回 INDEX_NONE） */
	UFUNCTION(BlueprintPure, Category = "ZC|Team")
	int32 GetActiveIndex() const { return ActiveIndex; }

	/** 当前上场角色 */
	UFUNCTION(BlueprintPure, Category = "ZC|Team")
	AZCPlayerCharacter* GetActiveMember() const;

	/** 取指定槽位角色（越界返回 nullptr） */
	UFUNCTION(BlueprintPure, Category = "ZC|Team")
	AZCPlayerCharacter* GetMember(int32 Index) const;

	/** 指定角色附近是否有敌人处于攻击前摇（换人弹刀的触发条件之一） */
	UFUNCTION(BlueprintPure, Category = "ZC|Team")
	bool IsAssistThreatActive(const AZCPlayerCharacter* Member) const;

	// ---------------- 纯逻辑规则 ----------------
	/**
	 * 能否换人：双方索引合法且不同，当前角色与目标角色均存活，当前角色不处于锁定动作
	 * （终结技 / 连携 / 支援突击，由调用方按其 ASC 标签计算 bOutgoingLocked）。
	 */
	static bool CanSwitchCharacter(int32 FromIndex, int32 ToIndex, int32 InTeamSize, bool bFromAlive, bool bToAlive, bool bOutgoingLocked);

	/** 是否触发极限支援（换人弹刀）：敌人前摇中且支援点 ≥ 1 */
	static bool CanTriggerAssistParry(int32 SupportPoints, bool bEnemyWindingUp);

	/** 换人成功广播（UI / 表现层订阅：刷新队伍栏高亮等） */
	UPROPERTY(BlueprintAssignable, Category = "ZC|Team")
	FZCTeamSwitchedSignature OnTeamSwitched;

	// ---------------- 可调参数 ----------------
	/** 换人弹刀招架窗口时长（秒）：从新角色上场起算，窗口内被打中即弹刀成功 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Team|Assist", meta = (ClampMin = "0.05"))
	float AssistParryWindow = 0.6f;

	/** 极限支援威胁检测距离（cm）：敌人前摇中且距当前角色在此范围内才触发换人弹刀 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Team|Assist", meta = (ClampMin = "0.0"))
	float AssistThreatRange = 450.0f;

	/** 调试：打印当前小队状态（槽位、上场、HP、能量、喧响值、支援点、是否死亡） */
	void LogTeamStatus() const;

protected:
	/** 开启换人弹刀招架窗口（给新上场角色挂 State.Parrying + State.AssistParry，到点清理） */
	void StartAssistParryWindow(AZCPlayerCharacter* Member);

	/** 结束换人弹刀招架窗口（计时到点 / 再次换人 / 子弹窗清理，幂等） */
	void ClearAssistParryWindow();

	/** 全队共享资源转移：喧响值 + 支援点从下场角色搬到上场角色，下场清零 */
	static void TransferSharedResources(AZCBaseCharacter* Outgoing, AZCBaseCharacter* Incoming);

	/** 小队成员（下标即槽位；下标 0 为初始玩家 Pawn） */
	UPROPERTY(Transient)
	TArray<TObjectPtr<AZCPlayerCharacter>> TeamMembers;

	/** 当前上场槽位 */
	int32 ActiveIndex = INDEX_NONE;

	/** 换人弹刀窗口计时 */
	FTimerHandle AssistParryTimerHandle;

	/** 持有换人弹刀窗口的角色 */
	TWeakObjectPtr<AZCPlayerCharacter> AssistParryMember;
};
