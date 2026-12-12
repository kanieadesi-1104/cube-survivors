# OpenSpec 工作流

## 每类信息只维护一次

| 信息 | 来源 | 更新条件 |
| --- | --- | --- |
| 项目入口 | 根 README | 入口或项目定位变化 |
| 产品目标、系统设计与待决项 | `docs/product/` 的各系统页面；README 只导航 | 收到新设计或明确调整产品规则 |
| 当前行为契约 | `openspec/specs/<capability>/spec.md` | 可观察行为或约束变化 |
| 具体变更的提案、任务与设计取舍 | `openspec/changes/<change>/` | 已选范围的评审、准备或实施推进 |
| 实现与验证状态 | `docs/project-state.json` | 新证据或实际状态变化 |
| 总览 | `docs/status.md`，自动生成 | 状态或活跃任务变化 |
| 操作与开发指南 | `docs/` 中对应页面 | 使用步骤、环境要求或结构变化 |
| 原始测试结果 | `Saved/` 或产物存储 | 执行检查时 |
| 已结束变更 | `openspec/changes/archive/` | 变更收尾 |
| 迁移前材料 | `docs/deprecated/` | 冻结，不再同步 |

## 开始与推进

尚未进入具体开发安排的策划放在[产品设计](product/README.md)，按系统维护规则，不同时维护整本正文、摘要和进度差异表。用户选定具体范围后，变更引用相关设计章节并对照现行规范；即使尚未编码，也可用变更记录该范围的评审与准备。未选入工作的目标不批量建任务，仍有效的设计不因未落地而弃用。

先查看当前状态和相关规范。新行为用 `$openspec-propose` 建立变更，已获实现授权的工作用 `$openspec-apply-change` 推进；`$openspec-update-change` 更新范围，`$openspec-sync-specs` 同步规范，`$openspec-archive-change` 结束变更。工具也可按自然语言选择流程。已明确授权的同一工作无需因模板再次确认。

官方 skills 原样安装在项目的 `.agents/skills/`，版本由 OpenSpec 2.3.0 提供。CLI 使用固定版本包装入口：

```powershell
.\Scripts\OpenSpec.ps1 list
.\Scripts\OpenSpec.ps1 new change improve-camp-guidance
.\Scripts\OpenSpec.ps1 status --change improve-camp-guidance
```

普通变更采用 `spec-driven`。不改变行为契约的纯验证或文档整理可以在该变更的 `.openspec.yaml` 设置 `skip_specs: true`，并在提案中解释；不要为了填模板制造无意义规范。设计只保留真正影响理解的取舍，不为每次小修建一篇 ADR。

## 收尾

1. 按实际结果更新任务；跳过的运行检查保持未完成并写明限制。没有执行依据不得勾选。
2. 改了行为就同步相关规范；指南仅更新受影响段落。更新能力的源码复核指纹和验证记录，使用 `python Scripts/Docs.py fingerprint <capability>` 取得当前指纹；该命令不证明运行成功。
3. 归档前在仓库根目录运行以下检查。

```powershell
python -m unittest Scripts.test_docs
python Scripts/Docs.py status
python Scripts/Docs.py check
.\Scripts\OpenSpec.ps1 validate --all --strict --no-interactive
```

4. 同步并归档已完成的变更。尚未完成的运行验收保留在独立活跃变更中。
5. **归档后再次运行第 3 步**，确认状态页移除已归档变更且导航有效。长期指南链接[活跃工作](status.md#活跃工作)，由生成器维护具体变更的入口。

## 控制长期噪音

- 原地维护当前事实；Git 保留普通编辑历史。只有重要行为变化进入发布说明，不建立每日工作流水账。
- 入口只列当前能力、活跃任务和实际限制；历史原文默认不搜索、不加载、不参与现行链接检查，`docs/deprecated/README.md` 的导航链接仍检查。
- 任务使用标准复选框 `- [ ]` 和 `- [x]`。概要只展示进度与任务入口，示例写入代码围栏。
- 本地链接使用行内或引用式写法。跨页定位优先使用显式锚点，也可引用普通标题。检查器会跳过行内代码及反引号、波浪线围栏。
- 状态生成不写“本次刷新时间”。同样输入生成同样内容，重复运行零差异。
- 验证记录指向具体版本和范围；文件改动后旧证据仍可追溯，但总览降为需复验。
- 机器盘符、端口和临时目录放在具体证据中，不写成全体协作者必须满足的项目常量。
- 自动化检查格式、路径和证据字段，语义变化仍需对照代码及实际测试。结构校验通过不等于玩法通过。

执行文档收尾可使用 `$project-doc-sync`。该 skill 聚焦差异与证据，不重写无关页面。
