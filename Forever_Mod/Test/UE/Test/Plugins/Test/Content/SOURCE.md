# Test mod 的第三方资产来源与许可

这个插件目录(`Forever_Mod/Test/UE/Test/Plugins/Test/Content`，游戏里是 `/Test/...`)里用到的第三方资产。mod 自己带的资产，来源说明就放在 mod 里；主程序的清单在 `Forever_UE/Content/3rdParty/SOURCES.md`，不再记这里的东西。往这个目录加新的第三方资产时在下面补一行。

本文件不是 UE 资产，不会被 cook 进 pak。

## 许可说明

- **CC-BY（CC BY 4.0）**：可以商用、可以修改，**必须署名**（作品名、作者、来源链接、许可链接，改过的要注明已修改），见 https://creativecommons.org/licenses/by/4.0/ 。署名一般放在游戏的制作人员名单 / 致谢里，下面"署名清单"可以直接用。

## 资产清单

| 文件夹 | Fab 商品 | 作者 | 许可 | 免费商用 | 用在哪、改了什么 |
|---|---|---|---|---|---|
| `Mohar` | [Mohar](https://www.fab.com/listings/caa6e576-14b7-4717-9fa6-6b482ee5828c) | Francesco Coldesina | CC-BY（Fab 库里记录的许可，2026-12-05 核对） | 可以，需署名 | `building_mohar` 小楼的成品模型。**已修改**(模型改过，具体改动没有记录在案)。2026-12-09 从主工程 `Content/3rdParty/Mohar` 搬过来，游戏里按地块等比缩放 |
| `T-34-85` | [KCISA - T-34-85](https://www.fab.com/listings/8aa6220b-b15a-4f90-b614-ee1756230671)（短链接 https://fab.com/s/c5b4e96ed2a9 ） | kcisa | CC-BY（2026-12-10 商品页显示的许可；Fab 库里实际领取到的许可没有核对） | 可以，需署名 | `vehicle_tank` 坦克。**已修改**：原来的静态网格重新拼成一个带骨骼的整车(去掉天线、合上指挥塔舱盖、主炮放平、加了炮塔/炮管/轮子/履带板骨骼)，贴图从 4096 降到 2048/1024，原静态网格和演示地图已删。流程见迷你工程的 `Scripts/TANK.md`。`Actor`、`Effects` 两个子文件夹里的蓝图和特效是我们自己做的，不属于这个商品 |
| `RPG7` | [RPG7](https://www.fab.com/listings/ada63d7d-f86c-425e-8b8b-e3f79602863d) | Max3d | Fab 标准（个人） | 可以 | `weapon_rpg` 火箭筒的发射器和火箭弹。**已修改**：原模型拆成空发射器 `SM_RPG7_Launcher` 和截尾火箭弹 `SM_RPG7_Rocket`(`Scripts/split_rpg7.py`、`import_rpg7.py`)。2026-12-11 从主工程 `Content/3rdParty/RPG7` 搬过来；`Actor`、`Effects`、`Sound`、`UI` 子文件夹是我们自己做的，不属于这个商品 |

## 署名清单（CC-BY 4.0）

发行带这个 mod 的版本时放进制作人员名单 / 致谢。格式：作品名 by 作者（来源），CC BY 4.0；用了改过的版本就加"（已修改）"。

- "Mohar" by Francesco Coldesina, https://www.fab.com/listings/caa6e576-14b7-4717-9fa6-6b482ee5828c , CC BY 4.0（已修改）
- "KCISA - T-34-85" by kcisa, https://www.fab.com/listings/8aa6220b-b15a-4f90-b614-ee1756230671 , CC BY 4.0（已修改）

许可链接：https://creativecommons.org/licenses/by/4.0/
