# Tools/Internal/Furniture：家具和设备资产

房间里所有的家具、店铺陈设、设备、屋顶机组(244 件，2026-12-16 全部重做)都由这里的脚本生成：用 Blender 的 Python 包(bpy)程序建模，贴图也是程序画的，不用任何第三方素材。改一件就改脚本里对应的函数，重新生成、重新导入。

## 文件

| 文件 | 作用 |
|---|---|
| `textures.py` | 31 套可平铺材质贴图(1K：颜色、法线、遮蔽/粗糙/金属)，纯 numpy |
| `prints.py` | 5 张图集(1K)：商品包装、书、海报挂画、屏幕画面、标牌。名字都是编的，没有真实品牌 |
| `materials.py` | 材质实例表：名字 → 贴图套 + 颜色和调节项。Blender 预览和 UE 导入读同一张表 |
| `flib.py` | 建模公共库：倒角盒、车削、扫掠、软垫、枕头、布料模拟、叶片、印刷品、柜门拉手、碰撞体；收尾时烘遮蔽和棱边磨损到顶点色 |
| `fam_*.py` | 各类家具：home 住宅、common 通用、office 办公、shop 店铺、food 餐饮、storage 超市仓库、industry 农牧工厂、station 车站、roof 屋顶露台、yard 室外院子、lamp 房间顶灯 |
| `make_furniture.py` | 主程序：生成 glb、`furniture.json`、布局用的尺寸表头文件、预览图 |
| `contact.py` | 把预览图拼成总览 |
| `import_furniture.py` | 导入 UE：贴图、主材质、材质实例、网格(一律开 Nanite)、简单碰撞 |
| `inspect_furniture.py` | 导入后核对 |
| `make_room_lamps.py` | 给四种顶灯建灯蓝图 `/Game/Asset/Basic/Room/Lamp/BP_Lamp_*`(光源参数在这里改)，导入网格之后跑 |
| `make_preview_data.py`、`preview.html` | 房间布局的俯视预览页(见 `Source/Test/Mod/ModTest.md`) |

## 步骤

建模要一个装了 bpy 的虚拟环境(只有生成资产时用，游戏不依赖)：

```powershell
python -m venv Tools\Internal\bpy_env
```
```powershell
Tools\Internal\bpy_env\Scripts\python.exe -m pip install --only-binary=:all: bpy==4.5.18 pillow
```

1. 贴图(普通 Python，要 numpy 和 pillow)：`python textures.py <工作目录>/Texture`、`python prints.py <工作目录>/Texture`。改了某几套可以只写套名。
2. 网格：设环境变量 `FURN_TEX=<工作目录>/Texture`(默认本目录下的 `Texture`)，用虚拟环境的 python 跑
   `make_furniture.py <工作目录>/glb --header <Forever_UE>/Source/Basic/map/room_furniture_catalog.h`。
   只做几件：`--only Bed_,Sofa3_A`；看效果：`--preview <目录>`，加 `--hits` 另出一张叠着碰撞体的。尺寸表变了要重编 Basic。
3. 导入：关掉编辑器，设 `FURNITURE_DIR=<工作目录>/glb`，跑 `import_furniture.py`(命令在文件头)。只导几件用 `FURNITURE_ONLY`，只改碰撞用 `FURNITURE_COLLISION_ONLY=1`。
4. 核对：同样的方式跑 `inspect_furniture.py`，没有 `BAD` 才算过。

## 约定

- 单位米；+X 是正面，-X 靠墙，+Z 朝上，原点在底面中心；+Y 是站在正面前方看时的右手边(导入后 UE 的 Y 取反，字不会镜像)。
- `@asset(名字, (进深, 宽, 高))` 登记一件，成品会缩放到正好这个占地。布局代码按尺寸表摆，**占地改了要看布局还合不合适**。布局占地和网格不一样的(遮阳伞)在 `make_furniture.py` 的 `FOOTPRINT` 里另给。
- 碰撞和外形写在一起：`a.hit(...)` 盒子(可旋转)、`a.hit_capsule(...)` 胶囊，1~7 个；什么都不写就是整个包围盒；`a.no_hit()` 不挡人。
- 材质只能用 `materials.py` 里有的名字；加新材质就在那里加一行，再跑一次导入的 `materials` 部分。
- 顶点色 R=遮蔽：采样点从三角形的角往中间收 35%，而且一个角再黑也不低于同面最亮角的六成。直接在角点采样会出问题——嵌板、书脊的角埋在边框里，采到全黑，插值后整块面发黑。
- 层高 4 米的房间里，按 1.5 倍摆放后家具不能高过 3.6 米，也就是模型高度不超过 2.4 米，超过的会被布局库跳过(背景布原来 2.6 米，照相馆里就一直摆不出来)。
- **全部开 Nanite**。Nanite 不支持半透明，玻璃用 `M_FurnitureGlass` 抖动镂空做出透明感，靠时间抗锯齿抹平(噪声是自己写的、按帧偏移；引擎自带的 DitherTemporalAA 在 Nanite 里不随帧变化，会留下固定的白点)，多层玻璃叠在一起会发白，所以有几件(机柜、售货机)干脆没装玻璃。
- 命令行建的材质要显式勾上"用于实例化网格"和"用于 Nanite"，否则独立运行的游戏里会变成引擎默认的灰色(导入脚本已经设了)。
