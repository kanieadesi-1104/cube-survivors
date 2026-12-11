# 方块幸存者 · UE 项目上下文

主工程使用 UE 5.8，编辑器和 Game 两个 Windows 目标都加载 `TP_ThirdPerson` Runtime 模块，模块前缀为 `TP_THIRDPERSON_API`。已交付的玩法是单机第三人称地牢。地图为 `/Game/Roguelite/Maps/RogueliteArena`。

- 框架采用 `ARogueliteGameMode`、`ARoguelitePlayerController`、`ARoguelitePlayerCharacter` 和 `ARogueliteDungeon`。战斗参数在 `RoguelitePlayerLoadout.cpp`，真实输入、挥击判定、角色表现与 HUD 由同一模块实现。运行时组件以 `TObjectPtr` 持有，临时目标优先使用 `TWeakObjectPtr`。
- v6 路线、通用补给和金币结算由 `RogueliteBuild.cpp`、`RoguelitePlayerLoadout.cpp` 和 `RogueliteLootChest.cpp` 承担。配置源为 `SourceAssets/V6/RouteRewards.json`，运行资产为 `/Game/Roguelite/V6/DT_RouteRewards`。调整数值时同步导入资产并运行 `Scripts/VerifyWeaponMcp.ps1 -WithRoutes`。
- v7 每层有三间主路战斗房；第一处岔路经一间支线战斗房和 Passage 驿道接回第二间主房。房间连接和门以双向 Neighbors 为准。RogueliteRegions.cpp 生成三层地标、坡桥及实例化铺装，使用支持 ISM 的独立 M_RegionInstanceTint。RogueliteRegionSky.cpp 提供每层天幕。地图保持北向朝上。
- WindDiver 与 HoverArcher 在普通波次中生成，使用 RogueliteFlight.cpp 的真实空中移动、碰撞和低位反击窗口。六个原创静态网格位于 /Game/Roguelite/V7；可编辑模型与导出脚本在 SourceAssets/V7。Scripts/VerifyCampaign.ps1 的 RegionAudit 参数复核楼层，Detour 配合 FullInput 复核真实支线路径。Scripts/VerifyWeaponMcp.ps1 -WithRoutes -WithFlightMeshes 核对主工程实况。
- 模块公开依赖 Core、CoreUObject、Engine、InputCore、EnhancedInput、AIModule、NavigationSystem、StateTreeModule、GameplayStateTreeModule、UMG、Slate 和 SlateCore。游戏使用原生输入绑定，配置的输入类为 EnhancedPlayerInput 与 EnhancedInputComponent。角色使用 CharacterMovement，敌人在房内导航表面寻路。
- 工程显式启用 StateTree 和 GameplayStateTree。编辑器还启用 ModelingToolsEditorMode、PythonScriptPlugin、EditorScriptingUtilities、ModelContextProtocol、EditorToolset 与 AutomationTestToolset。MCP 使用本地 `ue58` 连接，工具清单以当前编辑器实际返回为准。
- 编辑器使用 `Scripts/BuildEditor.ps1`，Windows 包使用 `Scripts/PackageDemo.ps1`。两者在 D 盘编译副本上工作，再发布至主工程。武器、敌人、首房和整局分别由 `Scripts/VerifyCampaign.ps1` 验证。
