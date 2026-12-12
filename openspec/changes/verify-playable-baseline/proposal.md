## Why

当前源码只完成了静态复核。构建、资产、交互和真人体验需要绑定当前版本与环境的验证记录。

## What Changes

登记当前仍待验证的检查及证据要求。构建、环境调整、运行游戏和招募试玩按实际授权执行。环境受阻时保持待验证并记录原因。

## Capabilities

### New Capabilities

无。

### Modified Capabilities

无。纯验证工作使用 `skip_specs: true`；如果后续发现需要修复行为，另行按实际范围建立增量规范。

## Impact

未来执行时会涉及本机 UE 工具链、编辑器、Windows 包和独立测试产物。当前只维护任务与证据状态，不更改游戏。
