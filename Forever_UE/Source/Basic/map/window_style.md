# window_style：窗的公共登记

`window_style.h` 只有内联函数。`building_style::ApplyInterior` 调 `Register(building.windowSpecs)`，所有用成套配色的建筑 mod 都带这份登记；外部 mod 不登记就只有窗洞、没有窗。

- `Make(mesh, width, height, tile)`：`/Game/Asset/Window/Mesh/<mesh>`；`width/height` 是网格的标称洞口（米），Core 按实际洞口不等比缩放（宽、高各自缩放，厚度不变）；`tile=true` 时沿墙按标称宽度拼接，块数取“洞宽 ÷ 标称宽”四舍五入，每块均分洞宽。
- 窗是永久的建筑摆件（`Building::GetWindowInstances`，`Source/Core/map/building.md`），带碰撞：人和子弹都挡。子弹、爆炸、扔出去的物品会把窗打碎(主程序的通用规则，这里不用登记任何东西)，碎了以后整扇消失、不再挡，见 `Source/Forever/Framework/ForeverWindowFrameworkComponent.md`。

| 标签 | 网格 | 标称宽×高(米) | 拼接 | 用在哪 |
|---|---|---|---|---|
| `small` | `SM_Window_Apartment` | 2.0 × 2.0 | 否 | 住宅和办公楼里不到 2.6 米宽的窗 |
| `sliding` | `SM_Window_Sliding` | 3.0 × 2.0 | 否 | 住宅 2.6 米以上的窗 |
| `balcony` | `SM_Window_Sliding` | 3.0 × 2.0 | 是 | 阳台的大窗 |
| `french` | `SM_Window_Balcony` | 3.0 × 2.9 | 是 | 住宅里落地的洞（落地推拉门） |
| `office` | `SM_Window_Office` | 4.0 × 2.0 | 是 | 办公楼房间的带形窗 |
| `shop` | `SM_Window_Shop` | 3.0 × 3.0 | 是 | 商业建筑的店面 |
| `factory` | `SM_Window_Factory` | 3.0 × 1.5 | 是 | 农场小屋、仓库、工厂，车站里的办公室和库房 |
| `station` | `SM_Window_Station` | 3.0 × 4.0 | 是 | 车站的大厅、走廊 |
| `corridor` | `SM_Window_Corridor` | 3.0 × 2.9 | 是 | 走廊、门厅、楼梯间的固定玻璃 |

- 哪个窗洞打什么标签由 `Tools/Internal/Building/tag_layouts.py` 决定（规则见该目录 `README.md` 的“窗”）。露台、屋顶女儿墙上的缺口不打标签。
- 模型由 `Tools/Internal/Props/fam_window.py` 生成，`import_props.py` 导入。窗网格开 Nanite；玻璃和家具的玻璃一样是抖动镂空（自己的主材质 `M_WindowGlass`，多了夜里房间亮灯时发光，见 `ForeverRoomLightFrameworkComponent.md`），不是真半透明：全城有几万扇窗，试过半透明玻璃加不开 Nanite，GPU 每帧多 5 毫秒（2026-12-18 实测 13.7→19.2 ms，改成现在这样后 14.7 ms）。抖动镂空在深度图里只挡三四成，所以材质里另有一条（2026-12-23）：正交视图、不是阴影通道、离相机 300 米以上这三条同时成立时整片不透明——只有天气组件从一千米外拍的"天空可见度"深度图满足，雪因此不会隔着玻璃飘进屋；太阳的影子（阴影通道）和 Lumen 的表面缓存（离得近）不受影响，见 `ForeverWeatherFrameworkComponent.md`。

## 已知限制

- 洞口和标称尺寸差得多时，窗框和五金会跟着拉伸变形。
- 商业建筑楼上带窗台的店面也用落地橱窗的网格（石材勒脚落在窗台上）。
