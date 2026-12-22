# Human（人物素体）

用 bpy 脚本生成游戏里的人物网格（一男一女），替换原来的 UE Mannequin 小白人。网格绑在 Mannequin 的骨架 `SK_Mannequin` 上（骨骼名、层级、参考姿势照搬），所以动画蓝图 `ABP_Unarmed`、全部现成动画、脚部 IK、布娃娃的物理资产都不用动。

只做了模型，没做任何外观逻辑：所有男性一个样、所有女性一个样，不按年龄变。留给逻辑用的接口见最后一节。

**现状(2026-12-22)**：第二版改成了动漫风格(大眼、小鼻小嘴、一缕缕的发束)，但用户看了明确说太丑。这套"用数学形状拼、再提取网格"的做法能保证骨架、蒙皮、变形目标、导入流程都对，外观质量有上限，达不到手工建模的动漫角色。下面"做法"里讲五官和头发的几条已经和代码不完全一致，以 `head.py`、`body.py` 里的注释为准：眼睛是贴合脸弧度的一块平球冠配动漫瞳孔贴图，头发是一层薄底加二十多缕顺着头型弯下来的发束(`lock()`)，皮肤、头发、眼睛的材质实例都是男女各一个，男女各约 1.5 万三角形。

## 产物

| 资产 | 说明 |
|---|---|
| `/Game/Asset/Characters/Human/Mesh/SKM_Human_Male`、`SKM_Human_Female` | 骨骼网格，3 级 LOD，两个变形目标 |
| `/Game/Asset/Characters/Human/Texture/T_Human_Male_D`、`T_Human_Female_D` | 头部贴图 2048x1024：眉毛、上眼线、嘴唇、腮红，其余全白；A 通道是粗糙度 |
| `/Game/Asset/Characters/Human/Texture/T_Human_Eye` | 眼球贴图 128x128；A 通道是虹膜区域 |
| `/Game/Asset/Characters/Human/Material/M_Human_Skin`、`M_Human_Hair`、`M_Human_Eye` | 母材质 |
| `MI_Human_Skin_Male/Female`、`MI_Human_Hair_Male/Female`、`MI_Human_Eye` | 材质实例 |

面数（三角形）：男女都是 LOD0 14936、LOD1 约 6300、LOD2 约 2500。原来的 Mannequin 是 92178 / 26998 / 12998。

身高：男 180.6 厘米、女 179.9 厘米（沿用 Mannequin 两副骨架各自的比例，没有改骨骼位置）。

## 流程

都在本目录下跑，编辑器要关着。

1. **导出参考骨架**（只在 Mannequin 资产变了以后才要重跑）
   ```
   UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<绝对路径>/dump_reference.py" -unattended -stdout -FullStdOutLogOutput -nosplash
   ..\bpy_env\Scripts\python.exe ref_npz.py
   ```
   输出到 `Saved/Human/ref`（不进 git）：每个网格一份骨骼表 JSON（局部和全局变换）和一份 npz（Mannequin 的顶点、三角形、权重）。
2. **生成**
   ```
   ..\bpy_env\Scripts\python.exe make_human.py [输出目录] [--sex male|female] [--only head] [--draft] [--no-render]
   ```
   默认输出到 `Saved/Human/out`：两个 GLB、三张贴图、`human.json`、`prev/` 下的预览图。一男一女全流程约 80 秒。`--only head` 只出头部预览（调脸时用，约 40 秒）；`--draft` 降低提取精度。需要 `scikit-image`：`bpy_env` 不进 git，新机器上要装一次 `..\bpy_env\Scripts\python.exe -m pip install scikit-image`。
4. **动画蓝图父类**(只需一次，已做)：`reparent_anim_blueprint.py` 把 `ABP_Unarmed` 的父类换成 C++ 的 `UForeverCharacterAnimInstance`(走路两腿收窄，见 `Source/Forever/Player/ForeverCharacterAnimInstance.md`)。

3. **导入**
   ```
   UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<绝对路径>/import_human.py" -unattended -stdout -FullStdOutLogOutput -nosplash
   ```
   日志前缀 `HUMAN`，最后一行 `done ok` 才算成功。

## 做法

- **形状**（`sdf.py`、`body.py`、`head.py`）：身体和头都是隐式曲面——一堆球、椭球、圆台、沿骨骼的肢体、分层截面的筒，做平滑并集和挖除。所有形状挂在参考骨架的关节位置上。只定义左半边，右半边镜像。
- **网格**（`meshing.py`）：行进立方体提取（身体 3 毫米、头 1.25 毫米），Blender 的塌边减面。头和身体是两块，在脖子中段缝合。法线直接取隐式曲面的梯度，所以减面以后明暗仍然平滑。
- **蒙皮**：每个顶点取 Mannequin 网格上最近的点，插值它的权重，再做两遍平滑、每顶点留 4 根骨骼。下巴以上整个头 100% 绑头骨骼。
- **五官**：鼻、唇、眼窝、眼裂、耳朵是几何；眼球是单独的球冠；眉毛、眼线、嘴唇颜色画在贴图上，贴图乘在肤色上。头部 UV 是绕头一圈的柱面展开，身体的 UV 全部指到贴图底部的空白处。
- **头发**：颅骨外扩一层再按发际线裁，男短发、女齐下巴的短发，各一款。
- **GLB**：手写的 glTF，骨骼节点的局部变换逐根照抄参考骨架。导入时把 Interchange 管线的骨架指定成 `SK_Mannequin`，不新建骨架。

## 调整时要知道的

- **重复导入只能原地覆盖**：两个网格被 `AForeverCharacter` 的构造函数引用着，是常驻对象。删它们、或者清空它们用到的母材质的节点，编辑器会断言崩掉（`!IsRooted()`）。所以 `import_human.py` 不删任何已有资产，母材质已存在就原样留着。要改母材质的节点图：关着编辑器删掉 `Content/Asset/Characters/Human/Material/M_Human_*.uasset`，再跑导入。
- **平滑并集会鼓包**：两个形状的表面离得近时，平滑并集会往外多鼓出平滑半径的四分之一。肘、膝用很小的半径；躯干筒的下端收进大腿里。
- **材质参数名**照渐隐模板能认的起（`BaseColorTexture`、`Tint`、`Roughness`），市民渐显渐隐时颜色才对，见 `Source/Forever/Element/StreamFadeMaterials.md`。
- `make_human.py` 生成时会自检眼球有没有穿出脸皮，日志里的 `eye cover ... thinnest cover` 是眼皮最薄处的厚度。

## 留给逻辑的接口

这些都已经在网格和材质里，但主程序还没有任何代码用到。

- **材质段**（槽名）：`Head`、`Torso`、`Hips`、`UpperArms`、`Forearms`、`Hands`、`Thighs`、`Calves`、`Feet`、`Hair`、`Eye`。前九个用同一个皮肤材质实例，分开是为了以后穿衣服时把盖住的部位隐藏（`ShowMaterialSection`）。头发现在和身体在同一个网格里，做换发型时再拆。
- **素体**：不带任何衣服，也没有性器官和乳头细节。
- **变形目标**（基础形状是成年人，拉到 1 是没发育的样子）：
  - `Immature`：女性平胸、胯窄、腰不收；男性肩窄、上臂细。
  - `ChildFace`：下巴短而窄、脸颊圆、鼻子小、眉骨平。
- **材质参数**：皮肤 `Tint`（肤色）；头发 `Tint`、`Roughness`；眼球 `IrisTint`（给虹膜染色，白色 = 贴图本来的棕色）、`Glow`。
- **身高成长曲线**（和用户商定的设计，未实现）：身高 = 该年龄的标准身高 × 市民自己的身高系数；标准身高按月线性插值，15 岁以后不变。

  | 年龄 | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 |
  |---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
  | 男 (cm) | 50 | 76 | 88 | 97 | 104 | 111 | 118 | 124 | 130 | 136 | 141 | 147 | 154 | 162 | 169 | 175 |
  | 女 (cm) | 49 | 74 | 86 | 95 | 103 | 110 | 116 | 122 | 128 | 134 | 141 | 148 | 154 | 159 | 163 | 165 |

  孩子不是等比缩小：整体缩到目标身高后头骨骼再放大、腿和手臂相对缩短（0 岁约 4 头身，6 岁约 6 头身，15 岁 7.5 头身）。设想的做法是给动画蓝图换一个 C++ 父类，在出姿势之后改骨骼缩放（引擎的 `FAnimInstanceProxy::Evaluate_WithRoot` 可以重写），没实测过。注意网格本身是 180 厘米高，要先缩到 175 / 165。
