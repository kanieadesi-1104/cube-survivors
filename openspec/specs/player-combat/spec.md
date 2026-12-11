# player-combat Specification

## Purpose

定义双职业的手动攻击、武器切换、移动、防御和资源反馈。本页是行为契约，源码复核与本机实测状态见 [项目状态](../../../docs/status.md)。

## Requirements

### Requirement: 手动攻击与武器分工

系统 SHALL 支持剑士的大剑、小刀、太刀及枪手的手枪、冲锋枪、步枪；玩家主动触发攻击，只有已解锁的本职业武器可通过 Q 切换。

#### Scenario: 按住与点按

- **WHEN** 玩家使用小刀、冲锋枪或步枪持续按住攻击
- **THEN** 武器按自身节奏持续出手；大剑、太刀和手枪保持点按出手的操作方式。

#### Scenario: 切换武器

- **WHEN** 玩家按 Q
- **THEN** 只在本局已获得且属于当前职业的武器中轮换，不授予未解锁武器。

### Requirement: 命中与弹药

系统 SHALL 区分近战刀刃有效阶段与枪械射击，提供枪手主动瞄准、命中反馈、弹匣与换弹；远程伤害随武器距离规则变化。

#### Scenario: 弹匣耗尽

- **WHEN** 枪手打空弹匣或按 R 请求换弹
- **THEN** 进入装填过程，弹药状态与 HUD 一致，不能把换弹期间当作正常开火。

### Requirement: 移动闪避和资源消耗

系统 SHALL 支持第三人称移动、跳跃、地面与空中闪避，并使闪避消耗和恢复受体力约束。

#### Scenario: 可通行路径上的闪避

- **WHEN** 玩家有足够体力并在无阻挡条件下请求地面或空中闪避
- **THEN** 闪避产生配置规定的水平位移和体力消耗；碰撞不能被闪避绕过。

### Requirement: 生存与成长边界

系统 SHALL 先扣护盾再扣生命，在有效受击后按当前配置执行保护窗口与延迟回盾，成长不能突破当前上限。

#### Scenario: 回盾重新计时

- **WHEN** 玩家在等待恢复护盾期间再次受到有效命中
- **THEN** 恢复等待从该次命中重新计时，HUD 不将正数小量生命显示为死亡。

## Implementation references

[武器参数](../../../Source/TP_ThirdPerson/RoguelitePlayerLoadout.cpp)、[手动攻击](../../../Source/TP_ThirdPerson/RogueliteManualCombat.cpp)、[闪避](../../../Source/TP_ThirdPerson/RogueliteDash.cpp)、[生存测试](../../../Source/TP_ThirdPerson/RogueliteSurvivalTests.cpp)。参数在代码及配置中维护，不复制完整数值表。
