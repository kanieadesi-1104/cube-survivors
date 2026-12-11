---
name: project-doc-sync
description: 更新本项目变更影响的 OpenSpec 规范、指南与验证状态，并检查和归档已完成的文档工作。用于功能收尾、文档同步或状态核对。
---

以当前 checkout 为根，先读 `docs/workflow.md` 和 `docs/status.md`，只加载本次变更相关规范。用户当次授权优先于工作流中的一般确认建议。

1. 读取本次代码、配置、资产或文档差异，判断是否影响可观察行为、操作步骤、环境要求或验证结论。无影响就不写文档。
2. 行为变化更新对应 OpenSpec delta 和现行规范；步骤变化更新对应指南。不要逐函数生成说明，不追加会话日志。
3. 读取实际验证证据。源码、编译、原生测试、输入回归和真人试玩分别判断；缺失的验证保留 pending。协作者报告只能作历史参考。
4. 更新 `docs/project-state.json` 中受影响的能力。用 `python Scripts/Docs.py fingerprint <capability>` 获取源码指纹；运行验证必须记录 scope、checkedAt、sourceFingerprint、artifact 和 evidence。不要为了消除过期提示伪造复核。
5. 更新活跃变更的任务。运行 `python Scripts/Docs.py status`、`python Scripts/Docs.py check` 与 `Scripts/OpenSpec.ps1 validate --all --strict --no-interactive`。不依赖 UE 的文档检查遇到 UE 环境问题仍应继续。
6. 按已有授权将已完成变更同步并归档；未完成的检查留在活跃变更。报告已完成内容和仍待验证的边界。

不得手改 `docs/status.md`，不得改写 `docs/deprecated/` 中的历史原文，不得重复生成进度表或兼容入口。没有事实变化不刷新日期。
