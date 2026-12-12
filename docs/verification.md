# 验证指南

当前验证状态统一见 [项目状态](status.md)。没有执行证据的内容必须标为“待验证”；历史报告中的执行次数和成功结论不自动计入当前验收。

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

先按[开发指南](development.md)核对本机环境，再根据变更范围选取检查。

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

[状态数据](project-state.json) 为每份游戏及交付规范维护一条能力记录。文档系统本身由回归测试和严格校验覆盖。具体待办见[活跃工作](status.md#活跃工作)。

### 源码复核

1. 核对 `inputs` 中的实现、配置和资产，检查共享代码涉及的所有能力。`tools` 单独列出验证脚本及测试代码。规范交给 OpenSpec 校验。
2. 用 `python Scripts/Docs.py fingerprint <capability>` 计算实现指纹。算法 `source-lf-v1` 按相对路径排序，对指定文本类型统一换行，资产按原始字节计算 SHA-256。
3. 核对实现后记录 `sourceReview.checkedAt`、包含该快照的完整 Git 提交号 `commit` 及 `fingerprint`。日期统一用 `YYYY-MM-DD`。未提交的输入也会影响指纹，不能将其归到其他提交。

### 验证记录

在对应能力的 `checks` 中按类别与范围分别记录。未列出的类别默认为待验证。无声或无渲染测试只能支持其覆盖的逻辑结论，声音与画面需分别验收。

| 字段 | 填写要求 |
| --- | --- |
| `kind` | `build` 编译、`native` 原生测试、`flow` 注入流程、`input` 输入回归、`play` 真人试玩 |
| `scope` | 具体场景，按适用情况包含职业、种子、帧率及样本范围 |
| `state` | `pending` 或 `blocked` 需写明 `reason`。以下字段用于 `verified` 和 `failed` |
| `checkedAt`、`summary` | 执行日期与实际结果摘要，保留失败条件 |
| `sourceFingerprint` | 执行时的实现指纹。原生、流程和输入测试还要以 `python Scripts/Docs.py fingerprint <capability> --tools` 记录 `toolsFingerprint` |
| `environment` | 对象，包含 `machine`、`platform`、`engine`、`configuration` |
| `artifact` | 对象，包含受检产物的 `name` 和原始字节的 `sha256` |
| `evidence` | 非空列表，每项为报告的 `path` 与原始字节的 `sha256`。哈希均用小写十六进制 |

本机文件使用 `Saved/Validation/<run>/` 下的报告、录音或录像，该目录不随 Git 提交。共享存储使用不含凭证的 HTTPS 产物地址。将核查所需的原件放在 `Saved/Validation/cache/<sha256>`，工具离线校验，不主动下载。不得用无关文件代替原始报告。

报告缺失或哈希不符时，状态页将对应记录标为待验证，严格检查报错。实现或相关测试变化时，已有结论显示待复验。保留原始指纹，取得新证据后再更新结果。哈希只证明文件内容一致，仍需人工核对报告能否支持结论。
