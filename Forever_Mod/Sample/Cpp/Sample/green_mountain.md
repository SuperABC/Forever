# green_mountain.h / green_mountain.cpp

## 职责

`MountainGreen`(`green_mountain`)：给 `small` 地图里手绘的 `green_mountain` 多边形填充山区景观。它不铺地面、不创建活动圆，只在多边形内直接向地形表面放树、灌丛、岩石、露岩和倒木。所有模型都由 `Tools/Internal/Props/fam_mountain.py` 自制，放在 Sample 插件中。

## 关键设计

- **显式使用**：`GetPowerFree`/`GetPowerLinked` 都是 0，不会被随机选进其它绿化区；只有路网绿化的 `id` 显式写 `green_mountain` 时才创建。手绘图形的 `output.greens[].id` 就是 `roadnet_file` 读到的 mod id。
- **无地面**：`LayoutGreen` 不设 `addGround`/`defaultGroundMaterial`，也不调用 `AddCircle`。绿化为纯景观；树木和石头的 Z 由引擎的 `Map::SampleHeight` 在被放置处采样得到。
- **边界内缩**：所有物件的最大水平半径外沿都在离多边形边界至少 0.5 地图单位（5m）的位置：中心距离门槛是 `0.5 + reach`（`reach` 按模型实际冠幅/石宽再留 10~20% 的随机缩放余量），连 15m 宽的橡树冠也不会伸进相邻地块的房子。距离在 mod 里按点到每条边的最短线段距离算，不改 Core 的接口。
- **布局**：用当前 Layout 的随机作用域里的 `RandomPoint`/`GetRandom`，不使用系统随机或时间。数量由 `GetPolygonArea()` 决定：先盖主景露岩、倒木、树桩、大/中石块，再用带最小间距的候选点成片种树、灌丛和小石；脚部占位防止树干从岩石里长出来，树冠允许自然重叠。树、灌丛的基础数量是初版密度的 1 倍（`kForestScale`），石头（含小碎石、露岩）也是 1 倍（`kDensityScale`）；倒木、树桩仍只作少量点缀。
- **随坡度调整**：先按面积定总需求，再用 `terrain.SampleSlope` 做拒绝采样，把同样多的物件优先留在平缓处，不改变总数量。坡度权重 `max(0,1-slope/1.1)^1.6`（0=平地最密，1≈45°时≈0.02）；树、灌丛、石头共用。用户最后定稿不再按海拔衰减，`GreenTerrain::SampleHeight` 仍在框架里供以后需要时用。
- **走两条现成渲染路径**：大树、松、灌丛和小碎石用 `AddTreeSingle` 交给 Core Vegetation（树按每网格每格 ISM、Nanite；不足 3m 的灌木/小石按高度缩小剔除距离）；大石、露岩、倒木和树桩数量少，用 `AddDecoration` 走绿化区静态装饰的常驻 ISM 并保留碰撞。小碎石不套风摆材质。
- **共用主程序资产**：橡树、松、灌丛是 Sample 自制的山区变体；大中冠层还混入主程序的 `SM_Tree_Pine_L/S`、`SM_Tree_Sophora_L/S`、`SM_Tree_Plane_L/S`（`/Game/Asset/Vegetation/Mesh`，权重约三分之一到一半），不复制、不修改主程序资产。
- **落地**：树根和石脚在模型里都往 `z=0` 以下延伸；`AddDecoration` 再给一点负 `z`，坡面上不露底。

## 依赖关系

- 依赖：`map/green_mod.h`（`GreenMod`、`AddTreeSingle`/`AddDecoration`/`RandomPoint`）、Sample 插件 `/Sample/Model` 里的自制资产，以及主程序 `/Game/Asset/Vegetation/Mesh` 里已有的松、槐、梧桐树。
- 被谁依赖：`mod_sample.cpp`（`GetModGreens`/`RegisterModGreens`）、`config_small.json`/`config_sample.json`/主工程 config 的 `green_mods`。
