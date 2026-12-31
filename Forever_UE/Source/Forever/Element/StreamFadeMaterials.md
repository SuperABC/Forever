# StreamFadeMaterials.h / .cpp

## 职责

世界子系统：给**任意**原材质找一个能渐变的顶替材质(2026-12-15)。mod 的载具不用做任何配合，原材质资产从不改动。

## 为什么要顶替

普通不透明材质没有透明度可调，引擎也没有绕开材质的开关。改原材质要逐个动资产，玩家装的 mod 更改不到，所以渐变的 2 秒里临时换成模板。

## 模板

`/Game/Asset/Core/Common/Material/Fade/`，由 `Tools/Internal/StreamFade/build_fade_materials.py` 生成。`MI_Fade_<种类>_<Opaque|Translucent>[_DS]`：

- `Opaque` 顶替不透明和镂空的材质：按比例随机丢像素(抖动)，由 TSR 抹平。不用真半透明：会透过车身看到内部，前后顺序也会错；抖动的阴影也跟着一起渐变。
- `Translucent` 顶替原来就半透明的材质(车窗)：直接乘不透明度。
- `_DS` 双面。

选哪个(`MakeFade`)：
1. 最底层的父材质在 `FindDedicatedTemplate` 表里：用专门的副本(glTF 导入的 `M_Default`、市民身体、车灯)，参数名完全一样，`CopyMaterialUniformParameters` 整套照抄，和原来基本一致。
2. 其它：通用模板，`FillGeneric` 认出多少填多少。市民头像(`TextureStatic`，只有一张颜色贴图)也走这条。
3. 不是表面材质(贴花、后处理等)、模板加载失败：返回空，这个槽不渐变，突然出现/消失。

## 通用模板怎么认(`FillGeneric`)

打包后的游戏里读不到材质节点，能读到的只有参数(名字和值)、用到的贴图、混合模式、单双面、着色模型。
- **法线**：贴图压缩格式是 Normalmap。
- **其它贴图**：先看参数名再看资产名，拆成单词后认常见叫法(`BaseColor`/`Albedo`/`Diffuse`/`_BC`/`_D`，`Rough`/`_R`，`Metal`/`_M`，`ORM`/`RMA`/`MRA` 打包贴图的通道，`Emissive`/`_E`，`Opacity`/`_O`)。颜色贴图必须是 sRGB，粗糙度、金属度必须不是。名字都认不出时，拿一张 sRGB 贴图当颜色。
- **颜色、数值参数**：按名字打分取最像的；划痕、灰尘、闪片等附加层的降分。
- 虚拟贴图填不进普通贴图参数，跳过。
- 颜色写死在材质里、或靠混合/程序化算出来的读不到，用默认灰，每个材质打一条日志。渐变结束换回原材质时会有跳变。某款车觉得明显，就给它的父材质加一个专门的副本(脚本的 `COPIES` + `FindDedicatedTemplate`)。
- 材质实例的静态开关在运行时抄不过来，专门的副本按父材质的默认开关编译。

## 加专门副本时的坑

原材质的 OpacityMask 输入上可能开着"使用固定值"(`UseConstant`)，复制出来还开着，接上的渐变节点不起作用，模型一直是实的；Python 读写不到这个开关，编译也不报错。`TextureStatic` 就是这样，所以头像改用通用模板。新加副本后要看一眼画面。

## 缓存

同一个原材质共用一份顶替材质(`Acquire`/`Release` 计数)，没人用 30 秒后释放，所以占用只和身边正在渐变的种类有关，和装了多少 mod 无关。只引用贴图，不复制。动态材质(市民头像每人一份)用完立刻丢掉。
`WarmUp` 在加载界面的"预热车辆"阶段加载全部模板，`PrecacheOn` 再让引擎提前准备它们的渲染管线(管线没准备好时引擎先不画这个网格，第一次渐变会少画一小段)。

## 依赖关系

- 被谁依赖：`UStreamFadeComponent`、`UForeverTrafficFrameworkComponent::WarmVehicleClasses`。
