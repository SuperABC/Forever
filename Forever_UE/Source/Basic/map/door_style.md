# door_style：门的公共登记

`door_style.h` 只有内联函数，建筑 mod 和房间 mod 都用它登记“门洞标签 → 门”，不再各写各的路径。

- 住宅入户门`home`(2026-12-18)：网格只有门框加一扇门(建模 1.2×2.4 米)，`fixedWidth`=0.2、`fixedHeight`=0.3：门洞固定 2×3 米(用户 2026-12-18 定，模板里不是这个尺寸的也改成这样)，网格按门洞缩放。
- 车库门的`DoorSpec::fixedWidth`=0.6(6米)：模板里车库开口有十几米宽，Core 按这个宽度在开口中间挖一个 6 米的门洞放门，两边补成墙(见`Source/Core/map/building.md`"门窗洞口")。
- `Make(mesh, lift)`：`/Game/Asset/Door/Mesh/<mesh>` + 动画类 `/Script/Forever.DoorNativeAnimInstance`（不用动画蓝图，按骨骼名驱动，见 `Source/Forever/Element/DoorNativeAnimInstance.md`）。`lift=true` 是上掀门：厚度跟高度一起缩放，开门时间 1.6 秒。
- `Register(specs)`：登记下表的全部标签。房间 mod 没登记的标签，Core 会退回建筑 mod 的登记（`Building::BuildDoors`）。
- `Gate()`：园区大门。园区门没有洞高，高度跟宽度一起缩放。

| 标签 | 网格 | 标称洞口(宽×高，米) | 骨骼 | 用在哪 |
|---|---|---|---|---|
| `home` | `SKM_Door_Home` | 2.0 × 3.0 | `leaf` | 住宅入户门（深色木门，两侧窄侧窗，上面亮子） |
| `plain` | `SKM_Door_Home` | 1.2 × 2.4（不固定，按洞缩放） | `leaf` | 只有门框和一扇门的平板门；别墅房门、别墅放不下玻璃门的露台门 |
| 别墅`entrance` | `SKM_Door_HomeDouble` | 2.0 × 3.0 | `leaf_l`、`leaf_r` | 别墅入户门（深色木门套、两扇实木镶板门、上面两块实木亮子；只在 `building_residence_low` 里登记） |
| `room` | `SKM_Door_Room` | 2.0 × 3.0 | `leaf` | 室内房门、店铺后门（浅色木门） |
| `office` | `SKM_Door_Office` | 2.0 × 3.0 | `leaf` | 办公室门（木门带竖条视窗，磨砂侧窗） |
| `terrace`、`exit` | `SKM_Door_Terrace` | 2.0 × 3.0 | `leaf` | 通露台的门、通室外的侧门（单开玻璃门） |
| `entrance` | `SKM_Door_Entrance` | 4.0 × 3.0 | `leaf_l`、`leaf_r` | 建筑主入口（双开玻璃门） |
| `garage` | `SKM_Door_Garage` | 4.0 × 3.0 | `panel` | 别墅车库（上掀门） |
| 园区门 | `SKM_Door_Gate` | 8.0 × 2.6 | `leaf_l`、`leaf_r` | 铁艺双开大门 |

- 门网格是骨骼网格，按洞口大小不等比缩放（见 `Source/Core/map/door.md`）。单开门的门扇在洞口正中，两侧是固定的侧板或侧窗；固定部分（侧板、亮子、门柱）在物理资产里有碰撞，门扇的碰撞跟着动画走。
- 模型由 `Tools/Internal/Props/fam_door.py` 生成，`import_props.py`（材质）+ `import_rigs.py`（骨骼网格和物理资产）导入。
- 哪个门洞打什么标签由 `Tools/Internal/Building/tag_layouts.py` 按几何决定（规则见该目录 `README.md` 的“门”）：通阳台、敞开店面、走廊之间、楼梯口不放门；装门的洞一律 3 米高。别墅的门是按户型手工定的。
- 别墅入口 `building_residence_low` 把 `entrance` 改登记成 `SKM_Door_HomeDouble`(双开实木门，2026-12-19；之前是单扇的 `SKM_Door_Home`)。
- 带侧板/亮子的门(`room`/`office`/`terrace`/`entrance`)整体按洞缩放，门扇大约占洞宽的一半、洞高的四分之三，洞小了人就过不去(人的胶囊直径 0.84 米、高 1.92 米)。所以这些门的洞至少要有标称尺寸；窄门洞用 `plain`(门扇占洞宽约 84%)。
- 别墅的门(2026-12-19)：房门全改 `plain`、洞宽固定 1.2 米(绝对值，不随楼体缩放)、高 2.5 米；入户门洞宽固定 1.4 米(2026-12-19 改双开门后是 2.0 宽 × 3.0 高，c、d 两套 1.8 宽)；露台门在墙够长时是 2×3 米玻璃门(`terrace`)，墙太短(三处)改 `plain` 1.2 米。中心基本不动，挪了的几处门洞上的行人导航节点跟着挪了。

## 已知限制

- 车库门只是绕顶边翻平，不会收到顶上。
- 闭门器摇臂跟着门扇走，不连门框上的滑轨。
