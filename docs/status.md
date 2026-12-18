# 项目状态

> 自动生成。更新 [能力证据](project-state.json) 或活跃任务后运行 `python Scripts/Docs.py status`。

## 能力与证据

源码复核只确认实现入口。编译、原生测试、注入流程、输入回归和真人试玩分别记录，结论仅适用于列出的环境与范围。见[验证指南](verification.md)。

| 能力 | 源码复核 | 验证结果 |
| --- | --- | --- |
| [营地、引导与返回](../openspec/specs/journey/spec.md) | 已核对实现入口 | 注入流程待复验（深层、挑战与旧偏好迁移，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；注入流程待复验（两职业跨进程恢复，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；注入流程待复验（三楔、结局与档案，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；注入流程待复验（沿途手记与地图，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；注入流程待复验（新档、首区、失败和回营，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；编译待复验（UE 编辑器模块，Win64 / 5.8.3-58210709 / Development Editor / BLACKHOLE）；原生测试待复验（引导与存档，Win64 / 5.8.3-58210709 / Development Editor / BLACKHOLE）；输入回归、真人试玩待验证 |
| [玩家战斗与生存](../openspec/specs/player-combat/spec.md) | 已核对实现入口 | 输入回归待复验（剑士三地区、支路与终局，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；输入回归待复验（枪手三地区、支路与终局，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；注入流程待复验（地面与空中冲刺，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；输入回归待复验（枪手手柄从首次设置到片尾，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；注入流程待复验（瞄准、暂停和掩体，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；输入回归待复验（剑士键鼠从首次设置到片尾，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；编译待复验（UE 编辑器模块，Win64 / 5.8.3-58210709 / Development Editor / BLACKHOLE）；原生测试待复验（战斗能力与武器，Win64 / 5.8.3-58210709 / Development Editor / BLACKHOLE）；真人试玩待验证 |
| [地牢与三地区](../openspec/specs/dungeon/spec.md) | 已核对实现入口 | 编译待复验（UE 编辑器模块，Win64 / 5.8.3-58210709 / Development Editor / BLACKHOLE）；原生测试待复验（地牢规则与净空，Win64 / 5.8.3-58210709 / Development Editor / BLACKHOLE）；注入流程待复验（战斗房地形与第一波，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；注入流程待复验（布局、战役、事件与驿站，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；输入回归、真人试玩待验证 |
| [敌人与遭遇](../openspec/specs/enemy-encounters/spec.md) | 已核对实现入口 | 注入流程待复验（演练场全图鉴，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；注入流程待复验（极限场景威胁调度，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；编译待复验（UE 编辑器模块，Win64 / 5.8.3-58210709 / Development Editor / BLACKHOLE）；原生测试待复验（战斗规则与信号辨识，Win64 / 5.8.3-58210709 / Development Editor / BLACKHOLE）；注入流程待复验（敌人和熔炉飞行专项，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；输入回归、真人试玩待验证 |
| [奖励与构筑](../openspec/specs/rewards-builds/spec.md) | 已核对实现入口 | 编译待复验（UE 编辑器模块，Win64 / 5.8.3-58210709 / Development Editor / BLACKHOLE）；原生测试待复验（路线与奖励配置，Win64 / 5.8.3-58210709 / Development Editor / BLACKHOLE）；注入流程待复验（武器与路线奖励，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；输入回归、真人试玩待验证 |
| [界面与音画反馈](../openspec/specs/interface-feedback/spec.md) | 已核对实现入口 | 注入流程待复验（四场景遥测与预警采集，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；注入流程待复验（片尾与撤离画面，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；输入回归待复验（无渲染显示超时，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；输入回归待复验（设置与输入切换，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；注入流程待复验（设置、重绑和画面回退，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；注入流程待复验（游戏混音总线，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；注入流程待复验（极限场景帧时间，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；注入流程待复验（普通与精英持续采样，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；注入流程待复验（界轴第一阶段帧时间，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；注入流程待复验（普通与精英短时采样，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；编译待复验（UE 编辑器模块，Win64 / 5.8.3-58210709 / Development Editor / BLACKHOLE）；原生测试、真人试玩待验证 |
| [构建与交付](../openspec/specs/delivery-verification/spec.md) | 已核对实现入口 | 编译通过（UE 编辑器模块，Win64 / 5.8.3-58210709 / Development Editor / BLACKHOLE）；编译通过（Windows 运行包与清单，Win64 / 5.8.3-58210709 / Development / BLACKHOLE）；原生测试、注入流程、输入回归、真人试玩待验证 |

## 活跃工作

- [deliver-cube-survivors](../openspec/changes/deliver-cube-survivors/tasks.md) · 进行中，任务 16/20
- [verify-playable-baseline](../openspec/changes/verify-playable-baseline/tasks.md) · 进行中，任务 5/7
