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
| [VerifyPractice.ps1](../Scripts/VerifyPractice.ps1) | 独立报告目录，用 `-Rendered -Detail` 分别检查 28 类训练对手的演练与细节。`-Gunner -Palette 2 -LowFlash` 可复查低闪烁的配色。演练无正式战斗收益 |
| [VerifyPlayerData.ps1](../Scripts/VerifyPlayerData.ps1) | 以 `-Report` 指定新的测试目录，使用合成存档和偏好核对复制、跳过已有档位与旧代隔离，不操作真实玩家档案 |
| [VerifyJourney.ps1](../Scripts/VerifyJourney.ps1) | 从新档开始。默认测试阵亡救援，`-ReturnAfterGuardian` 先回营再出发，`-Ending` 经三章、三楔到片尾和收藏。可用 `-Gunner`、`-LaunchEntry`、`-Rendered`、`-LowQuality`。位置和清敌含注入，奖励、交互与片尾走实际菜单 |
| [VerifyCampaign.ps1](../Scripts/VerifyCampaign.ps1) | `Campaign/Input/Weapons/Enemies/Routes`。地图用 `-RegionAudit`，房间实测用 `-TerrainAudit`，九事件和驿站用 `-EventAudit`，整局操作用 `-Suite Input -FullInput -AbilityInput -MenuKeys -DefensiveInput -Detour -Fps 60`。加入 `-Gunner` 复验枪手 |
| [VerifyChallenges.ps1](../Scripts/VerifyChallenges.ps1) | 用旧版偏好和独立档位依次运行首胜、五级深层、三个地区、限时与两种固定构筑。十二次启动共用该测试档，清场、站位和职业考验信号含注入。可加 `-Rendered` 采图 |
| [VerifyManual.ps1](../Scripts/VerifyManual.ps1) | 指定 `-Executable`，从布置的场景检查瞄准、切换、遮挡、暂停与失焦恢复。用 `-Fps` 与 `-Rendered` 切换条件 |
| [VerifyInterface.ps1](../Scripts/VerifyInterface.ps1) | 指定 `-Executable`。连续两次启动检查键位交换、手柄、缩放、音量、设置保存与重置、窗口超时回退和右摇杆转向。渲染时还在实际菜单控件上分派指针事件，检查画幅偏移、职业按钮与音量微调。添加 `-Rendered -Width 1280 -Height 720` 采图，实物显示器切换需单独观察 |
| [VerifySwordDash.ps1](../Scripts/VerifySwordDash.ps1) | `-ReportName Validation/Run001/Dash`。对照地面和空中冲刺距离、碰撞与体力。不同帧率各用独立用户目录 |
| [VerifyRecovery.ps1](../Scripts/VerifyRecovery.ps1) | 同一职业顺序启动六次，比较每次退出前与继续后的快照哈希，覆盖战斗回退、交易、换区、重试、结算与档位隔离。清敌和移动包含注入 |
| [VerifyExpeditionAudio.ps1](../Scripts/VerifyExpeditionAudio.ps1) | 在游戏内录制分组混音，使用 [检查脚本](../Scripts/CheckExpeditionAudio.py) 复核电平、切换、左右定位、四种地面接触声、十八种武器形态、预警避让、静音与削波。未观察耳机或音箱上的听辨 |
| [VerifyPressure.ps1](../Scripts/VerifyPressure.ps1) | 单独运行普通、精英、终局和极限场景。`-Capture` 保存图像，`-Report` 接受简单目录名。用 `-LowQuality`、`-Palette 1`、`-Palette 2 -LowFlash` 对照画质与辅助，核对实际设置、帧时间、有效对象、危险节奏和材质回退 |
| [VerifyWindows.ps1](../Scripts/VerifyWindows.ps1) | 对照构建报告与随包清单逐文件校验，未列出的文件、缺失、重复或哈希变化均报告失败。保留原包的流程见[开发指南](development.md#本地替换与完整性) |
| [VerifyBuildMatrix.ps1](../Scripts/VerifyBuildMatrix.ps1) | 路线和构筑组合回归 |
| [VerifyBalanceMatrix.ps1](../Scripts/VerifyBalanceMatrix.ps1) | 平衡与压力样本，不能作为真人难度评分 |

示例中的结果目录是本次运行的独立名称，重跑时换一个名称，避免覆盖失败证据：

```powershell
.\Scripts\VerifyJourney.ps1 -LaunchEntry -Report Validation/Run001/Journey
.\Scripts\VerifyJourney.ps1 -Gunner -ReturnAfterGuardian -Report Validation/Run001/Journey
.\Scripts\VerifyCampaign.ps1 -Suite Input -FullInput -MenuKeys -Seed 441 -Report Validation/Run001/Combat
.\Scripts\VerifyCampaign.ps1 -Suite Input -JourneyInput -Detour -Fps 60 -Seed 441 -Report Validation/Run001/Keyboard
.\Scripts\VerifyCampaign.ps1 -Suite Input -PadInput -Gunner -Detour -Fps 60 -Seed 441 -Report Validation/Run001/Pad
```

上述专项使用支持测试参数的 Development 版本。执行候选包时，显式将 `-Executable` 指向候选目录内 `UE5_RogueliteDemo/Binaries/Win64/UE5_RogueliteDemo.exe`。默认无渲染的输入回归用于核对逻辑。渲染采图另跑，硬件性能采样独占游戏进程。

种子 441 的 `-JourneyInput` 或 `-PadInput` 可加 `-BranchInput`。它会在首区从第二间主路房实走精英支路，领取记录员的 20 金、在驿站购物，再往返检查奖励、余额和已售罄状态。脚本检查 `BRANCH_INPUT COMPLETE`、战役 13 箱与最终回营。与 `-Detour` 合用时，还会走首条支线，总计 14 箱。

- `-WeaponInput` 让同一职业的三个武器家族分别完成实战命中。检查每个家族的输入、接收、命中、伤害和切回起手武器。
- 加 `-WeaponTactics` 要求在轮换试射之后，两个副武器家族分别在至少两个房间命中八次以上，并记录短刃抓收招、长刀追移动目标，或冲锋枪近距离四连中、步枪远距离手瞄命中的实战样例。
- `-Gunner -PrecisionInput` 在枪手完整操作流程中额外要求手动瞄准爆头、主动开始并完成强化换弹。可与前两项合用。比较 `EXPEDITION_COMBAT_FINAL` 和 `JOURNEY_INPUT ROUTE`，核对结局前与冷读记录的机会和使用次数。
- `VerifyPressure.ps1 -Scene normal,elite -Warmup 5 -Seconds 16` 使用原敌人生命。若提前清场，样本失败。需要持续负载时在独立目录加 `-SustainRoster -Seconds 90`，逐帧核对开场阵容并补足敌人生命，日志为 `sustained-room`，仅用于持续渲染和调度。两者及终局采样都有脚本补足玩家生命。单列 `-Scene final` 检查机枢第一阶段，解楔后体验另跑完整输入。
- `VerifyPressure.ps1 -Scene stress` 保留原来的近身发射样本。另开目录加 `-Crossfire` 复测对向弹道，检查全部八枚控制弹同帧产生有效位移。两者分别记录位移次数、终止次数、总距离和特效复用。位移发生在世界空间，镜头可见性仍需看图。对比优化前后要保持场景、时长、引擎设置、硬件与负载条件一致。

做战术对照时，保留同一职业、种子、设备、帧率、分支和画面设置。先跑 `-Suite Input -JourneyInput -WeaponInput -Seed 441 -Detour -Fps 60`，再用同一程序加 `-WeaponTactics` 启动。两次各用新档，第一轮包含三家族试射。用 [CompareWeapons.py](../Scripts/CompareWeapons.py) 的 `compare` 命令依次传入两份 JSON 报告和新输出路径。脚本核对程序哈希、日志、路线、进阶、三楔和终局，并列出每间房战术轮减对照轮的时间、受伤、直接伤害、技能、次级伤害、换弹与打断等差值。单次自动对照无法代表玩家收益或平衡性。

`-Suite Campaign -TerrainAudit` 单独运行。按三个地区检查 24 间普通布局、6 间精英布局、3 个守卫场地。逐个走查 660 个地面出生点、13 条桥面通路、门口第一波、掩体和坡面。加 `-Rendered` 取得 33 张肩后视角图。此专项会注入房间状态，主线领奖和最终胜利另用 `-RegionAudit`。

普通 `-FullInput` 直接进入战役并自动控制转镜。`-JourneyInput` 从新档设置页开始，以输入事件走菜单、练习场、战役和片尾，`-PadInput` 改用模拟手柄按键和摇杆。两者都需复核完整日志中的开场、各区、锁楔、片尾、回营和正常退出。测试驱动可读取世界和目标位置，无法代替真人寻找路线、操作实体设备或主观评价。

MCP 验证前必须确认监听者是当前工程的编辑器，再握手、枚举工具和读取资产。连接失败、端口冲突或插件缺失是环境限制，不能据此宣称资产不存在，也不应为文档任务重启编辑器。

在 `VerifyCampaign.ps1` 中增加 `-Suite Weapons -Rendered -WeaponPortraits` 检查十八种武器的实装侧影。`-Suite Campaign -RegionAudit -Rendered -StoryFrames` 采集三地的入口、驿站、主路第三间和地图。核对场景可见性、信封与文字、发现时机和重复收录。`VerifyJourney.ps1 -Ending -Rendered` 还应检查跨职业试用后取消出发、恢复原配置及回营读信。截图需另行查看，存在文件不代表画面可读。

发行包请在独立玩家目录上验证解压后的 `CubeSurvivors.exe`、根目录启动脚本和实际操作，记录可见画面和存档位置。Development 的 `-LaunchEntry` 不能替代发行版操作。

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
