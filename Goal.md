# v8 实施目标 · 敌人进攻与三层成长

在 D 盘主工程交付可玩的普通难度。两职业都能从首房打到第三层，敌人及时接敌和出手，玩家看清预警后可以躲过。唯一实施依据是 [v8 开发任务书](Docs/UE5_开发任务书_v8_敌人进攻与成长平衡.md)。

2026-11-21 已发布 Windows 版 11。第 11 版专项复验覆盖 18 间首层普通房，全部满足等待门槛。第 10 版记录了 701 两职业和 441 横扫剑士三次三层通关，共 90 波。[正式试玩入口](LaunchDemo.cmd) · [完整验收](Docs/v8_敌人进攻与成长验收.md) · [11 版逐房实测](Saved/BalanceV8/Fairness11/Rooms-07-10-11.csv) · [10 版长程记录](Saved/BalanceV8/FinalRuns10/Metrics.csv)

## 进度和验收条件

- [x] 确认主工程、协作约定、v7 起点和任务书。主工程 Git 尚无提交，原有源文件视作用户工作保留。
- [x] 取得当前 D 盘编辑器 MCP 握手，读回地图、12 行路线数据与 6 个飞敌网格。两项 v7 编辑器测试通过。[连接与资产实测](Saved/BalanceV8/Before/MCP-Editor.json)
- [x] 保存 v7 原包与指纹。在同一可执行文件上对照旧行为、A 行为和 B 公开参照版，运行 54 次首房和 18 次首层三房，保留失败样本。[首房](Saved/BalanceV8/Paired04/Metrics.csv) · [首层](Saved/BalanceV8/FirstFloor04/Metrics.csv)
- [x] 完成近战接敌、可见射线、前摇与恢复、飞敌低位窗口、房间预算和错峰。就绪起手三档最差 P95 为 0.0335 秒，遮挡专项通过，07 首层样本预算超额 0、最短独立释放间隔 0.200 秒。[单敌](Saved/BalanceV8/FoeFinal04/Summary.json) · [整房](Saved/BalanceV8/Pressure07/敌人进攻逐房逐波复核.md)
- [x] B 使用 6 HP/5 盾，末次受击第 4 秒首回 1 盾，受击保护 0.50 秒。37/56/93 HP、分层伤害、成长与盾边界已实测。[编辑器参数及边界测试](Saved/BalanceV8/Editor06/MCP-Editor.json) · [Windows 专项](Saved/BalanceV8/FoeFinal04/Summary.json)
- [x] 构建编辑器及 Windows 游戏，验证自动化、房间、四路线、支线、飞敌末波与死亡重开。正式包 10 在同一 701 种子上，两职业都以正常游戏速度通关三层、击杀 217 个敌人、领取 12 箱。各候选的其它通关、阵亡和超时均保留。[最终包三层记录](Saved/BalanceV8/FinalRuns10) · [六武器、四构筑和重开](Saved/BalanceV8/Regression04)
- [x] 更新 D 盘试玩入口，核对发布目录七项文件的 SHA-256。直接从 `LaunchDemo.cmd` 用菜单按键分别选择剑士和枪手，默认 B，两场各击杀 21 敌、领取首箱，进程退出码均为 0。[发布清单](Saved/BalanceV8/PublishedHashes.json) · [剑士](Saved/BalanceV8/LaunchEntryFinal10/Result-Sword.json) · [枪手](Saved/BalanceV8/LaunchEntryFinal10/Result-Gunner.json)
- [x] 第 10 版 B 进行了 6 场同种子、双职业、60 FPS 首层复测。后续普通房的空档与等待目标 12/12 达成，524 次起手无预算超额。[10 版压力数据](Saved/BalanceV8/FinalPressure10/首层压力复核.md)
- [x] 第 11 版按同一逐房口径复测 441、701、812、两职业、60 FPS。18/18 间合法申请等待 P95 ≤1 秒，最差 0.883 秒，单次最长 1.217 秒（门槛 2 秒）。518 次起手无超预算，424 次实际释放的最短独立间隔为 0.200 秒。原 10 版的 1.067 秒仍计入原结果。701 枪手 30/60/120 FPS 独立首房全部达标；30 FPS 教学波保留一次 1.567 秒真实等待，该房 P95 为 0.367 秒。[三版同口径对照](Saved/BalanceV8/Fairness11/Summary-07-10-11.json) · [实际交接事件](Saved/BalanceV8/Fairness11/HandoffPairs.csv)
- [ ] 真人试玩各职业并评分。实际 0/3 人，无“积极性”和“预警公平性”的真人中位数。已有渲染与脚本记录可供回看。[最终版实机片段](Media/V8/剑士首层实机.mp4)

## 证据记录

- v7 主工程发布包游戏二进制 SHA-256 为 `CAA0AA668A4CF360E12DE32E847CAF18E04D328FEDAB011C1775F4C387016E3B`。立项任务书 SHA-256 为 `8E2569E651C1E75707C86EE3BAFEABA1921B9FB217FD7E54B507DC512682FC83`。实施后在原任务书开头加了验收入口，便于从同一份任务书查阅结果。
- 既有首房与三层基线见 [v7 验收](Docs/v7_区域与空中敌人验收.md)。新运行证据放在 `Saved/BalanceV8`。
- 系统 TCP 保留区间 7953–8052 包含默认端口 8000，本次使用编辑器进程参数在 127.0.0.1:18330 建立本地 MCP 连接。
- v7 原包在三个种子、两职业、30/60/120 FPS 共 18 个首房输入用例中全部通关，18 次均无生命损失。[原包对照数据](Saved/BalanceV8/V7Original/Input/Metrics.csv)
- 已实现两步配置、房间错峰与分批增援、玩家和敌人分层数值、独立受击保护及回盾。已构建首轮编辑器候选，用 MCP 执行了包括血盾与成长在内的三项测试。[编辑器编译](Saved/BalanceV8/EditorBuild-01.log) · [运行结果](Saved/BalanceV8/Editor01/MCP-Editor.json)
- 首轮编辑器游戏模式专项 100 项通过。600 cm 普通近战从接敌到起手 1.267 秒；小刀三次各在两个低位窗口内以 19 刺击败 93 HP 悬翼射手；首层单射手第 3 发扣生命、第 6 发致死，期间被动回盾 0。[真实场景日志](Saved/BalanceV8/EditorTrial01/Enemies-441-Sword-Headless-60fps-v8B-Balance.log)
- 首轮 Windows 候选在 30/60/120 FPS 各通过 100 项专项与 44 项原敌人回归，共 432 项断言。第二轮又以已就绪的飞敌为起点测量 90 次合法接敌，60 FPS 的地面与飞敌 P95 均为 0.0167 秒。[三档帧率](Saved/BalanceV8/FoeCandidate01) · [就绪后起手](Saved/BalanceV8/FoeCandidate02)
- 第一轮原有输入策略在 441 两条剑士路线的首房阵亡；701 精准与游击各击败 217 敌、开启 12 箱并三层通关。枪手的 701 首房第三波仍出现 6.77 秒才有首个威胁，已针对阵位距离调整并安排复测。[完整原样样本](Saved/BalanceV8/Routes01)
- 第二轮已用真实关卡重载验证死亡后以同一职业重开，回到第一层、零击杀、满血盾，新的首击生效。[重开日志](Saved/BalanceV8/Restart02/Input-441-Sword-Headless-60fps-v8B-Restart.json)
- 04 的横扫、连刺（含支线）、精准与 06 的游击均以正常速度完成三层。07 的首层后续普通房 24/24 的长空档占比为 0%。少数房间的等待 P95 超过 1 秒，最慢一次 1.267 秒；保留飞敌已经承诺的预警和错峰约束。真人读招评分为 0 人。[实机验收报告](Docs/v8_敌人进攻与成长验收.md)
- 候选 04 已完整构建和烹饪。游戏进程 SHA-256 为 `3CCC2602D8B3A400594392E02B301E1638A06A8E7E99876D2DB0938C08C9DCF9`。MCP 在当时的主工程模块通过 5 项原生测试。[04 打包记录](Saved/BalanceV8/Candidate04-UAT.log) · [04 指纹](Saved/BalanceV8/Candidate04-hashes.json) · [04 编辑器结果](Saved/BalanceV8/Editor04/MCP-Editor.json)
- 第 10 版游戏进程 SHA-256 为 `738DA133BBFA6A1F4E8CB8837E62F189E082F5AB1F9C1B9D22254E9C21C86461`，当时主工程编辑器模块为 `B07EBAED51FD0E6181F53D0A5C574BB5068F4A654A12B6553C45DC2A0E288EE3`。MCP 读回地图、路线数据、飞敌网格，原生测试 5/5 通过。[10 打包记录](Saved/BalanceV8/Candidate10-UAT.log) · [10 编辑器结果](Saved/BalanceV8/Editor10/MCP-Editor.json)
- 当前第 11 版游戏进程 SHA-256 为 `6257B9A87770CF46ED65E6D5862CADCAACD2BFEFC4499ACB526F2E8C3CB8AD7F`。已核对正式目录七项文件。直接从项目根目录的启动入口选择枪手，默认 B 实跑 701 首房，21 杀、开箱、退出码 0。最终主工程 MCP 6/6，通过包含五种情形的交接专项。[11 正式入口](Saved/BalanceV8/Fairness11/PublishedEntry/Result-Gunner.json) · [11 编辑器](Saved/BalanceV8/Fairness11/FinalMCP/MCP-Editor.json) · [11 构建和指纹](Saved/BalanceV8/Fairness11/Release.json)
