# ForeverGlassBurstEffect

## 职责

窗被打碎时飞溅的碎片（纯视觉，一次性）。由 `UForeverWindowFrameworkComponent::Break` 生成，`duration`（2.5 秒）后自己销毁。

## 关键设计

- **和窗的模型无关**：只知道窗洞底边中点、朝向、宽高和室外方向。碎片是主程序自带的一片默认网格 `SM_Glass_Shard`，一个 ISM 装所有碎片。
- **不开物理**：`Tick` 里自己算抛物线和自转，`BatchUpdateInstancesTransforms` 一次写回。每片落到“窗外地面”或“窗内地板”的高度（调用方用射线找好传进来）就平躺着停住，最后 `fadeSeconds`（0.5 秒）缩小到没有；地上留着的是窗户组件摆的那一摊常驻碎玻璃。
- **方向**：冲击方向只取垂直于窗面的那一份。85% 的碎片顺着它飞到窗的另一侧，其余溅回来；没有方向（零向量）就两边各掉一些。
- 没有碰撞、不投影。同爆炸特效，不用 Niagara。

## 依赖关系

- 依赖：`/Game/Asset/Core/Window/Mesh/SM_Glass_Shard`（`Tools/Internal/Props/fam_glass.py`）。
- 被谁依赖：`UForeverWindowFrameworkComponent`。
