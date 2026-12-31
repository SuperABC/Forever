# MiscMaterials

`build_misc_materials.py`：生成只在一处用到的小材质。用 UE 命令行 Python 运行（编辑器要关着），可以重复跑。

| 资产 | 用处 | 内容 |
|---|---|---|
| `/Game/Asset/Core/Characters/Avatar/M_Avatar` | 市民头像方块（`Source/Forever/Player/ForeverCharacter.cpp`） | 贴图参数 `Texture` 连底色，粗糙度 0.8。参数名不能改：代码和渐隐模板都按 `Texture` 找贴图 |
| `/Game/Asset/Core/Terrain/Plain/M_Plain` | 原来给火车轨道 `TrackBridge` 的地面槽用；`TrackBridge` 已换成自制的 `SM_Track_Single`，现在没有轨道网格引用它 | 平原三张贴图按世界坐标三向投影（法线主轴硬切换），4m 一铺。`PlainRoughness` 其实是 ORM 打包图：R 遮蔽、G 粗糙度 |

这两个材质以前分别是 `Common/Material/TextureStatic` 和 `Common/Material/BasicCoordinate`（加 `Terrain/Plain/Plain` 材质实例），2026-12-16 整理资产时拆到用处并简化。
