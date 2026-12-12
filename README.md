# 方块幸存者 · Cube Survivors

UE 5.8 第三人称单机地牢项目。当前代码包含剑士与枪手、回响营地、按动作完成的引导、三地区房间战斗、武器路线和回营地流程。

[项目状态](docs/status.md) 按环境和范围列出已记录的验证结果。其他机器的成功记录不能证明当前运行包通过验收。

| 需要了解什么 | 唯一入口 |
| --- | --- |
| 现在做到哪里，哪些内容待验证 | [项目状态](docs/status.md) |
| 成品目标、系统设计和未立项内容 | [产品设计](docs/product/README.md) |
| 如何启动、操作和完成一局 | [试玩指南](docs/play.md) |
| 代码结构与配置源 | [项目结构](docs/project.md) |
| 在自己的机器上开发 | [开发环境与构建](docs/development.md) |
| 怎样验证，结果意味着什么 | [验证指南](docs/verification.md) |
| 资产来源与生成流程 | [资产说明](docs/assets.md) |
| 怎样提需求、维护文档、结束变更 | [OpenSpec 工作流](docs/workflow.md) |

当前行为契约在 [openspec/specs](openspec/specs)，进行中的工作在 [openspec/changes](openspec/changes)。文档入口和规范使用稳定名称，不按版本复制。过去的说明、计划和报告统一冻结在 [弃用资料](docs/deprecated/README.md)，不再作为现行依据。

文档工具的[环境要求](docs/development.md#文档工具独立运行)和[检查命令](docs/workflow.md#收尾)可独立于 UE 使用。

`LaunchDemo.cmd` 启动已有的 `Build/WindowsDemo` 包；包不存在时先按开发指南准备本机环境。Git 仓库不携带构建产物，不能把源码 ZIP 当成可运行发布包。
