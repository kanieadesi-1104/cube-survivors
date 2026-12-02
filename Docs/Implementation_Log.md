## 2026-11-10 · 剑刃横扫与地空等距闪避

修正实际剑模型的扫动姿态；新增角色移动组件，在原生碰撞和重力中按模拟时间完成 300 cm / 0.20 s 闪避，并清理结束余速。已更新 D 盘独立包；三档帧率、落地/暂停/撞墙、三个朝向的攻击闭环与原战斗/房门回归通过。见 [修复报告](Sword_Dash_Fix_2026-11-10.md)。

## 2026-11-10 · v2 手动战斗与随机房间首版交付

完成两职业单点攻击、按住右键手瞄与松开最近目标辅助、冷却无队列及 UI/失焦清输入；主流程迁移到 7–9 房随机地牢、实体升降门、有限遭遇、一次清房奖励、三主路房后挑战守卫。Tab 展示探索地图且不暂停；普通菜单移除旧试炼，中文说明已同步。

修复枪口穿过薄墙、开局数字键重置职业/HP、地牢敌人深坠落误计杀、封门提示残留；验证器修复宝箱路径末点、枪手绕墙有效射击及强制回退同模式签名比较。生产代码冻结后重建独立包，26 个最终运行全部通过：Manual 32、Faults 72、20 结构种子（20 不同签名、0 随机回退），3 正常种子覆盖两职业，含连续两局及强制回退共 5 局，每个 Play 均检查回主菜单新开局。

详见 [最终报告](Manual_Rooms_Report_2026-11-10.md)、[测试汇总](ManualRooms-TestSummary-20261110.json) 与 [文件清单](ManualRooms-ReleaseManifest-20261110.json)。[新流程录像](../Media/Manual-Rooms-Playthrough-20261110.mp4) 为 3:00.88、1280×720，自动化真实 PlayerInput 画面、无音轨。普通窗口另完成开始/地图/暂停/设置/回主菜单检查。

---

**以下是保留原文的历史开发记录；旧“当前”状态与玩法不覆盖 2026-11-10 v2。**
# Implementation log

## Menu and melee update — 2026-11-08

Added Chinese main, pause and settings menus with character selection, an explicit Start action, Resume, Settings and Return to Main Menu. Camera sensitivity, invert-Y and borderless fullscreen are functional saved settings; settings Back preserves its originating menu. Combat HUD text remains English.

Swordfighter movement controls normal facing independently of mouse camera rotation. Automatic melee acquisition handles visible targets at the side or rear and animates a complete windup, horizontal active sweep and recovery to the original weapon pose. Damage is synchronized with the active sweep; pause/resume preserves animation progress. Rifle combat retains its existing behavior.

The rendered `Saved/Logs/Experience-Capture-Delivery.log` records 52 passing checks with no failures. `Saved/Logs/Combat-Experience-1.log` records 22 passing legacy combat-boundary checks with no failures. Final package build and verification status belongs in [Menu_Melee_Report_2026-11-08.md](Menu_Melee_Report_2026-11-08.md); the update recording is `Media/Menu-Melee-Update-20261108.mp4`.

Navigation, full-playthrough and performance results below belong to the November 7 build. They are historical evidence and do not establish completion of the new menu or sword requirements.

## Historical delivery — 2026-11-07

The primary project was moved to `D:\UE5Projects\UE5_RogueliteDemo`. Enhanced Input, pause recovery, a normal enemy cap of two, navigation and actual combat were verified for that delivery. Capped random upgrades, chest attack mechanics, two boss attacks and a fallback layout were implemented. See `Delivery_Report_2026-11-07.md` for that build's evidence and `Acceptance_Status.md` for dated acceptance records. Entries below are historical and include superseded implementations.

## Scope interpretation

The attached planning pack is treated as a source of game requirements and acceptance criteria. Its operational language is not a separate instruction hierarchy for this assistant. The user's direct instruction is to build a UE 5.8 minimum viable demo autonomously, without asking the user to resolve routine decisions.

## M0 — project foundation

- Confirmed Unreal Engine 5.8.3 is installed at `D:\UE5\UE_5.8\UE_5.8` and Visual Studio C++ tools are available.
- Copied the UE 5.8 third-person C++ template into the workspace and preserved the supplied planning plan, checklist and asset registry in `Docs/Reference/`.
- Downloaded the sword and rifle packs from Quaternius's official itch.io pages after the planning-pack Google Drive links returned quota errors. Both source packs are CC0; the rifle ZIP includes its license file. Original ZIPs and SHA-256 hashes are retained in `Content/ThirdParty/Quaternius/OriginalPacks/` and `THIRD_PARTY_ASSETS.md`.
- Extracted `Sword_Big.fbx` and `AssaultRifle_1.fbx` to `SourceAssets/ThirdParty/Quaternius/` for repeatable editor imports.

## M1–M5 — first gameplay slice

The native gameplay slice implements role selection, movement and dash, visible target locking, automatic line-of-sight attacks, enemy pursuit and variants, XP/gold drops, level-up choices, priced chests, seed-driven raised modules, a 25-kill altar, boss and run results. A Python editor script imports the real weapon FBXs and creates the arena map and tint material. Because weapon models are loaded through string paths in C++, `/Game/ThirdParty/Quaternius` is listed under `DirectoriesToAlwaysCook`; the final Cook reference set contains the sword, rifle and their imported materials. UE 5.8.3 compiled both Editor and Game targets and successfully cooked, staged, and archived a Win64 Development package in `Build/WindowsDemo/` (48 files; approximately 0.96 GB). C++ warnings are from UE's deprecated `APawn::GetMovementBase` override in the template's `Character` class; MSVC 14.51 also reports that it is newer than UE's preferred 14.50 toolchain.

### Input repair — 2026-10-27

- After the corrected input config still failed to make the game playable, movement, camera, jump and dash were bound directly to keys on the pawn, bypassing project axis/action mapping setup. The pawn and controller now both ensure the run starts automatically as the sword fighter; `1` or `2` can select a role in the first eight seconds.
- Enemy AI now owns an `AAIController`, and the first wave spawns 1–2 enemies within the central platform. Further waves wait until the current group is cleared and then pause for three seconds before spawning.
- Rebuilt and repackaged after these changes; a full playthrough with keyboard input is still to be confirmed.

## Runtime repair — 2026-11-07

The primary project is now D:\UE5Projects\UE5_RogueliteDemo. Live window inspection reproduced the upgrade pause deadlock. Upgrade keys and Escape now execute while paused, and duplicate role/upgrade key bindings were merged. The packaged log also exposed the invalid digital-key BindAxisKey assertions; pawn movement was replaced with a runtime Enhanced Input mapping context. A real game-world integration probe confirmed W displacement, A movement, jump, air dash, upgrade resume, pause/resume and frozen paused time at seed 1234.

Dynamic Recast navigation, reachable spawn points and MoveToActor now replace straight-line pursuit. Small enemy attacks have a 0.4-second telegraph and recheck obstruction/height/range. Boss telegraphs stop movement and stay at their displayed origin. Navigation validation found raised-platform entrance lips; bridges now meet the platform edges with overlap. Seed 1234 validates paths to all room approaches. The expanded seed run is recorded under Saved/Verification; consult its actual results and Docs/Acceptance_Status.md for remaining requirements.

## Known gaps (initial delivery; current status in Acceptance_Status.md)

- This remains an MVP blockout: one zone, primitive environment art, and no production character animation, audio, permanent progression, or three-zone campaign.
- A PIE end-to-end playthrough and performance pass have not been recorded. Opening the editor triggered a Windows Firewall permission prompt; it was left for the user to handle, so no editor interaction or PIE run was performed.

