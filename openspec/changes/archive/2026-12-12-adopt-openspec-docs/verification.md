# 文档迁移验证

日期：2026-12-12。源码基线：`15ab9d4e2423edc78b3606f8607065f5d5d91ec4`。范围为文档、文档工具和文档输入输出引用；不包含游戏运行验收。

| 检查 | 结果 |
| --- | --- |
| 旧材料迁移 | 61/61 份 SHA-256 与迁移前一致，集中保存在已弃用目录 |
| 主规范 | 八项能力，OpenSpec 严格校验通过 |
| 活跃变更 | 迁移和后续纯验证均声明 skip_specs；没有制造玩法增量 |
| 现行文档引用 | 本地链接目标存在；旧入口未恢复 |
| 状态生成 | 同输入内容一致，重复执行不改文件修改时间 |
| 失效检测 | 临时样本中的实现变化使源码复核与运行证据降级 |
| 证据检查 | 临时样本中的篡改或缺失证据被拒绝；越界证据路径被拒绝 |
| 错链检查 | 临时样本的不存在文件链接被检出 |
| 脚本语法 | 三份 PowerShell、两份 Python 解析通过；未运行构建或音频生成 |
| 自定义 skill | skill-creator quick_validate 通过 |
| 改动范围 | Source、Config、Content、启动入口和 uproject 无差异 |

执行入口：`python Scripts/Docs.py status`、`python Scripts/Docs.py check`、`Scripts/OpenSpec.ps1 validate --all --strict --no-interactive`。校验脚本只检查文档与所列证据字段，不独立判断测试报告语义是否支持验收结论。

本次 UE skill、MCP、构建、Windows 试玩均按用户授权跳过。历史机器路径与验收声明不升级为本机事实。所有运行能力保持待验证，待办位于 `openspec/changes/verify-playable-baseline/`。
