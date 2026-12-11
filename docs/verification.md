# 验证指南

当前验证状态统一见 [项目状态](status.md)。没有执行证据的内容必须标为“待验证”；历史报告中的执行次数和成功结论不自动计入当前验收。文档迁移的 UE 豁免只适用于对应迁移任务。

## 证据等级

| 证据 | 可以说明 | 不能说明 |
| --- | --- | --- |
| 源码与配置检查 | 有实现入口、目标参数或测试定义 | 已在编辑器或 Windows 运行 |
| 编译成功 | 指定目标编译完成 | 资产一致、玩法正确或能完整通关 |
| 原生 Automation 结果 | 指定测试及条件通过 | 未覆盖的交互、视觉、声音或性能 |
| 注入清场的流程测试 | 状态转换和结算路径 | 玩家真实战斗难度 |
| 输入驱动回归 | 指定职业、种子、包和参数的自动化表现 | 真人能理解提示、体验满意 |
| 真人试玩 | 指定参与者和场景的观察 | 所有硬件、所有种子、无限时长稳定 |

## 现有验证入口

以下为可复用入口，不是本次执行记录。先完成本机环境适配，再按变更范围选取检查。

| 入口 | 范围与重要参数 |
| --- | --- |
| [VerifyWeaponMcp.ps1](../Scripts/VerifyWeaponMcp.ps1) | 原生武器测试；`-WithRoutes` 比较 12 行路线配置；`-WithFlightMeshes` 读回 6 个飞敌网格；`-WithBalance`、`-WithJourney` 扩展测试；`-Port` 必须来自当前编辑器配置 |
| [VerifyJourney.ps1](../Scripts/VerifyJourney.ps1) | 营地、引导、首区结算和回营地；可用 `-Gunner`、`-ReturnAfterGuardian`、`-LaunchEntry`；地牢部分使用注入清场 |
| [VerifyCampaign.ps1](../Scripts/VerifyCampaign.ps1) | `Campaign/Input/Weapons/Enemies/Routes`；`-FullInput`、`-Detour`、`-RegionAudit`、`-FirstFloor` 按范围选择 |
| [VerifyBuildMatrix.ps1](../Scripts/VerifyBuildMatrix.ps1) | 路线和构筑组合回归 |
| [VerifyBalanceMatrix.ps1](../Scripts/VerifyBalanceMatrix.ps1) | 平衡与压力样本，不能作为真人难度评分 |

示例中的结果目录是本次运行的独立名称，重跑时换一个名称，避免覆盖失败证据：

```powershell
.\Scripts\VerifyJourney.ps1 -LaunchEntry -Report Validation/Run001/Journey
.\Scripts\VerifyJourney.ps1 -Gunner -ReturnAfterGuardian -Report Validation/Run001/Journey
.\Scripts\VerifyCampaign.ps1 -Suite Input -FullInput -MenuKeys -Seed 441 -Report Validation/Run001/Combat
```

MCP 验证前必须确认监听者是当前工程的编辑器，再握手、枚举工具和读取资产。连接失败、端口冲突或插件缺失是环境限制，不能据此宣称资产不存在，也不应为文档任务重启编辑器。

## 记录方式

原始结果放入 `Saved/Validation/<run>/` 或可长期访问的产物存储。简短证据条目保存报告引用、SHA-256、范围、职业、种子、UE 版本、平台、配置、源码指纹及运行包指纹。共享状态如果引用本机 `Saved` 文件，须注明它不随 Git 提供。

在 `docs/project-state.json` 更新对应能力的 `runtime`；`verified` 必须有当前源文件指纹、验证时间、范围、产物标识和可检查的证据文件。缺少任一项就保留 `pending`，说明原因。源文件变化会使状态页显示需复验，而不是自动沿用旧结论。

当前尚待真人确认的内容包括营地入口理解、首区引导与难度、声音体验和长时稳定性；这些保存在 [待验证变更](../openspec/changes/verify-playable-baseline/tasks.md)，不在多个页面重复维护完成勾选。
