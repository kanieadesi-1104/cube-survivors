# 开发环境与构建

从当前 checkout 的 `UE5_RogueliteDemo.uproject` 开始，不依赖任何协作者的盘符布局。工程声明 UE 5.8；确切补丁版本、Visual Studio C++ 工具链和 Windows SDK 应以当前机器为准。

## 先确认本机条件

1. 在本机安装的 UE 5.8 中打开本工程，确认插件可用及实际地图。
2. 确认当前源代码、编辑器模块和 Windows 包是否来自同一构建；保留编辑器未保存内容。
3. 查看构建脚本的 `engineRoot`、`buildRoot` 和发布输出，确认不会写到其他工程。

当前 [BuildEditor.ps1](../Scripts/BuildEditor.ps1) 与 [PackageDemo.ps1](../Scripts/PackageDemo.ps1) 仍包含协作者机器的固定引擎目录和 D 盘构建副本。运行前按本机安装位置与工作目录核对并调整路径。

## 现有构建入口

| 入口 | 行为 | 运行前条件 |
| --- | --- | --- |
| `Scripts/BuildEditor.ps1` | 构建 Editor 目标并复制 Binaries | 核对脚本路径、工具链和工作副本 |
| `Scripts/BuildEditor.ps1 -ImportMVPContent` | 额外生成或导入内容并复制资产 | 会影响资产；必须明确需要导入并保护用户编辑 |
| `Scripts/PackageDemo.ps1 -CandidateOnly` | 构建、烹饪和暂存 Windows 候选 | 同上，并确认暂存及归档位置 |
| `Scripts/PackageDemo.ps1` | 将 Windows 暂存结果发布到 `Build/WindowsDemo` | 会更新本机试玩包，需先完成适当验证 |
| [LaunchDemo.cmd](../LaunchDemo.cmd) | 启动根目录下现有 Windows 包 | 不会自动构建，也不证明包与源码匹配 |

不把执行一次打包与完成真人验收混为一谈。验证命令及证据范围见 [验证指南](verification.md)。

## 文档工具独立运行

文档生成、检查与回归测试需要 Python 3.11+。OpenSpec 的 PowerShell 入口通过 npm 缓存使用 Node 22.22.0 和 OpenSpec 2.3.0。完整命令见[文档收尾](workflow.md#收尾)。

首次调用需要访问 npm。下载受阻时仍可运行 Python 检查，单独记录 OpenSpec 无法执行的原因。
