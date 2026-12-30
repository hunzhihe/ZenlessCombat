// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ZCTeamSubsystem.generated.h"

class AActor;
class AZCPlayerCharacter;
class AZCBaseCharacter;
class UZCGameplayAbility;

/** 小队换人成功（FromIndex → ToIndex，均从 0 起） */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FZCTeamSwitchedSignature, int32, FromIndex, int32, ToIndex);

/**
 * 三人小队管理（阶段五）。
 *
 * 职责：
 *   1. 小队名册：以 GameMode 的默认 Pawn 为 1 号位，再生成 2 名同职业队友（隐藏/无碰撞/停用移动），
 *      三名角色各自持有独立 ASC、属性集（HP/能量 等）与技能状态
 *   2. 换人（Q=逆序上一名 / E=顺序下一名 / Tab 顺切别名 / 1·2·3 直选）：Possess 切换控制权，同时做换人表现 ——
 *      新角色出现在被替换角色的后侧（Q 左后方 / E 右后方，见 SwitchInBackOffset/SwitchInSideOffset），
 *      播放入场蒙太奇 AMT_SwitchIn_Normal；被替换角色原地播放退场蒙太奇 AMT_SwitchOut_Normal，
 *      退场期间无碰撞、无敌、停用移动，播完自动隐藏休眠；两者相对位置恰好满足：
 *      Q 时被替换角色在新角色右前方，E 时在新角色左前方。
 *      镜头由表现层独立相机系统（ZC_Presentation 的 UZCCameraSubsystem / AZCCombatCameraDirector）接管：
 *      换人广播 OnTeamSwitched 后由相机导演按时间轴从旧角色缓动到新角色（观察模式可关闭跟随）
 *   3. 共享资源：喧响值（Decibel）与支援点（SupportPoints）全队共享 —— 换人时从下场角色搬到上场角色；
 *      能量（Energy）与 HP 各自独立，不随换人重置
 *   4. 极限支援（换人弹刀）：敌人前摇中（附近有带 State.EnemyWindup 的单位）且支援点 ≥ 1 时换人，
 *      新上场角色播 Parry_H 换人弹刀动画、挂 State.Parrying + State.AssistParry 短暂招架窗口，消耗 1 支援点；
 *      弹刀成功后由 CombatComponent 打开「支援追击窗口」，窗口内按左键释放支援突击
 *
 * 纯逻辑判定抽成静态函数（CanSwitchCharacter / CanTriggerAssistParry / ComputeSwitchEntryOffset）便于自动化测试锁定规则。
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

	/**
	 * 切换到指定槽位（从 0 起）；索引非法/同槽位/目标或当前死亡/当前处于锁定动作时拒绝并返回 false。
	 * @param bReverseOrder 换人方向：true=逆序（Q：上一名，新角色从被替换角色左后方冲出，下场角色位于其右前方退场）；
	 *                      false=顺序（E：下一名，新角色从右后方冲出，下场角色位于其左前方退场）
	 */
	UFUNCTION(BlueprintCallable, Category = "ZC|Team")
	bool SwitchTo(int32 TargetIndex, bool bReverseOrder = false);

	/** 顺序循环切换到下一名存活队员（E / Tab） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Team")
	bool SwitchNext();

	/** 逆序循环切换到上一名存活队员（Q） */
	UFUNCTION(BlueprintCallable, Category = "ZC|Team")
	bool SwitchPrevious();

	/** 小队是否已初始化 */
	UFUNCTION(BlueprintPure, Category = "ZC|Team")
	bool IsTeamInitialized() const { return TeamMembers.Num() > 0; }

	/** 当前换人冷却剩余秒数（0 = 可换人；供 UI/调试显示） */
	UFUNCTION(BlueprintPure, Category = "ZC|Team")
	float GetSwitchCooldownRemaining() const;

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

	/**
	 * 查找指定角色附近的前摇威胁：返回是否存在 State.EnemyWindup 敌人；
	 * bOutHeavy 输出是否存在重攻击前摇（State.EnemyWindup.Heavy，重攻击优先用于选择弹刀 GA）。
	 */
	bool FindAssistThreat(const AZCPlayerCharacter* Member, bool& bOutHeavy) const;

	/**
	 * 查找指定角色附近的前摇威胁并返回威胁 Actor（重攻击前摇优先；距离 ≤ AssistThreatRange）。
	 * bOutHeavy 输出选中的威胁是否重攻击前摇。无威胁返回 nullptr。
	 */
	AActor* FindAssistThreatActor(const AZCPlayerCharacter* Member, bool& bOutHeavy) const;

	// ---------------- 纯逻辑规则 ----------------
	/**
	 * 能否换人：双方索引合法且不同，当前角色与目标角色均存活，当前角色不处于锁定动作
	 * （终结技 / 连携 / 支援突击，由调用方按其 ASC 标签计算 bOutgoingLocked）。
	 */
	static bool CanSwitchCharacter(int32 FromIndex, int32 ToIndex, int32 InTeamSize, bool bFromAlive, bool bToAlive, bool bOutgoingLocked);

	/** 是否触发极限支援（换人弹刀）：敌人前摇中且支援点 ≥ 1 */
	static bool CanTriggerAssistParry(int32 SupportPoints, bool bEnemyWindingUp);

	/**
	 * 纯逻辑：支援点为 0 且敌人正在前摇时，Q/E 不换人，改为由当前角色触发闪避 GA
	 * （走闪避 GA 的前摇闪避登记：前摇 1s 内按闪避即算闪避成功，接触点按完美闪避结算）。
	 */
	static bool ShouldDodgeInsteadOfSwitch(int32 SupportPoints, bool bEnemyWindingUp);

	/**
	 * 纯逻辑：换人冷却是否生效（上次成功换人距今 < Cooldown 秒则拒绝换人）。
	 * 时间使用世界时间秒；LastSwitchTime 初始为极小值，保证开局即可换人。
	 */
	static bool IsSwitchCooldownActive(float NowSeconds, float LastSwitchTimeSeconds, float CooldownSeconds);

	/**
	 * 纯逻辑：按敌人前摇轻重选择换人弹刀 GA —— 重攻击前摇 → GA_Parry_H（AMT_Parry_H），
	 * 轻攻击前摇 → GA_Parry_L（AMT_Parry_L）。
	 */
	static TSubclassOf<UZCGameplayAbility> SelectAssistParryAbilityClass(bool bEnemyHeavyWindup);

	/**
	 * 纯逻辑：换人入场位置相对被替换角色的局部偏移（X=角色前方，Y=角色右侧）。
	 * 顺序换人（E，bReverseOrder=false）→ 右后方：(-Back, +Side)；
	 * 逆序换人（Q，bReverseOrder=true） → 左后方：(-Back, -Side)。
	 * 被替换角色不位移，因此恰好位于新角色的另一侧前方（顺序=左前方，逆序=右前方）。
	 */
	static FVector ComputeSwitchEntryOffset(bool bReverseOrder, float BackOffset, float SideOffset);

	/** 纯逻辑：按被替换角色的位置与朝向计算新角色入场位置 */
	static FVector ComputeSwitchEntryLocation(const FVector& OutgoingLocation, const FRotator& OutgoingRotation, bool bReverseOrder, float BackOffset, float SideOffset);

	/**
	 * 纯逻辑：轻击弹刀（GA_Parry_L）B 的站位 —— A 正后方 ApproachDistance 处（ApproachDistance = AMT_Parry_L 整段根位移）。
	 * B 从该点朝 A 朝向方向播放 AMT_Parry_L，根位移走完恰好落在 A 原位置（A 原地播放退场蒙太奇不动）。
	 */
	static FVector ComputeLightParryApproachLocation(const FVector& OutgoingLocation, const FVector& OutgoingForward, float ApproachDistance);

	/**
	 * 纯逻辑：重击弹刀（GA_Parry_H）B 的站位 —— A 正后方，且位于敌人前向攻击判定的最远处。
	 * 敌人前向判定轴最远点 P = EnemyLocation + EnemyForward * HeavyAttackMaxReach（含 ForwardOffset 的轴末端，不含半径）；
	 * 把 P 投影到 A 的正后方轴上：d = max(0, dot(P − A, −AForward))，B = A + (−AForward) * d。
	 * 典型（A、敌人、P 共线且 A 面向敌人）时 d = HeavyAttackMaxReach − dist(E, A)，即 B 落在判定轴末端。
	 */
	static FVector ComputeHeavyParryStandLocation(const FVector& OutgoingLocation, const FVector& OutgoingForward, const FVector& EnemyLocation, const FVector& EnemyForward, float HeavyAttackMaxReach);

	/**
	 * 纯逻辑：换人弹刀 B 的入场朝向 —— 水平面朝向被弹刀敌人（只取 Yaw，Roll/Pitch 归零）。
	 * B 与敌人水平位置重合（无有效方向）时回退为 FallbackYaw。
	 */
	static FRotator ComputeParryFacingRotation(const FVector& IncomingLocation, const FVector& EnemyLocation, float FallbackYaw);

	/** 换人成功广播（UI / 表现层订阅：刷新队伍栏高亮等） */
	UPROPERTY(BlueprintAssignable, Category = "ZC|Team")
	FZCTeamSwitchedSignature OnTeamSwitched;

	// ---------------- 可调参数 ----------------
	/** 换人弹刀招架窗口时长（秒，旧换人弹刀窗口工具用）：默认 1.2s 以覆盖敌人完整 1.0s 前摇 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Team|Assist", meta = (ClampMin = "0.05"))
	float AssistParryWindow = 1.2f;

	/** 极限支援威胁检测距离（cm）：敌人前摇中且距当前角色在此范围内才触发换人弹刀 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Team|Assist", meta = (ClampMin = "0.0"))
	float AssistThreatRange = 450.0f;

	/** 换人入场位置：新角色落在被替换角色后方多少 cm（Q=左后 / E=右后） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Team|Switch", meta = (ClampMin = "0.0"))
	float SwitchInBackOffset = 150.0f;

	/** 换人入场位置：新角色落在被替换角色左侧（Q）或右侧（E）多少 cm */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Team|Switch", meta = (ClampMin = "0.0"))
	float SwitchInSideOffset = 120.0f;

	/** 换人冷却（秒）：一次换人成功后，冷却时间内拒绝再次换人（默认 1.0s；0 = 无冷却） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ZC|Team|Switch", meta = (ClampMin = "0.0"))
	float SwitchCooldown = 1.0f;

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

	/** 上一次成功换人的世界时间（秒）；初始极小值保证开局可换人 */
	float LastSwitchTimeSeconds = -1000000.0f;

	/** 换人弹刀窗口计时 */
	FTimerHandle AssistParryTimerHandle;

	/** 持有换人弹刀窗口的角色 */
	TWeakObjectPtr<AZCPlayerCharacter> AssistParryMember;
};
