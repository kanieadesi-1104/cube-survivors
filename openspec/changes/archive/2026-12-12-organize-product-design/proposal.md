# Proposal

## Why

用户要求撤销上次整本策划加导读的接入方式，按现有规则重新整理并提交推送。未立项的产品设计应按系统维护，不能以摘要、差异表和完整副本重复表达同一规则。

## What Changes

- 从干净 HEAD 重新整理外部策划书，将设计规则分配到 `docs/product/` 的系统页面；入口只做导航。
- 保留全部章节的设计内容和锚点；历史工程判断与来源声明集中存放，标注待验证及缺失材料。
- 更新阅读和维护路由，明确产品设计、具体 OpenSpec 变更、当前规范和证据状态的归属。
- 检查内容覆盖、链接、状态与 OpenSpec 结构，归档本次文档整理并提交推送。

## Capabilities

### New Capabilities

无。

### Modified Capabilities

无。本次按现有文档契约整理设计输入，不改变行为契约，使用 `skip_specs: true`。

## Impact

仅文档与路由配置。玩法规范、代码、资产和七项运行状态不变。稿件中的阶段 A–E 不是本次开发任务；UE skill 缺失及既有 MCP 连接阻塞不阻塞用户已授权的独立文档整理，运行验收仍留在 verify-playable-baseline。
