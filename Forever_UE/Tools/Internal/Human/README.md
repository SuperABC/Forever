# Human（人物素体）

用 bpy 脚本生成动漫风格的人物网格（一男一女）。骨骼名、层级、参考姿势照搬 UE Mannequin 的骨架，所以主程序的动画蓝图和全部动画都能直接用在它上面。

**放在哪、谁在用**（2026-12-22）：模型导入到 Sample mod 的插件里（`/Sample/Human`），带自己的骨架资产 `SK_Human`，不引用主程序 `/Game` 下的任何资产。由 Sample 的日程 mod `scheduler_sample` 指定给市民当外观（`Forever_Mod/Sample/Cpp/Sample/scheduler_sample.md`）；主程序默认的人物仍是 Mannequin 小白人加头像方块。主程序怎么接受 mod 的骨骼网格见 `Source/Forever/Player/ForeverCharacter.md`“身体”。

用户看过后明确说外观还不行。这套“用数学形状拼、再提取网格”的做法能保证骨架、蒙皮、变形目标、导入流程都对，外观质量有上限，达不到手工建模的动漫角色；调过的方向和用户的具体意见记在 `head.py`、`body.py` 的注释里。

## 产物

| 资产 | 说明 |
|---|---|
| `/Sample/Human/Mesh/SKM_Human_Male`、`SKM_Human_Female` | 骨骼网格，3 级 LOD，两个变形目标 |
| `/Sample/Human/Mesh/SK_Human` | 骨架。物理资产不带（2026-12-23）：导入时自动生成的那份刚体少、关节全是默认限制，倒地很僵硬，`import_human.py` 的 `drop_physics` 会删掉它；主程序做布娃娃时借默认身体的。只想去掉现有网格上的物理资产、不重新导入：`set HUMAN_ONLY=physics` 再跑 `import_human.py` |
| `/Sample/Human/Texture/T_Human_Male_D`、`T_Human_Female_D` | 头部贴图 2048x1024：眉毛、睫毛、嘴，其余全白；A 通道是粗糙度 |
| `/Sample/Human/Texture/T_Human_Eye` | 眼睛贴图 256x256；A 通道是虹膜区域 |
| `/Sample/Human/Material/M_Human_Skin`、`M_Human_Hair`、`M_Human_Eye` | 母材质 |
| `MI_Human_Skin_*`、`MI_Human_Hair_*`、`MI_Human_Eye_*` | 材质实例，男女各一个 |

面数（三角形）：男女都约 1.5 万（LOD0），LOD1 约 6300、LOD2 约 2500。Mannequin 是 92178 / 26998 / 12998。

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

- **重复导入是原地覆盖**，母材质已存在就原样留着。要改母材质的节点图：关着编辑器删掉插件里 `Content/Human/Material/M_Human_*.uasset`，再跑导入。（被 C++ 构造函数用 `ConstructorHelpers` 引用的资产是常驻对象，无界面脚本里删它们或清空它们的材质节点，编辑器会断言 `!IsRooted()` 崩掉；人物模型放在主工程时踩过。）
- **平滑并集会鼓包**：两个形状的表面离得近时，平滑并集会往外多鼓出平滑半径的四分之一。肘、膝用很小的半径；躯干筒的下端收进大腿里。
- **材质参数名**照渐隐模板能认的起（`BaseColorTexture`、`Tint`、`Roughness`），市民渐显渐隐时颜色才对，见 `Source/Forever/Element/StreamFadeMaterials.md`。
- `make_human.py` 生成时会自检眼球有没有穿出脸皮，日志里的 `eye cover ... thinnest cover` 是眼皮最薄处的厚度。

## 留给逻辑的接口

下面这些已经在网格和材质里，主程序还没有代码用到(身高除外)。

- **材质段**（槽名）：`Head`、`Torso`、`Hips`、`UpperArms`、`Forearms`、`Hands`、`Thighs`、`Calves`、`Feet`、`Hair`、`Eye`。前九个用同一个皮肤材质实例，分开是为了以后穿衣服时把盖住的部位隐藏（`ShowMaterialSection`）。头发现在和身体在同一个网格里，做换发型时再拆。
- **素体**：不带任何衣服，也没有性器官和乳头细节。
- **变形目标**（基础形状是成年人，拉到 1 是没发育的样子）：
  - `Immature`：女性平胸、胯窄、腰不收；男性肩窄、上臂细。
  - `ChildFace`：下巴短而窄、脸颊圆、鼻子小、眉骨平。
- **材质参数**：皮肤 `Tint`（肤色）；头发 `Tint`、`Roughness`；眼球 `IrisTint`（给虹膜染色，白色 = 贴图本来的棕色）、`Glow`。
- **身高**已经实现(2026-12-22)：成年身高是市民的基础属性，按年龄的成长曲线在 Core(`Source/Core/populace/citizen.md`“身高体重”)，UE 把角色等比缩放到这个身高。本网格的高度按包围盒顶算(含头发，约 185 厘米)。孩子的头身比例还没处理：设想是在动画蓝图的 C++ 父类 `UForeverCharacterAnimInstance` 里按年龄改骨骼缩放，没实测过。
