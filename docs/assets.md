# 资产说明

本页保存资产入口与来源边界。文件存在不证明引擎加载、导入一致性或声音播放正常；实际验证状态见 [项目状态](status.md)。

## 项目资产

| 资产 | 作者源与生成入口 | 运行目录 |
| --- | --- | --- |
| 三种宝箱与六把武器 | [SourceAssets/V3](../SourceAssets/V3)、[BuildArmory.py](../SourceAssets/V3/BuildArmory.py)、[MeshManifest.json](../SourceAssets/V3/MeshManifest.json) | `Content/Roguelite/V3` |
| 路线奖励 | [RouteRewards.json](../SourceAssets/V6/RouteRewards.json)、[ImportRouteRewards.py](../Scripts/ImportRouteRewards.py) | `Content/Roguelite/V6` |
| 两种飞敌的六个网格部件 | [BuildFliers.py](../SourceAssets/V7/BuildFliers.py)、[FlightMeshes.json](../SourceAssets/V7/FlightMeshes.json) | `Content/Roguelite/V7` |
| 区域天幕材质 | [BuildRegionSkyMaterial.py](../Scripts/BuildRegionSkyMaterial.py)、[场景调色](../Source/TP_ThirdPerson/RogueliteRegionSky.cpp) | `Content/Roguelite/V7`。命令行加 `-skyonly` 可单独生成天幕 |
| 标题字、职业、回路与遗物图标 | [SurveyStamps](../Source/TP_ThirdPerson/RogueliteSurveyStamps.h) | 项目内绘制，由 Slate 按视口缩放 |
| Windows 启动图与程序图标 | [MakeWindowsBrand.ps1](../Scripts/MakeWindowsBrand.ps1) | 复用标题字笔画，程序绘制营地夜景、两位勘探者与定界楔。输出 `Content/Splash/Splash.bmp` 和 `Build/Windows/Application.ico`，加 `-Check` 可复核两份文件 |
| 救援索、界轴、修桥与工作台 | [Finale](../Source/TP_ThirdPerson/RogueliteFinale.cpp)、[Homecoming](../Source/TP_ThirdPerson/RogueliteHomecoming.cpp) | 复用营地的实例材质，三维场景实时渲染 |
| 营地与地区方块、材质 | [OutpostArt](../Source/TP_ThirdPerson/RogueliteOutpostArt.cpp)、[Regions](../Source/TP_ThirdPerson/RogueliteRegions.cpp)、[BuildOutpostMaterial.py](../Scripts/BuildOutpostMaterial.py) | `Content/Roguelite/Materials/M_OutpostVoxel.uasset` 读取每个实例的底色与发光色 |
| 十八种武器插画与装配 | [武器侧视图](../Source/TP_ThirdPerson/RogueliteWorkshopArt.h)、[武器细节](../Source/TP_ThirdPerson/RogueliteWeaponDetail.cpp) | 工坊随面板绘制，人物装备在世界中装配 |
| 沿途手记与九处实景 | [原文和批注](../Source/TP_ThirdPerson/RogueliteFieldNotes.cpp)、[地区造景](../Source/TP_ThirdPerson/RogueliteRegionArt.cpp) | 地区入口、驿站和清场出口，使用实例方块和地图标记 |
| 七种基础战斗音效 | [GenerateCombatAudio.py](../Scripts/GenerateCombatAudio.py)、[音频清单](../SourceAssets/CombatAudio/manifest.json) | `Content/Roguelite/Audio` |
| 七首主题的 17 条分轨、5 条环境声和 72 种音效 | [作者说明与曲目](../SourceAssets/ExpeditionAudio/README.md)、[分轨清单](../SourceAssets/ExpeditionAudio/manifest.json)、[合成器与乐谱](../Scripts/ExpeditionAudio.py)、[导入器](../Scripts/ImportExpeditionAudio.py) | `Content/Roguelite/Audio`，由 [Score](../Source/TP_ThirdPerson/RogueliteScore.cpp) 分层播放 |

音频生成器使用程序合成，清单记录格式、测量和哈希。`CombatAudioPreview.wav` 是试听拼接，不作为单独游戏音效导入。生成器仅更新音频与清单，说明统一在本页维护。导入流程见 [ImportCombatPresentation.py](../Scripts/ImportCombatPresentation.py)。

## 第三方素材

| 素材包 | 来源 | 仓库中的来源记录 |
| --- | --- | --- |
| Quaternius Medieval Weapons | [作者页面](https://quaternius.itch.io/lowpoly-medieval-weapons) | [下载与许可说明](<../Content/ThirdParty/Quaternius/OriginalPacks/Medieval Weapons Pack License.txt>)；原 ZIP 没有独立许可文件，现有说明记录作者页面标注 CC0 |
| Quaternius Ultimate Gun Pack | [作者页面](https://quaternius.itch.io/50-lowpoly-guns) | [许可文件](<../Content/ThirdParty/Quaternius/OriginalPacks/Ultimate Gun Pack License.txt>) |

原始 ZIP 位于 [OriginalPacks](../Content/ThirdParty/Quaternius/OriginalPacks)，导入的剑与步枪位于 `Content/ThirdParty/Quaternius`，作者 FBX 位于 [SourceAssets/ThirdParty](../SourceAssets/ThirdParty)。许可说明依据仓库内的来源记录，外部页面声明待核验。

引擎基础形状及 ThirdPerson/Variant 模板内容与项目原创素材分开识别。许可、原始素材包、机器生成的资产清单属于仍有效的素材元数据，保留在素材旁；旧版项目署名文档已弃用，由本页承接现行说明。
