# ForeverWindowFrameworkComponent.h / .cpp

## 职责

打碎窗户（2026-12-22）。窗的模型是 mod 指定的（`BuildingMod::windowSpecs`，见 `Core/map/building.md`“建筑窗”），Core 和这里都不认识任何具体的窗：
只用到每扇窗的位置、缩放和网格包围盒，碎了以后的样子全用主程序自带的默认资产。碎没碎记在 Core（`Building::IsWindowBroken`，随存档）。

市民和组织自己修窗还没做，见根目录 `TODO.md`。

## 什么时候碎（主程序的通用规则，不经脚本）

| 来源 | 入口 | 规则 |
|---|---|---|
| 子弹 | `UForeverWeaponComponent::FireHitscan` | 每条弹丸射线打中的组件交给 `BreakWindowAt`，是窗就碎。这一发停在窗上（`weapon_fire` 事件照发，`hit` 是窗上的命中点），下一发穿过去。只算 `FireMode::Hitscan`：相机这类没有射线的（`Custom`）和射线只用来瞄准的（`Launch`，火箭筒）不会打碎 |
| 爆炸 | `UForeverAssetFrameworkComponent::ApplyAreaDamage` | `area_damage` 执行完后 `BreakWindowsInRadius`：爆心到窗包围盒最近点不超过半径的全碎；脚本写了 `occlusion` 时，从爆心抬高 30cm 往窗中心打一条 `ECC_Visibility` 线，先碰到的不是这扇窗自己就不碎（同 `FForeverDamage::DamageArea`）|
| 扔出去的物品 | `AAssetElement::Launch` 打开物理碰撞通知，`OnThrownHit` | 一碰就碎，不看速度（用户定）。物品是物理模拟的，碰到的那一下已经被弹开，不会穿过去；窗碎了以后再扔才飞得进去 |

火箭弹、炮弹这类飞行物（mod 的蓝图，碰撞是 `WorldDynamic`）：窗的碰撞除了家具那套（人、物理物体、射线、相机）还挡 `WorldDynamic`，所以飞行物撞在玻璃上就地爆炸，再由它的 `area_damage` 把窗炸碎；不挡的话会穿过玻璃飞进楼里才炸（2026-12-22 用户发现）。碰撞是凸包的窗（外壳 ISM 自己带碰撞）没有加这一条。

窗没有血量，一下就碎。载具撞、近战不会碎。远处的窗也能打碎：窗和外壳碰撞全城常驻，不随距离增删（狙击枪射程 300 米）。

mod 的武器不用写任何脚本就能打碎窗；射线不算子弹的武器把 `fireMode` 设成 `Launch`。

## 登记和查找

- 外壳提交时（`UForeverBuildingFrameworkComponent::FlushShellInstances`）每扇窗调一次 `RegisterWindow`：记下建筑、第几扇（`Building::GetWindowInstances` 的下标）、外壳 ISM 和实例下标、世界变换、网格包围盒、所属房间、碰撞所在的组合体。全部登记完 `FinishRegistering`，把 Core 里已经碎了的（读档）直接摆成碎的，不放碎片和声音。
- 按 8 米一格的空间表存（窗的包围盒碰到哪几格就记进哪几格）。
- **认出打中了哪扇窗**：命中结果里只有组件。窗的碰撞在每栋楼的组合碰撞体里，一个组合体装好几扇窗；`BreakWindowAt` 在命中点那一格里找“碰撞组件是它、命中点落在它包围盒里（放宽 5cm）”的窗。碰撞是凸包的窗（外壳 ISM 自己带碰撞）同样按组件 + 包围盒找。
- 窗的碰撞单独成包、每个形状带窗的编号（`FCompoundCollisionItem::tag`，见 `Element/CompoundCollisionComponent.md`）：打碎时 `RemoveTag` 只删这扇窗的形状、重建它所在的那一个物理体（最多 32 个形状）。

## 打碎时做的事（`Break`）

1. Core 记上 `SetWindowBroken`。
2. **模型藏起来**：外壳 ISM 里这一个实例缩到 0.0001 倍。不删实例，别的窗的下标不变。整扇连窗框一起消失（用户定：认不出 mod 模型里哪部分是玻璃，这样最通用，人也能直接穿过）。
3. **碰撞去掉**：`UCompoundCollisionComponent::RemoveTag`。人、子弹、扔的东西之后都能穿过窗洞。
4. **发光假窗**：房间的窗换上默认的竖直薄片 `SM_Window_BrokenGlow`（1 米见方，按窗洞宽高缩放），全城一个 ISM。材质 `MI_WindowGlowBroken` 是窗玻璃主材质 `M_WindowGlass` 的实例，`Opacity=0`、`CurtainShare=0`：白天和没亮灯时完全镂空看不见；夜里房间亮灯时远看和没碎的窗一样亮；走近（`GlowNear` 15 米内）镂空到看不见，看到的是真窗洞。亮度和随机数的逐实例数据位置同外壳窗（5、6），登记给 `UForeverRoomLightFrameworkComponent::AddWindow`（带 `bPushNow`，马上写上房间现在的亮度）。走廊的窗本来不亮，不放。
5. **地上的碎玻璃**：默认网格 `SM_Glass_Debris`（一摊 110 片，每片约 6~24 厘米，占地宽 2 米、进深 0.7 米；用户嫌小，2026-12-22 从 1.5~6 厘米放大到和飞溅的碎片差不多，改大小要改 `Tools/Internal/Props/fam_glass.py` 重新生成导入）。不跟窗缩放（用户定：窗被横向拉长时碎片不能变成长条）：原样大小，窗每宽 2 米沿墙多摆一摊，交替转 180 度，全城一个 ISM，没有碰撞，显示距离 `debrisCullDistance`（80 米）。窗外一摊：从窗底往外 45cm 处向下打射线（只找 `WorldStatic`：地形、楼板、露台），最远 200 米；窗内地板上一摊（向下最远 8 米）。一直留着。读档时按碎窗重新摆。
6. **飞溅的碎片**：`AForeverGlassBurstEffect`（`Player/ForeverGlassBurstEffect.md`），离玩家镜头 `effectDistance`（100 米）以内才放。片数 = 窗面积 × `shardsPerSquareMeter`（8），6~`maxShards`（40）片；碎片也不跟窗缩放，每片各向等比，大小 = 默认网格（约 9 厘米）× `shardScale`（2.5，用户嫌小调大过）× 随机 0.6~1.6。
7. **声音**：`/Game/Asset/Core/Sound/glass_break`（`Tools/Internal/SoundGen/soundgen.py` 合成），在窗中心播，3 米内满音量、到 `soundDistance`（60 米）衰减完。

默认资产：三个网格和两个材质由 `Tools/Internal/Props/fam_glass.py`、`mats_glass.py` 生成（`/Game/Asset/Window`）。

## 预热

`FinishRegistering` 开头调一次 `Warmup`（地图上有窗才做）：加载三个默认网格和声音，编辑器版本里等网格后台编译完；把发光假窗、碎玻璃两个实例池建好并各放一个实例在地底 2 公里处，碎片特效也在那里放一次。不预热的话第一次打碎窗时会闪一下引擎的默认方块（2026-12-22 用户发现）。

## 已知限制

- 碎了的窗整扇消失，窗框不留。
- 发光假窗的颜色是固定的暖色，不跟原来那扇窗的玻璃颜色。
- 扔出去的物品碰碎窗的那一下自己会被弹开。
- 窗外的碎玻璃靠向下的射线找地面：读档时如果下面的地面还没有碰撞就不摆（窗内那一摊落在楼板上，不受影响）。
- 窗台高的窗能不能跳出去看角色的跳跃高度，这里不管。

## 依赖关系

- 依赖：`Core/map/building`（碎窗状态）、`Element/CompoundCollisionComponent`、`Framework/ForeverRoomLightFrameworkComponent`、`Player/ForeverGlassBurstEffect`。
- 被谁依赖：`UForeverBuildingFrameworkComponent`（登记）、`UForeverWeaponComponent`、`UForeverAssetFrameworkComponent`、`AAssetElement`（打碎）、`Source/Test/UE`（`components` 套件里的 `window:` 检查）。
