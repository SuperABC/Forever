# Tools/Internal/NightSky：夜空贴图和天穹材质

给`UForeverSkyFrameworkComponent`的天穹(星空+月亮)生成资产，用法见`Source/Forever/Framework/ForeverSkyFrameworkComponent.md`"夜空"一节。

| 文件 | 作用 |
|---|---|
| `make_night_sky.py` | numpy 生成 `T_NightStars.hdr`(4096x2048 经纬度星图，含银河)和 `T_Moon.png`(512x512 月面反照率)，另出一张 `preview_stars.png` 看效果 |
| `build_night_sky.py` | 无界面 UE：把引擎的天空球复制成 `/Game/Asset/Core/Sky/Mesh/SM_SkyDome`(引擎内容按路径加载不会被打包)，导入两张贴图到 `/Game/Asset/Core/Sky/Texture`(经纬度 HDR 自动变成立方体贴图)，生成天穹材质 `/Game/Asset/Core/Sky/Material/M_NightSky` |

## 步骤

1. `python make_night_sky.py <输出目录> [--seed N]`(要 numpy、pillow)。星星数量、银河宽度、月海和环形山都在脚本里调。
2. 关掉编辑器，`set NIGHT_SKY_DIR=<输出目录>`，跑
   `UnrealEditor-Cmd.exe <Forever.uproject绝对路径> -ExecutePythonScript="<绝对路径>/Tools/Internal/NightSky/build_night_sky.py" -unattended -stdout -FullStdOutLogOutput -nosplash`，
   日志最后是 `NIGHTSKY done ok` 才算成功。材质会删掉重建。

## 材质

- 不受光、作为天空(Is Sky)、双面。自发光 = 大气亮度(`SkyAtmosphereViewLuminance`) + 0号大气光圆盘×`SunDiskScale` + 自定义节点画的星星和月亮。
  天穹挡住了原来大气直接画天空的位置，所以大气和太阳圆盘要在材质里自己画。
- 参数全部由天空组件每帧写：`NightFactor`、`StarBrightness`、`StarAxisX/Y/Z`(天球坐标系三个轴的世界方向，Z=北天极)、`MoonDirection`/`SunDirection`(世界空间单位向量，从相机指向月亮/太阳)、
  `MoonAngularRadius`(弧度)、`MoonBrightness`、`SunDiskScale`。贴图参数 `StarsTexture`(立方体)、`MoonTexture`。
- 星星：视线投影到天球坐标(`StarAxisX/Y/Z`)再取立方体贴图，贴近地平线变暗；月亮：圆盘内按球面法线和太阳方向算明暗(月相)，暗面留一点地照，圆盘挡住后面的星星。
