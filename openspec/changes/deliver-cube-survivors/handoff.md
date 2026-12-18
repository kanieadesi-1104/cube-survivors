# 《方块幸存者》开发交接

2026-12-18 已恢复开发。以 `5382797` 重新编译并核对本项目 UE MCP。种子 441 能离开营地，首区通行曾卡在门口，新测试定位到训练靶装饰生成的导航障碍，修复与回归进行中。`0d57e38` 保存了七首主题、五种环境及扩充的音效素材。未生成新 Windows 包，`LaunchDemo.cmd` 仍启动原有 `Build/WindowsDemo`。

## 恢复上下文

在仓库根目录先读 [项目状态](../../../docs/status.md)、[协作约定](../../../AGENTS.md)、[项目结构](../../../docs/project.md) 和 [工作流](../../../docs/workflow.md)。接着读本变更的 [提案](proposal.md)、[设计](design.md)、[任务](tasks.md) 及相关增量与现行规范。全部 [产品设计](../../../docs/product/README.md) 已通读，继续时按系统回查。当前变更和 [旧版基线核验](../verify-playable-baseline/tasks.md) 均未归档。

用户已授权完整产品，包括设计中待定、建议及后续阶段的内容，可自主取舍冲突、开发、使用协作代理、操作本项目 UE、构建测试、本地提交和维护 OpenSpec。保留所有已有工作和未保存编辑，不付费、不对外发布、不上传私有材料。恢复后不需要重复立项或逐步征询。最终目标包含完整工程、可直接运行的 Windows 版本、文档及真实验证记录。

本地 `main` 以 `5942788` 为起点。`44264b1` 保存方案与基线，`206995f` 引入引擎定位和候选包隔离，`39f9e8f` 集成游戏及首轮诊断修正，`9f9a7edf9e357c4e41a9a2a77329ac440551b751` 保存追加的战斗与压力测试以及未完成的配乐脚本。先看 `git status --short --branch` 和 `git log -6 --oneline`，直接沿现有分支接续，保留暂停期间的新改动。

## 恢复操作

上次使用 UE 5.8.3，16 GB 内存，编译并行数为 3。本机详情见 `Saved/Validation/Initial-5942788/Environment.json`。重新确认当前机器、引擎、SDK、可用 UE 专项技能与本项目编辑器状态。不要复用中断构建的二进制。以下命令在项目根目录的 PowerShell 7 中分步执行，编译成功后再启动测试。

```powershell
. .\Scripts\ProjectBuild.ps1
$ctx = Get-CubeBuildContext
$run = 'Validation/Resume-' + (Get-Date -Format 'yyyyMMdd-HHmmss')
.\Scripts\BuildEditor.ps1 -MaxActions 3
```

用 `UE5_RogueliteDemo.uproject` 启动或连接当前工程的 UE MCP，核对端口所属进程、握手、工具清单、工程和地图 `/Game/Roguelite/Maps/RogueliteArena`。上次监听者已退出，不假设端口固定。关闭任何编辑器前核查脏包、打开资产及 PIE。测试脚本自动隔离 UserDir，每次重跑换一个报告目录。

```powershell
.\Scripts\VerifyJourney.ps1 -Executable $ctx.Editor -EditorProject $ctx.Project -Report "$run/Journey"
.\Scripts\VerifyCampaign.ps1 -Executable $ctx.Editor -EditorProject $ctx.Project -Suite Campaign -Seed 441 -RegionAudit -Report "$run/Campaign"
Get-ChildItem "Saved/$run" -Recurse -Filter *.log | Select-String 'REGION_NAV|SURVEY_SNAPSHOT_REJECTED|failures=|FAIL'
```

核对 JSON 的 Passed、失败计数及完成标志，进程退出码为零仍可能有失败。重点对比 `RogueliteDungeon.cpp` 的计划边界、导航体积、Recast 注册与最近投影，排查强制回退模板入口中心是否可达。保留真实通行断言。确认营地木靶数排除了地牢练习靶，检查首次快照拒绝及随后重试，核对回营与读档计时。

## 上次证据及边界

以下均在本机 `Saved/Validation/`，原始报告未入 Git。`docs/project-state.json` 只记录当前快照能支持的证据。以下中间构建结果不能直接转记给最新代码。

- `Initial-5942788/` 保存原版环境、哈希、旧版 MCP 及原 Windows 包的双职业首轮、路线与输入记录。
- `Editor-20261217-215803-116-11768/Build.json` 对应集成提交前的 Editor 构建。`Native-215803/MCP-Editor.json` 中原生测试 16/16 通过，包含 600 个布局样本和 9,920 波次生成。已读回 12 行路线与 6 个飞敌网格。存在缺音效警告，未验证实际导航、音画和真人体验。
- `FirstEditor-215803/Sword-Continue-Headless.json` 及同名日志中 17 项有 2 项失败，阶段 8 木靶计数、阶段 10 导航超时。第一次 `SURVEY_SNAPSHOT_REJECTED floor=1 room=0 pawn=0 map=0` 约两秒后重试成功。
- 同目录 `Campaign-441-Sword-Headless-Region.json` 及同名日志中 18 项有 1 项失败，阶段 6 回退模板在 `REGION_NAV waiting=room-center floor=1 id=0 point=V(0)` 等待约 45 秒。已加投影诊断、空闲且无投影时延迟 0.35 秒重建、木靶过滤和计时精度修正，尚未复测。
- `Editor-20261217-220508-662-3988/Editor.log` 是用户要求暂停时中止的候选构建。Editor 编译进行至 67/78，尚未烹饪或暂存。当前源码的编译、Windows 运行、性能和真人试玩均待验证。

## 后续开发入口

任务验收以 [tasks.md](tasks.md) 为准，保留未完成项。以下路径省略 `Source/TP_ThirdPerson/Roguelite` 前缀。

- `Expedition`、`Profile`、`Journey`、`DungeonSave`、`PlayerProgress` 负责三槽及双副本 CRC 存档、远征与恢复。用独立存档核查跨进程继续、损坏回退与重复结算。勿覆盖玩家的 `Saved/SaveGames/Survey`。
- `Abilities`、`Circuits`、`Elements`、`BuildMenu`、`LootChest` 负责职业战斗与构筑。`DungeonLayout`、`RegionPlans`、`DungeonEvents`、`Stations` 与 `EnemyActions`、`EnemyStatus`、`BossEncounters` 等已接入四层内容，需验证实际交互、守卫和终局三楔。用 `-campaignverify -eventaudit` 核对九事件及三驿站的完成标志。
- `FrontEnd`、`Slate`、`Pages`、`CampMenus`、`Archives`、`Options` 已有菜单。营地场景仍只有三个旧交互点，需补齐四处主题设施、夜景桥梁、角色叙事、失败和结局镜头。`CombatHUD` 仍需接入地图、指引、目标楔、技能爆发反馈与可访问性设置。
- `Scripts/ExpeditionAudio.py` 是七主题草稿，仅做过语法解析，音效写到 Pulse，尚无生成入口和新导入资产。按 `RogueExpedition::Sound` 调用补齐清单，生成母带，参考 `Scripts/ImportCombatPresentation.py` 独立导入 SoundWave，完成分层混音、音量设置与实听。
- 按 [验证指南](../../../docs/verification.md) 重跑 `VerifyWeaponMcp.ps1` 的 `-AllRoguelite -WithRoutes -WithFlightMeshes -WithJourney -WithBalance`，指定实际端口和新报告目录。恢复双职业、武器、路线、敌人、真实输入与 `VerifyPressure.ps1 -Capture` 回归。压力场景已有脚本，尚无实测指标。
- 通过前置检查后运行 `.\Scripts\PackageDemo.ps1 -CandidateOnly -MaxActions 3`。核对 `Saved/Validation/Windows-*/Build.json` 与 `Build/Candidates`，先测试候选包，再用 `PublishWindows.ps1 -BuildReport` 指定已验证报告进行本地替换，复验 `LaunchDemo.cmd`。分别记录编译、原生、注入、输入、真人试玩，按工作流校验文档和 OpenSpec。
