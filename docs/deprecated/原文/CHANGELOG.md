## 2026-11-10 — 剑刃方向与等距闪避修复

- 横扫有效阶段按实际剑模型轴向构造姿态，刃口沿扫动切线，保留完整起手与收剑。
- 两职业闪避统一为水平 300 cm / 0.20 s，保留跳跃重力和碰撞，结束清理高速余速。
- 30 / 60 / 120 FPS、最终包实渲与原有手动战斗/房间边界回归共 7 次通过运行、564 条通过断言；详情见 [修复报告](Docs/Sword_Dash_Fix_2026-11-10.md)。

## 2026-11-10 — v2 首版已交付

- 两职业改为左键单点攻击，右键按住手动瞄准、松开最近有效敌人辅助；保留相机相对移动、挥剑闭环与输入清理。
- 正常开始改为 7–9 房随机地牢：战斗房升门封锁、有限敌人、清场开门和一次奖励，三主路房后挑战守卫，支线及回访保留状态。
- 加入中文房间进度、手瞄提示及 Tab 实时地图；更新主菜单和中文操作说明。
- 修正薄墙伸枪口、数字键重置职业/HP、深坠落敌人误计杀及封门完成提示。
- 最终独立包 26 个运行零失败：Manual 32、Faults 72、20 / 20 结构种子且 20 不同签名/0 随机回退；3 个正常种子覆盖两职业，加连续两局与强制回退，共完成 5 局。
- [最终报告](Docs/Manual_Rooms_Report_2026-11-10.md)、[测试汇总](Docs/ManualRooms-TestSummary-20261110.json)、[SHA256 清单](Docs/ManualRooms-ReleaseManifest-20261110.json)、[3:00.88 无音频实机录像](Media/Manual-Rooms-Playthrough-20261110.mp4)。录像为自动化真实输入，当前仍是单层原型。

---

**以下保留历史变更原文，旧自动攻击、右键锁定和击杀祭坛规则已由 v2 覆盖。**
# Changelog

## 0.1.0 — project foundation

- Copied the UE 5.8 Third Person C++ template into this workspace and renamed its project descriptor.
- Added the original design plan, execution checklist and asset registry under `Docs/Reference/`.
- Added the native roguelite gameplay slice and setup scripts; see `Docs/Implementation_Log.md` for the latest state.

## 0.2.0 — playable-slice content

- Imported Quaternius's CC0 sword and automatic rifle meshes and retained both original packs and license records.
- Added UE editor import/map generation automation and an ASCII-path build script for this Windows workspace.
- Added an always-cook rule so runtime-loaded weapon meshes ship in the standalone build.
- Added altar kill-progress prompts before the guard can be awakened.
- Built and archived the Win64 Development demo under `Build/WindowsDemo/`.

## 0.2.1 — input mapping repair

- Moved keyboard, mouse, jump, dash and gamepad mappings into UE's actual `DefaultInput.ini`.
- Rebuilt the standalone Windows demo with the corrected input config.

## 0.2.2 — immediate controls and paced enemy waves

- Start the run automatically and bind movement, camera, jump and dash directly to input keys.
- Keep starting role selection available for the first eight seconds.
- Spawn 1–2 enemies on the starting platform; wait for the group to be defeated and then pause before the next wave.
- Enable enemy AI possession so enemies can chase the player and attack at close range.

