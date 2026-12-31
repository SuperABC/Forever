# green_mountain.h / green_mountain.cpp

## 职责

`MountainGreen`(`green_mountain`)：给 `small` 地图里手绘的 `green_mountain` 多边形填充山区景观。它不铺地面、不创建活动圆，只在多边形内直接向地形表面放树。现在只放树：原先的岩石、灌木、倒木、树桩、中橡树和小高山松都已按用户要求全部去掉，不再摆放。模型都由 `Tools/Internal/Props/fam_mountain.py` 等工具自制，放在 Sample 插件中。

## 关键设计

- **显式使用**：`GetPowerFree`/`GetPowerLinked` 都是 0，不会被随机选进其它绿化区；只有路网绿化的 `id` 显式写 `green_mountain` 时才创建。手绘图形的 `output.greens[].id` 就是 `roadnet_file` 读到的 mod id。
- **无地面**：`LayoutGreen` 不设 `addGround`/`defaultGroundMaterial`，也不调用 `AddCircle`。绿化为纯景观；树木的 Z 由引擎的 `Map::SampleHeight` 在被放置处采样得到。
- **边界内缩**：所有树的最大水平半径外沿都在离多边形边界至少 0.5 地图单位（5m）的位置：中心距离门槛是 `0.5 + reach`（`reach` 按模型实际冠幅再留 10~20% 的随机缩放余量），连 15m 宽的橡树冠也不会伸进相邻地块的房子。距离在 mod 里按点到每条边的最短线段距离算，不改 Core 的接口。
- **布局**：用当前 Layout 的随机作用域里的 `RandomPoint`/`GetRandom`，只种树。保留的树保持原有的种类配比，整体密度为原来的4倍（`kForestScale=4`），**不把被删种类空出来的名额补到别的树上**：大树基准 `countForDensity(10.5f,4)`×4，其中山区橡树大 75%、槐树大 15%、悬铃木大 10%；中层保留 `countForDensity(7.5f,5)`×4 的 20% 槐树小和 10% 悬铃木小（原 70% 中橡树去掉、不补）；高山松大和主程序松树大各占 `countForDensity(20,2)`×4 的一半；小树只留 `countForDensity(15,2)`×4 的 40% 主程序小松树（原 60% 小高山松去掉、不补）。候选点用最小间距防止树根/树干交叉，树冠允许自然重叠。
- **随坡度调整**：先按面积定总需求，再用 `terrain.SampleSlope` 做拒绝采样，把同样多的物件优先留在平缓处，不改变总数量。坡度权重 `max(0,1-slope/1.1)^1.6`（0=平地最密，1≈45°时≈0.02）。用户最后定稿不再按海拔衰减，`GreenTerrain::SampleHeight` 仍在框架里供以后需要时用。
- **渲染路径**：所有保留的树都用 `AddTreeSingle` 交给 Core Vegetation（树按每网格每格 ISM、Nanite）。已去掉的 `SM_Tree_MountainOak_M`、`SM_Tree_MountainPine_S`、`SM_Shrub_MountainHeath`、`SM_Deadwood_MountainLog_A`、`SM_Deadwood_MountainStump_A`、`SM_Rock_MountainBoulder_A/B/C`、`SM_Rock_MountainOutcrop_A` 资产文件保留在插件里但不再引用，以后要加时再恢复摆放。
- **共用主程序资产**：保留的山区专属树是 `SM_Tree_MountainOak_L`、`SM_Tree_MountainPine_L`；另外混入主程序的 `SM_Tree_Pine_L/S`、`SM_Tree_Sophora_L/S`、`SM_Tree_Plane_L/S`（`/Game/Asset/Vegetation/Mesh`），不复制、不修改主程序资产。
- **落地**：树根在模型里往 `z=0` 以下延伸，由 `AddTreeSingle` 按地形 `SampleHeight` 落位。

## 依赖关系

- 依赖：`map/green_mod.h`（`GreenMod`、`AddTreeSingle`/`RandomPoint`）、Sample 插件 `/Sample` 里的自制资产，以及主程序 `/Game/Asset/Vegetation/Mesh` 里已有的松、槐、梧桐树。
- 被谁依赖：`mod_sample.cpp`（`GetModGreens`/`RegisterModGreens`）、`config_small.json`/`config_sample.json`/主工程 config 的 `green_mods`。
