# 2026-11-07 可玩性修复与验证

主工程：`D:\UE5Projects\UE5_RogueliteDemo`。
独立游戏：`Build\WindowsDemo\UE5_RogueliteDemo.exe`。
UE 5.8.3 的 Editor 模块和 Win64 Development 包均已重新构建。

## 本次修复

1. 用 Enhanced Input 映射键盘/鼠标/手柄移动，移除把键盘数字键作为模拟轴绑定导致的 UE 断言。
2. 升级选择和 Esc 可以在暂停中执行；合并重复的 1/2 绑定，避免升级暂停后无法恢复。
3. 每组 1–2 只怪，清空后等待 3 秒；死亡立即销毁，不继续累计生成。25 杀后停止普通波次。
4. 接入动态导航和可达生成点；AI 绕障追击，停步距离保持在近战范围内。
5. 小怪攻击有 0.4 秒前摇，结算时检查距离、高差和遮挡；Boss 范围预警期间停步，预警中心固定。
6. 坡桥端点按方形平台实际边界计算，消除斜向高台入口的大台阶；调整初始镜头及文字可读性。
7. D 盘工程的编辑器 DLL 同步更新。C 盘目录保留旧备份，增加 `PROJECT_MOVED.txt` 指向主工程。

## 已获得的证据

| 范围 | 结果 | 证据 |
|---|---|---|
| Editor 构建 | 成功 | `Saved/Logs/BuildEditor-Latest.log` |
| Windows 打包 | 成功，UAT exit 0 | `Saved/Logs/PackageMVP-Latest.log` |
| 100 个真实运行世界的导航连通 | 100/100 通过 | `Docs/Navigation-100-Seeds.csv`、`Saved/Verification/Seed-1.log` 至 `Seed-100.log` |
| 最终包双职业运行回归 | 20/20 通过，剑士/枪手各 10 次 | `Docs/Runtime-20-Seeds.csv`、`Saved/Verification-Final/Seed-1.log` 至 `Seed-20.log` |
| 实窗升级选择 | 连续两次选择成功，恢复战斗 | 本次 computer-use 窗口观察 |
| 武器原始包 SHA-256 | 与素材清单一致 | `THIRD_PARTY_ASSETS.md` |

最终包的每次回归均检查：导航到所有房间交互入口、敌人实际扣玩家 HP、W/A 位移、Space 跳跃、Shift 空中冲刺及冷却、升级暂停和 3 键恢复、Esc 暂停/恢复、暂停计时冻结、自动击杀、全测试期间存活敌人峰值不超过 2。20 次均没有检测到输入断言、测试失败或致命错误。

输入验证在引擎真实运行中向 PlayerInput 注入持续按下/释放，经 Enhanced Input 和 CharacterMovement 完成。测量位移期间暂时忽略敌人胶囊阻挡，避免敌人贴身挡路把正确输入误判为失败；战斗检查前恢复碰撞。此验证不等同于人手操作通关。

第一轮导航有 45/100 失败，修复前摘要保留在 `Docs/Verification-Before-Edge-Fix.csv`；第二轮全数通过。此后只调整 AI 停步距离和回归探针，地图几何未改变。最终包重新执行了 20 次双职业回归。

构建与关键源码 SHA-256 记录在 `Docs/RuntimeRepair-BuildManifest.json`，用于区分旧副本和已验证版本。

## 尚未完成的整体验收

两职业完整通关/死亡重开、Boss 第二种招式、升级池与宝箱机制、实际走完整条跨平台路线、全部遮挡边界、性能及录屏仍需继续。详见 `Docs/Acceptance_Status.md`。本报告只确认上述修复和测试范围，不宣布整个原始 MVP 目标已完成。
