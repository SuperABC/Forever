# MapArrow

M 地图上玩家位置和朝向的箭头贴图 `/Game/Blueprint/UI/Map/T_PlayerArrow`（`WBP_Map` 的 `PlayerMarker` 用它）。

1. `python make_player_arrow.py T_PlayerArrow.png`：画 128×128 的箭头（亮橙色导航箭头、白色粗描边、外圈深色软阴影，朝 +X 即图片右方）。要 pillow。
2. 编辑器关着时用 UE 命令行跑 `import_player_arrow.py`：导入成界面贴图（不生成 mip、不流送）。

显示尺寸在代码里固定成 48 像素（`Source/Forever/UI/MapWidget.h` 的 `kPlayerMarkerSize`），方向由 `MapWidget::UpdatePlayerMarker` 按角色 Yaw 转。
