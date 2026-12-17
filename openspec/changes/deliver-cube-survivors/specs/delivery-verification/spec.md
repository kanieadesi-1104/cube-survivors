# Spec Delta

## ADDED Requirements

### Requirement: 工程内构建与隔离验证

系统 SHALL 能从当前工程定位 UE 5.8 构建 Editor 与 Windows，区分候选、正式入口和此前版本。自动化使用独立数据目录。

#### Scenario: 打包新版本

- **WHEN** 在不同盘符安装的 UE 5.8 本机生成候选并复验
- **THEN** 记录实际路径与版本、运行程序及内容哈希，候选失败不覆盖上一份可运行包，测试不改玩家存档。
