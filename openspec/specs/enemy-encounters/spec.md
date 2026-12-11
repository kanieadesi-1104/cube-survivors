# enemy-encounters Specification

## Purpose

定义地面敌人、飞敌与整房攻击调度的可观察约束。本页是行为契约，配置和测试定义不能代替执行结果；公平性、帧率与真人难度状态见 [项目状态](../../../docs/status.md)。

## Requirements

### Requirement: 可辨识且受条件约束的攻击

敌人 SHALL 依照距离、遮挡、前摇、释放和恢复条件攻击；已进入前摇的攻击保持可辨识的预警。

#### Scenario: 遮挡远程射线

- **WHEN** 玩家与射手之间存在有效遮挡
- **THEN** 射手按遮挡规则处理攻击，不能把穿墙伤害视为合法命中。

### Requirement: 整房预算与错峰

整房遭遇 SHALL 通过攻击预算和释放间隔协调敌人，处理排队、取消与远程交接，而不靠永久冻结敌人控制难度。

#### Scenario: 多敌同时申请

- **WHEN** 多个已就绪敌人同时请求攻击
- **THEN** 调度遵守预算与释放间隔，日志能够区分合法等待、阻挡和实际释放。

### Requirement: 飞行与低位反击窗口

风剪翼兽与悬翼射手 SHALL 使用真实空中移动和碰撞，并在相应攻击后提供近战可利用的低位窗口。

#### Scenario: 剑士反击飞敌

- **WHEN** 飞敌完成俯冲或射击进入低位窗口，剑士在有效距离内攻击
- **THEN** 近战有效命中能够造成伤害；飞敌不得因不可接近而让房间永远无法清场。

### Requirement: 明确平衡配置

正常流程 SHALL 使用当前默认平衡配置；调试对照配置与测试注入必须可区分。

#### Scenario: 对照测试报告

- **WHEN** 使用 Legacy、A 或 B 配置执行对照
- **THEN** 报告记录配置、帧率、种子和职业，不能将其他配置的结果作为默认模式验收。

## Implementation references

[敌人参数](../../../Source/TP_ThirdPerson/RogueliteEnemyTuningV8.cpp)、[平衡模式](../../../Source/TP_ThirdPerson/RogueliteBalanceV8.h)、[Flight](../../../Source/TP_ThirdPerson/RogueliteFlight.cpp)、[攻击预算](../../../Source/TP_ThirdPerson/RogueliteRoomPressure.cpp)、[交接测试](../../../Source/TP_ThirdPerson/RogueliteRangedHandoffTests.cpp)。
