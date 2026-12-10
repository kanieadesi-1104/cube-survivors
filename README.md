# 方块幸存者 · Cube Survivors

本地 P1 已加入可操作的回响营地、按动作完成的首次引导、首区结算和返回流程。首位守卫后可以继续原有三地区战役。本轮使用本机 UE 5.8.3 构建；启动与操作见 [操作指南](操作指南.md)，验收证据见 [P1 测试摘要](Docs/P1-TestSummary.json)。

以下下载链接为历史 v8 试玩包，不包含本地 P1 更新。

**[下载完整 Windows 试玩包（约 358 MiB）](https://github.com/kanieadesi-1104/cube-survivors/releases/download/v8-playtest-20261202/Cube-Survivors-v8-Windows-x64.zip)** · [试玩发布页](https://github.com/kanieadesi-1104/cube-survivors/releases/tag/v8-playtest-20261202)

完整解压后双击最外层的 **UE5_RogueliteDemo.exe** 开始游戏。GitHub 的 Code → Download ZIP 提供可编辑工程源码。

UE 5.8.4 Windows 单机试玩版。剑士和枪手可在遗迹林地、潮汐水渠和赤铁熔炉三层随机地牢中手动战斗。金色路标引向主路，青绿路标引向可重新汇入主路的支线。清完房间后，可以用宝箱选择武器路线、进阶，或花金币购买另一项补给。

v8 普通难度中，两职业从 6 生命、5 护盾起步。受击后连续 4 秒无伤会回第一点盾。近战前锋会更早接敌，远程与重招分开预警；可以用掩体断开射线，等飞敌落低后反击。[v8 任务书](Docs/UE5_开发任务书_v8_敌人进攻与成长平衡.md) · [验收记录](Docs/v8_敌人进攻与成长验收.md)

## 开始游戏

在工程目录双击 **LaunchDemo.cmd**，或打开 **Build/WindowsDemo/UE5_RogueliteDemo.exe**。保留可执行文件旁的游戏目录。进入中文菜单后选择剑士或枪手开始。修改工程时，使用同目录下的 UE5_RogueliteDemo.uproject。

- [操作指南](操作指南.md)介绍开局、按键、武器、换弹和开箱。
- 石门遗迹首房第二波出现俯冲型风剪翼兽，潮汐回廊开始出现从空中点射的悬翼射手。地面剑士可以在它们落低时反击。[区域与飞敌任务书](Docs/UE5_开发任务书_v7_区域探索与空中遭遇.md) · [v7 Windows 验收](Docs/v7_区域与空中敌人验收.md) · [实机图集](Media/V7/实机画面.md) · [飞敌 Blender 源文件](SourceAssets/V7/FlightCreatures.blend)
- 首层第一间主路房固定掉银箱。在箱边按 **F** 切换两项，按 **E** 领取。剑士可选横扫或连刺，枪手可选精准或游击。[v6 任务书](Docs/UE5_开发任务书_v6_宝箱与武器构筑.md) · [Windows 验收与同种子对照](Docs/v6_宝箱与武器构筑验收.md)
- 同一种子下的大剑与小刀实机录像可对照观看。[大剑横扫](Media/V6/Seed441-Sweep.mp4) · [小刀连刺](Media/V6/Seed441-Stab.mp4)
- 小刀和大剑的现行数值、两款参考游戏的依据、同种子房间对照及编辑器验证见 [v5 武器任务书](Docs/UE5_开发任务书_v5_武器分工与双参考.md)。
- 房型、敌人编组和枪械距离衰减见 [v4 房间与武器任务书](Docs/UE5_开发任务书_v4_房间编组与武器.md)。
- [《元气骑士》房间与刷怪实录](Docs/元气骑士_房间与刷怪实录.md)和[敌人图鉴统计](Docs/元气骑士_怪物图鉴统计.md)收录实况时间点、真实图片及按名称逐项核对的来源。

## 可编辑资产

[三种宝箱](Media/V3/ChestTiers.png) · [开合动作](Media/V3/ChestMotion.png) · [六把武器](Media/V3/Armory.png) · [Blender 源文件](SourceAssets/V3) · [宝箱概念图](SourceAssets/V3/Reference/Chest_Concept.png)

## 构建与验证

主工程路径为 D:\UE5Projects\UE5_RogueliteDemo。下列命令在该目录下执行，Windows 包输出到 Build/WindowsDemo。v6 的发布指纹、MCP 结果、逐房数据与输入回归放在 Saved/BuildV6。打开主工程编辑器后，带 WithRoutes 参数的脚本会比较 12 行奖励配置，并执行两项原生编辑器测试。

```powershell
.\Scripts\BuildEditor.ps1
.\Scripts\PackageDemo.ps1
.\Scripts\VerifyWeaponMcp.ps1 -WithRoutes -WithFlightMeshes
.\Scripts\VerifyCampaign.ps1 -Suite Campaign -RegionAudit -Rendered -Seed 441 -Report MapV7/Replay
.\Scripts\VerifyCampaign.ps1 -Route 2 -FullInput -MenuKeys -Detour -Seed 441 -Report MapV7/Replay
.\Scripts\VerifyBuildMatrix.ps1 -Report BuildV6/Replay
.\Scripts\VerifyCampaign.ps1 -Suite Campaign -Seed 441
.\Scripts\VerifyCampaign.ps1 -Suite Input -Seed 443 -Gunner
.\Scripts\VerifyCampaign.ps1 -Suite Weapons
.\Scripts\VerifyCampaign.ps1 -Suite Enemies
```

开始一局时随机生成地图。通过启动参数 `-seed=441` 可复现相同生成条件。设置保存在本机，角色成长在每次重新开局时重置。

## 历史资料与署名

[v3 三层地牢任务书](Docs/UE5_开发任务书_v3_三层地牢.md) · [v3 验收](Docs/三层地牢试玩验收.md) · [v2 手动房间验收](Docs/Manual_Rooms_Report_2026-11-10.md) · [第三方资源署名](THIRD_PARTY_ASSETS.md)

