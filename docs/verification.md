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
| [VerifyJourney.ps1](../Scripts/VerifyJourney.ps1) | 从新档开始。默认测试阵亡救援，`-ReturnAfterGuardian` 先回营再出发，`-Ending` 经三章、三楔到片尾和收藏。可用 `-Gunner`、`-LaunchEntry`、`-Rendered`、`-LowQuality`。位置和清敌含注入，奖励、交互与片尾走实际菜单 |
| [VerifyCampaign.ps1](../Scripts/VerifyCampaign.ps1) | `Campaign/Input/Weapons/Enemies/Routes`。地图用 `-RegionAudit`，九事件和驿站用 `-EventAudit`，整局操作用 `-Suite Input -FullInput -AbilityInput -MenuKeys -DefensiveInput -Detour -Fps 60`。加入 `-Gunner` 复验枪手 |
| [VerifyRecovery.ps1](../Scripts/VerifyRecovery.ps1) | 同一职业顺序启动六次，比较每次退出前与继续后的快照哈希，覆盖战斗回退、交易、换区、重试、结算与档位隔离。清敌和移动包含注入 |
| [VerifyExpeditionAudio.ps1](../Scripts/VerifyExpeditionAudio.ps1) | 在游戏内录制分组混音，使用 [检查脚本](../Scripts/CheckExpeditionAudio.py) 复核电平、切换、左右定位、静音与削波。未观察耳机或音箱上的听辨 |
| [VerifyPressure.ps1](../Scripts/VerifyPressure.ps1) | 单独运行普通、精英、终局和极限场景。`-Capture` 保存图像，`-Report` 接受简单目录名。用 `-LowQuality`、`-Palette 1`、`-Palette 2 -LowFlash` 对照画质与辅助，核对实际设置、帧时间、有效对象、危险节奏和材质回退 |
| [VerifyWindows.ps1](../Scripts/VerifyWindows.ps1) | 对照构建报告与随包清单逐文件校验，未列出的文件、缺失、重复或哈希变化均报告失败。保留原包的流程见[开发指南](development.md#本地替换与完整性) |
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
