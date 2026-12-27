// Copyright (c) ZenlessCombat. All Rights Reserved.

#include "ZCGameplayTags.h"

/**
 * FNativeGameplayTag 的实际定义点。
 * 每个标签在模块启动时注册一次，模块卸载时自动注销；
 * 第三个参数是编辑器里看到的注释，方便策划/程序对齐语义。
 */
namespace ZCGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Move, "InputTag.Move", "移动输入（Axis2D）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Look, "InputTag.Look", "视角输入（Axis2D）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Jump, "InputTag.Jump", "跳跃输入");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(InputTag_Attack, "InputTag.Attack", "普攻输入");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Test_MeleeAttack, "Ability.Test.MeleeAttack", "阶段一测试用近战攻击技能");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Combo_Attack, "Ability.Combo.Attack", "四段普攻连招技能");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Dodge, "Ability.Dodge", "闪避技能");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Parry, "Ability.Parry", "弹刀/招架技能");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_ChainAttack, "Ability.ChainAttack", "连携技（重击失衡敌人后QTE触发）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_HitReaction, "Ability.HitReaction", "受击动作 GA（重/轻 × 背后/正面 四个受击 GA 共用；硬直用 State.Hit）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Ultimate, "Ability.Ultimate", "终结技（R键，喧响值满值释放并清空量表）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_AssistAttack, "Ability.AssistAttack", "支援突击（换人弹刀成功后支援追击窗口内左键释放）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_AssistParry, "Ability.AssistParry", "换人弹刀 GA（极限支援：轻攻击 GA_Parry_L / 重攻击 GA_Parry_H）");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Slot_ChainAttack, "Ability.Slot.ChainAttack", "槽位：连携技QTE（最高优先级）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Slot_AssistFollowUp, "Ability.Slot.AssistFollowUp", "槽位：支援追击");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Slot_DodgeCounter, "Ability.Slot.DodgeCounter", "槽位：闪避反击");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Slot_DashAttack, "Ability.Slot.DashAttack", "槽位：冲刺攻击");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Slot_NormalAttack, "Ability.Slot.NormalAttack", "槽位：普通攻击");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Slot_Ultimate, "Ability.Slot.Ultimate", "槽位：终结技");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Attacking, "State.Attacking", "攻击中，用于技能互斥");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Hit, "State.Hit", "受击硬直");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Dead, "State.Dead", "已死亡");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Dodging, "State.Dodging", "闪避中");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Invincible, "State.Invincible", "无敌：伤害结算层丢弃本次伤害");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Parrying, "State.Parrying", "弹刀判定窗口中");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_PerfectDodgeWindow, "State.PerfectDodgeWindow", "完美闪避窗口（闪避起手前段）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_DodgeCounterWindow, "State.DodgeCounterWindow", "闪避反击窗口（完美闪避后短暂开启）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_EnemyWindup, "State.EnemyWindup", "敌人攻击前摇（预警）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_EnemyWindup_Heavy, "State.EnemyWindup.Heavy", "敌人重攻击前摇（与 State.EnemyWindup 同时存在；换人弹刀选 GA_Parry_H）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Staggered, "State.Staggered", "失衡（失衡值累积满后进入）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_ChainAttackWindow, "State.ChainAttackWindow", "连携技QTE窗口（重击失衡敌人后开启）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_ChainAttacking, "State.ChainAttacking", "连携技释放中（无敌/不可被闪避弹刀取消）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_SpecialAttacking, "State.SpecialAttacking", "特殊技释放中（防重入/动作锁）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Ultimating, "State.Ultimating", "终结技释放中（锁定动作，不可被闪避弹刀连招连携取消）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_AssistFollowUpWindow, "State.AssistFollowUpWindow", "支援追击窗口（换人弹刀成功后开启，按攻击键释放支援突击）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_AssistAttacking, "State.AssistAttacking", "支援突击释放中（长前后摇锁定动作）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_AssistParry, "State.AssistParry", "换人弹刀标记（与 State.Parrying 共存，区分极限支援与普通招架）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_AssistParrying, "State.AssistParrying", "换人弹刀 GA 动作进行中（忽略移动转向/TurnBack，动作锁定）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_AssistParryKnockback, "State.AssistParryKnockback", "重击弹刀定格/击退 1 秒期间（全部输入无效）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Running, "State.Running", "奔跑状态（移动满阈值后挂上；Run 状态下第一次攻击触发冲刺攻击）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_RushAttacking, "State.RushAttacking", "冲刺攻击/闪避反击攻击片段中（忽略移动输入与朝向跟随）");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Damage, "Data.Damage", "SetByCaller：本次伤害数值");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Daze, "Data.Daze", "SetByCaller：本次失衡值增量");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Effect_Damage_Melee, "Effect.Damage.Melee", "近战伤害效果（表现层用）");
}
