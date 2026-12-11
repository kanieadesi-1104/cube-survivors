# 菜单与近战更新验收 — 2026-11-08

主工程：`D:\UE5Projects\UE5_RogueliteDemo`。引擎：UE 5.8.3。最终独立包：Win64 Development。双击根目录 `LaunchDemo.cmd`，或 `Build/WindowsDemo/UE5_RogueliteDemo.exe`。

本次交付完成主菜单、暂停/设置流程、闭合的横扫挥剑、WASD 朝向与鼠标镜头分离，以及侧后方自动近战。当前仍是方块角色原型，挥剑由实际武器网格和握点的程序动画驱动；战斗 HUD 保留英文。

## 逐项结果

| 用户要求 | 实现与直接证据 |
|---|---|
| 主菜单及暂停菜单 | 正常启动停在中文主菜单，不启动对局或刷怪；支持角色选择、开始、设置、退出。Esc 打开继续/设置/返回主菜单；设置返回来源菜单。返回主菜单重载关卡，清空旧对局。最终包 Experience 检查与下述真实 UI 点击均通过。 |
| 完整横扫循环 | 实际剑网格完成持剑、蓄力、水平横扫、收剑、精确恢复待机姿势。侧面、背面各连续观察 3 次闭合循环；同一目标每次横扫只命中一次，伤害只发生于有效横扫段。暂停冻结姿态、相位、伤害和对局时钟，恢复后继续；死亡取消并复位。 |
| 镜头与朝向分开 | 真实 PlayerInput MouseX 输入改变镜头，静止角色朝向保持不变。相同输入在灵敏度 0.5/1.5 下镜头分别旋转 17.5°/52.5°，角色角度为 0°。W/D/S/A 分别移动并使角色转向实际移动方向，移动不会转动镜头。 |
| 侧后方自动攻击 | 隔离场景中，背后和侧面的敌人都连续受击，不要求先转人物或镜头；边向前移动边自动侧击仍可命中。武器握点和出剑方向独立于角色朝向。墙体和高度差遮挡保留。 |
| 暂不改变远程机制 | `RifleShot` 与修改前保存的源文件逐字符一致（1879 字符）。枪械挂点和原有枪手攻击朝向逻辑保留。最终包 Combat 检查包含原枪击、穿透、弹射及遮挡，全部通过。菜单和公共输入门控适用于两职业。 |

设置包括鼠标灵敏度、反转垂直视角、无边框全屏和恢复默认控制设置。控制设置立即保存，已验证返回主菜单重载后保留。启动器不再强制窗口模式，以允许保存的显示偏好生效。交付前实际点击恢复默认控制设置，并切回窗口模式。

## 最终版本证据

以下测试均直接运行 2026-11-08 最后打包的 exe；不是沿用 11 月 7 日的结果。

| 验证 | 结果 | 文件（相对工程根目录） |
|---|---|---|
| UE Editor C++ 构建 | Succeeded | `Saved/Logs/Build-Experience-5.log` |
| 最终 Win64 构建、Cook、Stage、Archive | BUILD SUCCESSFUL，ExitCode=0 | `Saved/Logs/Package-MenuMelee-Final-UAT.log` |
| Experience 功能回归 | 52 PASS，COMPLETE failures=0 | `Saved/MenuMelee-Final-Experience/Seed-1.log` |
| Combat 回归 | 22 PASS，COMPLETE failures=0 | `Saved/MenuMelee-Final-Combat/Seed-1.log` |
| 两职业实际输入回归 | 2/2 种子通过，无超时 | `Saved/MenuMelee-Final-Input/Results.csv` |
| 最终包实际渲染 Experience | 52 PASS，COMPLETE failures=0，225 帧 | `Saved/Logs/MenuMelee-Final-Capture.log` |
| 最终包真实鼠标点击与 Esc | 完整菜单往返，正常退出 | `Saved/Logs/MenuMelee-Final-Manual.log` |

真实 UI 检查从外层启动 exe 正常开机，依次点击主菜单设置、恢复默认控制、关闭无边框全屏、返回、开始游戏；Esc 暂停后点击设置，Esc 回原暂停页，点击继续，再次暂停并点击返回主菜单，最后点击退出。观察到中文正常显示，2560×1440 无边框与 1280×720 窗口切换生效；继续时对局保留，主菜单重新出现，退出后无残留游戏进程。

Experience 的侧后方攻击使用静止、耐久较高的测试目标，以观察完整循环；输入通过 PlayerInput 链路进入。自动测试的菜单往返主要调用菜单 API，真实按钮交互由上述独立包 UI 操作补充。Combat 与输入回归另行覆盖普通敌人追击、真实扣血、击杀销毁和同时不超过两只怪的波次行为。测试 Actor 只在显式验证参数下创建。

转身跨过 ±180° 的蓄力/收剑边界，使用连续累积角度避免武器突然翻转。最终包 60 Hz 检查分别取得 40/12 个世界姿态样本，跨界且发生真实 W 移动，最终武器和握点精确回到起始相对姿态。低频录屏用于查看动作，连续性数值判断以此 60 Hz 检查与代码审查为主。

## 录像与复现

`Media/Menu-Melee-Update-20261108.mp4` 是最终独立包的实际渲染验证录像，1280×720，225 帧，覆盖约 24.62 秒。它是测试场景录像，包含镜头输入、菜单往返、侧后方挥剑、运动中挥剑和归位。独立包不输出截图追踪时间日志，因此编码采用原始 PNG 的写入时间保持录制节奏；完整解码检查成功。原始帧在 `Saved/MenuMelee-Final-Capture`。菜单截图为 `Media/Menu-Main-20261108.png`、`Media/Menu-Settings-20261108.png`、`Media/Menu-Pause-20261108.png`。

在工程根目录 PowerShell 运行：

```powershell
.\Scripts\VerifyDemo.ps1 -Suite Experience -Seeds 1 -Parallel 1 -ReportName Experience-Recheck
.\Scripts\VerifyDemo.ps1 -Suite Combat -Seeds 1 -Parallel 1 -ReportName Combat-Recheck
.\Scripts\VerifyDemo.ps1 -Suite Mixed -Seeds 2 -GameplaySeeds 2 -Parallel 1 -ReportName Input-Recheck
```

这些命令使用无渲染验证模式。观看实际游戏请运行 `LaunchDemo.cmd`。本次没有重跑历史 100 种子导航、两职业整局或性能测试；那些结果仍属于 11 月 7 日报告，不能视为此次构建的新测量。

源文件、Editor DLL、游戏 exe、Cook 内容和录像的 SHA-256 记录在 `Docs/MenuMelee-BuildManifest-20261108.json`。早期失败日志保留用于追溯；本报告只引用以上最终通过的日志。
