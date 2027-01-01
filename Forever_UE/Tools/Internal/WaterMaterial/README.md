# WaterMaterial

用编辑器 Python 生成 `Content/Asset/Terrain/Water/` 下的水面资产。波浪公式读自 `Source/Forever/Water/WaterWave.inc` 并内联进 Custom 节点。

| 资产 | 内容 |
|---|---|
| `MPC_Water` | C++ 每帧写的参数，清单和含义见脚本里的 `MPC_SCALARS`/`MPC_VECTORS` |
| `MF_WaterSurface` | 材质函数：世界坐标 + 浪幅系数 + 层数 → 水面高度(厘米)、顶点偏移、法线(`Normal` 输出保留给别的材质/mod 用，`M_WaterSurface` 自己不再用它) |
| `M_WaterSurface` | 水面材质=引擎 Water 插件的 `Water_Material` 复制一份，在最后接上我们的波浪和背面处理 |
| `MI_WaterSurface` | 水面网格实际用的实例=插件的 `Water_Material_CustomMesh` 复制一份，父级改成 `M_WaterSurface` |
| `PP_Underwater` | 水下后处理：视线起点在水面下的像素，按水中路径做吸收和雾 |
| `M_WaterRippleStep` | 交互波纹的模拟：读上一张状态图集，把波动方程推进一步(`UForeverRippleFrameworkComponent` 每帧往另一张图集上画) |
| `M_WaterRippleStamp` | 交互波纹的注入：把一个扰动(砸一下、在水里挪动)加进状态图集，加法混合，强度编码走顶点色；`MaxHeight` 标量由 C++ `UForeverRippleFrameworkComponent::kStampMax` 创建实例时写入 |

## 运行（编辑器必须关闭）
```
UnrealEditor-Cmd.exe C:/Workspace/UE5/Projects/Forever/Forever_UE/Forever.uproject -ExecutePythonScript=C:/Workspace/UE5/Projects/Forever/Forever_UE/Tools/Internal/WaterMaterial/build_water_assets.py -unattended -nosplash -stdout -FullStdOutLogOutput
```
- uproject 必须绝对路径；日志找 `[build_water_assets] finished OK`，有 `PROBLEM` 行就是没建好。
- 着色器编译错误要进游戏才报(日志里搜 `Failed to compile Material`)。
- 可重复运行：`MF_WaterSurface`/`PP_Underwater` 清空节点重建；`M_WaterSurface`/`MI_WaterSurface` 删掉后从插件材质重新复制。
- 改波浪只改 `WaterWave.inc` 再重跑。

## 几个不能踩的点
- **`MPC_Water` 里已有的参数不能重建**：材质是按参数的内部编号(GUID)引用它的，不是按名字。脚本只追加新参数、去掉不要的，已有的原样留着；
  整个列表重建会让所有引用它的材质(包括水花粒子的 `M_WaterSplash` 这种本脚本管不到的)报 `CollectionParameter has invalid parameter`。
- **水面的顶点偏移只用我们的波浪**，插件材质自己的偏移(纹理浪的高度通道)丢掉：水面的形状必须只有一个来源，否则网格和后处理/C++ 算的水面对不上。
- **色调映射之前的后处理材质里不要乘预曝光**：引擎读场景颜色时已经除掉、输出时再乘回去，材质里看到的就是真实亮度。
- **后处理里重建像素的世界坐标用视口坐标(0 号纹理坐标)配 `ScreenToTranslatedWorld`**，不要用像素坐标配 `SVPositionToTranslatedWorld`：
  这个后处理在超分辨率(TSR)放大之后跑，像素坐标是输出分辨率的，那个矩阵是按内部渲染分辨率建的，算出的点会偏(内部 74% 时屏幕中心低 2 厘米)。

## M_WaterSurface 在插件材质上改了什么
在原材质最终的材质属性后面接一组 Break/Make，只换这几项，其余(水色、法线贴图、折射、反射、单层水的吸收散射)原样保留：
- **顶点偏移**=`MF_WaterSurface` 的输出。浪幅系数和层数默认读顶点 `UV0`(我们的水面网格写的)；
  关掉静态开关 `Wave From Vertex Data` 就改用材质参数 `Wave Amplitude Factor`/`Wave Octaves`。
- **法线**=像素着色器里的 Custom 节点 `WavePixelNormal`(脚本里的 `pixel_normal_code`)算的逐像素波浪法线，再叠原材质的法线贴图(纹理浪)。
  水面网格本身是平的，切线空间=世界空间。
  - 同一个波浪函数算到最多 36 层(网格/查询/后处理只用前 12 层)，三个采样点合在一个循环里，另外两点只记相对第一个点的偏移和相位差
    (第一个点的相位先对 2π 取余)，避免世界坐标几公里时高层相位差被 float 舍入吃掉；常数从 `WaterWave.inc` 里读。
  - 层数按像素在水面上盖多大来定：一层浪的波长至少是像素大小的 N 倍才算，N 是材质参数 `Wave Normal Pixels`(默认 2.5，调小更锐但远处更容易闪)；
    像素大小取偏向长边的折中(长边^0.75×短边^0.25)。近处 36 层，越远越少。
  - 背面(从水下往上看)的层数另有上限：材质参数 `Underside Normal Octaves`(默认 12)，太多的话透过水面看到的画面全是噪点。
    背面的细碎折射扰动主要靠纹理浪，强度是参数 `Underside Detail Normal Strength`(默认 1，即原强度；贴图有多级缩小，不出噪点)。
    背面折射保留多少是参数 `Underside Refraction Strength`(默认 0.3；调大扰动更明显，但贴着水面看时屏幕两边的竖条会回来)。
  - 照原版按距离把法线往竖直方向收，最多收 80%。
  - 叠纹理浪的强度是材质参数 `Detail Normal Strength`(默认 0.25)。两个新参数都在分组 `Forever Wave` 里。
  - 掠射角处陡浪会让反射方向朝下、反射出来是黑的：照原版的 `R.y = abs(R.y)`，把反射方向翻回朝上再反推法线，只处理正面。
  - 下雨时再加一层雨点的涟漪，正反两面都有(从水下往上看也看得到)：Custom 节点 `RainRipple`，和地面水坑同一张贴图、同一个算法
    (`Tools/Internal/Weather/weather_ground.hlsl`：六层不同大小和朝向，每个落点每轮随机打不打)，
    法线叠上涟漪，自发光里再把涟漪的圈提亮一点(水体本身的颜色比反射亮得多，光靠法线几乎看不出来)。
    背面(从水下往上看)的圈一侧提亮、另一侧压暗，像被斜着照亮的小鼓包，在全反射的亮区和能看到天的暗区里都看得出来。
    强度读 `MPC_Water` 的 `WaterRain`(天气组件经水面组件的 `SetRain` 给)，时间用 `WaterTime`，60 米外淡出。
    不直接读天气的参数集 `MPC_Weather`：一个材质最多引用两个参数集，插件的水材质自己用了一个，加上 `MPC_Water` 就满了。
    涟漪贴图 `T_WeatherRipple` 由 `Tools/Internal/Weather/build_weather_assets.py` 生成，**要先跑它再跑本脚本**；缺了脚本只报一行警告，水面照常但没有涟漪。
  - **交互波纹**(人、船、落水的东西推出来的波)只加到法线上：Custom 节点 `InteractRipple` 读状态图集(贴图参数 `RippleAtlas`，水面组件给水面网格的
    动态实例每帧换成最新的那张；默认是引擎的黑图)，四级各取三个点算出水面的坡度、按各级的窗口淡出后相加，乘材质参数 `Ripple Normal Strength`
    (默认 5，分组 `Forever Wave`)、夹到 0.7 以内，和雨点涟漪的法线偏移加在一起。雨点涟漪那条"圈提亮"的路只按 `Ripple Lift Strength`(默认 0.25；1=原样，尾迹会成两道白线，像画上去的)走一点，
    没有白沫，也不挪顶点；为什么要放大 5 倍见 `Source/Forever/Framework/ForeverRippleFrameworkComponent.md`"水面上怎么显示"。
    **没有波纹在算时整段跳过，而且必须是真的分支**(`[branch]`，分支里取样都用指定精度的那种)：被编译器摊平的话水面每个像素每帧都白白取十几次样。
    各级的窗口和开关读 `MPC_Water` 的 `WaterRipple`、`WaterRippleCenter0..3`。
- **背面(从水下往上看)**：全反射角以外原材质是黑的，补上和后处理同一个算法的水体散射亮度(自发光)；折射率向 1 靠拢(原强度贴着水面看时屏幕两边会拉出竖条)。

## 光照(后处理和水面背面共用 `light_block`)
水体散射的亮度=散射颜色×"被这些光照着的白色漫反射面的亮度"，后者直接读引擎这一帧的值：0 号大气光(白天太阳、夜里扮月光的同一盏灯)
到地面的照度×高度角正弦、实时捕获的天光球谐朝上的漫反射值、再加 C++ 给的环境光(`WaterLight`)。再乘"相机越深越暗"和"朝上看亮朝下看暗"两个修正。
单位和场景一致，所以水下和岸上受同一套曝光控制，不需要任何昼夜系数。

## mod 用这套水
- 要做自己的水(泳池之类)：在 mod 的插件里建 `MI_WaterSurface` 的子实例，改水色等参数；mod 自己的网格没有我们写的顶点 UV，
  关掉 `Wave From Vertex Data`，`Wave Amplitude Factor` 设 0 就是平的。
- 别的材质要跟着水面起伏：调 `MF_WaterSurface`。
- 目前只是材质能用：水体的位置和水位没有接口声明，mod 的水里不能游泳、没有水下画面(见 TODO)。
- mod 的水没有交互波纹：状态图集是运行时建的，只有水面组件给地形水面建的那个动态实例拿得到(`RippleAtlas` 在别的实例上是黑图)。

## 调试
`UForeverWaterFrameworkComponent::debugMode`：1 直通；2 把"视线起点在水下"的区域染红(对照水面网格的边缘看半水面的分界)；3 水中路径灰度；
4 屏幕顶上一条"50% 灰漫反射面该有的亮度"(核对光照单位，应当和阳光下的浅色地面差不多亮)；5 水面不叠纹理浪；6 纹理浪按原强度叠。
