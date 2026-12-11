## Why

用户要求将根目录弃用资料改用英文目录名并移入 docs，随后同步文档、提交和推送。此工作延续已获授权的纯文档迁移，不需要 UE 运行验证。

## What Changes

- 旧资料集中到 `docs/deprecated/`，保留 61 份历史原文内容，不创建旧路径兼容入口。
- 同步现行导航、协作规则、OpenSpec 配置和文档系统规范中的位置说明。
- 检查工具排除历史原文，但检查弃用目录入口的导航链接。
- 连同上一轮尚未提交的 OpenSpec 文档重构提交并推送当前 main 分支。

## Capabilities

### New Capabilities

无。

### Modified Capabilities

无行为契约变化。仅直接调整 documentation-system 中的存放路径，使用 skip_specs 避免制造无意义增量。

## Impact

文档及其检查工具。不修改游戏代码、资产或运行验证结论；历史报告正文不重写。
