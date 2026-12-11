# journey Specification

## Purpose

定义从职业选择、营地练习到三地区冒险和返回营地的现行流程。本页是行为契约，本机运行与真人体验的证据状态见 [项目状态](../../../docs/status.md)。

## Requirements

### Requirement: 营地准备与出发

系统 SHALL 在正常菜单选定职业后提供可操作营地，允许通过武器架切换职业，通过练习靶练习，并由出发入口进入正式冒险。

#### Scenario: 练习后正式出发

- **WHEN** 玩家在营地移动、攻击练习靶并与出发入口交互
- **THEN** 练习不授予正式经验、金币或击杀进度，出发进入第一地区并重置本局成长统计。

### Requirement: 按实际动作完成引导

系统 SHALL 按职业保存已完成教学标记，提示随真实动作完成而退出；只显示相关且尚未完成的教学。

#### Scenario: 再次游玩已学动作

- **WHEN** 玩家完成对应教学动作并在后续正常游玩中返回
- **THEN** 已完成提示不反复要求完成，另一职业的独立教学状态保持正确。

### Requirement: 首区选择与返回

系统 SHALL 在首位守卫奖励领取后提供继续下一地区或结束本局返回营地的选择；失败也允许返回营地。

#### Scenario: 奖励确认后继续

- **WHEN** 玩家领取首位守卫奖励并选择继续
- **THEN** 进入第二地区；重复确认不得额外跳过地区。

#### Scenario: 返回营地再出发

- **WHEN** 玩家结束本局或失败后返回营地并再次出发
- **THEN** 保留选择的职业与教学标记，重新开始第一地区，本局成长被重置。

### Requirement: 保存范围明确

系统 SHALL 仅持久保存已实现的设置和教学标记，不宣称提供中途续局。

#### Scenario: 退出后重新启动

- **WHEN** 玩家退出游戏并重新启动正常流程
- **THEN** 设置与已完成教学可保留，不能继续已退出的那一局。

## Implementation references

[Journey](../../../Source/TP_ThirdPerson/RogueliteJourney.cpp)、[Menus](../../../Source/TP_ThirdPerson/RogueliteMenus.cpp)、[原生契约测试](../../../Source/TP_ThirdPerson/RogueliteJourneyTests.cpp)、[流程验证入口](../../../Scripts/VerifyJourney.ps1)。流程测试的注入清场不能证明真实战斗难度。
