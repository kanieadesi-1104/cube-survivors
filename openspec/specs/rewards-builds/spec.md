# rewards-builds Specification

## Purpose

定义宝箱选择、四条职业路线、武器解锁、金币消费和本局成长。本页是行为契约，运行资产一致性和实际奖励流程的证据状态见 [项目状态](../../../docs/status.md)。

## Requirements

### Requirement: 职业路线与进阶

系统 SHALL 为剑士提供横扫与连刺，为枪手提供精准与游击，并通过符合条件的宝箱先选路线再选进阶。

#### Scenario: 首次选择路线

- **WHEN** 尚未选路线的玩家领取符合条件的银级以上奖励
- **THEN** 提供当前职业的路线选择，确认后获得对应武器与效果，不授予另一职业路线。

#### Scenario: 已有路线继续成长

- **WHEN** 已选路线且尚未进阶的玩家领取下一个符合条件的奖励
- **THEN** 在该路线的进阶中选择，不重新随机覆盖已有路线。

### Requirement: 一箱一选与明确价格

系统 SHALL 允许 F 预览、E 确认，明确区分免费项与金币项，每箱只领取一项。

#### Scenario: 领取付费备选

- **WHEN** 玩家选择有价格的备选并确认
- **THEN** 只有金币足够才扣款发奖；重复交互不得重复扣款或发奖。

### Requirement: 守卫精通与跨层钱包

系统 SHALL 区分普通奖励与守卫奖励，按条件授予精通；换层保留本局钱包并重置该层购买价格进度。

#### Scenario: 普通箱与首位守卫

- **WHEN** 玩家在首区领取普通宝箱，随后领取守卫奖励
- **THEN** 普通箱不提前冒充守卫精通，守卫奖励确认后再触发相应精通和结算流程。

### Requirement: 数据源一致

运行时路线表 SHALL 与已导入的作者配置对应，配置修改必须通过实际读回验证。

#### Scenario: 修改路线数据

- **WHEN** 作者修改路线 JSON 并导入编辑器资产
- **THEN** 比较行名及字段内容；仅修改 JSON 而未验证资产时不能报告同步完成。

## Implementation references

[路线 JSON](../../../SourceAssets/V6/RouteRewards.json)、[Build](../../../Source/TP_ThirdPerson/RogueliteBuild.cpp)、[LootChest](../../../Source/TP_ThirdPerson/RogueliteLootChest.cpp)、[路线验证](../../../Source/TP_ThirdPerson/RogueliteRouteVerification.cpp)。
