# 剑士战斗体验更新 · 2026-11-08

主工程：`D:\UE5Projects\UE5_RogueliteDemo`。引擎：本机 UE 5.8.3。独立包：`Build/WindowsDemo/`，通过根目录 `LaunchDemo.cmd` 启动。本次范围为已约定的五项：剑士动作、打击反馈、敌人行为、战斗 HUD、小型完整战斗场景。

## 可玩的变化

1. 剑士有头部、躯干、双臂、双手和双腿；右手持续跟随剑柄，上身配合预备、横扫、收招。移动、跳跃、落地、冲刺和受击各有姿态。WASD 决定行进朝向，鼠标控制镜头，自动攻击可以选择侧面、后方的可见目标。
2. 横扫带蓝色剑光，命中带火花、闪白和视觉反冲；死亡立即停止攻击、关闭碰撞、仅结算一次，并在 0.32 秒倒伏缩小后销毁。挥剑、命中、击杀、受伤、冲刺、预警和升级共七个原创合成音效已经导入并接入实际播放。
3. 游荡者使用 0.50 秒前摇后出拳；突袭者使用 0.38 秒前摇后沿确定方向短冲刺，移动使用 CharacterMovement 碰撞与地面检测。守卫保留圆形震击和扇形劈砍。预警使用可打包的运行时网格与材质，显示攻击方向与范围。
4. 中文战斗 HUD 显示目标、击杀数、时间、生命、经验、等级、金币、冲刺冷却、敌人生命和前摇/收招状态；自动目标和手动锁定标记不同。升级卡片和胜败结果已经中文化。状态提示移出人物脚下，避免与敌人血条重叠；关闭默认运动模糊以保持动作清楚。
5. 主菜单新增“剑士试炼”，进入铜环小场地：固定剑士、每组 1–2 只敌人、保证出现普通与快速敌人、12 杀停刷、升级、两种宝箱、祭坛守卫、胜败和重开。常规探索仍使用原有地图、职业选择和 25 杀目标。试炼重开保留模式，返回主菜单清除模式。

## 当前独立包的验证

以下均使用本次新编译并 Cook 的独立 EXE，未将历史包记录冒充当前结果。

| 检查 | 结果 | 证据 |
|---|---|---|
| 战斗表现、音频与生命周期 | 51 PASS，0 FAIL | `Saved/CombatFeel-Final-Feel/Seed-1.log` |
| 菜单、设置、移动、视角和挥剑闭环 | 52 PASS，0 FAIL | `Saved/CombatFeel-Final-Experience/Seed-1.log` |
| 战斗墙体/跨层/范围等边界 | 22 PASS，0 FAIL | `Saved/CombatFeel-Final-Combat/Seed-1.log` |
| 输入、暂停与基础场景 | 2/2 种子通过 | `Saved/CombatFeel-Final-Input/Results.csv` |
| 常规剑士、枪手完整对局 | 2/2 通过；清怪、升级、宝箱、守卫、胜败、重开 | `Saved/CombatFeel-Final-Full/Results.csv` |
| 试炼完整对局与真实渲染 | 13 PASS，0 FAIL；12 杀停刷、升级、宝箱、两种守卫攻击、胜败与重开 | `Saved/Logs/CombatFeel-Final-Trial-Capture.log` |
| 真实 UI 点击 | 主菜单进入试炼，Esc 暂停，设置返回暂停，继续时保留升级选择，选择升级恢复战斗，再返回主菜单 | `Saved/Logs/CombatFeel-Final-UI.log`，本次对话的原始窗口截图 |

最终独立包实机录像：`Media/Combat-Feel-Trial-20261108.mp4`，909 张原始帧，按截图写入时间编码，时长约 99.83 秒，已通过 FFmpeg 全片解码检查。该录像没有音轨；游戏本身有已验证播放的音效。原始帧为 `Saved/CombatFeel-Final-Trial-Capture/`，编码日志为 `Saved/Logs/CombatFeel-Encode.log`。编辑器渲染预验另保留在 `Saved/Logs/CombatFeel-Trial-Capture.log`。

构建记录：`Saved/Logs/CombatFeel-Build-3.log`（Editor 成功）；`Saved/Logs/CombatFeel-Package.log` 与 `Saved/Logs/CombatFeel-Package-Details.log`（Win64 Development 构建、Cook、Stage、Archive 成功）。源码、配置、关键资源、独立包和录像的哈希快照在 `Docs/CombatFeel-BuildManifest-20261108.json`。

音频检查包含七个资产的时长/通道、真实音频组件的 IsPlaying 状态与播放后自动销毁；源 WAV 的峰值、RMS 与哈希见 `SourceAssets/CombatAudio/manifest.json`。没有把数值或组件检查描述为人工听感验收。

## 已修复的验收问题

- Canvas 原先传入只有复合字体的描述，导致全部 HUD 文本被跳过；改用引擎持有的运行时 UFont，独立包中中文和数字均已实际显示。
- 命令行试炼返回主菜单时被再次自动启用；使用显式 `trial=0` 覆盖。试炼开局的旧职业快捷键也不能再切成枪手。
- 测试夹具原先在 Static 组件上动态赋网格，导致测试地板为空；修正为先设置 Movable，并增加三处真实地面射线检查。生产战斗逻辑和原有断言未因此放宽。
- 试炼最后一名敌人刚死亡时，经验拾取尚未完成；将“多次升级”的验收移至实际胜利前，击杀数仍在达标时精确检查。
- 验证脚本显式返回成功退出码，便于连续运行多个套件。

## 边界与复现

角色和敌人依然是程序驱动的方块造型，当前没有正式骨骼角色、动画蒙太奇、复杂连招或最终场景美术。剑光表示攻击覆盖区域，基础攻击距离与剑的实体长度并非完全相同；它属于游戏化剑光效果。远程玩法保留原有逻辑，未开展远程动画重做。该版本是战斗体验阶段交付，完整 Roguelite 内容、长期成长、存档和发布质量工作仍属于后续阶段。

```powershell
.\Scripts\VerifyDemo.ps1 -Suite Feel -Seeds 1 -Parallel 1 -ReportName Feel-Recheck
.\Scripts\VerifyDemo.ps1 -Suite Experience -Seeds 1 -Parallel 1 -ReportName Experience-Recheck
.\Scripts\VerifyDemo.ps1 -Suite Combat -Seeds 1 -Parallel 1 -ReportName Combat-Recheck
.\Scripts\VerifyDemo.ps1 -Suite Full -Seeds 2 -Parallel 2 -ReportName Full-Recheck
.\Scripts\VerifyDemo.ps1 -Suite Full -Seeds 1 -Parallel 1 -ReportName Trial-Recheck -ExtraArguments '-combattrial'
```

Feel 套件需要实际音频设备，不能附加 `-nosound`。所有验证入口仅在显式传入对应验证参数时启用，正常游戏不会生成测试夹具。
