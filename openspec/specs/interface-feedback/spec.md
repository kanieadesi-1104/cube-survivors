# interface-feedback Specification

## Purpose

定义菜单、暂停、地图、HUD 和战斗反馈的现行交互边界。源码核对不等于可读性或音画验收，本机体验的证据状态见 [项目状态](../../../docs/status.md)。

## Requirements

### Requirement: 菜单与暂停隔离

系统 SHALL 提供职业选择、暂停、设置和结算操作，暂停或菜单状态不应泄漏普通攻击输入。

#### Scenario: 暂停后恢复

- **WHEN** 玩家暂停并恢复当前局
- **THEN** 返回正确的游戏状态，鼠标与攻击保持状态被正确处理，不因菜单点击产生额外攻击。

### Requirement: HUD 反映实际资源与奖励

HUD SHALL 显示生命、护盾、体力、弹药和当前奖励提示，并使教学提示与清场提示可辨认。

#### Scenario: 小量生命仍存活

- **WHEN** 玩家生命为正但小于一个整数单位
- **THEN** 显示仍有生命的数值，不把存活状态显示成零。

### Requirement: 地图忠于实际连接

地图 SHALL 保持北向固定，区分主路、支路、已发现地点、出口与封门状态；营地不显示地牢地图。

#### Scenario: 打开房间地图

- **WHEN** 玩家在地牢按 Tab
- **THEN** 地图反映当前发现信息和真实门关系，不虚构邻接出口。

### Requirement: 战斗反馈与音效

系统 SHALL 以命中、受击、攻击预警、闪避和奖励反馈辅助理解当前战斗。声音与视觉反馈需独立验证。

#### Scenario: 玩家受到有效伤害

- **WHEN** 在开启声音与渲染的正常战斗中，玩家受到一次未被保护窗口抵消的非致命伤害
- **THEN** HUD 反映实际扣减的护盾或生命，玩家能听到受击音效。

#### Scenario: 无声测试的边界

- **WHEN** 自动化使用无声或无渲染模式运行
- **THEN** 结果只能证明其覆盖的逻辑，不能标记声音或视觉体验已验收。

## Implementation references

[Menus](../../../Source/TP_ThirdPerson/RogueliteMenus.cpp)、[HUD](../../../Source/TP_ThirdPerson/RogueliteCombatHUD.cpp)、[Presentation](../../../Source/TP_ThirdPerson/RoguelitePresentation.cpp)、[音效清单](../../../SourceAssets/CombatAudio/manifest.json)。
