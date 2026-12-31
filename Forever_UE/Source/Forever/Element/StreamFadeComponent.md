# StreamFadeComponent.h / .cpp

## 职责

流式生成/销毁时的渐显渐隐(2026-12-15)，`AVehicleElement` 和 `ACitizenElement` 各带一个。只管外观，什么时候销毁由调用方(交通/人口组件)决定。

## 关键设计

- **时长**：控制台变量 `Forever.FadeSeconds`(默认 2 秒，0=不渐变)，运行中改立即生效。
- **接口**：`Appear()` 刚生成时从完全透明开始渐显；`FadeIn()`/`FadeOut()` 从当前程度接着变，已经在往这个方向变时什么也不做，所以调用方可以每帧调；`IsFadedOut()` 淡完了可以销毁；`ShowNow()` 立刻完全显示(被玩家接管时)。
- **只在渐变期间换材质**：开始变透明时，把 Actor 上(含子 Actor)骨骼网格和静态网格的每个材质槽换成 `UStreamFadeMaterials` 给的顶替材质，完全显示后换回。平时用的是原材质，没有额外开销。原来槽上没有覆盖材质的，换回时也清成没有。渐变期间别处又换过材质的槽不动。
- **透明程度走自定义图元数据**第 1 位(`kHiddenDataIndex`；第 0 位是车灯亮度)，不写在材质上，所以同款车能共用一份顶替材质。没写过是 0=完全显示。
- 游戏里不显示的网格(`bHiddenInGame`，如相机组件的编辑器示意模型)跳过。
- 只在渐变期间 Tick。

## 已知限制

- 车灯照出的光不跟着淡，只有灯罩会淡。
- 粒子、控件等不是网格的东西不渐变。

## 依赖关系

- 依赖：`Element/StreamFadeMaterials`。
- 被谁依赖：`AVehicleElement`、`ACitizenElement`、`UForeverTrafficFrameworkComponent`、`UForeverPopulaceFrameworkComponent`。
