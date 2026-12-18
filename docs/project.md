# 项目结构

本页说明当前代码入口；具体行为以相应规范为准，源码复核与运行验证状态见 [项目状态](status.md)。

## 工程与运行入口

- [UE5_RogueliteDemo.uproject](../UE5_RogueliteDemo.uproject) 关联 UE 5.8，Runtime 模块为 `TP_ThirdPerson`。
- [DefaultEngine.ini](../Config/DefaultEngine.ini) 指定默认地图 `/Game/Roguelite/Maps/RogueliteArena` 和 `ARogueliteGameMode`。
- [模块依赖](../Source/TP_ThirdPerson/TP_ThirdPerson.Build.cs) 包含 EnhancedInput、AI、导航、StateTree、UMG、Slate 等；“有依赖”不代表每个系统都使用该技术实现。
- [输入配置](../Config/DefaultInput.ini) 使用 EnhancedPlayerInput / EnhancedInputComponent；Roguelite 的交互还直接通过 C++ 绑定按键。
- `Variant_Combat`、`Variant_Platforming`、`Variant_SideScrolling` 是同模块中的模板内容，不是当前地牢流程的独立交付承诺。

## 能力与实现入口

| 能力 | 主要实现 | 行为契约 |
| --- | --- | --- |
| 营地、引导与结算 | [Journey](../Source/TP_ThirdPerson/RogueliteJourney.cpp)、[Menus](../Source/TP_ThirdPerson/RogueliteMenus.cpp) | [旅程](../openspec/specs/journey/spec.md) |
| 营地设施与挑战 | [Outpost](../Source/TP_ThirdPerson/RogueliteOutpost.cpp)、[CampMenus](../Source/TP_ThirdPerson/RogueliteCampMenus.cpp)、[Archives](../Source/TP_ThirdPerson/RogueliteArchives.cpp) | [旅程](../openspec/specs/journey/spec.md) |
| 断点、账本与档位 | [Profile](../Source/TP_ThirdPerson/RogueliteProfile.cpp)、[Expedition](../Source/TP_ThirdPerson/RogueliteExpedition.cpp)、[DungeonSave](../Source/TP_ThirdPerson/RogueliteDungeonSave.cpp) | [旅程](../openspec/specs/journey/spec.md) |
| 救援、终章和航图 | [Finale](../Source/TP_ThirdPerson/RogueliteFinale.cpp)、[Homecoming](../Source/TP_ThirdPerson/RogueliteHomecoming.cpp)、[RouteBook](../Source/TP_ThirdPerson/RogueliteRouteBook.cpp) | [旅程](../openspec/specs/journey/spec.md) |
| 移动、攻击、换弹与闪避 | [MVP](../Source/TP_ThirdPerson/RogueliteMVP.cpp)、[ManualCombat](../Source/TP_ThirdPerson/RogueliteManualCombat.cpp)、[Dash](../Source/TP_ThirdPerson/RogueliteDash.cpp) | [玩家战斗](../openspec/specs/player-combat/spec.md) |
| 房间、门、主支路与区域 | [Dungeon](../Source/TP_ThirdPerson/RogueliteDungeon.cpp)、[Regions](../Source/TP_ThirdPerson/RogueliteRegions.cpp) | [地牢探索](../openspec/specs/dungeon/spec.md) |
| 事件、驿站与布景 | [DungeonEvents](../Source/TP_ThirdPerson/RogueliteDungeonEvents.cpp)、[EventChoices](../Source/TP_ThirdPerson/RogueliteEventChoices.cpp)、[Stations](../Source/TP_ThirdPerson/RogueliteStations.cpp)、[RegionArt](../Source/TP_ThirdPerson/RogueliteRegionArt.cpp) | [地牢探索](../openspec/specs/dungeon/spec.md) |
| 地面和空中敌人、攻击调度 | [Enemies](../Source/TP_ThirdPerson/RogueliteEnemies.cpp)、[Flight](../Source/TP_ThirdPerson/RogueliteFlight.cpp)、[RoomPressure](../Source/TP_ThirdPerson/RogueliteRoomPressure.cpp) | [敌人与遭遇](../openspec/specs/enemy-encounters/spec.md) |
| 武器、宝箱、路线与成长 | [PlayerLoadout](../Source/TP_ThirdPerson/RoguelitePlayerLoadout.cpp)、[Build](../Source/TP_ThirdPerson/RogueliteBuild.cpp)、[LootChest](../Source/TP_ThirdPerson/RogueliteLootChest.cpp) | [奖励与构筑](../openspec/specs/rewards-builds/spec.md) |
| 菜单、HUD、地图与反馈 | [CombatHUD](../Source/TP_ThirdPerson/RogueliteCombatHUD.cpp)、[Presentation](../Source/TP_ThirdPerson/RoguelitePresentation.cpp)、[EffectPool](../Source/TP_ThirdPerson/RogueliteEffectPool.cpp) | [界面与反馈](../openspec/specs/interface-feedback/spec.md) |
| 输入、设置与焦点 | [Controls](../Source/TP_ThirdPerson/RogueliteControls.cpp)、[Input](../Source/TP_ThirdPerson/RogueliteInput.cpp)、[Options](../Source/TP_ThirdPerson/RogueliteOptions.cpp)、[Slate](../Source/TP_ThirdPerson/RogueliteSlate.cpp) | [界面与反馈](../openspec/specs/interface-feedback/spec.md) |
| 战斗读数、地图与配乐 | [BattleReadout](../Source/TP_ThirdPerson/RogueliteBattleReadout.cpp)、[SurveyMap](../Source/TP_ThirdPerson/RogueliteSurveyMap.cpp)、[Score](../Source/TP_ThirdPerson/RogueliteScore.cpp) | [界面与反馈](../openspec/specs/interface-feedback/spec.md) |

## 数据来源

武器参数在 `RoguelitePlayerLoadout.cpp`，默认平衡模式在 [RogueliteBalanceV8.h](../Source/TP_ThirdPerson/RogueliteBalanceV8.h)，敌人配置结合 [DefaultGame.ini](../Config/DefaultGame.ini) 和 [EnemyTuningV8](../Source/TP_ThirdPerson/RogueliteEnemyTuningV8.cpp)。文档不复制完整数值表，避免调参后出现第二个来源。

路线作者数据为 [RouteRewards.json](../SourceAssets/V6/RouteRewards.json)，运行时资产为 `Content/Roguelite/V6/DT_RouteRewards.uasset`。源码 JSON 与编辑器资产是否一致，需要实际读回验证；文件同时存在不是一致性的证据。

工程素材、第三方许可和作者源文件见 [资产说明](assets.md)。需要运行程序的检查见 [验证指南](verification.md)。
