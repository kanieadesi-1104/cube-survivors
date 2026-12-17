# 开发环境与构建

从当前 checkout 的 `UE5_RogueliteDemo.uproject` 开始，不依赖任何协作者的盘符布局。工程声明 UE 5.8；确切补丁版本、Visual Studio C++ 工具链和 Windows SDK 应以当前机器为准。

## 先确认本机条件

1. 在本机安装的 UE 5.8 中打开本工程，确认插件可用及实际地图。
2. 确认当前源代码、编辑器模块和 Windows 包是否来自同一构建；保留编辑器未保存内容。
3. 查看构建脚本的 `engineRoot`、`buildRoot` 和发布输出，确认不会写到其他工程。

[构建环境](../Scripts/ProjectBuild.ps1) 从脚本所在工程取得项目文件，优先使用 `-EngineRoot`、其次 `UE_ENGINE_ROOT`，最后查找 Epic 安装注册表。脚本核对实际版本并在本 checkout 构建。建议使用 PowerShell 7，等待用户保存后关闭当前工程的编辑器再重建。通过 `-MaxActions` 调整并行数，默认 3。

## 现有构建入口

| 入口 | 行为 | 运行前条件 |
| --- | --- | --- |
| `Scripts/BuildEditor.ps1` | 构建本工程 Editor 目标 | 核对引擎、工具链和工作区 |
| `Scripts/BuildEditor.ps1 -ImportMVPContent` | 额外在工程中生成或导入初始内容 | 会影响资产，仅在明确需要导入时使用 |
| `Scripts/PackageDemo.ps1 -CandidateOnly` | 构建、烹饪和暂存 Windows 候选 | 同上，并确认暂存及归档位置 |
| `Scripts/PackageDemo.ps1` | 构建候选并替换 `Build/WindowsDemo`，保留上一个目录 | 直接更新本机试玩包，验证时先使用候选模式 |
| [PublishWindows.ps1](../Scripts/PublishWindows.ps1) | 用 `-BuildReport` 指向已验证的 Build.json，复核哈希后切换本机包 | 候选的用户目录在包外，启动前保留原本地偏好与存档 |
| [LaunchDemo.cmd](../LaunchDemo.cmd) | 启动根目录下现有 Windows 包 | 不会自动构建，也不证明包与源码匹配 |

执行 `Scripts/PackageDemo.ps1 -CandidateOnly` 默认重新构建编辑器和 Development 游戏。使用 `-Configuration Shipping` 选择发行配置。日志、版本和哈希留在 `Saved/Validation/` 子目录，候选目录位于 `Build/Candidates/`，具体路径见该次报告。只有已确认 Editor 对应同一源码时才使用 `-SkipEditorBuild`。验证命令及证据范围见 [验证指南](verification.md)。

## 文档工具独立运行

文档生成、检查与回归测试需要 Python 3.11+。OpenSpec 的 PowerShell 入口通过 npm 缓存使用 Node 22.22.0 和 OpenSpec 2.3.0。完整命令见[文档收尾](workflow.md#收尾)。

首次调用需要访问 npm。下载受阻时仍可运行 Python 检查，单独记录 OpenSpec 无法执行的原因。
