# dungeon Specification

## Purpose

定义三地区战役的房间连通、战斗门、主支路、波次和区域推进。本页是行为契约，本机完整通关和多种子运行的证据状态见 [项目状态](../../../docs/status.md)。

## Requirements

### Requirement: 三地区与可复现布局

系统 SHALL 提供三个地区的战役，并允许用指定种子复现相同生成条件；生成失败时保留可用的回退布局机制。

#### Scenario: 固定种子检查

- **WHEN** 使用同一版本和相同种子生成地牢
- **THEN** 布局签名和连通关系可复核，回退发生时可识别，不将回退伪装成正常随机生成。

### Requirement: 主路与支线连通

每层 SHALL 包含三间主路战斗房、可选支线战斗及守卫房；实际门连接与双向邻接关系保持一致。

#### Scenario: 支线重新汇入

- **WHEN** 玩家从第一处岔路进入支线并通过驿道
- **THEN** 能沿真实出口回到主路，不依赖地图上不存在的连线。

### Requirement: 房间封闭与清场奖励

系统 SHALL 在战斗房遭遇开始后封门，按波次推进，最后一波清场后开放出口并生成一次奖励。

#### Scenario: 未清场不得提前离开

- **WHEN** 当前遭遇仍有活动敌人或待处理的后续波次
- **THEN** 保持战斗边界，不能提前领取最终清场奖励；结束后不得重复发奖。

### Requirement: 守卫门槛与地区推进

系统 SHALL 在本层三间主路战斗房清场后开放守卫入口，并通过守卫奖励推进或结束战役。

#### Scenario: 第一地区奖励后选择

- **WHEN** 第一地区守卫奖励已领取
- **THEN** 遵循旅程规范提供继续或返回；后续地区按各自结算路径推进，第三地区结束本局。

## Implementation references

[Dungeon](../../../Source/TP_ThirdPerson/RogueliteDungeon.cpp)、[房间结构](../../../Source/TP_ThirdPerson/RogueliteDungeon.h)、[Regions](../../../Source/TP_ThirdPerson/RogueliteRegions.cpp)、[区域检查](../../../Source/TP_ThirdPerson/RogueliteRegionVerification.cpp)、[原生布局契约](../../../Source/TP_ThirdPerson/RogueliteJourneyTests.cpp)。
