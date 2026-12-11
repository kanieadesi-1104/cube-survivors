# 项目协作约定

先读 [项目状态](docs/status.md)，再按任务读取 [项目结构](docs/project.md) 与相关 `openspec/specs/*/spec.md`。文档维护规则见 [OpenSpec 工作流](docs/workflow.md)。不要默认加载 `docs/deprecated/`、`openspec/changes/archive/` 或整套历史日志。

## 事实与进度

- 当前规范只在 `openspec/specs/` 维护；具体变更的计划、设计和任务放在 `openspec/changes/<change>/`。任务勾选不等于游戏验收通过。
- 未立项的产品设计按系统在 `docs/product/` 单一维护；涉及玩法方向时按目录读取相关系统页面。选定具体开发范围后才建立 OpenSpec 变更，不批量把策划转成任务。设计目标与历史陈述不等于当前实现、通过证据或用户开发授权。
- `docs/project-state.json` 保存能力的证据状态，`docs/status.md` 由 `python Scripts/Docs.py status` 生成，禁止手工维护第二份进度表。
- 源码存在、编译通过、自动化通过、真人试玩通过分别记录。缺少对应版本和范围的证据时写“待验证”。不得把旧报告的成功结论提升为本机结果。
- 只更新受影响内容；无事实变化不改日期、不生成日报，不为内部重命名创建规范。原始报告放 `Saved/` 或外部产物存储。
- 已结束的变更同步规范后归档。旧项目材料只保留在 `docs/deprecated/`，不创建重定向、兼容说明或回退副本。

## 环境与 UE

- 以本次实际 checkout 和 `UE5_RogueliteDemo.uproject` 为项目入口。引擎、编译目录、端口、SDK 和运行包均需在当前机器确认；不得照抄历史绝对路径。
- 修改 UE 代码或资产时，主动使用本机可用的 UE C++ foundations 及相关专项 skills，并连接当前项目的 UE MCP。先核对握手、工具和工程，再做相关读取或测试。可玩改动使用 UE 5.8 构建并从 Windows 试玩入口复验；保留用户未保存编辑。
- 纯文档任务的 UE 验证豁免以当次用户授权为准，记录在对应变更中，不自动扩展到未来玩法改动。
- 文档任务遇到协作者环境依赖时记录限制并继续独立工作，不擅自安装 UE、改全局配置、重启编辑器或声称测试通过。未来 UE 任务若必需依赖缺失，应说明实际限制并遵循当次授权。

## OpenSpec

本仓库使用 OpenSpec 2.3.0；`Scripts/OpenSpec.ps1` 提供固定版本入口。官方 skills 位于 `.agents/skills/openspec*`，自定义文档收尾在 `.agents/skills/project-doc-sync/`。项目约束写入 `openspec/config.yaml`，不修改官方 skills。

用户已明确授权实现时，按授权完成计划、实现和收尾，不因模板流程重复索取同一许可。新的范围变化或破坏性操作仍需按实际授权判断。

收尾运行 `python Scripts/Docs.py status`、`python Scripts/Docs.py check` 和 `Scripts/OpenSpec.ps1 validate --all --strict --no-interactive`；这些只验证文档，不代替 UE 测试。
