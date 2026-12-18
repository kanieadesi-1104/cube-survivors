# 营地与远征的声音

[配乐脚本](../../Scripts/ExpeditionAudio.py)内含原创旋律、和声、节奏、合成器和拟音。使用固定种子的噪声、振荡器、滤波器和包络生成，无外部录音、采样包或音色库。首批七个短音沿用 [CombatAudio](../CombatAudio/manifest.json)。[清单](manifest.json)逐项保存本批母带的长度、采样率、用途和 SHA-256。

## 曲目与分轨

| 位置 | 曲目标识 | 每分钟拍数 | 分轨 |
| --- | --- | --- | --- |
| 回响营地 | Camp | 80 | 基础 |
| 石门遗迹 | Gate | 100 | 基础、交战、危机 |
| 潮汐回廊 | Tide | 96 | 基础、交战、危机 |
| 熔炉 | Furnace | 120 | 基础、交战、危机 |
| 区域守卫 | Sentinel | 128 | 基础、交战、危机 |
| 界轴中庭 | Axis | 144 | 基础、交战、危机 |
| 片尾 | Dawn | 80 | 基础 |

每首 16 小节，每小节四拍。同一主题的分轨同时从停止的 Quartz 时钟启动，静音轨保留相位。探索、交战、精英或低血警戒在换小节时渐变。五个环境循环独立于音乐音量，武器、预警和人物短声使用音效音量。关卡制作时用世界坐标触发空间声音，界面提示用二维声音。

## 动作与地面

18 种武器形态各有独立音色。石板、营地木板和木桥、铁面、浅水各有左脚、右脚和落地声。步点取自腿部动作，落地时读取接触面与速度。干桥与石坝覆盖浅水判定。连续枪声与脚步避让危险提示。游戏侧选声见 [Foley](../../Source/TP_ThirdPerson/RogueliteFoley.cpp)。

## 重建与检查

从工程根目录运行。重建母带需 Python 3.10 以上及 NumPy。检出工程可以直接使用已导入资产。修改曲谱或声音时重新生成并审阅清单，导入会替换同名工程资产。母带位于 `Saved/ExpeditionAudio`。

```powershell
python -X utf8 Scripts/ExpeditionAudio.py
python -X utf8 Scripts/ExpeditionAudio.py --check
. .\Scripts\ProjectBuild.ps1
$ctx=Get-CubeBuildContext
$import=(Resolve-Path Scripts/ImportExpeditionAudio.py).Path
& $ctx.Editor $ctx.Project -run=pythonscript "-script=$import" -nop4 -nullrhi -nosound -unattended
.\Scripts\VerifyExpeditionAudio.ps1 -Executable $ctx.Editor -EditorProject $ctx.Project
```

已有 70 项基础资产时，可以在命令行导入参数后加 `-ExpeditionFoley`，只导入 12 种武器变体和 12 种地面接触声。

使用 Development 游戏包时给脚本传 `-Executable` 并省略工程参数。脚本新建隔离存档，使用 UE 混音器录制游戏内部立体声输出，不读取系统输入设备，不改变系统音量。`Measurements.json` 包含各时段均方根电平、左右预警声道差、静音段、30 段独立音色、危险提示与动作声并发和削波检查。实体设备重放及玩家能否正确辨识提示需要独立观察。
