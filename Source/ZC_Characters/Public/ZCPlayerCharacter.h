// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "InputActionValue.h"
#include "ZCBaseCharacter.h"
#include "ZCCombatTypes.h"
#include "ZCPlayerCharacter.generated.h"

class UAnimMontage;
class UAnimSequenceBase;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UZCCharacterDataAsset;
class UZCCombatComponent;
class UZCComboComponent;

/**
 * 玩家角色。
 *
 * 阶段一负责三件事：
 *   1. 相机与移动（第三人称，鼠标控制视角）
 *   2. Enhanced Input 的输入映射与绑定
 *   3. 把"攻击"输入转成技能激活
 *
 * 关于输入资产：正式做法是在编辑器里做 IA_/IMC_ 资产。
 * 但目前工程还没有任何输入资产，为了阶段一能立刻跑起来，
 * 这里在运行时用 C++ 构造等价的 InputAction / MappingContext（见 CreateRuntimeInputAssets）。
 * 等美术/策划做出资产后，把 DefaultMappingContext 换成资产引用即可，输入绑定代码不用改。
 */
UCLASS()
class ZC_CHARACTERS_API AZCPlayerCharacter : public AZCBaseCharacter
{
	GENERATED_BODY()

public:
	AZCPlayerCharacter();

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void PawnClientRestart() override;
	virtual void UnPossessed() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	// ---------------- 角色数据资产（统一配置入口） ----------------
	/**
	 * 玩家角色数据资产：属性 / 战斗参数 / 受击与连招收招动画 / 换人动画 / 各技能动画与数值统一在此配置。
	 * 在角色蓝图（BP_ZCPlayerCharacter）里指定 DA_Character_Anbi 即可；留空使用 C++ 内置默认数据
	 * （GetDefault<UZCCharacterDataAsset>()，与旧硬编码一致）。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Data")
	TObjectPtr<UZCCharacterDataAsset> CharacterData;

	// ---------------- 三人小队（阶段五） ----------------
	/**
	 * 换人下场前清理：取消一切动作（攻击中的技能、闪避、招架）、连招收招、连携/支援追击窗口、
	 * 停止位移；由 UZCTeamSubsystem::SwitchTo 在 UnPossess 之前调用。
	 */
	void PrepareForSwitchOut();

	/**
	 * 休眠 / 唤醒：下场角色隐藏 + 关闭碰撞 + 停用移动；上场角色恢复显示/碰撞/行走模式。
	 * 隐藏角色仍保留自己的 ASC、属性（HP/能量）与技能状态，换回时原样继续。
	 */
	void SetTeamDormant(bool bDormant);

	/**
	 * 播放换人入场动画：
	 *   bAssistParry=false → 入场蒙太奇 AMT_SwitchIn_Normal（独占槽位，混入/倍率可调）
	 *   bAssistParry=true  → Parry_H_00_SwitchIn_Attack_Ex（极限支援·换人弹刀，序列动态蒙太奇）
	 * @return 入场动画持续时长（秒；找不到动画返回 0）
	 */
	float PlaySwitchInAnimation(bool bAssistParry);

	/**
	 * 立即硬停尚未播完的换人入场蒙太奇（0 秒混出、不交叉淡出）并停掉入场根运动速度。
	 * 用途：换人后立刻按攻击键时，先清掉入场姿势再播攻击蒙太奇，
	 * 避免入场蒙太奇以 0.2s 混出与攻击第 1 段同时叠加导致姿势异常。
	 */
	void StopSwitchInAnimationImmediately();

	/**
	 * 换人入场期间推动/按住方向键时调用：以 SwitchInMoveCancelBlendTime（默认 0.08s）短混出停掉入场蒙太奇，
	 * 让基础移动状态机（Walk/Run 根运动）接管；不按方向键则入场完整播完。
	 */
	void InterruptSwitchInAnimationForMove();

	/** 换人时读取当前移动档位：true=奔跑档（bShouldRun），false=行走/静止 */
	bool IsRunningLocomotion() const;

	/** 换人时新角色继承旧角色的移动档位：下一次开始移动时直接以 walk/run 对应档位起步 */
	void InheritLocomotionState(bool bWasRunning);

	/**
	 * 普通换人待退场（P1：A 退场与 B 入场同步）：
	 * 保持显示站定、关闭碰撞、无敌（State.Invincible）、停用移动，先不播退场蒙太奇；
	 * 由 SwitchTo 紧接着调用 BeginSwitchOutExit 与入场同步播放退场。
	 */
	void PrepareSwitchOutStandby();

	/** 可选：延迟 Delay 秒后开始退场表现（Delay <= 0 立即开始；默认换人流程同步调用 BeginSwitchOutExit） */
	void ScheduleSwitchOutExit(float Delay);

	/**
	 * 换人退场表现（被替换角色）：
	 * 保持显示并播放退场动画（SwitchOut_Normal），退场期间无碰撞、无敌（State.Invincible）；
	 *   bApplyRootMotion=true（普通换人 / 轻击、重击弹刀）：切到 MOVE_Flying，由退场蒙太奇根运动真实带走角色；
	 *   bApplyRootMotion=false：保持 MOVE_None，原地播放退场蒙太奇（不产生位移，保留给特殊表现用）；
	 * 退场动画播完后自动隐藏并进入休眠（SetTeamDormant(true)）。返回退场持续时长（秒）。
	 */
	float BeginSwitchOutExit(bool bApplyRootMotion = true);

	/**
	 * 轻击弹刀（GA_Parry_L）B 的出发距离（cm）：B 位于 A 正后方该距离处，
	 * 走完 AMT_Parry_L 整段根运动位移后恰好到达 A 原位置。
	 * 计算顺序：配置 LightParryApproachDistanceOverride（>0 时覆盖）→ 蒙太奇根运动总位移 → FallbackApproachDistance。
	 */
	float GetAssistParryLightApproachDistance() const;

	/** 重击弹刀定格/击退 1 秒期间（State.AssistParryKnockback）：所有操作输入无效 */
	bool IsAssistParryKnockbackLocked() const;

	/** 取消尚未完成的退场（待退场或退场动画播完前又被换回场上时）：停计时、清无敌、停退场蒙太奇（幂等） */
	void CancelSwitchOutExit();

	// ---------------- 受击 ----------------
	/**
	 * 玩家被打断：先取消所有带 State.Attacking 的技能（连招技能结束时会自动停连招），
	 * 再走基类的硬直 / 击退 / 受击动画。
	 */
	virtual void HandleHitReceived(const FZCDamageInfo& DamageInfo, const FVector& HitDirection) override;

	// 调试命令：正式包中函数体为空（见 .cpp 里的 UE_BUILD_SHIPPING 守卫）
	/**
	 * 调试用控制台命令：模拟按一次攻击键。
	 * 用途：无头环境（-game -nullrhi）下验证连招与蒙太奇链路，不依赖真实输入设备。
	 * 用法：控制台输入 ZCTestCombo，或启动参数 -ExecCmds="ZCTestCombo"
	 */
	UFUNCTION(Exec)
	void ZCTestCombo();

	/**
	 * 调试用控制台命令：自动连打一整套连招（每 0.2 秒补一次输入），
	 * 跑完 6 秒自动退出进程。
	 * 用途：无头环境一次性验证四段的蒙太奇/时长/缩放是否都对得上。
	 * 用法：-ExecCmds="ZCTestComboChain"
	 */
	UFUNCTION(Exec)
	void ZCTestComboChain();

	/** 调试用：开/关武器轨迹绘制（PIE 里看清刀扫过哪里） */
	UFUNCTION(Exec)
	void ZCToggleTrail();

	/** 调试用：能量、喧响值、支援点直接拉满（PIE 验收强化特殊技 E / 终结技 R / 换人弹刀） */
	UFUNCTION(Exec)
	void ZCDebugFillResources();

	/** 调试用：打印三人小队状态（槽位、上场、HP、能量、喧响、支援点） */
	UFUNCTION(Exec)
	void ZCDebugTeam();


protected:
	// ---------------- 输入处理 ----------------
	void Input_Move(const FInputActionValue& Value);
	void Input_Look(const FInputActionValue& Value);
	void Input_JumpStarted(const FInputActionValue& Value);
	void Input_JumpCompleted(const FInputActionValue& Value);
	void Input_AttackStarted(const FInputActionValue& Value);
	/** 闪避（左 Shift）：激活闪避技能 */
	void Input_DodgeStarted(const FInputActionValue& Value);
	/** 弹刀/格挡（旧 Q 键已让位给换人；待换人弹刀新 GA 接入，当前未绑定按键）：激活弹刀技能 */
	void Input_ParryStarted(const FInputActionValue& Value);
	/** 分支技（鼠标右键）：能量不足 GA_Anbi_Branch_Normal，能量足够 GA_Anbi_Skill；不打断普攻攻击序列，可打断收招 */
	void Input_BranchSkillStarted(const FInputActionValue& Value);
	/** 终结技（R）：喧响值满值时释放 */
	void Input_UltimateStarted(const FInputActionValue& Value);
	/** 换人：逆序切上一名队员（Q） */
	void Input_TeamSwitchPrev(const FInputActionValue& Value);
	/** 换人：顺序切下一名队员（E；Tab 保留为循环顺切） */
	void Input_TeamSwitchNext(const FInputActionValue& Value);
	/** 换人：直接切换 1 / 2 / 3 号位（数字键 1 / 2 / 3） */
	void Input_TeamSwitchSlot1(const FInputActionValue& Value);
	void Input_TeamSwitchSlot2(const FInputActionValue& Value);
	void Input_TeamSwitchSlot3(const FInputActionValue& Value);

	/**
	 * 发起换人（延迟到下一帧执行）：Possess 换人会销毁当前正在处理输入的 InputComponent，
	 * 不能在输入回调栈内直接销毁自己；TargetIndex 传 INDEX_NONE 表示循环切下一名（顺序/逆序由 bReverseOrder 决定）。
	 * @param bReverseOrder true=逆序（Q：上一名，入场从左后方冲出）；false=顺序（E：下一名，入场从右后方冲出）
	 */
	void RequestTeamSwitch(int32 TargetIndex, bool bReverseOrder = false);

	/** 连携 QTE 窗口变化：临时屏幕提示（正式 HUD 接入后由 CommonUI 订阅同一事件） */
	UFUNCTION()
	void HandleChainAttackWindowChanged(bool bOpen, AActor* Target);

	/** 支援追击窗口变化：临时屏幕提示（正式 HUD 接入后由 CommonUI 订阅同一事件） */
	UFUNCTION()
	void HandleAssistFollowUpWindowChanged(bool bOpen);

	/** 运行时构造输入资产（阶段一临时方案，见类注释） */
	void CreateRuntimeInputAssets();

	/**
	 * 把 CharacterData（未指定则用默认数据）写入属性集、战斗组件、连招组件、受击字段、换人动画，
	 * 并通过 ASC 分发给各技能实例。在 PostInitializeComponents（GAS 授予技能之后）调用。
	 */
	void ApplyCharacterData();

	/** 解析实际使用的数据资产：优先 CharacterData，否则取 UZCCharacterDataAsset 的类默认对象 */
	const UZCCharacterDataAsset* ResolveCharacterData() const;

	/** 把默认映射上下文挂到本地玩家输入子系统 */
	void AddDefaultMappingContext();

	/** 从本地玩家输入子系统摘掉自己的映射上下文（换人下场时调用，避免多套 IMC 叠加） */
	void RemoveDefaultMappingContext();

	// ---------------- 组件 ----------------
	/**
	 * 相机参考组件（不再作为运行时 ViewTarget；实际镜头由 ZC_Presentation 的独立相机导演统一输出）。
	 * 这些组件挂在胶囊体上，相对角色支点（胶囊中心）的局部 Transform 就是相机导演读取的机位：
	 *   - 可在角色蓝图视口中直接拖动/旋转调节；
	 *   - 主视角相机作为常规主机位的基准机位（距离 / 俯仰 / 偏航偏移）；
	 *   - 其余 4 个为轻击弹刀的招架支援开始 / 瞬间视角（左 / 右）。
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ZC|Camera", meta = (DisplayName = "主视角相机"))
	TObjectPtr<UCameraComponent> MainViewCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ZC|Camera", meta = (DisplayName = "弹刀开始视角·左"))
	TObjectPtr<UCameraComponent> ParryStartLeftCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ZC|Camera", meta = (DisplayName = "弹刀开始视角·右"))
	TObjectPtr<UCameraComponent> ParryStartRightCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ZC|Camera", meta = (DisplayName = "弹刀瞬间视角·左"))
	TObjectPtr<UCameraComponent> ParryMomentLeftCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ZC|Camera", meta = (DisplayName = "弹刀瞬间视角·右"))
	TObjectPtr<UCameraComponent> ParryMomentRightCamera;

public:
public:
	/** 以下 Getter 返回对应相机组件相对角色胶囊（角色支点）的局部 Transform（供相机导演读取） */
	UFUNCTION(BlueprintPure, Category = "ZC|Camera")
	FTransform GetMainViewCameraTransform() const;

	UFUNCTION(BlueprintPure, Category = "ZC|Camera")
	FTransform GetParryStartLeftCameraTransform() const;

	UFUNCTION(BlueprintPure, Category = "ZC|Camera")
	FTransform GetParryStartRightCameraTransform() const;

	UFUNCTION(BlueprintPure, Category = "ZC|Camera")
	FTransform GetParryMomentLeftCameraTransform() const;

	UFUNCTION(BlueprintPure, Category = "ZC|Camera")
	FTransform GetParryMomentRightCameraTransform() const;

protected:
	/**
	 * 战斗组件：攻击判定与伤害结算。
	 * 必须用 UPROPERTY 成员持住（之前 CreateDefaultSubobject 的返回值没保存）：
	 * 没有成员引用时蓝图编辑器不会把它当成组件模板，选中后细节面板是空白的。
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ZC|Combat")
	TObjectPtr<UZCCombatComponent> CombatComponent;

	/** 连招组件：驱动四段普攻的时间轴、输入缓存与收招。同样必须由 UPROPERTY 持有 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ZC|Combo")
	TObjectPtr<UZCComboComponent> ComboComponent;

	// ---------------- 运行时输入资产 ----------------
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> AttackAction;

	/** 闪避输入（左 Shift） */
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> DodgeAction;

	/** 弹刀/格挡输入（旧 Q 键）：换人键改为 Q/E 后暂未绑定按键，保留绑定代码待新弹刀 GA 接入 */
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ParryAction;

	/** 分支技输入（鼠标右键）：能量不足 GA_Anbi_Branch_Normal / 能量足够 GA_Anbi_Skill */
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> BranchSkillAction;

	/** 终结技输入（R）：喧响值满值时释放 */
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> UltimateAction;

	/** 换人输入：Q=逆序上一名；E=顺序下一名（Tab 保留顺切别名）；1/2/3=直接切到对应槽位 */
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> TeamSwitchPrevAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> TeamSwitchNextAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> TeamSwitchSlot1Action;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> TeamSwitchSlot2Action;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> TeamSwitchSlot3Action;

	/** 最近一次左键按下的技能槽位（优先级：支援追击 > 闪避反击 > 角色专属 > 冲刺攻击 > 普通攻击） */
	UPROPERTY(BlueprintReadOnly, Transient, Category = "ZC|Input")
	EZCAttackInputSlot LastAttackInputSlot = EZCAttackInputSlot::NormalAttack;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	// ---------------- 换人动画（阶段五） ----------------
	/** 常规换人入场蒙太奇（默认 AMT_SwitchIn_Normal，内含 SK_Anbi08_Anbi_SwitchIn_Normal，1.77s） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Team", meta = (DisplayName = "换人入场蒙太奇"))
	TSoftObjectPtr<UAnimMontage> SwitchInNormalMontage;

	/** 常规换人退场蒙太奇（默认 AMT_SwitchOut_Normal，内含 SK_Anbi08_Anbi_SwitchOut_Normal，0.93s；退场期间无碰撞、无敌） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Team", meta = (DisplayName = "换人退场蒙太奇"))
	TSoftObjectPtr<UAnimMontage> SwitchOutNormalMontage;

	/** 极限支援（换人弹刀）动画（默认 SK_Anbi05_Anbi_Parry_H_00_SwitchIn_Attack_Ex，2.90s） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Team")
	TSoftObjectPtr<UAnimSequenceBase> AssistParryAnimation;

	/** 入场蒙太奇播放倍率 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Team", meta = (ClampMin = "0.05", ClampMax = "4.0"))
	float SwitchInPlayRate = 1.0f;

	/** 入场动画混入时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Team", meta = (ClampMin = "0.0"))
	float SwitchInBlendInTime = 0.06f;

	/** 入场动画混出时间（秒；弹刀动态蒙太奇混出 / 入场取消时停用） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Team", meta = (ClampMin = "0.0"))
	float SwitchInBlendOutTime = 0.2f;

	/** 入场动画被移动输入打断时的快速混出时间（秒，默认 0.08s：越小移动恢复越快） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Team", meta = (ClampMin = "0.0"))
	float SwitchInMoveCancelBlendTime = 0.08f;

	/** 退场蒙太奇播放倍率 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Team", meta = (ClampMin = "0.05", ClampMax = "4.0"))
	float SwitchOutPlayRate = 1.0f;

	/** 退场动画混入时间（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Team", meta = (ClampMin = "0.0"))
	float SwitchOutBlendInTime = 0.06f;

	/** 退场动画混出时间（秒；退场被提前取消时停用蒙太奇） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Team", meta = (ClampMin = "0.0"))
	float SwitchOutBlendOutTime = 0.2f;

	/** 退场蒙太奇缺失/failed 时的兜底时长（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Team", meta = (ClampMin = "0.05"))
	float SwitchOutFallbackDuration = 0.9333f;

	/** 当前换人入场动画（动态蒙太奇，仅记录用） */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveSwitchMontage;

	/** 当前换人退场动画（动态蒙太奇，仅记录用） */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveSwitchOutMontage;

	/** 退场计时器：退场播完（FinishSwitchOutExit）与可选延迟调度共用 */
	FTimerHandle SwitchOutTimerHandle;

	/** 退场期间是否由本角色挂上了无敌标签（结束/取消时按此移除，避免误清其他无敌来源） */
	bool bSwitchOutInvincible = false;

	/** 是否处于待退场（A 保持显示/无碰撞/无敌，等待立即同步退场） */
	bool bSwitchOutPendingExit = false;

	/** 是否处于退场表现中（退场动画尚未播完） */
	bool bIsSwitchingOut = false;


	/** 退场表现结束：清理无敌、隐藏并休眠 */
	void FinishSwitchOutExit();

	// ---------------- 手感参数 ----------------
	/** 鼠标灵敏度 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ZC|Input", meta = (ClampMin = "0.01"))
	float LookSensitivity = 1.0f;

private:
	/** 映射上下文是否已添加，避免重复添加 */
	bool bMappingContextAdded = false;

	/** 自动连打调试用的定时器句柄 */
	FTimerHandle ComboChainTestTimerHandle;
};
