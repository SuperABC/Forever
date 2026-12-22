# ModProp.h / ModProp.cpp

## 职责

把一份加载好的资产(`FModAsset`，见 `Mod/ModAssetSubsystem.md`)变成场景里的东西。2026-12-20 由 `AnimatedDecoration`(只管带动画的骨骼网格)扩成三种类型都管。

- `Place(owner, 挂点, asset, 变换)` → `FModProp`：静态网格、骨骼网格建成 `owner` 的组件，Actor 蓝图生成单独的 Actor。句柄统一 `Destroy()`，谁摆的谁销毁。
- `SpawnActor(...)`：一律变成一个 Actor，给要移动、挂接的用(手持武器、投掷预览、`spawn_actor`)；网格用引擎自带的 `AStaticMeshActor`/`ASkeletalMeshActor`，可移动。要在 `FinishSpawning` 之前做别的事(登记所属脚本、写初速度)就用拆开的 `ActorClassOf` + `SetupActor`。
- `MakeVisualOnly(actor)`：关掉全部组件的碰撞和物理，只当模型。

## 关键设计

- **合并渲染不走这里**：家具、树、绿化、站牌里的静态网格由各组件自己合并成 ISM；这里的静态网格只有建筑和园区的装饰(本来就一个一个组件)。
- **骨骼网格**：碰撞预设 BlockAll、形状来自物理资产(不模拟，跟着骨骼走，没有形状就没有碰撞)；看不见不更新姿势，远处降低更新频率。动画序列循环播放、随机起始时间(`FMath`，纯表现，不进 Core 随机流)，在组件注册前写进 `AnimationData`，注册时开始播。
- **Actor**：父类不限，碰撞、逻辑归它自己；不挂到宿主上(建筑、园区都不会动)。父类选 `ASceneElement` 的可以自己定显示距离(见 `SceneElement.md`)，这由摆放的一方读，`Place` 本身不管距离。

## 依赖关系

- 被谁依赖：`ABuildingElement`(装饰、家具，跟近处 LOD)、`UForeverPropFrameworkComponent`(建筑外的，以及建筑装饰里自己定了显示距离的 Actor，按相机距离)、`UForeverZoneFrameworkComponent`(静态网格装饰)、`AAssetElement`、`UForeverThrowableComponent`、`UForeverWeaponVisualComponent`、`UForeverStoryFrameworkComponent::ApplySpawnActor`。
