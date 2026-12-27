// Copyright (c) ZenlessCombat. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h"

/**
 * 项目原生 Gameplay Tag 集中声明。
 *
 * 采用 UE5 的 FNativeGameplayTag：标签在模块加载时自动注册，
 * 不需要在 DefaultGameplayTags.ini 里手写字符串，避免拼错和不同步。
 * 命名遵循 A.B.C 层级，第一段表示归属域（InputTag / Ability / State / Data / Effect）。
 */
namespace ZCGameplayTags
{
	// ---------- 输入（Enhanced Input 与技能输入绑定共用） ----------
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_Move);
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_Look);
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_Jump);
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(InputTag_Attack);

	// ---------- 能力分类 ----------
	/** 测试用近战普攻（阶段一验证技能链路） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Test_MeleeAttack);

	/** 四段普攻连招技能（阶段二，纯逻辑版本） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combo_Attack);
	/** 闪避技能（阶段三 T2） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Dodge);
	/** 弹刀/招架技能（阶段三 T4-lite） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Parry);
	/** 连携技（阶段四：重击失衡敌人后 QTE 触发） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_ChainAttack);

	/** 受击动作 GA（4 个方向/轻重受击 GA 共用 AssetTag；受击硬直用 State.Hit） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_HitReaction);
	/** 终结技（阶段四扩展：R 键，喧响值满值释放并清空量表） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Ultimate);
	/** 支援突击（阶段五：换人弹刀成功后支援追击窗口内按左键释放） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_AssistAttack);
	/** 换人弹刀（极限支援）GA：GA_Parry_L / GA_Parry_H */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_AssistParry);

	// ---------- 技能槽位（单键多动作按优先级选槽，参考 CodeZ 结构） ----------
	/** 槽位：连携技 QTE（优先级最高） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Slot_ChainAttack);
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Slot_AssistFollowUp);
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Slot_DodgeCounter);
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Slot_DashAttack);
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Slot_NormalAttack);
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Slot_Ultimate);

	// ---------- 战斗状态 ----------
	/** 正在攻击：用于互斥判定，避免一次攻击里重复触发同一招式 */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Attacking);
	/** 受击硬直 */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Hit);
	/** 已死亡 */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dead);
	/** 闪避中（阶段三：闪避技能激活期间持有） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dodging);
	/** 无敌：伤害结算层看到此标签直接丢弃本次伤害（闪避无敌帧 / 弹刀成功等） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Invincible);
	/** 弹刀判定窗口中 */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Parrying);
	/** 完美闪避窗口（闪避起手前段）：窗口内被攻击命中视为完美闪避 */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_PerfectDodgeWindow);
	/** 闪避反击窗口：完美闪避成功后短暂开启，供 Dodge Counter 技能判定 */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_DodgeCounterWindow);
	/** 敌人攻击前摇（预警） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_EnemyWindup);
	/** 敌人重攻击前摇（与 State.EnemyWindup 同时存在；换人弹刀据此选 GA_Parry_H，否则 GA_Parry_L） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_EnemyWindup_Heavy);
	/** 失衡：失衡值累积满后进入（阶段四） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Staggered);
	/** 连携技 QTE 窗口（重击失衡敌人后由攻击方持有，窗口内按攻击键触发连携） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_ChainAttackWindow);
	/** 连携技释放中（无敌/锁定动作；闪避、弹刀、连招均被阻挡） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_ChainAttacking);
	/** 特殊技释放中（阶段四扩展）：防重入与动作锁（动画实例据此暂停朝向跟随/TurnBack） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_SpecialAttacking);
	/** 终结技释放中（阶段四扩展）：锁定动作，闪避/弹刀/连招/连携均被阻挡 */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Ultimating);
	/** 支援追击窗口（阶段五）：换人弹刀成功后短暂开启，窗口内按攻击键释放支援突击 */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_AssistFollowUpWindow);
	/** 支援突击释放中（阶段五）：长前后摇锁定动作，闪避/弹刀/连招/特殊技/连携/换人均被阻挡 */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_AssistAttacking);
	/** 换人弹刀标记（阶段五）：与 State.Parrying 同时挂在新上场角色身上，用于区分普通招架与极限支援 */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_AssistParry);
	/** 换人弹刀 GA 动作进行中（GA_Parry_L/H 持有：动画实例忽略移动转向/TurnBack，动作锁定） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_AssistParrying);
	/** 重击弹刀定格/击退 1 秒期间（GA_Parry_H 持有：全部输入无效——移动/闪避/攻击/分支技/终结技/换人） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_AssistParryKnockback);
	/** 奔跑状态（移动持续满走→跑阈值后由动画实例挂上；冲刺攻击判定用） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Running);
	/** 冲刺攻击/闪避反击攻击片段进行中（GA 临时挂载：动画实例忽略移动输入/朝向跟随/TurnBack） */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_RushAttacking);

	// ---------- SetByCaller 数据通道 ----------
	/** 伤害数值通道，GameplayEffect 通过它读取本次伤害 */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage);
	/** 失衡值增量通道（阶段四）：Daze GE 通过它读取本次累积的失衡值 */
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Daze);

	// ---------- 效果 / 表现 ----------
	ZC_CORE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Effect_Damage_Melee);
}
