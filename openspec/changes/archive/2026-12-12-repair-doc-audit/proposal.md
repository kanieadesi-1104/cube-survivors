## Why

同一提交重新检出会触发七项过期提示，占位报告却能生成通过结论。变更归档和草案阶段也会产生断链或误导计数。

## What Changes

- **BREAKING** 直接替换证据数据结构，分离复核、验证类别和报告可用性。
- 修正依赖范围、任务摘要、链接校验及归档收尾，精简重复说明。
- 明确可观察的音画反馈场景，增加隔离回归测试。

## Capabilities

### New Capabilities

无。

### Modified Capabilities

- `documentation-system` 规范指纹、证据、导航和任务视图。
- `interface-feedback` 补充受击反馈的观察条件。

## Impact

影响文档工具、状态数据、现行说明与项目自定义技能。仅验证文档系统，不改 UE 代码和资产，不执行游戏验收，已有试玩任务保持独立。
