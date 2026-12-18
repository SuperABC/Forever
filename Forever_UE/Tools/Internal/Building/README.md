# 建筑材质和模板标签

自制建筑材质的生成/导入，以及给 `.layout` 按结构打标签的脚本。贴图全部由程序生成，没有外部素材。

| 文件 | 作用 |
|---|---|
| `surfaces.py` | 生成贴图（颜色、法线、AO/粗糙/缝），复用 `../Furniture/textures.py` 的噪声函数 |
| `materials.py` | 材质实例表：哪套贴图、什么颜色、金属度、粗糙度 |
| `preview.py` | 把材质铺成小墙面拼图，不开引擎看效果 |
| `import_building.py` | 无界面导入：贴图、母材质、实例、六槽方块 |
| `layout_io.py` | 读写 `.layout`（往返语义不变） |
| `structures.py` | 每族模板的结构表、空间归类、天井和室内空洞 |
| `tag_layouts.py` | 按几何给墙、地板、天花板打六面标签 |
| `yard_paths.py` | 从一楼模板生成“占地 + 露天通路”表 `Source/Basic/map/building_yard_paths.h` |

## 材质

- 资产在 `Content/Asset/Building/{Texture,Material,Mesh}`，一套贴图配多种颜色。名字清单就是 `materials.py`。
- 母材质 `M_Building` 在世界空间铺贴图：先按楼体朝向转正，再从**楼体的角和一楼地面**开始量，砖缝、面板缝能和墙角、楼层对上。
  每个实例带 5 个数（cos、sin、楼体原点 xyz），由 `BuildingElement` 写进合批；没有每实例数据的网格（园区铺地）用材质参数 `Frame`=(cos, sin)。
- 颜色贴图除以整套的平均色再乘 `Tint`，所以 `materials.py` 里写的就是最终颜色；ORM 的 B 通道是缝的蒙版，缝用 `JointTint`，没有金属感。
- `Macro` 是大尺度明暗变化的强度，遮大墙面的重复感；室内材质是 0。
- `Box` 网格有 6 个材质槽（西东北南上下），六面不同材质的墙和楼板用它；六面相同的仍用单材质方块。

```bash
# 贴图(普通 python，需要 numpy、Pillow)；只重做几套就在后面写名字
python surfaces.py C:/Workspace/furn_work/BTexture [Brick Marble ...]
python preview.py C:/Workspace/furn_work/BTexture out.png
# 导入(关着编辑器)。BUILDING_PART=textures,materials,mesh 只做一部分，BUILDING_ONLY=材质名,... 只做几个
BUILDING_TEX=C:/Workspace/furn_work/BTexture UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript=.../import_building.py -unattended
# 日志里要看到 BUILDING done ok
```

加一种颜色：`materials.py` 加一行，`BUILDING_PART=materials` 重新导入。

## 标签

**一块完整的矩形体量是一个结构，四面一种外墙材质，材质只在结构边上换**，不按朝向、也不按房间类型。

| 部位 | 外侧面 | 内侧面 | 两端和上下面 |
|---|---|---|---|
| 外墙 | `outside_<结构>` | `inside_<空间>` | 跟外侧走（窗台、洞口侧壁和外墙一体） |
| 内墙 | — | 两侧各按所在空间 | 跟自己那一侧走 |
| 女儿墙、露天栏板 | `outside_<结构>` | 同外侧 | 顶面 `coping` |
| 地板 | 外露侧边 `outside_<结构>` | 顶面 `floor_<空间>` | 悬空看得见时底面 `soffit` |
| 天花板 | 外露侧边 `outside_<结构>` | 底面 `ceiling_<空间>`（挑檐 `soffit`） | 上面没有楼板盖着时顶面 `roof` |

**看不见的面跟着看得见的那面走**（隔墙被邻居的墙挡住的一面、上下层之间夹着的楼板面、被外墙挡住的楼板边）。
六面相同的盒子引擎用单材质方块画，合批数差好几倍，所以不要给看不见的面单独打标签。楼板上下层的叠放关系写在 `structures.py` 的 `below`。

- 空间：`room` `corridor` `lobby` `stair` `elevator` `garage` `warehouse` `balcony` `market` `hangar` `stall`。
- 露天的顶面：`roof` `terrace` `pavement` `yard` `driveway` `pier`。地下层的外侧统一 `outside_base`。
- 一块地板或天花板横跨几种空间时自动切开；切线都是已有元素的边，所以楼体怎么缩放都对得上。
- 房间外墙有一段伸进走廊或楼梯间、那边又没有自己的墙时，从里面会看到外墙材质：脚本给走廊补一面墙，门洞照搬。
- 屋顶小屋贴着屋面边时，女儿墙在小屋那一段断开，免得两面墙重叠闪烁。

### 门

同一个脚本顺带给门洞打标签(对应 `Source/Basic/map/door_style.h` 登记的门)，不打标签的就是敞开的洞：

| 情况 | 标签 |
|---|---|
| 房间通走廊或通室外，宽不超过 2.6 米 | 这一族的房间门：住宅 `home`、办公 `office`、其余 `room` |
| 走廊、门厅通室外：宽不超过 2.6 米 / 不超过 6 米 | `exit`(单开玻璃侧门) / `entrance`(双开玻璃门) |
| 通露台、屋面，宽不超过 3 米 | `terrace` |
| 通阳台；更宽的敞开店面和门洞；走廊之间；楼梯、电梯、车库、路边摊 | 不放门 |

打了标签的门洞一律改成 3 米高(`DOOR_HEIGHT`，位置写成“层高 − 0.3”)：门网格按 3 米做，层高 5 米的门厅里洞口上面留墙，不把门拉长。

别墅的门是按户型手工定的(`entrance`/`room`/`terrace`/`garage`)，脚本不动(`keep_doors`)。

带侧板/亮子的门(不是纯门板)的门洞固定尺寸(`DOOR_SIZE`，用户 2026-12-18 定)：单开的室内门`room`、办公室门`office`、露台门`terrace`、侧门`exit` 3 米宽，双开的入口`entrance` 4 米宽，一律从地板起 4 米高；以原洞口中心为中心改(相对系数和绝对偏移各取两端平均，两边各伸出半宽)，碰到同一面墙上别的洞就不改宽(打印出来)。纯门板的住宅门`home`、车库门不改(它们由 `door_style.h` 的 `fixedWidth/fixedHeight` 定)。层高不到 4 米的楼层 Core 把洞顶裁到天花板。改过尺寸的门再跑脚本时按原标签认(按宽度判会认不出)，重跑结果不变。

### 窗

同一个脚本给窗洞打标签(对应 `Source/Basic/map/window_style.h` 登记的窗)，不打标签的只是洞：

| 情况 | 标签 |
|---|---|
| 露台、屋顶、露天元素上的缺口(女儿墙开口)，车库、路边摊 | 不放窗 |
| 只有下沿(洞顶顶到天花板、下面有窗台)的洞：围栏式开口，比如商场走廊朝中庭、车站/机场二楼大厅、住宅外廊和楼梯间(2026-12-18) | 不放窗 |
| 开到地面、另一侧是室内元素的洞(房间和走廊之间的通道，比如车站走廊通两侧售票厅和商店) | 不放窗 |
| 车站：大厅、走廊、商业区 / 其余房间 | `station` / `factory` |
| 农场小屋、仓库、工厂 | `factory` |
| 商业建筑：走廊门厅 / 店面 | `corridor` / `shop` |
| 办公楼和通用模板：走廊门厅 / 房间 3 米以上 / 更窄的 | `corridor` / `office` / `small` |
| 住宅：落地的洞 / 阳台 / 走廊门厅楼梯间 3.5 米以上 / 其余 2.6 米以上 / 更窄的 | `french` / `balcony` / `corridor` / `sliding` / `small` |

住宅(`preset_residence_*`，不含别墅)里手搭的 2 米小窗顺带放大：宽取所在墙长的 45%(2~3 米)，两侧至少留 0.8 米墙、不碰同一面墙上别的洞，放不下就不动；窗顶从离天花板 1 米抬到 0.4 米(`WINDOW_TOP`)。窗台高度不动，家具按它避让。别墅的窗是按户型手工定的，只打标签不改尺寸。

```bash
python tag_layouts.py            # 只检查。"!!" 开头的要人处理：一面墙跨两个结构、找不到结构、切不开、没声明的内部空洞
python tag_layouts.py --write    # 写回 Resource/Layouts，可以重复执行，结果不变
python yard_paths.py             # 改过一楼模板的墙或导航后也要跑
```

新模板：在 `structures.py` 加一族（前缀、验证用的几个楼体尺寸、结构矩形、上下层叠放关系），跑检查到没有 `!!` 再写入。改已有模板的墙之后重跑即可，手工改过的标签会被覆盖。

`Saved/*LayoutGen`、`Saved/StationLayoutTags` 下以前的一次性脚本不要再跑，会写回旧标签。
