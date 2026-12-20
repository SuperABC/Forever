# ForeverPropFrameworkComponent.h / ForeverPropFrameworkComponent.cpp

## 职责

建筑外自由摆放的**骨骼网格和 Actor**(园区装饰、绿化区装饰、站牌、树)按相机距离生成和销毁(2026-12-20)。静态网格不走这里(各组件自己常驻)，建筑里的跟建筑近处 LOD 走(`Element/BuildingElement.md`)。

## 关键设计

- 各组件在生成世界时 `AddProp(asset, 变换)` 登记，拿到 id；`RemoveProp(id)` 注销并立刻销毁。一件都没登记时不 Tick。
- 每 `scanInterval`(0.25 秒)按相机到它的直线距离重新挑一遍：`spawnDistance`(200 米)以内生成、近的先来，超过 `despawnDistance`(230 米)销毁；每帧最多 `maxOpsPerFrame`(2)件。开局生成完(`IsInitialGenerationDone`)之后才开始。
- 怎么摆是 `ModProp::Place`。Actor 的状态不保存，走远再回来是新的一个；蓝图把自己销毁了，要等走远再回来才重新出现。
- 登记项不存档：读档后各组件按 Core 里存的装饰重新登记。

## 依赖关系

- 依赖：`Element/ModProp.h`、`Mod/ModAssetSubsystem.h`、`AForeverFrameworkActor`。
- 被谁依赖：`ForeverZoneFrameworkComponent`、`ForeverGreenFrameworkComponent`、`ForeverTrafficFrameworkComponent`(站牌)、`ForeverVegetationFrameworkComponent`。
