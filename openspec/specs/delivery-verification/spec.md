# delivery-verification Specification

## Purpose

定义源码、构建产物和验证结论之间的交付契约，避免把协作者机器的状态推广到当前环境。现有构建脚本仍需本机适配，详见 [开发指南](../../../docs/development.md)。

## Requirements

### Requirement: 可识别的 Windows 入口

交付的 Windows 包 SHALL 包含可执行入口与所需旁置内容；源码仓库的启动入口指向当前本机包，不自动代表包已构建。

#### Scenario: 从源码取得项目

- **WHEN** 使用者仅取得仓库源码而没有 Build 产物
- **THEN** 文档说明需先构建或取得运行包，不承诺直接启动成功。

### Requirement: 验证结论绑定证据

成功结论 MUST 绑定源码或资产版本、产物标识、执行环境、检查范围和结果；缺失项标为待验证。

#### Scenario: 引用历史机器报告

- **WHEN** 当前 checkout 仅有旧摘要或日志引用
- **THEN** 保留历史来源，不自动将当前机器状态升级为通过。

### Requirement: 保护当前工作区

验证流程 SHALL 区分只读检查、构建、资产导入和发布；不得为了文档任务覆盖未保存编辑。

#### Scenario: 编辑器或工具不可用

- **WHEN** 文档维护遇到缺失 UE skill、MCP 或协作者路径
- **THEN** 按当次授权记录阻塞或豁免并继续独立的文档工作，不伪造运行结果。

## Implementation references

[启动入口](../../../LaunchDemo.cmd)、[构建脚本](../../../Scripts/BuildEditor.ps1)、[打包脚本](../../../Scripts/PackageDemo.ps1)、[验证指南](../../../docs/verification.md)。
