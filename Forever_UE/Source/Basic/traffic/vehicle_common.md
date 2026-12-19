# vehicle_common.md：Basic 载具模型资产的做法(材质合并和 LOD)

只有文档，没有代码。Basic 的全部载具 mod(`vehicle_*`)用的模型都按这里的做法生成；别的 mod 作者的载具可以参考，
引擎不要求、也不替作者做(运行时没法合并材质或生成 LOD)。2026-12-19 起。

## 为什么

载具是骨骼网格，每个材质槽是一个独立的绘制段：主画面画一次，阴影里按页再画一次，GPU 蒙皮也按段做。
原来每辆车 12~30 个槽，路口 80 辆车每帧上千次绘制。合并后每辆车只剩 2 个槽(不透明部分 + 车窗玻璃)，
远处再换减面的 LOD，画面不变。

## 做法

模型由 `Tools/Internal/Props` 的 bpy 脚本生成(`fam_auto.py` 私家车、`fam_truck.py` 卡车和公交、`fam_craft.py` 飞机/船/火车车厢)，
材质用 `Tools/Internal/Furniture/materials.py` 的家具材质表：每个材质 = 一套 1024 的平铺贴图(颜色/法线/ORM) + 颜色乘数、
粗糙度、法线强度、磨损、自发光、平铺尺寸这几个参数。

1. **导出时合并**(`Tools/Internal/Props/packed.py`、`Furniture/flib.py` 的 `export_glb(pack=...)`)：类别表 `kinds.KINDS` 里
   `packed=True` 的类别(`vehicle` 骨骼网格、`vehicle_static` 静态网格)，"普通家具材质"的面全部并进一个槽 `VehiclePacked`，
   每个面的材质编号写进第二套 UV 的 x(`TEXCOORD_1.x`，整数，半精度 UV 下 2048 以内都是精确的)。
   车窗玻璃、车灯、发光、图集(印刷品、屏幕)、抖动镂空这些特殊材质不合并，照旧各自一个槽。
2. **编号表** `Tools/Internal/Props/packed_palette.json`：`materials`(材质名，下标就是编号)、`textures`(贴图套名，下标就是贴图数组的层)。
   **只增不删**：导出遇到新材质/新贴图套就接在末尾写回，已有车的编号不变，不用重新导出别的车。要随 git 提交。
3. **导入时建主材质**(`import_props.py` 的 `build_vehicle_packed`，masters 步骤每次都重建)：
   - 三张贴图数组 `/Game/Asset/Vehicle/Material/TA_VehiclePacked_{D,N,ORM}`：编号表里每个贴图套一层，取自 `/Game/Asset/Room/Texture` 的
     `T_<套>_{D,N,ORM}`，烘焙上限 512(`PACKED_ARRAY_SIZE`)。用编辑器工具 `UForeverAssetTools::BuildTextureArray` 建(见 `Source/ForeverTools/ForeverTools.md`)。
   - 主材质 `/Game/Asset/Vehicle/Material/M_VehiclePacked`：三个 Custom 节点按 UV1.x 查参数表(每个材质三行 float4：颜色和贴图层、
     粗糙度乘数/加数/法线强度/磨损、平铺尺寸/自发光)，参数表在建材质时按编号表写成常量数组。坐标 = UV0 × 平铺尺寸，加上贴图层，
     从三张数组取样，后面是和家具主材质 `M_Furniture` 一样的表面公式(颜色 × 乘数，顶点色 G 磨损提亮，顶点色 R 遮蔽)。
     所有合并的车共用这一个主材质(着色器只有一份)。
   - **每辆车一个材质实例** `MI_<车>_Packed`(`packed.make_instance`)，只多一个 `BaseColor` 参数=这辆车合并部分按面积加权的平均颜色
     (导出时 `flib.export_glb` 统计每种材质的面积，写进 props.json 的 `packed_area`)。主材质画画面时不用它(乘 0 接进去)，
     只是让流式渐显渐隐能认出颜色：UE 的 `UStreamFadeMaterials` 渐变时把材质临时换成通用模板，按参数名(`BaseColor` 最优先)猜颜色，
     合并材质里没有普通颜色贴图，不加这个参数渐变时整辆车是默认灰。
   - `import_rigs.py`/`import_props.py` 遇到槽名 `VehiclePacked` 就接这个实例，其余槽照常按槽名接材质。
4. **LOD**(`packed.LODS`)：LOD1 = 40% 三角形、屏幕尺寸 0.3 切换；LOD2 = 12%、0.1 切换。
   - 骨骼网格：`import_rigs.py` 导入后调 `UForeverAssetTools::GenerateSkeletalLods`(引擎的骨骼网格减面；刚性蒙皮，每个面整块绑一根骨骼，
     减面不跨部件)。
   - 静态网格(火车车厢，非 Nanite)：`import_props.py` 用 `StaticMeshEditorSubsystem.set_lods`，2000 面以下的(灯罩)不做。

## 重新生成

```
..\bpy_env\Scripts\python.exe make_props.py <输出目录> --family fam_auto,fam_truck,fam_craft
```

然后关着编辑器依次跑 `import_props.py`、`import_rigs.py`(都设 `PROPS_DIR=<输出目录>`)、`make_vehicle_actors.py`，
命令见 `Tools/Internal/Props/README.md`。只改了某一辆车的建模，加 `--only`/`PROPS_ONLY`/`VEHICLE_ONLY` 只做那一辆；
masters 步骤会按最新的编号表重建主材质和贴图数组(新材质才需要)。

## 限制

- 只合并"一套平铺贴图 + 参数"的普通材质；新加一种特殊材质(比如带图集的贴花)会多一个槽。
- 编号表加了新材质，主材质要重建一次(着色器重新编译)；编号上限受参数表常量数组大小影响，几百个没问题。
- 贴图数组和家具共用的同名贴图是两份(数组 512，家具 1024)，多占约 10MB 显存。
- 渐变(160 米外淡入淡出的那一两秒)显示的是整车平均颜色的纯色，没有分部件的颜色。
- Sample mod 的坦克(`sample_vehicle` 类别)不合并，那是 mod 自己的资产。

## 依赖关系

- 依赖：`Tools/Internal/Props`(`packed.py`、`kinds.py`、`make_props.py`、`import_props.py`、`import_rigs.py`)、`Tools/Internal/Furniture/flib.py`、
  `Source/ForeverTools`(`BuildTextureArray`、`GenerateSkeletalLods`)。
- 被谁依赖：`vehicle_*.md` 各载具 mod 的模型都按这里生成。
